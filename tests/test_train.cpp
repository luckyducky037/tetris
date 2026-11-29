#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

#include "ai/weights_io.h"
#include "bench/protocol.h"
#include "train/trainer.h"
#include "tests/check.h"

using namespace tetris;

namespace {

GameSetup small_setup() {
    GameSetup s;
    s.rules = Rules::v1();
    s.model = MovementModel::v1();
    s.limits.max_pieces = 60;
    return s;
}

EvaluatorFactory linear_factory() {
    return [] {
        return std::make_unique<LinearEvaluator>(
            std::vector<Feature>{Feature::LinesCleared, Feature::Holes, Feature::AggregateHeight, Feature::Bumpiness});
    };
}

}  // namespace

TEST_CASE(seed_stream_never_repeats) {
    SeedStream s;
    std::set<std::uint32_t> seen;
    for (int i = 0; i < 10; ++i)
        for (std::uint32_t v : s.next(7)) {
            CHECK(seen.insert(v).second);
            CHECK(v >= kTrainSeedBase);
        }
}

TEST_CASE(rollouts_match_direct_play_and_thread_count) {
    const GameSetup setup = small_setup();
    const std::vector<std::vector<double>> cands = {{1, -1, -0.1, -0.1}, {5, -3, -0.5, -0.2}, {0, 0, 0, 0}};
    const std::vector<std::uint32_t> seeds = {3, 4, 5, 6};
    RolloutEvaluator one(linear_factory(), setup, 1), many(linear_factory(), setup, 4);
    CHECK_EQ(one.num_params(), 4u);
    const auto a = one.evaluate(cands, seeds), b = many.evaluate(cands, seeds);
    for (size_t c = 0; c < cands.size(); ++c) {
        LinearEvaluator e({Feature::LinesCleared, Feature::Holes, Feature::AggregateHeight, Feature::Bumpiness}, cands[c]);
        Policy p(e, setup.rules, setup.model, setup.policy);
        for (size_t s = 0; s < seeds.size(); ++s) {
            const EpisodeResult direct = play_episode(p, setup.rules, seeds[s], setup.limits);
            CHECK_EQ(a[c][s].stats.score, direct.stats.score);
            CHECK_EQ(b[c][s].stats.score, direct.stats.score);
            CHECK_EQ(a[c][s].stats.pieces, direct.stats.pieces);
        }
    }
    CHECK(mean_lines(a[1]) >= 0);
}

TEST_CASE(afterstate_env_runs_a_game) {
    const GameSetup setup = small_setup();
    AfterstateEnv env(setup);
    CHECK(env.done());
    env.reset(9);
    LinearEvaluator e({Feature::LinesCleared, Feature::Holes, Feature::AggregateHeight, Feature::Bumpiness},
                      {5, -3, -0.5, -0.2});
    long long lines = 0, points = 0;
    int steps = 0;
    while (!env.done()) {
        const auto& opts = env.options();
        REQUIRE(!opts.empty());
        size_t best = 0;
        for (size_t i = 1; i < opts.size(); ++i)
            if (e.evaluate(opts[i].after) >= e.evaluate(opts[best].after)) best = i;
        const auto out = env.step(best);
        lines += out.lines;
        points += out.points;
        ++steps;
        if (out.done) CHECK(out.capped);
    }
    CHECK_EQ(steps, 60);
    CHECK_EQ(env.game().stats().pieces, 60);
    CHECK_EQ(lines, env.game().stats().lines);
    CHECK_EQ(points, env.game().stats().score);
    CHECK_THROWS(env.step(0));
}

TEST_CASE(env_agrees_with_policy) {
    // Greedy on env options with the same evaluator reproduces play_episode exactly.
    const GameSetup setup = small_setup();
    LinearEvaluator e({Feature::LinesCleared, Feature::Holes, Feature::AggregateHeight, Feature::Bumpiness},
                      {5, -3, -0.5, -0.2});
    AfterstateEnv env(setup);
    env.reset(12);
    while (!env.done()) {
        const auto& opts = env.options();
        // Policy tie-break: last best within current, then hold wins ties.
        size_t best = 0;
        double bv = -1e300;
        double best_current = -1e300;
        size_t best_current_i = 0;
        for (size_t i = 0; i < opts.size(); ++i) {
            const double v = e.evaluate(opts[i].after);
            if (!opts[i].hold && v >= best_current) {
                best_current = v;
                best_current_i = i;
            }
        }
        best = best_current_i;
        bv = best_current;
        double best_hold = -1e300;
        size_t best_hold_i = 0;
        bool any_hold = false;
        for (size_t i = 0; i < opts.size(); ++i) {
            const double v = e.evaluate(opts[i].after);
            if (opts[i].hold && v >= best_hold) {
                best_hold = v;
                best_hold_i = i;
                any_hold = true;
            }
        }
        if (any_hold && best_hold >= bv) best = best_hold_i;
        env.step(best);
    }
    Policy p(e, setup.rules, setup.model, setup.policy);
    const EpisodeResult direct = play_episode(p, setup.rules, 12, setup.limits);
    CHECK_EQ(env.game().stats().score, direct.stats.score);
}

namespace {
class FixedTrainer final : public Trainer {
public:
    std::string name() const override { return "fixed"; }
    IterationReport iterate(TrainContext& ctx) override {
        const auto seeds = ctx.seeds.next(2);
        const auto games = ctx.rollouts.evaluate_one(params_, seeds);
        return IterationReport{mean_lines(games), mean_lines(games), static_cast<long long>(games.size()), "ok"};
    }
    std::vector<double> best_params() const override { return params_; }

private:
    std::vector<double> params_{5, -3, -0.5, -0.2};
};
}  // namespace

TEST_CASE(training_loop_logs_and_saves) {
    RolloutEvaluator rollouts(linear_factory(), small_setup(), 2);
    FixedTrainer t;
    TrainLoopOptions opt;
    opt.iterations = 4;
    opt.validate_every = 2;
    opt.validation_games = 3;
    opt.best_weights_path = "tetris_test_best_weights.txt";
    std::ostringstream log;
    run_training(t, rollouts, opt, log);
    const std::string s = log.str();
    CHECK(s.find("trainer=fixed") != std::string::npos);
    CHECK(s.find("iter=4") != std::string::npos);
    CHECK(s.find("validation_mean_lines") != std::string::npos);
    const auto saved = read_weight_file(opt.best_weights_path);
    REQUIRE(saved.size() == 1u);
    CHECK(saved[0] == t.best_params());
    std::remove(opt.best_weights_path.c_str());
}

TEST_CASE(bench_summary_statistics) {
    const Summary s = summarize({5, 1, 4, 2, 3, 9, 7, 8, 6, 10});
    CHECK_EQ(s.n, 10);
    CHECK_EQ(s.mean, 5.5);
    CHECK_EQ(s.median, 5.5);
    CHECK_EQ(s.min, 1.0);
    CHECK_EQ(s.max, 10.0);
    CHECK_EQ(s.median_lo, 2.0);  // order statistics 2 and 9 of 10: coverage 97.9%
    CHECK_EQ(s.median_hi, 9.0);
    CHECK(s.mean_lo < s.mean && s.mean < s.mean_hi);
    CHECK_EQ(summarize({}).n, 0);
}

TEST_CASE(bench_is_reproducible) {
    LinearEvaluator e({Feature::LinesCleared, Feature::Holes, Feature::AggregateHeight, Feature::Bumpiness},
                      {5, -3, -0.5, -0.2});
    BenchSpec spec;
    spec.games = 6;
    spec.limits.max_pieces = 80;
    spec.threads = 3;
    const BenchReport a = run_bench(e, spec);
    spec.threads = 1;
    const BenchReport b = run_bench(e, spec);
    for (int i = 0; i < 6; ++i) CHECK_EQ(a.games[i].stats.score, b.games[i].stats.score);
    CHECK_EQ(a.capped, 6);
    CHECK(format_tsv(a, "x").find("capped=6/6") != std::string::npos);
}
