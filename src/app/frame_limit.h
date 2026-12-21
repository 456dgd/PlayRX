#pragma once
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string_view>

namespace arx {

// A setting in the config file or an integer JSON value. Zero is unlimited.
inline int parse_frame_limit(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == text.npos) return -1;
  text = text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
  int n = 0;
  const auto end = text.data() + text.size();
  const auto r = std::from_chars(text.data(), end, n);
  return r.ec == std::errc{} && r.ptr == end && n >= 0 && n <= 240 ? n : -1;
}

// One per video source. The radio and capture threads never sleep here.
// A fixed schedule avoids turning 60 -> 30 into 60 -> 20 whenever a source
// frame arrives a fraction of a millisecond early.
class FrameLimit {
 public:
  using Clock = std::chrono::steady_clock;
  struct Stats {
    double fps = 0;
    uint64_t skipped = 0;
  };

  void set(int fps) {
    std::lock_guard lock(_mutex);
    const auto period = fps > 0 ? std::chrono::duration_cast<Clock::duration>(std::chrono::seconds(1)) / fps
                                : Clock::duration::zero();
    if (_period == period) return;
    _period = period;
    _run = {};
  }
  void reset() {
    std::lock_guard lock(_mutex);
    _run = {};
  }
  bool accept(Clock::time_point now = Clock::now()) {
    std::lock_guard lock(_mutex);
    auto &s = _run;
    if (_period.count()) {
      if (s.started && now < s.due) {
        ++s.stats.skipped;
        return false;
      }
      // Allow a small scheduling margin only on initial alignment. Do not
      // carry missed deadlines through a stall or queue frames for catch-up.
      if (!s.started || now - s.due >= _period) {
        const auto slack = std::min(_period / 5, std::chrono::duration_cast<Clock::duration>(std::chrono::milliseconds(4)));
        s.due = now + _period - slack;
      } else {
        s.due += _period;
      }
    }
    if (!s.started || now - s.last > kStale) {
      s.started = true;
      s.window = now;
      s.count = 0;
      s.stats.fps = 0;
    } else {
      ++s.count;
      const std::chrono::duration<double> elapsed = now - s.window;
      if (elapsed.count() >= 1) {
        s.stats.fps = s.count / elapsed.count();
        s.window = now;
        s.count = 0;
      }
    }
    s.last = now;
    return true;
  }

  Stats stats(Clock::time_point now = Clock::now()) const {
    std::lock_guard lock(_mutex);
    auto result = _run.stats;
    if (now - _run.last > kStale) result.fps = 0;
    return result;
  }

 private:
  static constexpr auto kStale = std::chrono::milliseconds(1250);
  mutable std::mutex _mutex;
  // Native clock ticks keep additions exact on platforms with sub-microsecond clocks.
  Clock::duration _period{};
  struct Run {
    bool started = false;
    Clock::time_point due{}, last{}, window{};
    unsigned count = 0;
    Stats stats;
  } _run;
};

}  // namespace arx
