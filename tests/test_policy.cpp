#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <set>
#include <sstream>

#include "ai/policy.h"
#include "ai/weights_io.h"
#include "tests/check.h"

using namespace tetris;

namespace {

Board well_board(int rows) {
    Board b(24);
    for (int y = 0; y < rows; ++y)
        for (int x = 1; x < kBoardWidth; ++x) b.set(x, y);
    return b;
}

std::set<std::pair<int, int>> cell_set(const PiecePose& p) {
    std::set<std::pair<int, int>> s;
    for (const Cell& c : cells_of(p)) s.insert({c.x, c.y});
    return s;
}

const std::set<std::pair<int, int>> kIInWell = {{0, 0}, {0, 1}, {0, 2}, {0, 3}};

LinearEvaluator simple_eval() {
    return LinearEvaluator({Feature::LinesCleared, Feature::Holes, Feature::AggregateHeight, Feature::Bumpiness},
                           {10.0, -5.0, -0.5, -0.2});
}

Observation obs_with(const Board& b, PieceType current, std::optional<PieceType> hold, std::vector<PieceType> preview,
                     const Rules& r = Rules::v1()) {
    return Observation{b, r.spawn_pose(current), hold, true, std::move(preview)};
}

Board random_board(std::mt19937& rng, int max_h) {
    Board b(24);
    for (int x = 0; x < kBoardWidth; ++x) {
        const int h = static_cast<int>(rng() % (max_h + 1));
        for (int y = 0; y < h; ++y)
            if (rng() % 5) b.set(x, y);
    }
    for (int y = 0; y < 24; ++y)
        if (b.row(y) == kFullRow) b.set(static_cast<int>(rng() % 10), y, false);
    return b;
}

}  // namespace

TEST_CASE(policy_takes_the_tetris) {
    const LinearEvaluator e = simple_eval();
    Policy p(e, Rules::v1(), MovementModel::v1());
    const auto d = p.decide(obs_with(well_board(4), PieceType::I, std::nullopt, {PieceType::O}));
    REQUIRE(d.has_value());
    CHECK(!d->hold);
    CHECK(cell_set(d->pose) == kIInWell);
}

TEST_CASE(policy_holds_for_a_better_piece) {
    const LinearEvaluator e = simple_eval();
    Policy p(e, Rules::v1(), MovementModel::v1());
    auto d = p.decide(obs_with(well_board(4), PieceType::O, PieceType::I, {PieceType::S}));
    REQUIRE(d.has_value());
    CHECK(d->hold);
    CHECK(d->pose.type == PieceType::I);
    CHECK(cell_set(d->pose) == kIInWell);

    // Empty hold slot: holding brings in the next piece.
    d = p.decide(obs_with(well_board(4), PieceType::O, std::nullopt, {PieceType::I}));
    REQUIRE(d.has_value());
    CHECK(d->hold);
    CHECK(d->pose.type == PieceType::I);

    // Hold not allowed: by config, or already used for this piece.
    Policy no_hold(e, Rules::v1(), MovementModel::v1(), PolicyConfig{false, 0, false});
    CHECK(!no_hold.decide(obs_with(well_board(4), PieceType::O, PieceType::I, {}))->hold);
    Observation used = obs_with(well_board(4), PieceType::O, PieceType::I, {});
    used.hold_available = false;
    CHECK(!p.decide(used)->hold);
}

TEST_CASE(policy_options_order) {
    const LinearEvaluator e = simple_eval();
    Policy p(e, Rules::v1(), MovementModel::v1());
    const auto opts = p.options(obs_with(Board(24), PieceType::T, PieceType::I, {PieceType::O}));
    CHECK_EQ(opts.size(), 34u + 17u);
    CHECK(!opts.front().hold);
    CHECK(opts.back().hold);
    CHECK(opts.back().pose.type == PieceType::I);
}

// Lookahead must equal a brute force that plays every pair of moves on copies of a real Game,
// using only the pieces the policy can see.
TEST_CASE(lookahead_matches_brute_force) {
    const LinearEvaluator e = simple_eval();
    constexpr double kLoss = -std::numeric_limits<double>::infinity();
    std::mt19937 rng(21);
    for (int preview : {1, 3}) {
        Rules r = Rules::v1();
        r.preview = preview;
        Policy p(e, r, MovementModel::v1(), PolicyConfig{true, 1, false});
        PlacementSearch search(r.rotation, MovementModel::v1());
        for (int trial = 0; trial < 60; ++trial) {
            std::vector<PieceType> seq;
            for (int i = 0; i < 8; ++i) seq.push_back(kAllPieceTypes[rng() % 7]);
            Game g(r, PieceGenerator::scripted(seq), random_board(rng, trial % 3 == 0 ? 21 : 12));
            if (g.over()) continue;
            if (trial % 2) {  // sometimes start with something in the hold slot
                g.hold();
                if (g.over()) continue;
                g.hard_drop();
                if (g.over()) continue;
            }
            const Observation obs = observe(g);
            double brute = kLoss;
            for (const Option& o1 : enumerate_options(obs, r, true, search)) {
                Game next = g;
                const bool hold_was_empty = !next.hold_piece().has_value();
                if (o1.hold) next.hold();
                next.place(o1.pose);
                double v;
                if (next.over()) {
                    v = kLoss;
                } else {
                    // What the policy knows: previews it saw, minus those consumed.
                    const size_t consumed = (o1.hold && hold_was_empty) ? 2 : 1;
                    const bool current_known = obs.preview.size() >= consumed;
                    Observation o2 = observe(next);
                    o2.preview.resize(obs.preview.size() >= consumed ? obs.preview.size() - consumed : 0);
                    std::vector<Option> second = enumerate_options(o2, r, true, search);
                    if (!current_known)
                        second.erase(std::remove_if(second.begin(), second.end(), [](const Option& o) { return !o.hold; }),
                                     second.end());
                    if (second.empty()) v = e.evaluate(o1.after);
                    else {
                        v = kLoss;
                        for (const Option& o2opt : second) v = std::max(v, e.evaluate(o2opt.after));
                    }
                }
                brute = std::max(brute, v);
            }
            const auto d = p.decide(obs);
            REQUIRE(d.has_value());
            CHECK_EQ(d->value, brute);
        }
    }
}

TEST_CASE(path_replays_to_decision) {
    const LinearEvaluator e = simple_eval();
    for (MovementModel m : {MovementModel::v1(), MovementModel::unlimited(true), MovementModel::inputs_per_row_limit(2)}) {
        Policy p(e, Rules::v1(), m, PolicyConfig{true, 0, true});
        Game g(Rules::v1(), 77);
        for (int i = 0; i < 40 && !g.over(); ++i) {
            const auto d = p.decide(g);
            REQUIRE(d.has_value());
            if (d->hold) g.hold();
            for (Move mv : d->path) {
                bool ok = true;
                switch (mv) {
                    case Move::Left: ok = g.shift(-1); break;
                    case Move::Right: ok = g.shift(+1); break;
                    case Move::RotateCW: ok = g.rotate(rotate_cw(g.active()->rot)); break;
                    case Move::RotateCCW: ok = g.rotate(rotate_ccw(g.active()->rot)); break;
                    case Move::Rotate180: ok = g.rotate(rotate_180(g.active()->rot)); break;
                    case Move::Down: ok = g.move_down(); break;
                    case Move::HardDrop: {
                        PiecePose q = *g.active();
                        q.y = g.board().drop_y(q);
                        while (g.move_down()) {
                        }
                        ok = *g.active() == q;
                        break;
                    }
                }
                CHECK(ok);
            }
            CHECK(*g.active() == d->pose);
            g.place(d->pose);
        }
    }
}

TEST_CASE(episodes_are_deterministic) {
    const LinearEvaluator e = simple_eval();
    Policy a(e, Rules::v1(), MovementModel::unlimited());
    Policy b(e, Rules::v1(), MovementModel::unlimited());
    const EpisodeResult x = play_episode(a, Rules::v1(), 5, {0, 300});
    const EpisodeResult y = play_episode(b, Rules::v1(), 5, {0, 300});
    CHECK_EQ(x.stats.lines, y.stats.lines);
    CHECK_EQ(x.stats.score, y.stats.score);
    CHECK_EQ(x.stats.pieces, y.stats.pieces);
}

TEST_CASE(episode_caps) {
    const LinearEvaluator e = simple_eval();
    Policy p(e, Rules::modern(), MovementModel::unlimited());
    const EpisodeResult r = play_episode(p, Rules::modern(), 1, {20, 0});
    CHECK(r.capped);
    CHECK(r.stats.lines >= 20);
    CHECK(r.stats.lines < 24);
    const EpisodeResult q = play_episode(p, Rules::modern(), 1, {0, 50});
    CHECK(q.capped);
    CHECK_EQ(q.stats.pieces, 50);
}

TEST_CASE(policy_rejects_bad_lookahead) {
    const LinearEvaluator e = simple_eval();
    CHECK_THROWS(Policy(e, Rules::v1(), MovementModel::v1(), PolicyConfig{true, 2, false}));
}

TEST_CASE(weights_io_round_trip) {
    CHECK((parse_weights(" 1 -2.5\t3e-2 ") == std::vector<double>{1, -2.5, 0.03}));
    CHECK(parse_weights("").empty());
    CHECK_THROWS(parse_weights("1 x"));
    std::ostringstream out;
    const std::vector<double> w = {0.1, -1.0 / 3.0, 12345.678};
    write_weights(out, w);
    CHECK(parse_weights(out.str()) == w);
}
