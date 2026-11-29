// NES controls (DAS, press-only rotation, no hard drop), the frame-exact Das movement model and
// the rows-per-input latency model.
#include <algorithm>
#include <random>
#include <set>

#include "ai/policy.h"
#include "ai/search.h"
#include "core/game.h"
#include "tests/check.h"

using namespace tetris;

namespace {

Rules nes_at(int level) {
    Rules r = Rules::nes();
    r.start_level = level;
    return r;
}

Board random_stack(std::mt19937& rng, int height, int max_h) {
    Board b(height);
    for (int x = 0; x < kBoardWidth; ++x) {
        const int h = static_cast<int>(rng() % (max_h + 1));
        for (int y = 0; y < h; ++y)
            if (rng() % 5 != 0) b.set(x, y);
    }
    for (int y = 0; y < height; ++y)
        if (b.row(y) == kFullRow) b.set(static_cast<int>(rng() % kBoardWidth), y, false);
    return b;
}

using CellSet = std::set<std::vector<int>>;
CellSet cell_sets(const std::vector<Placement>& v) {
    CellSet s;
    for (const Placement& p : v) {
        std::vector<int> c;
        for (const Cell& x : cells_of(p.pose)) c.push_back(x.y * 10 + x.x);
        std::sort(c.begin(), c.end());
        s.insert(c);
    }
    return s;
}
bool subset(const CellSet& a, const CellSet& b) { return std::includes(b.begin(), b.end(), a.begin(), a.end()); }

CellSet das_set(const Board& b, PieceType t, int fpr, bool record = false, MovementModel m = MovementModel::das()) {
    PlacementSearch s(RotationSystem::NoKick, m);
    s.set_record_frames(record);
    return cell_sets(s.run(b, Rules::nes().spawn_pose(t), fpr));
}

}  // namespace

// ---- engine ----

TEST_CASE(nes_das_timing) {
    Rules r = nes_at(0);  // 48 frames per row: no gravity during the test
    Game g(r, PieceGenerator::scripted({PieceType::O}), Board(r.board_height));
    const int x0 = g.active()->x;
    std::vector<int> shift_frames;
    for (int f = 0; f < 40; ++f) {
        const int before = g.active()->x;
        g.step(Key::Right);
        if (g.active()->x != before) shift_frames.push_back(f);
    }
    // Press, then 16 frames, then every 6, until the wall (O spans x..x+1, so x <= 8).
    CHECK(shift_frames == (std::vector<int>{0, 16, 22, 28}));
    const int expected_x = std::min(x0 + 4, 8);
    CHECK_EQ(g.active()->x, expected_x);
}

TEST_CASE(nes_wall_charges_das) {
    Rules r = nes_at(0);
    Board b(r.board_height);
    Game g(r, PieceGenerator::scripted({PieceType::O}), b);
    while (g.active()->x < 8) g.step(Key::Right);
    for (int i = 0; i < 3; ++i) g.step(Key::Right);  // against the wall: fully charged
    g.step(Key::Left);                                // new press: immediate
    CHECK_EQ(g.active()->x, 7);
}

TEST_CASE(nes_rotation_only_on_press_and_no_hard_drop) {
    Rules r = nes_at(0);
    Game g(r, PieceGenerator::scripted({PieceType::T}), Board(r.board_height));
    g.step(Key::RotateCW);
    CHECK_EQ(g.active()->rot, 1);
    g.step(Key::RotateCW);  // still held: no rotation
    CHECK_EQ(g.active()->rot, 1);
    g.step(Key::None);
    g.step(Key::RotateCW);
    CHECK_EQ(g.active()->rot, 2);
    const int y = g.active()->y;
    CHECK(!g.step(Key::HardDrop).locked);
    CHECK_EQ(g.active()->y, y);
    // v1 controls are unchanged: a held key acts every frame.
    Rules v1 = Rules::v1();
    v1.fixed_frames_per_row = 100;
    Game h(v1, PieceGenerator::scripted({PieceType::T}));
    h.step(Key::Left);
    h.step(Key::Left);
    CHECK_EQ(h.active()->x, 2);
}

// ---- Das search ----

TEST_CASE(das_frames_replay_exactly_in_the_engine) {
    // For every placement the search finds, its recorded keys, played through Game::step from the
    // spawn, lock the piece exactly there, on the last frame.
    std::mt19937 rng(21);
    size_t replayed = 0;
    for (bool charged : {false, true})
    for (int level : {0, 8, 9, 13, 18, 19, 29}) {
        const Rules r = nes_at(level);
        for (int trial = 0; trial < 6; ++trial) {
            const Board b = random_stack(rng, r.board_height, trial < 3 ? 8 : 16);
            for (PieceType t : kAllPieceTypes) {
                const PiecePose start = r.spawn_pose(t);
                if (!b.fits(start)) continue;
                PlacementSearch s(r.rotation, MovementModel::das(16, 6, 16, charged));
                s.set_record_frames(true);
                for (const Placement& p : s.run(b, start, r.frames_per_row(level))) {
                    Game g(r, PieceGenerator::scripted({t}), b);
                    const InputMask pre = s.frame_precharge(p);
                    if (!charged) CHECK_EQ(pre, Key::None);
                    if (pre != Key::None) g.charge_das(pre);
                    const std::vector<InputMask> keys = s.frame_inputs(p);
                    REQUIRE(!keys.empty());
                    for (size_t f = 0; f + 1 < keys.size(); ++f) REQUIRE(!g.step(keys[f]).locked);
                    REQUIRE(g.step(keys.back()).locked);
                    Board expect = b;
                    expect.place(p.pose);
                    expect.clear_full_rows();
                    CHECK(g.board() == expect);
                    ++replayed;
                }
            }
        }
    }
    CHECK(replayed > 2000);
}

TEST_CASE(das_fixpoint_skip_matches_frame_by_frame) {
    std::mt19937 rng(8);
    for (int trial = 0; trial < 30; ++trial) {
        const Board b = random_stack(rng, 22, 14);
        for (int fpr : {1, 2, 5, 13, 48})
            for (PieceType t : kAllPieceTypes) CHECK(das_set(b, t, fpr, false) == das_set(b, t, fpr, true));
    }
}

TEST_CASE(das_is_within_unlimited_and_grows_with_slower_gravity) {
    std::mt19937 rng(4);
    size_t at29 = 0, at19 = 0, at0 = 0;
    for (int trial = 0; trial < 40; ++trial) {
        const Board b = random_stack(rng, 22, 12);
        for (PieceType t : kAllPieceTypes) {
            PlacementSearch u(RotationSystem::NoKick, MovementModel::unlimited(true));
            const CellSet all = cell_sets(u.run(b, Rules::nes().spawn_pose(t)));
            const CellSet a = das_set(b, t, 1), c = das_set(b, t, 2), d = das_set(b, t, 48);
            CHECK(subset(a, all) && subset(c, all) && subset(d, all));
            at29 += a.size();
            at19 += c.size();
            at0 += d.size();
        }
    }
    CHECK(at29 < at19);
    CHECK(at19 < at0);
}

TEST_CASE(kill_screen_cannot_reach_the_walls) {
    // Level 29 (1 frame per row) on an empty board: the piece falls 18 rows in 18 frames, which
    // leaves time for the press and one auto-repeat (frame 16) only.
    const Board b(22);
    for (PieceType t : kAllPieceTypes) {
        PlacementSearch s(RotationSystem::NoKick, MovementModel::das());
        int lo = 99, hi = -99;
        for (const Placement& p : s.run(b, Rules::nes().spawn_pose(t), 1))
            for (const Cell& c : cells_of(p.pose)) lo = std::min(lo, c.x), hi = std::max(hi, c.x);
        CHECK(lo > 0);
        CHECK(hi < 9);
        // At level 19 (2 frames per row) both walls are reachable.
        PlacementSearch s2(RotationSystem::NoKick, MovementModel::das());
        lo = 99, hi = -99;
        for (const Placement& p : s2.run(b, Rules::nes().spawn_pose(t), 2))
            for (const Cell& c : cells_of(p.pose)) lo = std::min(lo, c.x), hi = std::max(hi, c.x);
        CHECK_EQ(lo, 0);
        CHECK_EQ(hi, 9);
    }
}

TEST_CASE(precharge_reaches_more_at_high_gravity) {
    std::mt19937 rng(31);
    size_t plain = 0, charged = 0;
    for (int trial = 0; trial < 30; ++trial) {
        const Board b = random_stack(rng, 22, 12);
        for (PieceType t : kAllPieceTypes) {
            const CellSet a = das_set(b, t, 2), c = das_set(b, t, 2, false, MovementModel::das(16, 6, 16, true));
            CHECK(subset(a, c));
            plain += a.size();
            charged += c.size();
        }
    }
    CHECK(plain < charged);
}

TEST_CASE(policy_uses_level_gravity) {
    // The same game at level 29 reaches fewer placements than at level 0.
    const Rules slow = nes_at(0), fast = nes_at(29);
    const Game a(slow, 5), b(fast, 5);
    CHECK_EQ(observe(a).frames_per_row, 48);
    CHECK_EQ(observe(b).frames_per_row, 1);
    const LinearEvaluator e({Feature::Holes}, std::vector<double>{-1.0});
    Policy pa(e, slow, MovementModel::das()), pb(e, fast, MovementModel::das());
    CHECK(pb.options(observe(b)).size() < pa.options(observe(a)).size());
    Policy pw(e, fast, MovementModel::das(), PolicyConfig{false, 0, true});
    const auto d = pw.decide(b);
    REQUIRE(d.has_value());
    CHECK(!d->frames.empty());
    CHECK(d->path.empty());
}

TEST_CASE(nes_episode_ends_by_the_kill_screen) {
    // Starting on level 29 with DAS, a decent evaluator still tops out within a few hundred lines.
    const LinearEvaluator e({Feature::Holes, Feature::AggregateHeight, Feature::LinesCleared, Feature::Bumpiness},
                            std::vector<double>{-0.36, -0.51, 0.76, -0.18});
    const Rules r = nes_at(29);
    Policy p(e, r, MovementModel::das());
    const EpisodeResult res = play_episode(p, r, 3, EpisodeLimits{2000, 0});
    CHECK(!res.capped);
    CHECK(res.stats.lines < 500);
}

// ---- latency: one input per k rows ----

TEST_CASE(rows_per_input_paths_respect_the_cooldown) {
    std::mt19937 rng(13);
    for (int k : {2, 3}) {
        for (int trial = 0; trial < 20; ++trial) {
            const Board b = random_stack(rng, 24, 8);
            PlacementSearch s(RotationSystem::NoKick, MovementModel::rows_per_input_limit(k));
            for (PieceType t : kAllPieceTypes) {
                for (const Placement& p : s.run(b, Rules::v1().spawn_pose(t))) {
                    int downs_since = k;  // the first input is free
                    for (Move m : s.path(p)) {
                        if (m == Move::Down) ++downs_since;
                        else {
                            CHECK(downs_since >= k);
                            downs_since = 0;
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE(rows_per_input_models_are_nested) {
    std::mt19937 rng(9);
    for (int trial = 0; trial < 40; ++trial) {
        const Board b = random_stack(rng, 24, 8);
        for (PieceType t : kAllPieceTypes) {
            const PiecePose start = Rules::v1().spawn_pose(t);
            auto run = [&](MovementModel m) {
                PlacementSearch s(RotationSystem::NoKick, m);
                return cell_sets(s.run(b, start));
            };
            const CellSet one = run(MovementModel::inputs_per_row_limit(1));
            const CellSet r1 = run(MovementModel::rows_per_input_limit(1));
            const CellSet r2 = run(MovementModel::rows_per_input_limit(2));
            const CellSet r4 = run(MovementModel::rows_per_input_limit(4));
            const CellSet zero = run(MovementModel::inputs_per_row_limit(0));
            CHECK(r1 == one);
            CHECK(subset(r2, r1));
            CHECK(subset(r4, r2));
            CHECK(subset(zero, r4));
        }
    }
}

TEST_CASE(new_movement_model_specs) {
    CHECK(MovementModel::parse("nes").kind == MovementKind::Das);
    CHECK_EQ(MovementModel::parse("nes").describe(), std::string("nes"));
    CHECK(MovementModel::parse("nes-charged").das_precharged);
    CHECK_EQ(MovementModel::parse("nes-charged").describe(), std::string("nes-charged"));
    const MovementModel d = MovementModel::parse("das:10:4:6");
    CHECK_EQ(d.das_delay, 10);
    CHECK_EQ(d.das_repeat, 4);
    CHECK_EQ(d.tap_interval, 6);
    CHECK_EQ(d.describe(), std::string("das:10:4:6"));
    CHECK_EQ(MovementModel::parse("das:10:4").tap_interval, 10);
    CHECK_EQ(MovementModel::parse("latency:1/3").rows_per_input, 3);
    CHECK_EQ(MovementModel::parse("latency:1/3").describe(), std::string("latency:1/3"));
    CHECK_THROWS(MovementModel::parse("latency:1/0"));
    CHECK_THROWS(MovementModel::parse("das:4:10"));
    CHECK_THROWS(MovementModel::parse("das:16"));
}
