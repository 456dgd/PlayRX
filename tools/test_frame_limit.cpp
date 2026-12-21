#include "frame_limit.h"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace std::chrono_literals;
using Clock = arx::FrameLimit::Clock;

int main() {
  using arx::parse_frame_limit;
  assert(parse_frame_limit("0") == 0 && parse_frame_limit(" 240\r") == 240);
  for (const char *s : {"", " ", "-1", "241", "25.5", "30s", "true", "\"30\"", "999999999999999"})
    assert(parse_frame_limit(s) < 0);

  const Clock::time_point start{};
  for (int source : {50, 60}) {
    for (int limit : {0, 1, 15, 24, 25, 30, 37, 50, 60, 120, 240}) {
      arx::FrameLimit limiter;
      limiter.set(limit);
      int passed = 0;
      Clock::time_point t;
      for (int i = 0; i < 10 * source; ++i) {
        // A fixed delay after each output frame would lose the early arrivals.
        t = start + std::chrono::duration_cast<Clock::duration>(std::chrono::nanoseconds(1000000000LL * i / source))
                  + (i % 3 == 1 ? 1ms : 0ms);
        if (limiter.accept(t)) ++passed;
      }
      const auto stats = limiter.stats(t);
      const int expected = limit ? std::min(source, limit) : source;
      std::printf("%d Hz -> cap %d: %d pictures in 10 s, measured %.1f fps\n", source, limit, passed, stats.fps);
      assert(passed == expected * 10);
      assert(stats.skipped + passed == static_cast<unsigned>(source * 10));
      assert(std::abs(stats.fps - expected) < 1.1);
      assert(limiter.stats(t + 2s).fps == 0);
    }
  }
  arx::FrameLimit a, b;
  a.set(30);
  b.set(30);
  assert(a.accept(start) && b.accept(start));
  assert(!a.accept(start + 10ms));
  a.set(30);
  assert(!a.accept(start + 11ms));  // unrelated settings do not grant a free frame
  assert(a.accept(start + 3s) && !a.accept(start + 3001ms));  // no burst after a stall
  a.reset();
  assert(a.accept(start + 3002ms) && a.stats(start + 3002ms).skipped == 0);
  a.set(1);
  assert(a.accept(start + 3003ms) && !a.accept(start + 3500ms));
  a.set(0);
  assert(a.accept(start + 3501ms) && a.accept(start + 3502ms));
}
