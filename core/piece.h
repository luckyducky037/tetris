// Tetromino types, rotation states and kick tables.
//
// Coordinates are x to the right, y up, with y = 0 the bottom row of the board.
// Every piece has an origin cell (x, y); a rotation state is four cell offsets from it.
// JLSTZ rotate about their centre cell, I and O follow the SRS "true rotation" boxes,
// so the shapes match both the guideline and v1's `spin` (see tests/test_piece.cpp).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace tetris {

enum class PieceType : std::uint8_t { I, O, T, S, Z, J, L };
inline constexpr int kNumPieceTypes = 7;
inline constexpr std::array<PieceType, kNumPieceTypes> kAllPieceTypes = {
    PieceType::I, PieceType::O, PieceType::T, PieceType::S, PieceType::Z, PieceType::J, PieceType::L};

char to_char(PieceType t);
std::optional<PieceType> piece_from_char(char c);

// 0 = spawn, 1 = clockwise (R), 2 = 180, 3 = counter-clockwise (L).
using Rotation = std::uint8_t;
inline constexpr Rotation rotate_cw(Rotation r) { return static_cast<Rotation>((r + 1) & 3); }
inline constexpr Rotation rotate_ccw(Rotation r) { return static_cast<Rotation>((r + 3) & 3); }
inline constexpr Rotation rotate_180(Rotation r) { return static_cast<Rotation>((r + 2) & 3); }

struct Offset {
    std::int8_t dx, dy;
    friend constexpr bool operator==(Offset, Offset) = default;
};

using Shape = std::array<Offset, 4>;

// The four cells of `type` in rotation state `rot`, relative to the origin.
const Shape& shape(PieceType type, Rotation rot);

enum class RotationSystem : std::uint8_t {
    NoKick,  // a rotation succeeds only in place (v1)
    SRS,     // guideline Super Rotation System wall kicks
};

// Offsets to try, in order, when rotating `type` from `from` to `to`. The first is always (0, 0).
// 180 degree rotations and the O piece only try (0, 0).
std::span<const Offset> kicks(RotationSystem system, PieceType type, Rotation from, Rotation to);

}  // namespace tetris
