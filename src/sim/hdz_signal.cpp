#include "hdz_signal.h"
#include "hdz.h"
#include "fft.h"
#include "tables.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <random>

namespace arx::sim {
namespace {
using namespace hdz;
using cf = std::complex<float>;
constexpr int kFrames = kHdzTestFrames;
constexpr int kSymbols = kFrames * FRAME + 1;

// Solid bars: only the DC field of each block is populated. The first half of the bits are
// stored in each cell's low two bits, the rest in its high two bits.
void block(uint8_t *p, int dc, bool chroma) {
  const int len = chroma ? 9 : 22;
  auto put = [&](int at, int n, int value) {
    for (int i = 0; i < n; ++i) {
      const int bit = at + i;
      p[bit / 2 % len] |= ((value >> (n - i - 1)) & 1) << (bit % 2 + (bit >= len * 2 ? 2 : 0));
    }
  };
  put(0, chroma ? 5 : 6, chroma ? 22 : 40);
  put(chroma ? 10 : 21, 1, dc < 0);
  put(chroma ? 14 : 25, chroma ? 6 : 8, std::abs(dc));
}

std::vector<uint8_t> picture(int frame) {
  std::vector<uint8_t> p(STREAM);
  for (size_t u = 0; u < STREAM / UNIT; ++u) {
    const int x = u % UNITS, y = u / UNITS;
    const int bar = x / 10;
    const bool box = y >= 68 && y < 78 && x >= frame * 9 && x < frame * 9 + 5;
    const int luma = box ? 162 : y >= 60 ? -126 : 120 - 48 * bar;
    uint8_t *unit = &p[u * UNIT];
    block(unit, luma, false);
    block(unit + 22, luma, false);
    block(unit + 44, y >= 60 ? 0 : (bar % 2 ? -38 : 38), true);
    block(unit + 53, y >= 60 ? 0 : (bar % 3 ? -28 : 28), true);
  }
  return p;
}

// Inverse of the receiver's sign/outer decisions, followed by the cyclic prefix.
std::vector<cf> symbols() {
  std::vector<cf> samples;
  samples.reserve(kSymbols * T);
  std::mt19937 rng(123);
  for (int frame = 0, sym = 0; frame < kFrames; ++frame) {
    const auto cells = picture(frame);
    size_t at = 0;
    for (int s = 0; s < FRAME + (frame == kFrames - 1); ++s, ++sym) {
      cf bins[N]{};
      const bool header = s >= 3 && s <= 15;
      const int phase = (4 - sym % 4) % 4;
      for (int k = 444; k >= -444; --k) {
        if (k >= -11 && k <= 3) continue;
        const int j = k + 513;
        auto &v = bins[(k + N) % N];
        if ((k + 444) % 32 == 8 * phase) {
          v = (rng() & 1) ? 1.8f : -1.8f;
        } else if (header) {
          const auto bits = rng();
          v = cf((bits & 1) ? .71f : -.71f, (bits & 2) ? .71f : -.71f);
        } else {
          const int cell = s >= 17 && DATA_CELL[phase][j] && at < cells.size() ? cells[at++] : rng() & 15;
          const auto level = [&](int a, int bits) {
            const bool pos = (a >= 2) ^ (bits & 1), outer = (a == 0 || a == 3) ^ ((bits >> 2) & 1);
            return (pos ? .447f : -.447f) * (outer ? 2 : 1);
          };
          const int q = XOR_PATTERN[phase][j];
          v = cf(level(q >> 2, cell), level(q & 3, cell >> 1));
        }
      }
      for (size_t i = 0; i < PILOTS.size(); ++i) bins[(PILOTS[i] + N) % N] = 1.8f * PILOT_SIGNS[i];
      for (auto &v : bins) v = std::conj(v);
      fft1024(bins);
      for (int i = -CP; i < N; ++i) samples.push_back(std::conj(bins[(i + N) % N]));
    }
  }
  return samples;
}

// A small windowed sinc interpolator, 27 -> 40 MS/s. Round to a whole pair at the loop boundary.
}  // namespace

std::vector<int16_t> hdz_signal(bool loop) {
  const auto x = symbols();
  constexpr int half = 16;
  float fir[40][2 * half];
  for (int phase = 0; phase < 40; ++phase)
    for (int k = 1 - half; k <= half; ++k) {
      const double a = std::numbers::pi * (k - phase / 40.);
      fir[phase][k + half - 1] = float((a ? std::sin(a) / a : 1.) * (0.5 + 0.5 * std::cos(a / half)));
    }
  const size_t pairs = (x.size() * 40 + 13) / 27;
  std::vector<int16_t> iq(pairs * 2);
  for (size_t i = 0; i < pairs; ++i) {
    const size_t center = i * 27 / 40;
    cf v{};
    for (int k = 1 - half; k <= half; ++k)
      v += fir[i * 27 % 40][k + half - 1] * x[(x.size() + center + k) % x.size()];
    auto q = [](float a) { return int16_t(std::clamp(std::lround(a * 12), -2048L, 2047L) * 16); };
    iq[2 * i] = q(v.real());
    iq[2 * i + 1] = q(v.imag());
  }
  // Loop only the six short frames. The four-symbol pilot and resampling
  // phases must both line up across the boundary.
  constexpr size_t span = size_t(kFrames - 1) * FRAME;
  static_assert(span % 4 == 0 && span * T * 40 % 27 == 0);
  if (loop) iq.resize(span * T * 40 / 27 * 2);
  return iq;
}
}  // namespace arx::sim
