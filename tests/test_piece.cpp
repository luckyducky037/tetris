#include <algorithm>
#include <set>

#include "core/piece.h"
#include "tests/check.h"

using namespace tetris;

namespace {
std::set<std::pair<int, int>> as_set(const Shape& s) {
    std::set<std::pair<int, int>> out;
    for (const Offset& o : s) out.insert({o.dx, o.dy});
    return out;
}
}  // namespace

TEST_CASE(piece_chars_round_trip) {
    for (PieceType t : kAllPieceTypes) CHECK(piece_from_char(to_char(t)) == t);
    CHECK(!piece_from_char('X').has_value());
}

TEST_CASE(every_state_has_four_distinct_cells) {
    for (PieceType t : kAllPieceTypes)
        for (Rotation r = 0; r < 4; ++r) CHECK_EQ(as_set(shape(t, r)).size(), 4u);
}

TEST_CASE(jlstz_rotate_clockwise_about_origin) {
    for (PieceType t : {PieceType::T, PieceType::S, PieceType::Z, PieceType::J, PieceType::L}) {
        for (Rotation r = 0; r < 4; ++r) {
            Shape rotated = shape(t, r);
            for (Offset& o : rotated) o = Offset{o.dy, static_cast<std::int8_t>(-o.dx)};  // (x, y) -> (y, -x)
            CHECK(as_set(rotated) == as_set(shape(t, rotate_cw(r))));
        }
        CHECK(as_set(shape(t, 0)).count({0, 0}) == 1);  // rotation centre is a cell
    }
}

TEST_CASE(t_points_up_then_right) {
    CHECK(as_set(shape(PieceType::T, 0)).count({0, 1}) == 1);
    CHECK(as_set(shape(PieceType::T, 1)).count({1, 0}) == 1);
    CHECK(as_set(shape(PieceType::T, 2)).count({0, -1}) == 1);
    CHECK(as_set(shape(PieceType::T, 3)).count({-1, 0}) == 1);
}

TEST_CASE(i_follows_srs_box) {
    // Spawn row, then right column, second-lowest row, left column of the 4x4 box.
    CHECK((as_set(shape(PieceType::I, 0)) == std::set<std::pair<int, int>>{{-1, 0}, {0, 0}, {1, 0}, {2, 0}}));
    CHECK((as_set(shape(PieceType::I, 1)) == std::set<std::pair<int, int>>{{1, 1}, {1, 0}, {1, -1}, {1, -2}}));
    CHECK((as_set(shape(PieceType::I, 2)) == std::set<std::pair<int, int>>{{-1, -1}, {0, -1}, {1, -1}, {2, -1}}));
    CHECK((as_set(shape(PieceType::I, 3)) == std::set<std::pair<int, int>>{{0, 1}, {0, 0}, {0, -1}, {0, -2}}));
}

TEST_CASE(o_never_changes) {
    for (Rotation r = 1; r < 4; ++r) CHECK(as_set(shape(PieceType::O, r)) == as_set(shape(PieceType::O, 0)));
}

TEST_CASE(kick_tables) {
    for (PieceType t : kAllPieceTypes)
        for (Rotation r = 0; r < 4; ++r) {
            CHECK_EQ(kicks(RotationSystem::NoKick, t, r, rotate_cw(r)).size(), 1u);
            CHECK(kicks(RotationSystem::SRS, t, r, rotate_cw(r))[0] == (Offset{0, 0}));
            CHECK_EQ(kicks(RotationSystem::SRS, t, r, rotate_180(r)).size(), 1u);
        }
    CHECK_EQ(kicks(RotationSystem::SRS, PieceType::O, 0, 1).size(), 1u);
    CHECK_EQ(kicks(RotationSystem::SRS, PieceType::T, 0, 1).size(), 5u);
    CHECK(kicks(RotationSystem::SRS, PieceType::T, 0, 1)[1] == (Offset{-1, 0}));
    CHECK(kicks(RotationSystem::SRS, PieceType::T, 0, 3)[1] == (Offset{1, 0}));
    CHECK(kicks(RotationSystem::SRS, PieceType::I, 0, 1)[1] == (Offset{-2, 0}));
    CHECK(kicks(RotationSystem::SRS, PieceType::I, 1, 0)[4] == (Offset{-1, -2}));
    // Each clockwise kick is the negation of the matching counter-clockwise one.
    for (PieceType t : {PieceType::T, PieceType::I})
        for (Rotation r = 0; r < 4; ++r) {
            auto cw = kicks(RotationSystem::SRS, t, r, rotate_cw(r));
            auto back = kicks(RotationSystem::SRS, t, rotate_cw(r), r);
            for (size_t i = 0; i < cw.size(); ++i)
                CHECK(cw[i] == (Offset{static_cast<std::int8_t>(-back[i].dx), static_cast<std::int8_t>(-back[i].dy)}));
        }
}
