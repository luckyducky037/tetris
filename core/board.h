// The playfield: 10 columns, up to kMaxHeight rows, one bitmask per row (bit x = column x).
// y = 0 is the bottom row. The falling piece is never stored here.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/piece.h"

namespace tetris {

inline constexpr int kBoardWidth = 10;
inline constexpr int kMaxBoardHeight = 40;
using RowMask = std::uint16_t;
inline constexpr RowMask kFullRow = (1u << kBoardWidth) - 1;

struct Cell {
    int x, y;
    friend constexpr bool operator==(Cell, Cell) = default;
};

// A piece at a position: type, rotation and origin.
struct PiecePose {
    PieceType type;
    Rotation rot;
    int x, y;
    friend constexpr bool operator==(const PiecePose&, const PiecePose&) = default;
};

std::array<Cell, 4> cells_of(const PiecePose& p);

class Board {
public:
    explicit Board(int height = 24);

    // Rows listed top first; '.' or ' ' is empty, anything else is filled. Rows not given are
    // empty. Throws std::invalid_argument on a malformed picture.
    static Board from_rows(int height, const std::vector<std::string_view>& rows_top_first);

    int height() const { return height_; }
    bool in_bounds(int x, int y) const { return x >= 0 && x < kBoardWidth && y >= 0 && y < height_; }
    // Out-of-bounds cells count as filled, so walls, floor and ceiling block pieces.
    bool filled(int x, int y) const { return !in_bounds(x, y) || ((rows_[y] >> x) & 1u); }
    void set(int x, int y, bool value = true);
    RowMask row(int y) const { return rows_[y]; }

    bool fits(const PiecePose& p) const;
    // Lowest y the piece reaches by dropping straight down from p (p must fit).
    int drop_y(const PiecePose& p) const;
    bool grounded(const PiecePose& p) const { return !fits({p.type, p.rot, p.x, p.y - 1}); }
    // Writes the piece's cells (which must fit). Does not clear lines.
    void place(const PiecePose& p);
    // Removes full rows, shifting the rows above down. Returns how many were removed.
    int clear_full_rows();
    int count_full_rows() const;

    // 1 + y of the highest filled cell in column x, or 0 if the column is empty.
    int column_height(int x) const;
    int filled_count() const;
    bool empty() const;

    std::string to_string() const;  // top row first, '#' filled, '.' empty
    friend bool operator==(const Board& a, const Board& b);

private:
    int height_;
    std::array<RowMask, kMaxBoardHeight> rows_{};
};

}  // namespace tetris
