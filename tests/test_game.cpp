#include <string>
#include <vector>

#include "core/game.h"
#include "tests/check.h"

using namespace tetris;

namespace {

// `rows` rows at the bottom, full except column `gap`.
Board well_board(int height, int rows, int gap = 0) {
    Board b(height);
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < kBoardWidth; ++x)
            if (x != gap) b.set(x, y);
    return b;
}

// I standing in column 0 with its bottom cell on row y.
PiecePose vertical_i(int x, int y) { return PiecePose{PieceType::I, 3, x, y + 2}; }

Game scripted(const Rules& r, std::vector<PieceType> seq, std::optional<Board> board = std::nullopt) {
    return Game(r, PieceGenerator::scripted(std::move(seq)), std::move(board));
}

}  // namespace

TEST_CASE(game_starts_with_first_draw) {
    PieceGenerator ref(Randomizer::Uniform, 1000);
    Game g(Rules::v1(), 1000);
    REQUIRE(g.active().has_value());
    CHECK(g.active()->type == ref.next());
    CHECK(g.queue().front() == ref.next());
    CHECK_EQ(g.queue().size(), 1u);
    CHECK(*g.active() == Rules::v1().spawn_pose(g.active()->type));
    CHECK_EQ(Game(Rules::modern(), 1).queue().size(), 5u);
}

TEST_CASE(hard_drop_locks_and_spawns_next) {
    Game g = scripted(Rules::v1(), {PieceType::I, PieceType::O});
    const StepResult r = g.hard_drop();
    CHECK(r.locked && r.spawned && !r.game_over);
    CHECK(g.board().filled(3, 0) && g.board().filled(6, 0));
    CHECK_EQ(g.stats().pieces, 1);
    CHECK_EQ(g.stats().score, 1);  // v1: one point per piece
    CHECK(g.active()->type == PieceType::O);
}

TEST_CASE(tetris_scoring_and_back_to_back) {
    Game g = scripted(Rules::v1(), {PieceType::I}, well_board(24, 9));
    StepResult r = g.place(vertical_i(0, 0));
    CHECK_EQ(r.lines_cleared, 4);
    CHECK_EQ(g.stats().score, 1 + 800);
    CHECK(g.back_to_back());
    r = g.place(vertical_i(0, 0));
    CHECK_EQ(r.lines_cleared, 4);
    CHECK_EQ(g.stats().score, 1 + 800 + 1 + 1200);
    // One row left: a single breaks the back-to-back chain.
    r = g.place(PiecePose{PieceType::I, 3, 0, 2});
    CHECK_EQ(r.lines_cleared, 1);
    CHECK(!g.back_to_back());
    CHECK_EQ(g.stats().lines, 9);
    CHECK_EQ(g.stats().clears[4], 2);
    CHECK_EQ(g.stats().clears[1], 1);
}

TEST_CASE(singles_doubles_triples) {
    for (int n = 1; n <= 3; ++n) {
        Game g = scripted(Rules::v1(), {PieceType::I}, well_board(24, n));
        const StepResult r = g.place(vertical_i(0, 0));
        CHECK_EQ(r.lines_cleared, n);
        const long long expected[] = {0, 100, 300, 500};
        CHECK_EQ(g.stats().score, 1 + expected[n]);
        // The cells of the I above the cleared rows drop down.
        CHECK_EQ(g.board().filled_count(), 4 - n);
        CHECK(g.board().filled(0, 0));
    }
}

TEST_CASE(nes_scoring_uses_level_at_clear) {
    Game g = scripted(Rules::nes(), {PieceType::I}, well_board(22, 12));
    for (int i = 0; i < 3; ++i) CHECK_EQ(g.place(vertical_i(0, 0)).lines_cleared, 4);
    CHECK_EQ(g.stats().score, 1200 * 3);  // all at level 0: the level rises after the clear
    CHECK_EQ(g.level(), 1);
    CHECK_EQ(g.stats().lines, 12);
}

TEST_CASE(hold_rules) {
    const Rules r = Rules::v1();
    Game g = scripted(r, {PieceType::T, PieceType::O, PieceType::I, PieceType::S});
    CHECK(g.hold_available());
    StepResult h = g.hold();  // empty slot: stash T, spawn O
    CHECK(h.held && h.spawned);
    CHECK(g.hold_piece() == PieceType::T);
    CHECK(g.active()->type == PieceType::O);
    CHECK(!g.hold_available());
    CHECK(!g.hold().held);  // once per piece
    g.hard_drop();          // O locks, I spawns
    CHECK(g.active()->type == PieceType::I);
    CHECK(g.hold_available());
    h = g.hold();  // swap: T comes back at its spawn pose
    CHECK(h.held);
    CHECK(*g.active() == r.spawn_pose(PieceType::T));
    CHECK(g.hold_piece() == PieceType::I);
    CHECK(g.queue().front() == PieceType::S);  // swapping does not consume the queue
}

TEST_CASE(hold_disabled) {
    Game g(Rules::nes(), 3);
    CHECK(!g.hold_available());
    CHECK(!g.hold().held);
    CHECK(!g.hold_piece().has_value());
}

TEST_CASE(game_over_when_spawn_blocked) {
    Board blocked(24);
    blocked.set(4, 22);
    CHECK(scripted(Rules::v1(), {PieceType::T}, blocked).over());

    // Holding into a piece whose spawn is blocked ends the game.
    Board i_blocked(24);
    i_blocked.set(6, 23);
    Game g = scripted(Rules::v1(), {PieceType::T, PieceType::I}, i_blocked);
    CHECK(!g.over());
    CHECK(g.hold().game_over);
    CHECK(g.over());
    CHECK(!g.active().has_value());

    // Locking so high that the next piece cannot appear.
    Board tower(24);
    for (int y = 0; y < 22; ++y) tower.set(4, y);
    Game t = scripted(Rules::v1(), {PieceType::O}, tower);
    CHECK(!t.over());
    const StepResult r = t.hard_drop();
    CHECK(r.locked && r.game_over);
    CHECK(t.over());
    CHECK(!t.step(Key::Left).locked);  // nothing happens after the end
}

TEST_CASE(place_validates_pose) {
    Game g = scripted(Rules::v1(), {PieceType::T});
    CHECK_THROWS(g.place(PiecePose{PieceType::T, 0, 4, 5}));   // floating
    CHECK_THROWS(g.place(PiecePose{PieceType::O, 0, 4, 0}));   // wrong piece
    CHECK_THROWS(g.place(PiecePose{PieceType::T, 0, 0, 0}));   // sticks out of the wall
    CHECK(g.place(PiecePose{PieceType::T, 2, 4, 1}).locked);   // upside-down T on the floor
}

TEST_CASE(step_gravity_then_lock) {
    Rules r = Rules::v1();
    r.spawn_delay_frames = 0;
    Game g = scripted(r, {PieceType::T, PieceType::O});
    CHECK_EQ(g.active()->y, 22);
    g.step(Key::None);
    CHECK_EQ(g.active()->y, 22);
    g.step(Key::None);
    CHECK_EQ(g.active()->y, 21);  // one row every 2 frames
    for (int i = 0; i < 42; ++i) g.step(Key::None);
    CHECK_EQ(g.active()->y, 0);
    g.step(Key::None);
    const StepResult s = g.step(Key::None);  // gravity tick on a grounded piece locks it
    CHECK(s.locked && s.spawned);
    CHECK(g.active()->type == PieceType::O);
    CHECK_EQ(g.stats().frames, 46);
}

TEST_CASE(step_inputs) {
    Rules r = Rules::v1();
    r.fixed_frames_per_row = 100;
    r.spawn_delay_frames = 0;
    Game g = scripted(r, {PieceType::T, PieceType::O});
    g.step(Key::Left);
    CHECK_EQ(g.active()->x, 3);
    g.step(Key::Right | Key::RotateCW);
    CHECK_EQ(g.active()->x, 4);
    CHECK_EQ(g.active()->rot, 1);
    g.step(Key::Left | Key::Right);  // both: no shift
    CHECK_EQ(g.active()->x, 4);
    g.step(Key::SoftDrop);
    CHECK_EQ(g.active()->y, 21);
    const StepResult s = g.step(Key::HardDrop);
    CHECK(s.locked);
    CHECK(g.board().filled(4, 0) && g.board().filled(5, 1));
}

TEST_CASE(step_spawn_delay) {
    Rules r = Rules::v1();
    r.spawn_delay_frames = 3;
    Game g = scripted(r, {PieceType::O});
    CHECK(g.step(Key::HardDrop).locked);
    for (int i = 0; i < 3; ++i) {
        CHECK(!g.step(Key::None).spawned);
        CHECK(!g.active().has_value());
    }
    CHECK(g.step(Key::None).spawned);
}

TEST_CASE(step_hold) {
    Rules r = Rules::v1();
    r.spawn_delay_frames = 0;
    Game g = scripted(r, {PieceType::T, PieceType::O});
    CHECK(g.step(Key::Hold).held);
    CHECK(g.active()->type == PieceType::O);
}

TEST_CASE(srs_wall_kick) {
    Game g = scripted(Rules::modern(), {PieceType::I});
    CHECK(g.rotate(1));  // vertical in column x + 1
    while (g.shift(+1)) {
    }
    CHECK_EQ(g.active()->x, 8);
    CHECK(g.rotate(2));  // flat would stick out of the wall: kicked one left
    CHECK_EQ(g.active()->x, 7);
    CHECK_EQ(g.active()->rot, 2);

    Rules nokick = Rules::modern();
    nokick.rotation = RotationSystem::NoKick;
    Game n = scripted(nokick, {PieceType::I});
    CHECK(n.rotate(1));
    while (n.shift(+1)) {
    }
    CHECK(!n.rotate(2));
    CHECK_EQ(n.active()->rot, 1);
}

TEST_CASE(same_seed_same_game) {
    for (const Rules& r : {Rules::v1(), Rules::modern()}) {
        Game a(r, 42), b(r, 42);
        for (int i = 0; i < 500 && !a.over(); ++i) {
            const InputMask in = static_cast<InputMask>((i * 7919) % 256);
            a.step(in);
            b.step(in);
            CHECK(a.board() == b.board());
            CHECK(a.active() == b.active());
        }
    }
}
