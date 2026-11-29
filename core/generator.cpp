#include "core/generator.h"

#include <stdexcept>

namespace tetris {

namespace {
// v1 drew piece_types[rng() % 7] from {'O', 'T', 'J', 'L', 'Z', 'S', 'I'}.
constexpr std::array<PieceType, kNumPieceTypes> kV1Order = {
    PieceType::O, PieceType::T, PieceType::J, PieceType::L, PieceType::Z, PieceType::S, PieceType::I};
}  // namespace

PieceGenerator::PieceGenerator(Randomizer kind, std::uint32_t seed) : kind_(kind), rng_(seed) {}

std::uint32_t PieceGenerator::bounded(std::uint32_t n) {
    const std::uint32_t limit = static_cast<std::uint32_t>((std::uint64_t{1} << 32) / n * n - 1);
    std::uint32_t v;
    do v = static_cast<std::uint32_t>(rng_());
    while (v > limit);
    return v % n;
}

PieceGenerator PieceGenerator::scripted(std::vector<PieceType> sequence) {
    if (sequence.empty()) throw std::invalid_argument("scripted sequence is empty");
    PieceGenerator g(Randomizer::Uniform, 0);
    g.script_ = std::move(sequence);
    return g;
}

PieceType PieceGenerator::next() {
    if (!script_.empty()) {
        const PieceType t = script_[script_pos_];
        script_pos_ = (script_pos_ + 1) % script_.size();
        return t;
    }
    if (kind_ == Randomizer::Uniform) return kV1Order[rng_() % kNumPieceTypes];
    if (bag_pos_ == kNumPieceTypes) {
        bag_ = kAllPieceTypes;
        for (int i = kNumPieceTypes - 1; i > 0; --i) std::swap(bag_[i], bag_[bounded(static_cast<std::uint32_t>(i + 1))]);
        bag_pos_ = 0;
    }
    return bag_[bag_pos_++];
}

}  // namespace tetris
