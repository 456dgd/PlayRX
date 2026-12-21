#include "elrs.h"
#include "crsf.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <string_view>
#include <system_error>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <filesystem>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <termios.h>
#include <IOKit/serial/ioss.h>
#else
// Linux termios2 supports the non-standard ELRS baud rate (420000).
#include <asm/termbits.h>
#endif
#endif

namespace arx::elrs {
namespace {

int64_t now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool valid_port(std::string_view name) {
#ifdef _WIN32
  return name.starts_with("COM") && name.size() > 3 && name.size() <= 8 && name[3] != '0' &&
         name.find_first_not_of("0123456789", 3) == std::string_view::npos;
#elif defined(__APPLE__)
  return (name.starts_with("/dev/cu.usb") || name.starts_with("/dev/cu.wchusb") ||
          name.starts_with("/dev/cu.SLAB_USBtoUART")) &&
         name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-", 5)
             == std::string_view::npos;
#else
  return (name.starts_with("/dev/ttyUSB") || name.starts_with("/dev/ttyACM")) && name.size() > 11 &&
         name.find_first_not_of("0123456789", 11) == std::string_view::npos;
#endif
}

std::string system_error(const char *message) {
#ifdef _WIN32
  const auto code = GetLastError();
#else
  const auto code = errno;
#endif
  return std::string(message) + "（系统错误 " + std::to_string(code) + "）";
}

class Serial {
 public:
  ~Serial() { close(); }
  std::string open(const std::string &name, int baud) {
    constexpr auto unavailable = "无法打开串口，请检查占用、权限和 USB 连接";
    constexpr auto unsupported = "串口配置失败，请检查驱动是否支持所选波特率";
#ifdef _WIN32
    _port = CreateFileA(("\\\\.\\" + name).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (_port == INVALID_HANDLE_VALUE) return system_error(unavailable);
    DCB config{};
    config.DCBlength = sizeof(config);
    if (!GetCommState(_port, &config)) return system_error(unsupported);
    config.BaudRate = baud;
    config.ByteSize = 8;
    config.Parity = NOPARITY;
    config.StopBits = ONESTOPBIT;
    config.fBinary = TRUE;
    config.fParity = config.fErrorChar = config.fNull = config.fAbortOnError = FALSE;
    config.fOutxCtsFlow = config.fOutxDsrFlow = config.fDsrSensitivity = FALSE;
    config.fInX = config.fOutX = FALSE;
    config.fDtrControl = DTR_CONTROL_DISABLE;
    config.fRtsControl = RTS_CONTROL_DISABLE;
    // Read available bytes immediately, or wait up to 20 ms for the first byte.
    COMMTIMEOUTS timeout{MAXDWORD, MAXDWORD, 20, 0, 100};
    if (!SetCommState(_port, &config) || !SetCommTimeouts(_port, &timeout))
      return system_error(unsupported);
    PurgeComm(_port, PURGE_RXCLEAR);
    _device = name;
    _next_probe = now_ms() + 1000;
#else
    _fd = ::open(name.c_str(), O_RDWR | O_NONBLOCK | O_NOCTTY | O_NOFOLLOW | O_CLOEXEC);
    if (_fd < 0) return system_error(unavailable);
    struct stat st{};
    if (fstat(_fd, &st) || !S_ISCHR(st.st_mode)) return "所选设备不是串口";
    if (ioctl(_fd, TIOCEXCL)) return system_error(unavailable);
#ifdef __APPLE__
    termios config{};
    if (tcgetattr(_fd, &config)) return system_error(unsupported);
    cfmakeraw(&config);
    config.c_cflag = CS8 | CLOCAL | CREAD;
    speed_t speed = baud;
    if (cfsetspeed(&config, B115200) || tcsetattr(_fd, TCSANOW, &config) || ioctl(_fd, IOSSIOSPEED, &speed))
      return system_error(unsupported);
#else
    termios2 config{};
    if (ioctl(_fd, TCGETS2, &config)) return system_error(unsupported);
    config.c_iflag = config.c_oflag = config.c_lflag = 0;
    config.c_cflag = BOTHER | CS8 | CLOCAL | CREAD;
    config.c_ispeed = config.c_ospeed = baud;
    config.c_cc[VMIN] = 1;
    config.c_cc[VTIME] = 0;
    if (ioctl(_fd, TCSETS2, &config)) return system_error(unsupported);
#endif
#endif
    return {};
  }

  void close() {
#ifdef _WIN32
    if (_port != INVALID_HANDLE_VALUE) CloseHandle(_port);
    _port = INVALID_HANDLE_VALUE;
#else
    if (_fd >= 0) ::close(_fd);
    _fd = -1;
#endif
  }

  // Bounded waits let us expire channels and join promptly on disconnect.
  int read(std::span<uint8_t> buffer) {
#ifdef _WIN32
    DWORD n = 0;
    if (!ReadFile(_port, buffer.data(), static_cast<DWORD>(buffer.size()), &n, nullptr)) return -1;
    // Some USB-UART drivers only return empty reads on unplug. Check the
    // driver and Windows device mapping during idle periods, at most once/s.
    if (!n && now_ms() >= _next_probe) {
      _next_probe = now_ms() + 1000;
      DWORD flags = 0;
      char target[512];
      if (!ClearCommError(_port, &flags, nullptr)) return -1;
      if (!QueryDosDeviceA(_device.c_str(), target, sizeof(target)) && GetLastError() == ERROR_FILE_NOT_FOUND)
        return -1;
    }
    return static_cast<int>(n);
#else
    pollfd p{_fd, POLLIN, 0};
    int ready = poll(&p, 1, 20);
    if (ready < 0) return errno == EINTR ? 0 : -1;
    if (!ready) return 0;
    if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) { errno = EIO; return -1; }
    auto n = ::read(_fd, buffer.data(), buffer.size());
    if (n < 0 && (errno == EINTR || errno == EAGAIN)) return 0;
    if (!n) { errno = EIO; return -1; }
    return static_cast<int>(n);
#endif
  }

  std::string send_bind() {
    constexpr auto frame = crsf::bind_frame();
    constexpr auto failure = "发送对频指令失败，请检查 USB 转串口模块";
#ifdef _WIN32
    DWORD n = 0;
    if (!WriteFile(_port, frame.data(), frame.size(), &n, nullptr)) return system_error(failure);
#else
    auto n = ::write(_fd, frame.data(), frame.size());
    if (n < 0) return system_error(failure);
#endif
    return static_cast<size_t>(n) == frame.size() ? "" : "串口写入不完整，对频指令发送失败";
  }

 private:
#ifdef _WIN32
  HANDLE _port = INVALID_HANDLE_VALUE;
  std::string _device;
  int64_t _next_probe = 0;
#else
  int _fd = -1;
#endif
};

// Feed the same parser and expiration logic as a real serial port.
void simulate(crsf::Decoder &decoder, int64_t now) {
  std::array<uint8_t, 26> rc{0xc8, 24, 0x16};
  const double t = now * 0.001;
  for (int ch = 0; ch < 16; ++ch) {
    const int value = ch < 4 ? 992 + int(800 * std::sin(t * (1.4 + ch * 0.4) + ch)) : 992;
    for (int bit = 0; bit < 11; ++bit) {
      const int idx = ch * 11 + bit;
      rc[3 + idx / 8] |= ((value >> bit) & 1) << (idx % 8);
    }
  }
  rc.back() = crsf::crc8({rc.data() + 2, 23});
  decoder.feed(rc, now);
  if (decoder.state.frames % 10 == 1) {
    std::array<uint8_t, 14> stats{0xc8, 12, 0x14, 54, 57, 99, 8};
    stats.back() = crsf::crc8({stats.data() + 2, 11});
    decoder.feed(stats, now);
  }
}
}  // namespace

std::vector<std::string> ports() {
  std::vector<std::string> result;
#ifdef _WIN32
  HKEY devices;
  if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DEVICEMAP\\SERIALCOMM", 0, KEY_QUERY_VALUE, &devices)
      != ERROR_SUCCESS) return result;
  for (DWORD i = 0;; ++i) {
    char name[512], port[32]{};
    DWORD len = sizeof(name), size = sizeof(port), type = 0;
    auto rc = RegEnumValueA(devices, i, name, &len, nullptr, &type, reinterpret_cast<BYTE *>(port), &size);
    if (rc == ERROR_MORE_DATA) continue;
    if (rc != ERROR_SUCCESS) break;
    if (type == REG_SZ && size && size <= sizeof(port) && !port[size - 1] && valid_port(port))
      result.emplace_back(port);
  }
  RegCloseKey(devices);
#else
  std::error_code ec;
  for (std::filesystem::directory_iterator it("/dev", ec), end; !ec && it != end; it.increment(ec)) {
    const auto path = it->path().string();
    if (valid_port(path) && std::filesystem::is_character_file(it->symlink_status(ec))) result.push_back(path);
  }
#endif
  std::sort(result.begin(), result.end(), [](const auto &a, const auto &b) {
    return a.size() == b.size() ? a < b : a.size() < b.size();
  });
  result.erase(std::unique(result.begin(), result.end()), result.end());
  return result;
}

struct Receiver::Impl {
  std::mutex commands, data;
  std::condition_variable wake;
  std::thread reader;
  std::atomic<bool> stopping{false};
  Serial serial;
  crsf::Decoder decoder;
  Log log;
  int64_t opened = 0, next_bind = 0;

  void report(const std::string &message, bool warning = false) const {
    if (log) log("[ELRS] " + message, warning);
  }

  void stop(bool announce) {
    {
      std::lock_guard lock(data);
      stopping = true;
    }
    wake.notify_one();
    if (reader.joinable()) reader.join();
    serial.close();
    std::string message;
    {
      std::lock_guard lock(data);
      if (decoder.state.connected) message = decoder.state.port + " 已断开";
      if (decoder.state.reconnecting) message = decoder.state.port + " 已停止自动重连";
      decoder = {};
    }
    if (announce && !message.empty()) report(message);
    log = {};
  }

  // Called by the reader only, after a previously opened device failed.
  // Retry the exact port and configuration. Never issue a command on reopen.
  bool reconnect(const std::string &port, int baud, std::string error) {
    error = port + " " + error + "，每 3 秒尝试重连";
    {
      std::lock_guard lock(data);
      decoder = {};  // drop partial packets, stale channels and link stats
      decoder.state.port = port;
      decoder.state.baud = baud;
      decoder.state.reconnecting = true;
      decoder.state.error = error;
    }
    serial.close();
    report(error, true);
    while (!stopping) {
      {
        std::unique_lock lock(data);
        if (wake.wait_for(lock, std::chrono::seconds(3), [&] { return stopping.load(); })) break;
      }
      auto list = ports();
      if (stopping || std::find(list.begin(), list.end(), port) == list.end()) continue;
      auto failure = serial.open(port, baud);
      if (!failure.empty()) {
        serial.close();
        auto message = port + " " + failure + "，每 3 秒尝试重连";
        if (message != error) {
          error = message;
          {
            std::lock_guard lock(data);
            decoder.state.error = error;
          }
          report(error, true);
        }
        continue;
      }
      {
        std::lock_guard lock(data);
        if (stopping) break;
        opened = now_ms();
        decoder.state.connected = true;
        decoder.state.reconnecting = false;
        decoder.state.error.clear();
      }
      report(port + " 已重新连接，等待 CRSF 数据");
      return true;
    }
    return false;
  }

  void run(bool demo, const std::string &port, int baud) {
    uint8_t buffer[1024];
    bool live = false, warned = false;
    int64_t next_warning = opened + 3000;
    uint64_t last_crc = 0;
    while (!stopping) {
      if (demo) std::this_thread::sleep_for(std::chrono::milliseconds(10));
      const int n = demo ? 0 : serial.read(buffer);
      if (stopping) break;
      if (n < 0) {
        if (!reconnect(port, baud, system_error("串口读取失败，请检查 USB 连接"))) break;
        live = warned = false;
        next_warning = opened + 3000;
        last_crc = 0;
        continue;
      }
      const int64_t now = now_ms();
      std::string message;
      bool warning = true;
      {
        std::lock_guard lock(data);
        if (demo) simulate(decoder, now);
        else decoder.feed({buffer, static_cast<size_t>(n)}, now);
        const auto &state = decoder.state;
        if (live != state.live) {
          live = state.live;
          warning = !live;
          message = live ? "已收到 CRSF 摇杆数据" : "通道数据超时或链路失效，已清除摇杆显示";
        } else if (now >= next_warning) {
          if (!state.frames && !warned) {
            warned = true;
            message = state.bytes ? "收到串口数据但没有有效通道帧，请检查波特率、CRSF 协议和遥控器连接"
                                  : "串口暂无数据，请检查接收机供电、共地、TX/RX 交叉接线和遥控器连接";
          } else if (state.crc_errors > last_crc) {
            message = "CRSF 校验失败累计 " + std::to_string(state.crc_errors) + " 次，请检查波特率和接线";
          }
          next_warning = now + 5000;
          last_crc = state.crc_errors;
        }
      }
      if (!message.empty()) report(port + " " + message, warning);
    }
  }
};

Receiver::Receiver() : _impl(std::make_unique<Impl>()) {}
Receiver::~Receiver() { _impl->stop(false); }

std::string Receiver::connect(const std::string &port, int baud, Log log) {
  auto &p = *_impl;
  std::lock_guard command(p.commands);
  const bool demo = port == "demo";
  std::string error;
  if (baud != 420000 && baud != 400000 && baud != 115200 && baud != 460800 && baud != 921600) {
    error = "不支持所选波特率";
  } else if (!demo) {
    auto list = ports();
    if (!valid_port(port) || std::find(list.begin(), list.end(), port) == list.end())
      error = "串口不存在，请刷新列表并选择 USB 转串口模块";
  }
  if (!error.empty()) return error;
  p.stop(true);
  p.log = std::move(log);
  if (!demo) error = p.serial.open(port, baud);
  p.opened = now_ms();
  p.stopping = false;
  {
    std::lock_guard lock(p.data);
    p.decoder.state.port = port;
    p.decoder.state.baud = baud;
    p.decoder.state.demo = demo;
    p.decoder.state.connected = error.empty();
    if (error.empty()) {
      try {
        p.reader = std::thread(&Impl::run, &p, demo, port, baud);
      } catch (const std::system_error &) {
        error = "无法创建串口读取线程";
      }
    }
    if (!error.empty()) {
      p.serial.close();
      p.decoder.state.connected = false;
      p.decoder.state.error = error;
      p.log = {};
    }
  }
  if (!error.empty()) return error;
  if (demo) p.report("已启动模拟摇杆，未连接真实接收机");
  else p.report(port + " 已打开，波特率 " + std::to_string(baud) + "，等待 CRSF 数据");
  return error;
}

void Receiver::disconnect() {
  std::lock_guard command(_impl->commands);
  _impl->stop(true);
}

std::string Receiver::bind() {
  auto &p = *_impl;
  std::lock_guard command(p.commands);
  std::string error, port;
  {
    std::lock_guard lock(p.data);
    const auto &state = p.decoder.state;
    const int64_t now = now_ms();
    port = state.port;
    if (state.reconnecting) error = "正在等待串口重连，无法发送对频指令";
    else if (!state.connected) error = "请先连接接收机串口";
    else if (state.demo) error = "模拟模式无法发送对频指令";
    else if (state.live) error = "遥控器仍有通道数据，请先关闭遥控器再对频";
    else if (now - p.opened < 500) error = "正在检测遥控器连接，请稍候重试";
    else if (now < p.next_bind) error = "请勿重复发送对频指令，至少间隔 3 秒";
    else {
      p.next_bind = now + 3000;
      error = p.serial.send_bind();
    }
  }
  if (error.empty())
    p.report(port + " 已发送对频请求（需 ELRS 3.4.0 及以上和双向串口）。请确认指示灯双闪后在遥控器上选择 Bind");
  return error;
}

Snapshot Receiver::snapshot() const {
  std::lock_guard lock(_impl->data);
  if (_impl->decoder.state.connected) _impl->decoder.refresh(now_ms());
  return _impl->decoder.state;
}

}  // namespace arx::elrs
