// Afterstates (the board right after a placement) and the hand-made features computed on them.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "core/board.h"

namespace tetris {

struct Afterstate {
    Board board;            // after full rows were cleared
    PiecePose pose;         // where the piece locked (coordinates before the clear)
    int lines_cleared = 0;  // rows cleared by this placement
    int eroded_cells = 0;   // cells of the placed piece that were in the cleared rows
};

// Locks `pose` onto a copy of `before` and clears full rows.
Afterstate make_afterstate(const Board& before, const PiecePose& pose);

enum class Feature : std::uint8_t {
    LinesCleared,       // rows cleared by the placement
    Holes,              // empty cells with a filled cell somewhere above them in the column
    AggregateHeight,    // sum of column heights
    Bumpiness,          // sum of |h[x] - h[x+1]|
    BumpinessSquared,   // sum of (h[x] - h[x+1])^2 (v1's "bumpiness")
    MaxHeight,          // tallest column
    WellSums,           // sum over well cells of their depth (cumulative well depth, Dellacherie)
    RowTransitions,     // filled/empty changes along each row up to the tallest column, walls filled
    ColumnTransitions,  // filled/empty changes up each column, floor filled
    RowsWithHoles,      // rows containing at least one hole
    HoleDepth,          // sum over holes of the filled cells above them
    LandingHeight,      // mean row of the placed piece's cells
    ErodedCells,        // lines_cleared * eroded_cells (Dellacherie)
    Count
};
inline constexpr int kNumFeatures = static_cast<int>(Feature::Count);

std::string_view feature_name(Feature f);
// Returns Feature::Count if `name` is unknown.
Feature feature_from_name(std::string_view name);

using FeatureVector = std::array<double, kNumFeatures>;

FeatureVector compute_features(const Afterstate& s);
inline double get(const FeatureVector& v, Feature f) { return v[static_cast<int>(f)]; }

// Column heights of a board (helper shared with evaluators and tests).
std::array<int, kBoardWidth> column_heights(const Board& b);

}  // namespace tetris
