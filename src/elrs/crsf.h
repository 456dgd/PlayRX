// ExpressLRS receiver -> flight controller UART, per
// https://github.com/tbs-fpv/tbs-crsf-spec/blob/main/crsf.md
#pragma once
#include "elrs.h"
#include <algorithm>
#include <climits>
#include <cstring>
#include <span>

namespace arx::elrs::crsf {

constexpr uint8_t crc8(std::span<const uint8_t> bytes, uint8_t poly = 0xd5) {
  uint8_t crc = 0;
  for (uint8_t b : bytes) {
    crc ^= b;
    for (int i = 0; i < 8; ++i)
      crc = static_cast<uint8_t>((crc << 1) ^ ((crc & 0x80) ? poly : 0));
  }
  return crc;
}

// Direct command, destination RX (0xec), origin FC (0xc8), RX_BIND.
// The command CRC covers type through subcommand. The outer CRC includes this CRC too.
constexpr auto bind_frame() {
  std::array<uint8_t, 9> f{0xc8, 7, 0x32, 0xec, 0xc8, 0x10, 0x01};
  f[7] = crc8({f.data() + 2, 5}, 0xba);
  f[8] = crc8({f.data() + 2, 6});
  return f;
}

class Decoder {
 public:
  Snapshot state;

  // Monotonic timestamps in ms. Anything from one byte to a batch of USB
  // transfers is valid. No heap allocation or waiting for a complete packet.
  void feed(std::span<const uint8_t> bytes, int64_t now) {
    // Never complete an old, interrupted packet after the receiver restarts.
    if (_used && now - _last_byte >= 250) _used = 0;
    if (!bytes.empty()) _last_byte = now;
    state.bytes += bytes.size();
    for (uint8_t b : bytes) {
      _buffer[_used++] = b;
      // Track the earliest possible incomplete frame, but allow a later
      // complete one to resynchronize immediately after a corrupt length.
      size_t discard = _used;
      for (size_t i = 0; i < _used; ++i) {
        const uint8_t *p = _buffer.data() + i;
        const size_t available = _used - i;
        if (p[0] != 0xc8 && p[0] != 0 && p[0] != 0xec) continue;
        if (available < 2) {
          discard = std::min(discard, i);
          break;
        }
        const size_t total = 2u + p[1];
        if (total < 14 || total > _buffer.size()) continue;
        if (available >= 3 && p[2] != 0x14 && !(p[2] == 0x16 && total >= 26)) continue;
        if (available < total) {
          discard = std::min(discard, i);
          continue;
        }
        if (available > total) continue;
        if (crc8({p + 2, total - 3}) != p[total - 1]) {
          ++state.crc_errors;
          continue;
        }
        // Newer ELRS versions append a status byte after the 16 channels.
        // Ignore extensions, but never unpack a short frame.
        if (p[2] == 0x16) {
          unsigned bits = 0, count = 0;
          const uint8_t *in = p + 3;
          for (int &channel : state.channels) {
            while (count < 11) {
              bits |= unsigned(*in++) << count;
              count += 8;
            }
            channel = bits & 0x7ff;
            bits >>= 11;
            count -= 11;
          }
          _last_rc = now;
          ++state.frames;
        } else {
          state.rssi = -int(p[7] == 1 ? p[4] : p[3]);
          state.lq = std::min<int>(100, p[5]);
          state.snr = static_cast<int8_t>(p[6]);
          _last_stats = now;
        }
        discard = _used;
        break;
      }
      // Drop processed frames and impossible prefixes, retaining up to 63
      // bytes for fragmented frames or resynchronization after an invalid CRC.
      if (discard) {
        _used -= discard;
        if (_used) std::memmove(_buffer.data(), _buffer.data() + discard, _used);
      }
    }
    refresh(now);
  }

  void refresh(int64_t now) {
    state.age_ms = _last_rc < 0 ? -1 : static_cast<int>(std::min<int64_t>(INT_MAX, now - _last_rc));
    state.live = state.age_ms >= 0 && state.age_ms < 500;
    if (!state.live) state.channels.fill(0);
    if (_last_stats < 0 || now - _last_stats >= 1500) {
      state.lq = -1;
      state.rssi = state.snr = 0;
    }
  }

 private:
  int64_t _last_rc = -1, _last_stats = -1, _last_byte = 0;
  std::array<uint8_t, 64> _buffer{};
  size_t _used = 0;
};

}  // namespace arx::elrs::crsf
