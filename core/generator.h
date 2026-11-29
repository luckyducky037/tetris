// Seeded piece sequences. Deterministic on every platform (std::mt19937 is fully specified and
// no std distributions are used), so a seed names the same game natively and in WebAssembly.
#pragma once

#include <array>
#include <cstdint>
#include <random>
#include <vector>

#include "core/piece.h"
#include "core/rules.h"

namespace tetris {

class PieceGenerator {
public:
    PieceGenerator(Randomizer kind, std::uint32_t seed);
    // Repeats `sequence` forever (tests, puzzles, replays). Throws if it is empty.
    static PieceGenerator scripted(std::vector<PieceType> sequence);
    PieceType next();
    Randomizer kind() const { return kind_; }

private:
    std::uint32_t bounded(std::uint32_t n);  // unbiased draw in [0, n)

    Randomizer kind_;
    std::mt19937 rng_;
    std::array<PieceType, kNumPieceTypes> bag_{};
    int bag_pos_ = kNumPieceTypes;
    std::vector<PieceType> script_;
    size_t script_pos_ = 0;
};

}  // namespace tetris
