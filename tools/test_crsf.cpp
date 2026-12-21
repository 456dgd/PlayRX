// Offline CRSF protocol and receiver lifecycle test. Never opens a real port.
#include "crsf.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

using namespace arx::elrs;
using namespace std::chrono_literals;

namespace {
void check(bool ok, const char *what) {
  if (ok) return;
  std::fprintf(stderr, "CRSF check failed: %s\n", what);
  std::exit(1);
}

// Fixed reference packet, including limits, 11-bit crossings and an embedded
// sync byte. The decoder and demo generator are not used to build these bytes.
constexpr std::array<uint8_t, 26> packed{
    0xc8, 0x18, 0x16, 0xac, 0x00, 0xdf, 0xc4, 0xff, 0xf7, 0x7f, 0x00, 0x04, 0xc0,
    0xff, 0xc8, 0x08, 0x10, 0xa9, 0x41, 0x57, 0x88, 0x5d, 0xa6, 0x14, 0xf8, 0x17};
constexpr std::array<int, 16> channels{
    172, 992, 1811, 1023, 2047, 0, 1, 2046, 200, 513, 1700, 928, 133, 1211, 1321, 1984};
constexpr std::array<uint8_t, 14> stats{
    0xc8, 0x0c, 0x14, 0x54, 0x2b, 0x58, 0xfe, 0x01, 0x02, 0x03, 0x35, 0x3a, 0xf6, 0x7a};

// Betaflight crsfRxBind(): https://github.com/betaflight/betaflight/blob/master/src/main/rx/crsf.c
static_assert(crsf::bind_frame() == std::array<uint8_t, 9>{0xc8, 7, 0x32, 0xec, 0xc8, 0x10, 1, 0x9e, 0xe8});

void protocol() {
  crsf::Decoder decoder;
  const auto &s = decoder.state;
  for (uint8_t b : packed) decoder.feed({&b, 1}, 0);
  check(s.channels == channels && s.frames == 1 && s.bytes == 26 && s.live, "fragmented RC packet");
  decoder.feed(stats, 200);
  check(s.lq == 88 && s.rssi == -43 && s.snr == -2 && s.age_ms == 200, "link stats and active antenna");
  auto bad = packed;
  bad[5] ^= 0x20;
  decoder.feed(bad, 499);
  check(s.crc_errors == 1 && s.frames == 1 && s.age_ms == 499 && s.live, "bad CRC ignored");
  decoder.feed(stats, 500);
  check(!s.live && s.age_ms == 500 && s.channels == Snapshot{}.channels, "stats cannot keep RC alive");
  decoder.refresh(2000);
  check(s.lq == -1 && s.rssi == 0 && s.snr == 0, "link stats expire");

  std::vector<uint8_t> batch{0xc8, 0x01, 0xc8, 0xff, 0x00, 0xc8, 0x3e, 0x16, 0xac};
  batch.insert(batch.end(), packed.begin(), packed.end());
  batch.insert(batch.end(), stats.begin(), stats.end());
  auto extended = packed;
  extended[1] = 25;
  extended.back() = 3;  // ELRS extended arming status
  batch.insert(batch.end(), extended.begin(), extended.end());
  batch.push_back(0xac);
  decoder.feed(batch, 2050);
  check(s.channels == channels && s.live && s.frames == 3 && s.lq == 88,
        "bad length, truncated prefix, multiple packets and extended frame");

  auto short_packet = packed;
  short_packet[1] = 23;
  short_packet[24] = 0x6b;
  decoder.feed({short_packet.data(), 25}, 2200);
  check(s.frames == 3 && s.age_ms == 150, "short packet with a correct CRC");
  std::array<uint8_t, 64> full;
  full.fill(0xff);
  std::copy_n(packed.begin(), 25, full.begin());
  full[1] = 62;
  full.back() = 0x41;
  decoder.feed(full, 2400);
  check(s.frames == 4 && s.age_ms == 0 && s.channels == channels, "maximum size packet");
  decoder.feed({packed.data(), 25}, 2410);
  decoder.feed({packed.data() + 25, 1}, 2990);
  check(s.frames == 4 && !s.live, "stale partial frame discarded after a break");

  for (int b = 0; b < 256; ++b) {
    std::array<uint8_t, 128> noise;
    noise.fill(static_cast<uint8_t>(b));
    noise[0] = 0xc8;
    noise[2] = 0x16;
    decoder.feed(noise, 3000);
    const auto before = s.frames;
    decoder.feed(packed, 3000);
    check(s.frames == before + 1 && s.channels == channels, "resynchronization after arbitrary lengths");
  }
}

void lifecycle() {
  Receiver rx;
  check(!rx.bind().empty(), "disconnected bind refused");
  check(!rx.connect("demo", 0).empty(), "unsupported baud refused");
  for (const char *port : {"", "COM1\\bad", "\\\\.\\COM1", "/tmp/x", "/dev/ttyUSB0/../null", "demo.exe"})
    check(!rx.connect(port, 420000).empty(), "arbitrary file or device path refused");
  check(!rx.snapshot().connected && !rx.snapshot().reconnecting, "invalid names did not start a reader");

  std::atomic<int> logs{0};
  auto log = [&](const std::string &line, bool warning) {
    check(!warning, "demo has no warnings");
    check(line.starts_with("[ELRS] "), "log prefix");
    ++logs;
  };
  check(rx.connect("demo", 420000, log).empty(), "demo started");
  auto until = std::chrono::steady_clock::now() + 2s;
  while (rx.snapshot().frames < 4 && std::chrono::steady_clock::now() < until)
    std::this_thread::sleep_for(5ms);
  auto s = rx.snapshot();
  check(s.demo && s.connected && !s.reconnecting && s.live && s.frames >= 4 && s.lq == 99 && s.crc_errors == 0,
        "demo through real parser");
  check(!rx.bind().empty(), "demo cannot write a bind packet");
  rx.disconnect();
  s = rx.snapshot();
  check(!s.demo && !s.connected && !s.reconnecting && !s.live && s.frames == 0 &&
            s.channels == Snapshot{}.channels && logs >= 3,
        "disconnect clears data and stops callbacks");
  rx.disconnect();
  std::atomic<bool> polling{true};
  std::thread observer([&] {
    while (polling) {
      auto sample = rx.snapshot();
      check(!sample.live || (sample.demo && sample.connected && sample.frames > 0), "snapshot consistency");
      std::this_thread::sleep_for(1ms);
    }
  });
  for (int i = 0; i < 12; ++i) {
    check(rx.connect("demo", 420000).empty(), "reconnect");
    std::this_thread::sleep_for(2ms);
    rx.disconnect();
  }
  polling = false;
  observer.join();
}
}  // namespace

int main() {
  protocol();
  lifecycle();
  std::puts("CRSF parsing, timeouts, bind packet, port validation and demo lifecycle passed.");
}
