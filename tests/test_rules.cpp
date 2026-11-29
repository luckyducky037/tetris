#include <algorithm>
#include <set>

#include "core/generator.h"
#include "core/rules.h"
#include "tests/check.h"

using namespace tetris;

TEST_CASE(nes_gravity_table) {
    const int expected[] = {48, 43, 38, 33, 28, 23, 18, 13, 8, 6};
    for (int l = 0; l <= 9; ++l) CHECK_EQ(nes_frames_per_row(l), expected[l]);
    CHECK_EQ(nes_frames_per_row(10), 5);
    CHECK_EQ(nes_frames_per_row(12), 5);
    CHECK_EQ(nes_frames_per_row(13), 4);
    CHECK_EQ(nes_frames_per_row(15), 4);
    CHECK_EQ(nes_frames_per_row(16), 3);
    CHECK_EQ(nes_frames_per_row(18), 3);
    CHECK_EQ(nes_frames_per_row(19), 2);
    CHECK_EQ(nes_frames_per_row(28), 2);
    CHECK_EQ(nes_frames_per_row(29), 1);
    CHECK_EQ(nes_frames_per_row(99), 1);
    CHECK_EQ(Rules::v1().frames_per_row(50), 2);
}

TEST_CASE(levels_every_ten_lines) {
    Rules r = Rules::nes();
    CHECK_EQ(r.level_for_lines(0), 0);
    CHECK_EQ(r.level_for_lines(9), 0);
    CHECK_EQ(r.level_for_lines(10), 1);
    CHECK_EQ(r.level_for_lines(195), 19);
    r.start_level = 5;
    CHECK_EQ(r.level_for_lines(10), 6);
    CHECK_EQ(Rules::v1().level_for_lines(1000), 0);
}

TEST_CASE(scoring_tables) {
    const Rules v1 = Rules::v1();
    CHECK_EQ(v1.line_clear_points(0, 0, false), 0);
    CHECK_EQ(v1.line_clear_points(1, 0, false), 100);
    CHECK_EQ(v1.line_clear_points(2, 0, false), 300);
    CHECK_EQ(v1.line_clear_points(3, 0, false), 500);
    CHECK_EQ(v1.line_clear_points(4, 0, false), 800);
    CHECK_EQ(v1.line_clear_points(4, 0, true), 1200);
    CHECK_EQ(v1.line_clear_points(1, 7, true), 100);
    CHECK_EQ(v1.lock_points(), 1);
    const Rules nes = Rules::nes();
    CHECK_EQ(nes.line_clear_points(1, 0, false), 40);
    CHECK_EQ(nes.line_clear_points(4, 0, false), 1200);
    CHECK_EQ(nes.line_clear_points(2, 9, false), 1000);
    CHECK_EQ(nes.lock_points(), 0);
}

TEST_CASE(spawn_poses_match_v1) {
    // v1 spawn cells (row from the top, column) converted to y = 23 - row.
    const Rules r = Rules::v1();
    auto cells = [&](PieceType t) {
        std::set<std::pair<int, int>> s;
        for (const Cell& c : cells_of(r.spawn_pose(t))) s.insert({c.x, c.y});
        return s;
    };
    using S = std::set<std::pair<int, int>>;
    CHECK((cells(PieceType::O) == S{{4, 23}, {5, 23}, {4, 22}, {5, 22}}));
    CHECK((cells(PieceType::T) == S{{4, 22}, {4, 23}, {3, 22}, {5, 22}}));
    CHECK((cells(PieceType::J) == S{{4, 22}, {5, 22}, {3, 22}, {3, 23}}));
    CHECK((cells(PieceType::L) == S{{4, 22}, {3, 22}, {5, 22}, {5, 23}}));
    CHECK((cells(PieceType::Z) == S{{4, 22}, {4, 23}, {3, 23}, {5, 22}}));
    CHECK((cells(PieceType::S) == S{{4, 22}, {4, 23}, {3, 22}, {5, 23}}));
    CHECK((cells(PieceType::I) == S{{4, 23}, {5, 23}, {3, 23}, {6, 23}}));
}

TEST_CASE(uniform_generator_matches_v1_draws) {
    const char order[] = {'O', 'T', 'J', 'L', 'Z', 'S', 'I'};
    PieceGenerator g(Randomizer::Uniform, 1234);
    std::mt19937 ref(1234);
    for (int i = 0; i < 1000; ++i) CHECK_EQ(to_char(g.next()), order[ref() % 7]);
}

TEST_CASE(bag_generator_deals_permutations) {
    PieceGenerator g(Randomizer::Bag7, 99);
    for (int bag = 0; bag < 200; ++bag) {
        std::set<PieceType> seen;
        for (int i = 0; i < 7; ++i) seen.insert(g.next());
        CHECK_EQ(seen.size(), 7u);
    }
}

TEST_CASE(generators_are_deterministic) {
    for (Randomizer k : {Randomizer::Uniform, Randomizer::Bag7}) {
        PieceGenerator a(k, 7), b(k, 7), c(k, 8);
        bool differs = false;
        for (int i = 0; i < 100; ++i) {
            const PieceType x = a.next();
            CHECK(x == b.next());
            differs |= x != c.next();
        }
        CHECK(differs);
    }
}

TEST_CASE(scripted_generator_cycles) {
    PieceGenerator g = PieceGenerator::scripted({PieceType::I, PieceType::O});
    CHECK(g.next() == PieceType::I);
    CHECK(g.next() == PieceType::O);
    CHECK(g.next() == PieceType::I);
    CHECK_THROWS(PieceGenerator::scripted({}));
}
