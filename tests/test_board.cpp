#include "core/board.h"
#include "tests/check.h"

using namespace tetris;

TEST_CASE(board_bounds_count_as_filled) {
    Board b(24);
    CHECK(!b.filled(0, 0));
    CHECK(b.filled(-1, 0));
    CHECK(b.filled(10, 0));
    CHECK(b.filled(0, -1));
    CHECK(b.filled(0, 24));
    CHECK(b.empty());
    CHECK_THROWS(Board(3));
    CHECK_THROWS(Board(41));
}

TEST_CASE(board_from_rows_round_trip) {
    Board b = Board::from_rows(6, {
                                      "#.........",
                                      "##......##",
                                      "##########",
                                  });
    CHECK(b.filled(0, 2));
    CHECK(!b.filled(1, 2));
    CHECK(b.filled(9, 1));
    CHECK_EQ(b.row(0), kFullRow);
    CHECK_EQ(b.to_string(), std::string("..........\n..........\n..........\n#.........\n##......##\n##########\n"));
    CHECK_EQ(b.filled_count(), 1 + 4 + 10);
    CHECK_THROWS(Board::from_rows(6, {"###"}));
}

TEST_CASE(clear_full_rows_keeps_order) {
    Board b = Board::from_rows(8, {
                                      "#.........",  // y=4
                                      "##########",  // y=3 full
                                      ".#........",  // y=2
                                      "##########",  // y=1 full
                                      "..#.......",  // y=0
                                  });
    CHECK_EQ(b.count_full_rows(), 2);
    CHECK_EQ(b.clear_full_rows(), 2);
    CHECK(b == Board::from_rows(8, {"#.........", ".#........", "..#......."}));
    CHECK_EQ(b.clear_full_rows(), 0);
}

TEST_CASE(clear_top_row) {
    Board b(4);
    for (int x = 0; x < 10; ++x) b.set(x, 3);
    b.set(0, 2);
    CHECK_EQ(b.clear_full_rows(), 1);
    CHECK(b.filled(0, 2));
    CHECK(!b.filled(0, 3));
}

TEST_CASE(column_heights_and_drop) {
    Board b = Board::from_rows(24, {
                                       "....#.....",
                                       "....#.....",
                                       "#...#.....",
                                   });
    CHECK_EQ(b.column_height(0), 1);
    CHECK_EQ(b.column_height(4), 3);
    CHECK_EQ(b.column_height(5), 0);
    // O over columns 4-5 lands on top of column 4.
    const PiecePose o{PieceType::O, 0, 4, 20};
    CHECK(b.fits(o));
    CHECK_EQ(b.drop_y(o), 3);
    CHECK(b.grounded({PieceType::O, 0, 4, 3}));
    CHECK(!b.grounded({PieceType::O, 0, 4, 4}));
    // O over columns 5-6 lands on the floor.
    CHECK_EQ(b.drop_y({PieceType::O, 0, 5, 20}), 0);
    CHECK(!b.fits({PieceType::O, 0, 9, 5}));  // sticks out of the right wall
    CHECK(!b.fits({PieceType::O, 0, 4, 23}));  // sticks out of the ceiling
}

TEST_CASE(place_writes_cells) {
    Board b(24);
    b.place({PieceType::T, 0, 4, 0});
    CHECK(b.filled(3, 0) && b.filled(4, 0) && b.filled(5, 0) && b.filled(4, 1));
    CHECK_EQ(b.filled_count(), 4);
}
