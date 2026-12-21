#include "elrs_service.h"
#include "log.h"
#include "perf.h"
#include <chrono>
#include <iomanip>
#include <map>
#include <sstream>

namespace arx {
namespace {
// Only the flat, typed fields used by these serial controls are accepted.
// In particular a quoted "true", a nested confirm or duplicate slot must
// never count as authorization to send a bind command.
struct Command {
  int slot = 0, baud = 420000, mode = 0;
  std::string port;
  bool confirm = false, show = true;
  bool parse(const std::string &body) {
    if (body.size() > 512) return false;
    std::istringstream in(body);
    std::map<std::string, bool> seen;
    auto quoted = [&](std::string &v) {
      return (in >> std::ws).peek() == '"' && (in >> std::quoted(v)) &&
             v.find_first_of("\\\"\r\n\t") == std::string::npos && v.find('\0') == std::string::npos;
    };
    char c;
    if (!(in >> c) || c != '{') return false;
    do {
      std::string k;
      if (!quoted(k) || !seen.emplace(k, true).second || !(in >> c) || c != ':') return false;
      if (k == "port") {
        if (!quoted(port)) return false;
      } else if (k == "slot" || k == "baud" || k == "mode") {
        int &v = k == "slot" ? slot : k == "baud" ? baud : mode;
        if (!(in >> v)) return false;
      } else if (k == "confirm" || k == "show") {
        if (!(in >> std::boolalpha >> (k == "confirm" ? confirm : show))) return false;
      } else return false;
      if (!(in >> c)) return false;
    } while (c == ',');
    return c == '}' && (in >> std::ws).eof() && slot >= 1 && slot <= kMaxSlots;
  }
};
}  // namespace

std::string ElrsService::json(int n, const elrs::Snapshot &s) const {
  std::ostringstream o;
  o << std::boolalpha << "{\"type\":\"elrs\",\"slot\":" << n << ",\"show\":" << slots_[n].show.load()
    << ",\"mode\":" << slots_[n].mode.load() << ",\"connected\":" << s.connected
    << ",\"reconnecting\":" << s.reconnecting
    << ",\"live\":" << s.live << ",\"demo\":" << s.demo << ",\"port\":" << std::quoted(s.port)
    << ",\"baud\":" << s.baud << ",\"age_ms\":" << s.age_ms << ",\"lq\":" << s.lq
    << ",\"rssi\":" << s.rssi << ",\"snr\":" << s.snr << ",\"bytes\":" << s.bytes
    << ",\"frames\":" << s.frames << ",\"crc_errors\":" << s.crc_errors
    << ",\"error\":" << std::quoted(s.error) << ",\"channels\":[";
  for (size_t i = 0; i < s.channels.size(); ++i) o << (i ? "," : "") << s.channels[i];
  o << "]}";
  return o.str();
}

void ElrsService::start(FeedServer &feeds, Overlay draw) {
  publisher_ = std::thread([this, &feeds, draw] {
    perf::name_thread("ELRS OSD");
    bool active[kMaxSlots + 1]{};
    using Clock = std::chrono::steady_clock;
    Clock::time_point next_report[kMaxSlots + 1]{};
    std::unique_lock<std::mutex> lock(wake_);
    while (!stopping_) {
      changed_ = false;
      lock.unlock();
      bool any = false;
      for (int i = 1; i <= kMaxSlots; ++i) {
        Slot &slot = slots_[i];
        if (!slot.dirty.exchange(false) && !active[i]) continue;
        const auto s = slot.rx.snapshot();
        if (s.connected && Clock::now() >= next_report[i]) {
          next_report[i] = Clock::now() + std::chrono::seconds(5);
          KP_LOGD("[ELRS] 槽位 %d · %s · %d 波特 · %llu 字节 · %llu 帧 · CRC 错误 %llu 次 · 距上次通道帧 %d ms · LQ %d",
                  i, s.port.c_str(), s.baud, static_cast<unsigned long long>(s.bytes),
                  static_cast<unsigned long long>(s.frames), static_cast<unsigned long long>(s.crc_errors),
                  s.age_ms, s.lq);
        }
        if (draw) draw(i, s, slot.mode, slot.show);
        feeds.publish_latest(i, json(i, s));
        active[i] = s.connected || s.reconnecting;
        any |= active[i];
      }
      lock.lock();
      auto ready = [&] { return stopping_ || changed_; };
      if (any) cv_.wait_for(lock, std::chrono::milliseconds(25), ready);
      else cv_.wait(lock, ready);
    }
  });
}

void ElrsService::demo(int slot) {
  std::string status, out;
  api("POST", "/api/elrs/connect", "{\"slot\":" + std::to_string(slot) + ",\"port\":\"demo\"}", status, out);
}

void ElrsService::stop() {
  {
    std::lock_guard<std::mutex> lock(wake_);
    stopping_ = true;
  }
  cv_.notify_one();
  if (publisher_.joinable()) publisher_.join();
  for (auto &slot : slots_) slot.rx.disconnect();
}

bool ElrsService::api(const std::string &method, const std::string &path, const std::string &body,
                      std::string &status, std::string &out) {
  if (method == "GET" && path == "/api/elrs/ports") {
    std::ostringstream o;
    o << "{\"ports\":[";
    bool first = true;
    for (const auto &p : elrs::ports()) {
      o << (first ? "" : ",") << std::quoted(p);
      first = false;
    }
    out = o.str() + "]}";
    return true;
  }
  if (method == "GET" && path == "/api/elrs") {
    out = "{\"receivers\":[";
    for (int i = 1; i <= kMaxSlots; ++i) {
      if (i > 1) out += ',';
      out += json(i, slots_[i].rx.snapshot());
    }
    out += "]}";
    return true;
  }
  if (method != "POST") return false;
  auto fail = [&](const std::string &error, const char *code = "400 Bad Request") {
    status = code;
    std::ostringstream o;
    o << "{\"ok\":false,\"error\":" << std::quoted(error) << "}";
    out = o.str();
    KP_LOGW("[ELRS] %s", error.c_str());
    return true;
  };
  Command c;
  if (!c.parse(body)) return fail("串口请求无效，请检查槽位和参数。");
  // Serial operations run on HTTP workers, never on the engine or video path.
  std::lock_guard<std::mutex> guard(commands_);
  Slot &slot = slots_[c.slot];
  std::string error;
  if (path == "/api/elrs/connect") {
    if (c.port.empty()) return fail("请先选择串口。");
    const auto current = slot.rx.snapshot();
    if (current.connected || current.reconnecting) return fail("请先断开当前串口。", "409 Conflict");
    if (c.port != "demo") {
      for (int i = 1; i <= kMaxSlots; ++i) {
        const auto other = slots_[i].rx.snapshot();
        if ((other.connected || other.reconnecting) && other.port == c.port)
          return fail("串口已由槽位 " + std::to_string(i) + " 使用。", "409 Conflict");
      }
    }
    error = slot.rx.connect(c.port, c.baud, [n = c.slot](const std::string &line, bool warning) {
      if (warning) KP_LOGW("槽位 %d %s", n, line.c_str());
      else KP_LOGI("槽位 %d %s", n, line.c_str());
    });
  } else if (path == "/api/elrs/disconnect") {
    slot.rx.disconnect();
  } else if (path == "/api/elrs/display") {
    if (c.mode != 1 && c.mode != 2) return fail("请选择摇杆模式 1 或 2。");
    slot.mode = c.mode;
    slot.show = c.show;
  } else if (path == "/api/elrs/bind") {
    if (!c.confirm || c.port.empty()) return fail("对频前需要确认接收机和串口。");
    if (slot.rx.snapshot().port != c.port) return fail("串口已变更，请重新确认。", "409 Conflict");
    error = slot.rx.bind();
  } else return false;
  {
    std::lock_guard<std::mutex> lock(wake_);
    slot.dirty = true;
    changed_ = true;
  }
  cv_.notify_one();
  if (!error.empty()) return fail(error, "409 Conflict");
  out = "{\"ok\":true}";
  return true;
}
}  // namespace arx
