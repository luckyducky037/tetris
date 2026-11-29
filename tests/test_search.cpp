#include <algorithm>
#include <map>
#include <random>
#include <set>

#include "ai/search.h"
#include "core/rules.h"
#include "tests/check.h"

using namespace tetris;

namespace {

size_t count(const Board& b, PieceType t, MovementModel m, const Rules& r = Rules::v1()) {
    PlacementSearch s(r.rotation, m);
    return s.run(b, r.spawn_pose(t)).size();
}

// Replays a path with the board's collision rules; returns the final pose, or nullopt if any move
// was impossible. Also reports the largest number of shifts/rotations between two Down moves.
std::optional<PiecePose> replay(const Board& b, RotationSystem rs, PiecePose p, const std::vector<Move>& path,
                                int* max_inputs_per_row) {
    int run = 0;
    *max_inputs_per_row = 0;
    for (Move m : path) {
        PiecePose q = p;
        switch (m) {
            case Move::Left: --q.x; break;
            case Move::Right: ++q.x; break;
            case Move::Down: --q.y; break;
            case Move::HardDrop: q.y = b.drop_y(p); break;
            case Move::RotateCW:
            case Move::RotateCCW:
            case Move::Rotate180: {
                const Rotation to = m == Move::RotateCW ? rotate_cw(p.rot) : m == Move::RotateCCW ? rotate_ccw(p.rot) : rotate_180(p.rot);
                bool ok = false;
                for (const Offset& k : kicks(rs, p.type, p.rot, to)) {
                    q = PiecePose{p.type, to, p.x + k.dx, p.y + k.dy};
                    if (b.fits(q)) {
                        ok = true;
                        break;
                    }
                }
                if (!ok) return std::nullopt;
                break;
            }
        }
        if (!b.fits(q)) return std::nullopt;
        if (m == Move::Down) run = 0;
        else if (m != Move::HardDrop) *max_inputs_per_row = std::max(*max_inputs_per_row, ++run);
        p = q;
    }
    return p;
}

Board random_stack(std::mt19937& rng, int height) {
    Board b(height);
    for (int x = 0; x < kBoardWidth; ++x) {
        const int h = static_cast<int>(rng() % 9);
        for (int y = 0; y < h; ++y)
            if (rng() % 5 != 0) b.set(x, y);
    }
    for (int y = 0; y < height; ++y)  // no full rows
        if (b.row(y) == kFullRow) b.set(static_cast<int>(rng() % kBoardWidth), y, false);
    return b;
}

}  // namespace

TEST_CASE(empty_board_placement_counts) {
    const Board b(24);
    const std::map<PieceType, size_t> expected = {
        {PieceType::I, 17}, {PieceType::O, 9}, {PieceType::T, 34}, {PieceType::S, 17},
        {PieceType::Z, 17}, {PieceType::J, 34}, {PieceType::L, 34},
    };
    for (auto [t, n] : expected) {
        CHECK_EQ(count(b, t, MovementModel::v1()), n);
        CHECK_EQ(count(b, t, MovementModel::unlimited(true)), n);
        CHECK_EQ(count(b, t, MovementModel::unlimited(false)), n);
        CHECK_EQ(count(b, t, MovementModel::inputs_per_row_limit(20)), n);
        CHECK_EQ(count(b, t, MovementModel::unlimited(true), Rules::modern()), n);
    }
}

TEST_CASE(zero_inputs_per_row_only_drops_straight) {
    const Board b(24);
    for (PieceType t : kAllPieceTypes) {
        PlacementSearch s(RotationSystem::NoKick, MovementModel::inputs_per_row_limit(0));
        const PiecePose start = Rules::v1().spawn_pose(t);
        const auto& out = s.run(b, start);
        REQUIRE(out.size() == 1u);
        CHECK(out[0].pose == (PiecePose{t, 0, start.x, b.drop_y(start)}));
    }
}

TEST_CASE(placements_are_resting_and_distinct) {
    std::mt19937 rng(5);
    for (int trial = 0; trial < 50; ++trial) {
        const Board b = random_stack(rng, 24);
        for (MovementModel m : {MovementModel::v1(), MovementModel::unlimited(true), MovementModel::unlimited(false),
                                MovementModel::inputs_per_row_limit(1), MovementModel::inputs_per_row_limit(3)}) {
            for (RotationSystem rs : {RotationSystem::NoKick, RotationSystem::SRS}) {
                PlacementSearch s(rs, m);
                for (PieceType t : kAllPieceTypes) {
                    const auto& out = s.run(b, Rules::v1().spawn_pose(t));
                    CHECK(!out.empty());
                    std::set<std::vector<int>> seen;
                    for (const Placement& p : out) {
                        CHECK(b.fits(p.pose));
                        CHECK(b.grounded(p.pose));
                        std::vector<int> cells;
                        for (const Cell& c : cells_of(p.pose)) cells.push_back(c.y * 10 + c.x);
                        std::sort(cells.begin(), cells.end());
                        CHECK(seen.insert(cells).second);
                    }
                    for (size_t i = 1; i < out.size(); ++i) CHECK(out[i - 1].order_key < out[i].order_key);
                }
            }
        }
    }
}

TEST_CASE(paths_replay_to_their_placement) {
    std::mt19937 rng(11);
    for (int trial = 0; trial < 30; ++trial) {
        const Board b = random_stack(rng, 24);
        for (MovementModel m : {MovementModel::v1(), MovementModel::unlimited(true), MovementModel::unlimited(false),
                                MovementModel::inputs_per_row_limit(2)}) {
            for (RotationSystem rs : {RotationSystem::NoKick, RotationSystem::SRS}) {
                PlacementSearch s(rs, m);
                for (PieceType t : kAllPieceTypes) {
                    const PiecePose start = Rules::v1().spawn_pose(t);
                    for (const Placement& p : s.run(b, start)) {
                        int per_row = 0;
                        const auto end = replay(b, rs, start, s.path(p), &per_row);
                        REQUIRE(end.has_value());
                        CHECK(*end == p.pose);
                        if (m.kind == MovementKind::InputsPerRow) CHECK(per_row <= m.inputs_per_row);
                    }
                }
            }
        }
    }
}

TEST_CASE(models_are_nested) {
    // Every hard-drop placement is reachable with soft drop; a larger input budget reaches more.
    std::mt19937 rng(3);
    auto key_set = [](const std::vector<Placement>& v) {
        std::set<std::vector<int>> s;
        for (const Placement& p : v) {
            std::vector<int> c;
            for (const Cell& x : cells_of(p.pose)) c.push_back(x.y * 10 + x.x);
            std::sort(c.begin(), c.end());
            s.insert(c);
        }
        return s;
    };
    auto subset = [](const auto& a, const auto& b) { return std::includes(b.begin(), b.end(), a.begin(), a.end()); };
    for (int trial = 0; trial < 50; ++trial) {
        const Board b = random_stack(rng, 24);
        for (PieceType t : kAllPieceTypes) {
            const PiecePose start = Rules::v1().spawn_pose(t);
            PlacementSearch v1(RotationSystem::NoKick, MovementModel::v1());
            PlacementSearch hd(RotationSystem::NoKick, MovementModel::unlimited(false));
            PlacementSearch sd(RotationSystem::NoKick, MovementModel::unlimited(true));
            PlacementSearch k1(RotationSystem::NoKick, MovementModel::inputs_per_row_limit(1));
            PlacementSearch k3(RotationSystem::NoKick, MovementModel::inputs_per_row_limit(3));
            const auto a = key_set(v1.run(b, start)), h = key_set(hd.run(b, start)), s = key_set(sd.run(b, start));
            const auto l1 = key_set(k1.run(b, start)), l3 = key_set(k3.run(b, start));
            CHECK(subset(h, s));
            CHECK(subset(l1, l3));
            CHECK(subset(l3, s));
            CHECK(a.size() <= s.size());
        }
    }
}

TEST_CASE(soft_drop_finds_tucks) {
    // An I can slide under the overhang at (4, 1) only by moving after it has landed.
    const Board b = Board::from_rows(24, {
                                             "#####.....",
                                             "####......",
                                         });
    const PiecePose tuck{PieceType::I, 0, 5, 0};  // cells x = 4..7 on the floor
    auto has = [&](MovementModel m) {
        PlacementSearch s(RotationSystem::NoKick, m);
        for (const Placement& p : s.run(b, Rules::v1().spawn_pose(PieceType::I)))
            if (p.pose == tuck) return true;
        return false;
    };
    CHECK(has(MovementModel::unlimited(true)));
    CHECK(has(MovementModel::inputs_per_row_limit(1)));
    CHECK(!has(MovementModel::unlimited(false)));
    CHECK(!has(MovementModel::v1()));
    CHECK(!has(MovementModel::inputs_per_row_limit(0)));
}

TEST_CASE(latency_limits_reach_on_tall_stacks) {
    // With the stack 2 rows below the spawn, a piece falls past the stack top quickly: with one
    // input per row it cannot reach the far wall, with many it can.
    Board b(24);
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < kBoardWidth; ++x)
            if (x != 4 && x != 5) b.set(x, y);  // a 2-wide shaft under the spawn
    auto max_left = [&](MovementModel m) {
        PlacementSearch s(RotationSystem::NoKick, m);
        int best = 99;
        for (const Placement& p : s.run(b, Rules::v1().spawn_pose(PieceType::O))) best = std::min(best, p.pose.x);
        return best;
    };
    CHECK_EQ(max_left(MovementModel::unlimited(true)), 0);
    CHECK_EQ(max_left(MovementModel::inputs_per_row_limit(4)), 0);
    CHECK(max_left(MovementModel::inputs_per_row_limit(1)) > 0);
}

TEST_CASE(spin_into_slot_after_landing) {
    // The T-slot under the overhang is reached by landing pointing right, then rotating.
    const Board b = Board::from_rows(24, {
                                             "##........",
                                             "#...######",
                                             "##.#######",
                                         });
    const PiecePose slot{PieceType::T, 2, 2, 1};  // pointing down into (2, 0)
    auto has = [&](RotationSystem rs, MovementModel m) {
        PlacementSearch s(rs, m);
        for (const Placement& p : s.run(b, Rules::v1().spawn_pose(PieceType::T)))
            if (p.pose == slot) return true;
        return false;
    };
    CHECK(b.fits(slot) && b.grounded(slot));
    CHECK(has(RotationSystem::SRS, MovementModel::unlimited(true)));
    CHECK(has(RotationSystem::NoKick, MovementModel::unlimited(true)));
    CHECK(!has(RotationSystem::SRS, MovementModel::unlimited(false)));
    CHECK(!has(RotationSystem::NoKick, MovementModel::v1()));
}

TEST_CASE(srs_kick_reaches_more_than_nokick) {
    // Kicks only add options: over many random stacks SRS reaches strictly more placements.
    std::mt19937 rng(17);
    size_t srs_total = 0, nokick_total = 0;
    for (int trial = 0; trial < 40; ++trial) {
        const Board b = random_stack(rng, 24);
        for (PieceType t : kAllPieceTypes) {
            PlacementSearch srs(RotationSystem::SRS, MovementModel::unlimited(true));
            PlacementSearch nk(RotationSystem::NoKick, MovementModel::unlimited(true));
            srs_total += srs.run(b, Rules::v1().spawn_pose(t)).size();
            nokick_total += nk.run(b, Rules::v1().spawn_pose(t)).size();
        }
    }
    CHECK(srs_total > nokick_total);
}

TEST_CASE(movement_model_parse) {
    CHECK(MovementModel::parse("v1").kind == MovementKind::V1);
    CHECK(MovementModel::parse("unlimited").soft_drop);
    CHECK(!MovementModel::parse("harddrop").soft_drop);
    CHECK_EQ(MovementModel::parse("latency:3").inputs_per_row, 3);
    CHECK_EQ(MovementModel::parse("latency:3").describe(), std::string("latency:3"));
    CHECK_THROWS(MovementModel::parse("latency:x"));
    CHECK_THROWS(MovementModel::parse("fast"));
}

TEST_CASE(no_placements_when_start_blocked) {
    Board b(24);
    b.set(4, 22);
    PlacementSearch s(RotationSystem::NoKick, MovementModel::unlimited());
    CHECK(s.run(b, Rules::v1().spawn_pose(PieceType::T)).empty());
}
