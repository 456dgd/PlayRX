#pragma once
#include <cstdint>
#include <vector>

namespace arx::sim {
// Synthetic 40 MS/s IQ, centered on the carrier. No hardware or files.
constexpr int kHdzTestFrames = 7;
std::vector<int16_t> hdz_signal(bool loop);
}  // namespace arx::sim
