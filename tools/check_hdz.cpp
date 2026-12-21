// Offline HDZero receive check. Generate baseband IQ only (no radio); optionally save a 40 MS/s
// recording for PlayRX_sim: check_hdz rec/sim_hdz_R1 && PlayRX_sim --sim rec/sim_hdz_R1.cs16
#include "blocks.h"
#include "hdz_signal.h"
#include "hdz.h"
#include "tables.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace hdz;
using cf = std::complex<float>;
constexpr int kFrames = arx::sim::kHdzTestFrames;

enum class Gap { None, Input, Equalizer };

void check(const std::vector<int16_t> &iq, Gap gap) {
  FrontEnd fe(0);
  Resampler rs(0);
  constexpr size_t bank = 8192;
  // Lose one bank partway through the second frame. A good receiver discards just that frame.
  constexpr size_t lost = (FRAME + 200) * T * 40 / 27 / bank * bank;
  std::vector<cf> y(bank * 27 / 40 + 2);
  std::vector<EqIn> batch;
  std::vector<std::vector<EqIn>> done;
  std::vector<uint8_t> pixels(size_t(W) * H * 4);
  int frames = 0, next = 0;
  fe.set_strips(gap == Gap::None ? 0 : 10);
  auto rows = [&](const uint8_t *cells, size_t n, int start, int end) {
    if (start != next || end <= start || end > ROWS) throw std::runtime_error("non-contiguous strips");
    decode_rows(cells, n, pixels.data(), start, end);
    next = end == ROWS ? 0 : end;
    if (end != ROWS) return;
    const size_t left = size_t(W * 180 + 80) * 4, right = left + 800 * 4;
    const int expected = frames + (frames >= 1 && gap != Gap::None);
    const size_t box = size_t(W * 580 + 40 + expected * 144) * 4;
    if (n != STREAM || expected >= kFrames || pixels[left] < 220 || pixels[left + 2] < 220 ||
        pixels[right] > 20 || pixels[right + 1] < 80 || pixels[box] < 210 || pixels[box + 3] != 255)
      throw std::runtime_error("wrong colour bars, moving box or frame order");
    ++frames;
  };
  for (size_t i = 0; i < iq.size() / 2; i += bank) {
    if (gap == Gap::Input && i == lost) continue;
    const size_t n = rs.process(iq.data() + 2 * i, std::min(bank, iq.size() / 2 - i), y.data());
    batch.clear();
    const bool restart = gap == Gap::Input && i == lost + bank;
    if (restart) {
      if (next == 0) throw std::runtime_error("input test did not interrupt a strip");
      fe.sync_gap(batch);
      next = 0;
    }
    const size_t skip = restart ? Resampler::TAPS : 0;
    fe.push_sync(y.data() + skip, n - skip, batch);
    if (gap == Gap::Equalizer && i == lost) {
      if (next == 0) throw std::runtime_error("equalizer test did not interrupt a strip");
      fe.equalize_gap();
      next = 0;
      continue;
    }
    if (!batch.empty()) {
      fe.equalize(std::move(batch), rows, done);
      if (!done.empty()) batch = std::move(done.back()), done.pop_back();
    }
  }
  const auto st = fe.status();
  const char *name = gap == Gap::None ? "continuous" : gap == Gap::Input ? "input gap" : "equalizer gap";
  std::printf("%s: sync %d, EVM %.1f dB, frames %d, drops %llu\n", name, int(st.locked),
              st.evm_db, frames, (unsigned long long)st.dropped);
  // The final symbol window needs a lookahead, so the last frame is still in progress.
  if (!st.locked || !std::isfinite(st.evm_db) || frames != kFrames - 1 - (gap != Gap::None) ||
      st.dropped != uint64_t(gap != Gap::None)) throw std::runtime_error("HDZero decode failed");

  // No remaining picture or false sync if the input disappears completely.
  batch.clear();
  fe.sync_gap(batch);
  std::fill(y.begin(), y.end(), cf{});
  for (int i = 0; i < 80; ++i) fe.push_sync(y.data(), y.size(), batch);
  if (fe.status().locked || batch.size() != 1 || batch.front().kind != EqIn::Unlock)
    throw std::runtime_error("false lock after signal loss");
}
}  // namespace

int main(int argc, char **argv) {
  if (argc > 2 || (argc == 2 && (argv[1][0] == '-' || !argv[1][0]))) {
    std::fprintf(stderr, "usage: check_hdz [output_prefix]\n");
    return argc == 2 && std::string(argv[1]) == "--help" ? 0 : 2;
  }
  try {
    const auto iq = arx::sim::hdz_signal(false);
    check(iq, Gap::None);
    check(iq, Gap::Input);
    check(iq, Gap::Equalizer);
    if (argc == 2) {
      const std::string base = argv[1];
      std::ofstream f(base + ".cs16", std::ios::binary), meta(base + ".json");
      // Loop the six short frames. The boundary must preserve both the four-symbol pilot phase and
      // the fractional resampling phase. Repeating seven frames causes a false unlock every 117 ms.
      constexpr size_t loop = size_t(kFrames - 1) * FRAME;
      static_assert(loop % 4 == 0 && loop * T * 40 % 27 == 0);
      f.write(reinterpret_cast<const char *>(iq.data()), loop * T * 40 / 27 * 2 * sizeof(int16_t));
      meta << "{\"sample_rate\":40000000,\"centre_hz\":5658000000}\n";
      f.close();
      meta.close();
      if (!f || !meta) throw std::runtime_error("cannot write recording");
    }
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "check_hdz: %s\n", e.what());
    return 1;
  }
}
