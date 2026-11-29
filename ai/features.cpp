#include "ai/features.h"

#include <algorithm>
#include <cstdlib>

namespace tetris {

namespace {
constexpr std::array<std::string_view, kNumFeatures> kNames = {
    "lines",       "holes",          "aggregate_height", "bumpiness",       "bumpiness_sq",
    "max_height",  "well_sums",      "row_transitions",  "col_transitions", "rows_with_holes",
    "hole_depth",  "landing_height", "eroded_cells",
};
}  // namespace

std::string_view feature_name(Feature f) { return kNames[static_cast<int>(f)]; }

Feature feature_from_name(std::string_view name) {
    for (int i = 0; i < kNumFeatures; ++i)
        if (kNames[i] == name) return static_cast<Feature>(i);
    return Feature::Count;
}

Afterstate make_afterstate(const Board& before, const PiecePose& pose) {
    Afterstate s{before, pose, 0, 0};
    s.board.place(pose);
    for (const Cell& c : cells_of(pose)) s.eroded_cells += s.board.row(c.y) == kFullRow;
    s.lines_cleared = s.board.clear_full_rows();
    return s;
}

std::array<int, kBoardWidth> column_heights(const Board& b) {
    std::array<int, kBoardWidth> h{};
    for (int x = 0; x < kBoardWidth; ++x) h[x] = b.column_height(x);
    return h;
}

FeatureVector compute_features(const Afterstate& s) {
    const Board& b = s.board;
    FeatureVector f{};
    const auto h = column_heights(b);
    const int max_h = *std::max_element(h.begin(), h.end());

    int aggregate = 0, holes = 0, hole_depth = 0, col_trans = 0, wells = 0;
    for (int x = 0; x < kBoardWidth; ++x) {
        aggregate += h[x];
        int above = 0;  // filled cells seen so far walking down from the column top
        for (int y = h[x] - 1; y >= 0; --y) {
            if (b.filled(x, y)) ++above;
            else {
                ++holes;
                hole_depth += above;
            }
        }
        bool prev = true;  // the floor
        for (int y = 0; y < b.height(); ++y) {
            const bool cur = b.filled(x, y);
            col_trans += cur != prev;
            prev = cur;
        }
        int run = 0;
        for (int y = b.height() - 1; y >= 0; --y) {
            if (!b.filled(x, y) && b.filled(x - 1, y) && b.filled(x + 1, y)) wells += ++run;
            else run = 0;
        }
    }
    int bump = 0, bump_sq = 0;
    for (int x = 0; x + 1 < kBoardWidth; ++x) {
        const int d = h[x] - h[x + 1];
        bump += std::abs(d);
        bump_sq += d * d;
    }
    int row_trans = 0, rows_with_holes = 0;
    for (int y = 0; y < max_h; ++y) {
        bool prev = true;  // left wall
        for (int x = 0; x <= kBoardWidth; ++x) {
            const bool cur = x == kBoardWidth ? true : b.filled(x, y);
            row_trans += cur != prev;
            prev = cur;
        }
        RowMask hole_mask = 0;
        for (int x = 0; x < kBoardWidth; ++x)
            if (!b.filled(x, y) && h[x] > y + 1) hole_mask |= static_cast<RowMask>(1u << x);
        rows_with_holes += hole_mask != 0;
    }
    int ymin = 1000, ymax = -1000;
    for (const Cell& c : cells_of(s.pose)) {
        ymin = std::min(ymin, c.y);
        ymax = std::max(ymax, c.y);
    }

    f[static_cast<int>(Feature::LinesCleared)] = s.lines_cleared;
    f[static_cast<int>(Feature::Holes)] = holes;
    f[static_cast<int>(Feature::AggregateHeight)] = aggregate;
    f[static_cast<int>(Feature::Bumpiness)] = bump;
    f[static_cast<int>(Feature::BumpinessSquared)] = bump_sq;
    f[static_cast<int>(Feature::MaxHeight)] = max_h;
    f[static_cast<int>(Feature::WellSums)] = wells;
    f[static_cast<int>(Feature::RowTransitions)] = row_trans;
    f[static_cast<int>(Feature::ColumnTransitions)] = col_trans;
    f[static_cast<int>(Feature::RowsWithHoles)] = rows_with_holes;
    f[static_cast<int>(Feature::HoleDepth)] = hole_depth;
    f[static_cast<int>(Feature::LandingHeight)] = (ymin + ymax) / 2.0;
    f[static_cast<int>(Feature::ErodedCells)] = static_cast<double>(s.lines_cleared) * s.eroded_cells;
    return f;
}

}  // namespace tetris
