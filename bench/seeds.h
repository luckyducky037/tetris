// Seed ranges shared by the benchmark and training code. Benchmark game i uses
// kBenchSeedBase + i (the legacy harness used the same 1000 + i). Validation and training seeds
// start far above, so a trainer never sees a benchmark game.
#pragma once

#include <cstdint>

namespace tetris {

inline constexpr std::uint32_t kBenchSeedBase = 1000;
inline constexpr std::uint32_t kValidationSeedBase = 1u << 29;
inline constexpr std::uint32_t kTrainSeedBase = 1u << 30;

}  // namespace tetris
