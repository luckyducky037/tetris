#include "ai/features.h"
#include "tests/check.h"

using namespace tetris;

TEST_CASE(features_hand_computed) {
    // heights: 1 3 0 1 2 0 1 1 1 1; one hole at (4, 0).
    const Board b = Board::from_rows(24, {
                                             ".#........",
                                             ".#..#.....",
                                             "##.#..####",
                                         });
    const Afterstate s{b, PiecePose{PieceType::T, 0, 1, 2}, 2, 3};
    const FeatureVector f = compute_features(s);
    CHECK_EQ(get(f, Feature::LinesCleared), 2.0);
    CHECK_EQ(get(f, Feature::Holes), 1.0);
    CHECK_EQ(get(f, Feature::AggregateHeight), 11.0);
    CHECK_EQ(get(f, Feature::Bumpiness), 10.0);
    CHECK_EQ(get(f, Feature::BumpinessSquared), 20.0);
    CHECK_EQ(get(f, Feature::MaxHeight), 3.0);
    CHECK_EQ(get(f, Feature::WellSums), 4.0);  // column 0: 1 + 2, column 2: 1
    CHECK_EQ(get(f, Feature::RowTransitions), 14.0);
    CHECK_EQ(get(f, Feature::ColumnTransitions), 12.0);
    CHECK_EQ(get(f, Feature::RowsWithHoles), 1.0);
    CHECK_EQ(get(f, Feature::HoleDepth), 1.0);
    CHECK_EQ(get(f, Feature::LandingHeight), 2.5);  // T cells on rows 2 and 3
    CHECK_EQ(get(f, Feature::ErodedCells), 6.0);
}

TEST_CASE(empty_board_features) {
    const Afterstate s{Board(24), PiecePose{PieceType::O, 0, 0, 0}, 0, 0};
    const FeatureVector f = compute_features(s);
    CHECK_EQ(get(f, Feature::Holes), 0.0);
    CHECK_EQ(get(f, Feature::AggregateHeight), 0.0);
    CHECK_EQ(get(f, Feature::RowTransitions), 0.0);
    CHECK_EQ(get(f, Feature::ColumnTransitions), 10.0);  // floor -> empty in every column
    CHECK_EQ(get(f, Feature::WellSums), 0.0);
}

TEST_CASE(make_afterstate_clears_and_erodes) {
    Board b(24);
    for (int y = 0; y < 2; ++y)
        for (int x = 1; x < kBoardWidth; ++x) b.set(x, y);
    const PiecePose i{PieceType::I, 3, 0, 2};  // vertical in column 0, rows 0..3
    const Afterstate a = make_afterstate(b, i);
    CHECK_EQ(a.lines_cleared, 2);
    CHECK_EQ(a.eroded_cells, 2);
    CHECK_EQ(a.board.filled_count(), 2);
    CHECK(a.board.filled(0, 0) && a.board.filled(0, 1));
    CHECK(a.pose == i);
}

TEST_CASE(feature_names_round_trip) {
    for (int i = 0; i < kNumFeatures; ++i) {
        const Feature f = static_cast<Feature>(i);
        CHECK(feature_from_name(feature_name(f)) == f);
    }
    CHECK(feature_from_name("nope") == Feature::Count);
}
