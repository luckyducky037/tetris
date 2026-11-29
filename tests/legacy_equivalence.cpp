// v2 against the v1 code itself: rotation (src/tetris_movement.h spin), the network
// (bench/legacy/ai_switchable.h MLP) and whole decisions (ai(): placement, hold, score).
//
// v1 indexes the board as [row from the top][column] on 24 rows; v2 uses (x, y) with y up, so
// row = 23 - y.
#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <vector>

#include "bench/legacy/ai_switchable.h"  // pulls in src/tetris_movement.h

#include "ai/policy.h"
#include "ai/weights_io.h"
#include "tests/check.h"

namespace {

using V1Loc = std::vector<std::pair<int, int>>;
using V1Grid = std::vector<std::vector<char>>;
using CellSet = std::set<std::pair<int, int>>;  // (row, col) in v1 coordinates

constexpr int kRows = 24;

std::map<char, V1Loc> v1_spawns() {
    std::map<char, V1Loc> sp;
    sp['O'] = {{0, 4}, {0, 5}, {1, 4}, {1, 5}};
    sp['T'] = {{1, 4}, {0, 4}, {1, 3}, {1, 5}};
    sp['J'] = {{1, 4}, {1, 5}, {1, 3}, {0, 3}};
    sp['L'] = {{1, 4}, {1, 3}, {1, 5}, {0, 5}};
    sp['Z'] = {{1, 4}, {0, 4}, {0, 3}, {1, 5}};
    sp['S'] = {{1, 4}, {0, 4}, {1, 3}, {0, 5}};
    sp['I'] = {{0, 4}, {0, 5}, {0, 3}, {0, 6}};
    return sp;
}

CellSet v1_cells(const tetris::PiecePose& p) {
    CellSet s;
    for (const tetris::Cell& c : tetris::cells_of(p)) s.insert({kRows - 1 - c.y, c.x});
    return s;
}

CellSet as_set(const V1Loc& loc) { return CellSet(loc.begin(), loc.end()); }

V1Grid v1_grid(const tetris::Board& b) {
    V1Grid g(kRows, std::vector<char>(10, '.'));
    for (int y = 0; y < kRows; ++y)
        for (int x = 0; x < 10; ++x)
            if (b.filled(x, y)) g[kRows - 1 - y][x] = 'X';
    return g;
}

void split(const std::vector<double>& w, std::vector<std::vector<double>>& w1, std::vector<double>& w2) {
    w1.assign(5, std::vector<double>(5));
    w2.assign(5, 0);
    for (int i = 0; i < 25; ++i) w1[i / 5][i % 5] = w[i];
    for (int i = 0; i < 5; ++i) w2[i] = w[25 + i];
}

std::string source_path(const std::string& rel) { return std::string(TETRIS_SOURCE_DIR) + "/" + rel; }

struct WeightSet {
    std::string label;
    std::vector<double> w;
    bool tanh;
};

std::vector<WeightSet> weight_sets() {
    std::vector<WeightSet> out;
    out.push_back({"champion", tetris::read_weight_file(source_path("weights/best/champion-gen1-tanh.txt"))[0], true});
    out.push_back({"trialanderror", tetris::read_weight_file(source_path("weights/best/trialanderror.txt"))[0], true});
    const auto gens = tetris::read_weight_file(source_path("weights/tanh-t1/w30.txt"));
    out.push_back({"tanh-t1/w30 line 78", gens.at(77), true});
    const auto noact = tetris::read_weight_file(source_path("weights/no-activation/w8.txt"));
    out.push_back({"no-activation/w8 line 1", noact.at(0), false});
    return out;
}

}  // namespace

TEST_CASE(v1_spin_equals_v2_rotation_states) {
    const auto sp = v1_spawns();
    const tetris::Rules rules = tetris::Rules::v1();
    for (auto [c, spawn] : sp) {
        const tetris::PieceType t = *tetris::piece_from_char(c);
        for (int dr : {0, 3, 9}) {
            for (int dc : {-2, 0, 3}) {
                V1Loc loc = spawn;
                for (auto& p : loc) {
                    p.first += dr;
                    p.second += dc;
                }
                tetris::PiecePose pose = rules.spawn_pose(t);
                pose.x += dc;
                pose.y -= dr;
                for (int k = 0; k < 8; ++k) {  // two full turns: v1's cell order must cycle too
                    CHECK(as_set(loc) == v1_cells(pose));
                    loc = spin(loc, c);
                    pose.rot = tetris::rotate_cw(pose.rot);
                }
            }
        }
    }
}

TEST_CASE(v1_network_scores_bit_for_bit) {
    std::mt19937 rng(2024);
    tetris::PlacementSearch search(tetris::RotationSystem::NoKick, tetris::MovementModel::v1());
    for (const WeightSet& ws : weight_sets()) {
        g_use_tanh = ws.tanh;
        std::vector<std::vector<double>> w1;
        std::vector<double> w2;
        split(ws.w, w1, w2);
        const tetris::V1MlpEvaluator e(ws.w, ws.tanh);
        int compared = 0;
        for (int trial = 0; trial < 300; ++trial) {
            tetris::Board b(kRows);
            for (int x = 0; x < 10; ++x) {
                const int h = static_cast<int>(rng() % 16);
                for (int y = 0; y < h; ++y)
                    if (rng() % 6) b.set(x, y);
            }
            for (int y = 0; y < kRows; ++y)  // keep some nearly-full rows so placements clear lines
                if (b.row(y) == tetris::kFullRow) b.set(static_cast<int>(rng() % 10), y, false);
            const tetris::PieceType t = tetris::kAllPieceTypes[rng() % 7];
            for (const tetris::Placement& p : search.run(b, tetris::Rules::v1().spawn_pose(t))) {
                V1Grid g = v1_grid(b);
                for (auto [r, col] : v1_cells(p.pose)) g[r][col] = 'X';
                const double legacy = MLP(w1, w2, g);
                const double v2 = e.evaluate(tetris::make_afterstate(b, p.pose));
                CHECK_EQ(v2, legacy);
                ++compared;
            }
        }
        CHECK(compared > 5000);
    }
    g_use_tanh = true;
}

// Plays v2 games with the v1 configuration; at every decision asks v1's ai() the same question and
// compares the hold choice, the final cells of the planned placement, and the score.
TEST_CASE(v1_decisions_match) {
    const auto sp = v1_spawns();
    const tetris::Rules rules = tetris::Rules::v1();
    long long decisions = 0, mismatches = 0, v1_unreachable = 0;
    int min_height_at_unreachable = 99;
    for (const WeightSet& ws : weight_sets()) {
        g_use_tanh = ws.tanh;
        std::vector<std::vector<double>> w1;
        std::vector<double> w2;
        split(ws.w, w1, w2);
        const tetris::V1MlpEvaluator e(ws.w, ws.tanh);
        tetris::Policy policy(e, rules, tetris::MovementModel::v1());
        for (std::uint32_t seed = 1000; seed < 1004; ++seed) {
            tetris::Game game(rules, seed);
            for (int n = 0; n < 1500 && !game.over(); ++n) {
                const auto d = policy.decide(game);
                REQUIRE(d.has_value());

                // The same position in v1's representation.
                const char cur = tetris::to_char(game.active()->type);
                const char hold = game.hold_piece() ? tetris::to_char(*game.hold_piece()) : '.';
                const char next = tetris::to_char(game.queue().front());
                V1Grid pieces = v1_grid(game.board());
                for (auto [r, col] : sp.at(cur)) pieces[r][col] = cur;
                std::vector<char> moves = ai(pieces, sp.at(cur), cur, false, false, hold, next, sp, w1, w2);

                // Where v1's plan puts the piece (as its planner simulates it).
                const V1Grid grid = convert_board(pieces, sp.at(cur));
                size_t i = 0;
                const bool v1_hold = moves[0] == 'S';
                char piece = cur;
                if (v1_hold) {
                    piece = hold == '.' ? next : hold;
                    i = 1;
                }
                V1Loc loc = sp.at(piece);
                for (; i < moves.size(); ++i) {
                    switch (moves[i]) {
                        case 'D': for (auto& p : loc) ++p.first; break;
                        case 'U': loc = spin(loc, piece); break;
                        case 'L': for (auto& p : loc) --p.second; break;
                        case 'R': for (auto& p : loc) ++p.second; break;
                        case ' ': loc = drop(grid, loc); break;
                    }
                }
                const double v1_score =
                    v1_hold ? generate_move(grid, sp.at(piece), piece, w1, w2).second
                            : generate_move(grid, sp.at(cur), cur, w1, w2).second;

                ++decisions;
                const bool same = v1_hold == d->hold && as_set(loc) == v1_cells(d->pose) && v1_score == d->value;
                if (!same) {
                    // Allowed only if v1 chose a placement that cannot actually be reached: its
                    // planner rotates with spin(), which never checks for collisions, so near the
                    // top it can score poses that overlap the stack or need an impossible rotation.
                    bool v1_choice_reachable = false;
                    tetris::PlacementSearch search(rules.rotation, tetris::MovementModel::v1());
                    const tetris::PieceType placed = *tetris::piece_from_char(piece);
                    const tetris::PiecePose start = v1_hold ? rules.spawn_pose(placed) : *game.active();
                    for (const tetris::Placement& p : search.run(game.board(), start))
                        v1_choice_reachable |= v1_cells(p.pose) == as_set(loc);
                    if (v1_choice_reachable) {
                        ++mismatches;
                        std::cerr << "mismatch (" << ws.label << ", seed " << seed << ", piece " << n
                                  << "): v1 hold=" << v1_hold << " score=" << v1_score << ", v2 hold=" << d->hold
                                  << " score=" << d->value << "\n"
                                  << game.board().to_string();
                    } else {
                        ++v1_unreachable;
                        int h = 0;
                        for (int x = 0; x < 10; ++x) h = std::max(h, game.board().column_height(x));
                        min_height_at_unreachable = std::min(min_height_at_unreachable, h);
                    }
                }
                if (d->hold) game.hold();
                if (game.over()) break;
                game.place(d->pose);
            }
        }
    }
    g_use_tanh = true;
    std::cout << "  v1 decisions compared: " << decisions << ", identical: " << decisions - mismatches - v1_unreachable
              << ", v1 chose an unreachable placement: " << v1_unreachable
              << " (stack height >= " << min_height_at_unreachable << " of 24), real mismatches: " << mismatches << "\n";
    CHECK(decisions > 10000);
    CHECK_EQ(mismatches, 0);
}
