#include "core/board.h"

#include <bit>
#include <stdexcept>

namespace tetris {

std::array<Cell, 4> cells_of(const PiecePose& p) {
    const Shape& s = shape(p.type, p.rot);
    std::array<Cell, 4> out{};
    for (int i = 0; i < 4; ++i) out[i] = Cell{p.x + s[i].dx, p.y + s[i].dy};
    return out;
}

Board::Board(int height) : height_(height) {
    if (height < 4 || height > kMaxBoardHeight) throw std::invalid_argument("board height out of range");
}

Board Board::from_rows(int height, const std::vector<std::string_view>& rows_top_first) {
    Board b(height);
    if (static_cast<int>(rows_top_first.size()) > height) throw std::invalid_argument("too many rows");
    const int top = static_cast<int>(rows_top_first.size()) - 1;
    for (int i = 0; i <= top; ++i) {
        std::string_view r = rows_top_first[i];
        if (r.size() != kBoardWidth) throw std::invalid_argument("row must have 10 cells");
        for (int x = 0; x < kBoardWidth; ++x)
            if (r[x] != '.' && r[x] != ' ') b.set(x, top - i);
    }
    return b;
}

void Board::set(int x, int y, bool value) {
    if (!in_bounds(x, y)) throw std::out_of_range("cell out of bounds");
    if (value)
        rows_[y] |= static_cast<RowMask>(1u << x);
    else
        rows_[y] &= static_cast<RowMask>(~(1u << x));
}

bool Board::fits(const PiecePose& p) const {
    const Shape& s = shape(p.type, p.rot);
    for (const Offset& o : s)
        if (filled(p.x + o.dx, p.y + o.dy)) return false;
    return true;
}

int Board::drop_y(const PiecePose& p) const {
    PiecePose q = p;
    while (fits({q.type, q.rot, q.x, q.y - 1})) --q.y;
    return q.y;
}

void Board::place(const PiecePose& p) {
    for (const Cell& c : cells_of(p)) set(c.x, c.y);
}

int Board::clear_full_rows() {
    int dst = 0;
    for (int src = 0; src < height_; ++src) {
        if (rows_[src] == kFullRow) continue;
        rows_[dst++] = rows_[src];
    }
    const int cleared = height_ - dst;
    for (; dst < height_; ++dst) rows_[dst] = 0;
    return cleared;
}

int Board::count_full_rows() const {
    int n = 0;
    for (int y = 0; y < height_; ++y) n += rows_[y] == kFullRow;
    return n;
}

int Board::column_height(int x) const {
    for (int y = height_ - 1; y >= 0; --y)
        if ((rows_[y] >> x) & 1u) return y + 1;
    return 0;
}

int Board::filled_count() const {
    int n = 0;
    for (int y = 0; y < height_; ++y) n += std::popcount(static_cast<unsigned>(rows_[y]));
    return n;
}

bool Board::empty() const {
    for (int y = 0; y < height_; ++y)
        if (rows_[y]) return false;
    return true;
}

std::string Board::to_string() const {
    std::string s;
    s.reserve(static_cast<size_t>(height_) * (kBoardWidth + 1));
    for (int y = height_ - 1; y >= 0; --y) {
        for (int x = 0; x < kBoardWidth; ++x) s += ((rows_[y] >> x) & 1u) ? '#' : '.';
        s += '\n';
    }
    return s;
}

bool operator==(const Board& a, const Board& b) {
    if (a.height_ != b.height_) return false;
    for (int y = 0; y < a.height_; ++y)
        if (a.rows_[y] != b.rows_[y]) return false;
    return true;
}

}  // namespace tetris
