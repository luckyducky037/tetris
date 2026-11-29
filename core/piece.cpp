#include "core/piece.h"

namespace tetris {

namespace {

constexpr Shape rotate_shape_cw(const Shape& s) {
    Shape out{};
    for (int i = 0; i < 4; ++i) out[i] = Offset{s[i].dy, static_cast<std::int8_t>(-s[i].dx)};
    return out;
}

constexpr std::array<Shape, 4> about_centre(const Shape& spawn) {
    std::array<Shape, 4> states{spawn, {}, {}, {}};
    for (int r = 1; r < 4; ++r) states[r] = rotate_shape_cw(states[r - 1]);
    return states;
}

// Indexed [PieceType][Rotation].
constexpr std::array<std::array<Shape, 4>, kNumPieceTypes> kShapes = {{
    // I: SRS 4x4 box, origin at the second cell of the spawn row.
    {{{{{-1, 0}, {0, 0}, {1, 0}, {2, 0}}},
      {{{1, 1}, {1, 0}, {1, -1}, {1, -2}}},
      {{{-1, -1}, {0, -1}, {1, -1}, {2, -1}}},
      {{{0, 1}, {0, 0}, {0, -1}, {0, -2}}}}},
    // O: origin bottom-left, identical in every state.
    {{{{{0, 0}, {1, 0}, {0, 1}, {1, 1}}},
      {{{0, 0}, {1, 0}, {0, 1}, {1, 1}}},
      {{{0, 0}, {1, 0}, {0, 1}, {1, 1}}},
      {{{0, 0}, {1, 0}, {0, 1}, {1, 1}}}}},
    about_centre({{{-1, 0}, {0, 0}, {1, 0}, {0, 1}}}),   // T
    about_centre({{{-1, 0}, {0, 0}, {0, 1}, {1, 1}}}),   // S
    about_centre({{{-1, 1}, {0, 1}, {0, 0}, {1, 0}}}),   // Z
    about_centre({{{-1, 1}, {-1, 0}, {0, 0}, {1, 0}}}),  // J
    about_centre({{{1, 1}, {-1, 0}, {0, 0}, {1, 0}}}),   // L
}};

using KickRow = std::array<Offset, 5>;

// SRS kick tables (y up), indexed by the state rotated *from*, for clockwise and counter-clockwise.
constexpr std::array<KickRow, 4> kJlstzCw = {{
    {{{0, 0}, {-1, 0}, {-1, 1}, {0, -2}, {-1, -2}}},  // 0 -> R
    {{{0, 0}, {1, 0}, {1, -1}, {0, 2}, {1, 2}}},      // R -> 2
    {{{0, 0}, {1, 0}, {1, 1}, {0, -2}, {1, -2}}},     // 2 -> L
    {{{0, 0}, {-1, 0}, {-1, -1}, {0, 2}, {-1, 2}}},   // L -> 0
}};
constexpr std::array<KickRow, 4> kJlstzCcw = {{
    {{{0, 0}, {1, 0}, {1, 1}, {0, -2}, {1, -2}}},     // 0 -> L
    {{{0, 0}, {1, 0}, {1, -1}, {0, 2}, {1, 2}}},      // R -> 0
    {{{0, 0}, {-1, 0}, {-1, 1}, {0, -2}, {-1, -2}}},  // 2 -> R
    {{{0, 0}, {-1, 0}, {-1, -1}, {0, 2}, {-1, 2}}},   // L -> 2
}};
constexpr std::array<KickRow, 4> kICw = {{
    {{{0, 0}, {-2, 0}, {1, 0}, {-2, -1}, {1, 2}}},  // 0 -> R
    {{{0, 0}, {-1, 0}, {2, 0}, {-1, 2}, {2, -1}}},  // R -> 2
    {{{0, 0}, {2, 0}, {-1, 0}, {2, 1}, {-1, -2}}},  // 2 -> L
    {{{0, 0}, {1, 0}, {-2, 0}, {1, -2}, {-2, 1}}},  // L -> 0
}};
constexpr std::array<KickRow, 4> kICcw = {{
    {{{0, 0}, {-1, 0}, {2, 0}, {-1, 2}, {2, -1}}},  // 0 -> L
    {{{0, 0}, {2, 0}, {-1, 0}, {2, 1}, {-1, -2}}},  // R -> 0
    {{{0, 0}, {1, 0}, {-2, 0}, {1, -2}, {-2, 1}}},  // 2 -> R
    {{{0, 0}, {-2, 0}, {1, 0}, {-2, -1}, {1, 2}}},  // L -> 2
}};
constexpr std::array<Offset, 1> kNoKick = {{{0, 0}}};

}  // namespace

char to_char(PieceType t) { return "IOTSZJL"[static_cast<int>(t)]; }

std::optional<PieceType> piece_from_char(char c) {
    for (PieceType t : kAllPieceTypes)
        if (to_char(t) == c) return t;
    return std::nullopt;
}

const Shape& shape(PieceType type, Rotation rot) { return kShapes[static_cast<int>(type)][rot & 3]; }

std::span<const Offset> kicks(RotationSystem system, PieceType type, Rotation from, Rotation to) {
    from &= 3;
    to &= 3;
    if (system == RotationSystem::NoKick || type == PieceType::O) return kNoKick;
    if (to == rotate_cw(from)) return (type == PieceType::I ? kICw : kJlstzCw)[from];
    if (to == rotate_ccw(from)) return (type == PieceType::I ? kICcw : kJlstzCcw)[from];
    return kNoKick;
}

}  // namespace tetris
