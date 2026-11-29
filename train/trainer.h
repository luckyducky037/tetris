// Interfaces for learning algorithms (fixed GA, CEM, RL). The algorithms themselves live in
// subclasses of Trainer; this header and train/*.cpp only provide the plumbing they share:
//
//   GameSetup         the ruleset + movement model + policy options a trainer optimises for
//   SeedStream        fresh, never-repeating training seeds (disjoint from bench/validation seeds)
//   RolloutEvaluator  plays parameter vectors on seeds, in parallel (black-box fitness: GA, CEM)
//   AfterstateEnv     a step-by-step environment over afterstate options (value-based RL)
//   Trainer           one iterate() = one generation / batch; best_params() = current incumbent
//   run_training      drives a Trainer, validates its incumbent periodically, saves weights
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <span>
#include <string>
#include <vector>

#include "ai/evaluator.h"
#include "ai/movement.h"
#include "ai/policy.h"
#include "bench/seeds.h"
#include "core/rules.h"

namespace tetris {

struct GameSetup {
    Rules rules = Rules::v1();
    MovementModel model = MovementModel::v1();
    PolicyConfig policy{};
    EpisodeLimits limits{};  // e.g. cap lines so a strong genome's game ends
};

using EvaluatorFactory = std::function<std::unique_ptr<ParametricEvaluator>()>;

class SeedStream {
public:
    explicit SeedStream(std::uint32_t base = kTrainSeedBase) : next_(base) {}
    // n seeds never handed out before by this stream.
    std::vector<std::uint32_t> next(int n);

private:
    std::uint32_t next_;
};

// Black-box fitness: play each parameter vector on each seed. Every candidate sees the same seeds
// in a call (common random numbers), which makes comparisons between candidates much less noisy.
class RolloutEvaluator {
public:
    // threads = 0 uses std::thread::hardware_concurrency().
    RolloutEvaluator(EvaluatorFactory factory, GameSetup setup, int threads = 0);

    std::size_t num_params() const { return num_params_; }
    const GameSetup& setup() const { return setup_; }
    const EvaluatorFactory& factory() const { return factory_; }

    // results[c][s] = game of candidate c on seeds[s].
    std::vector<std::vector<EpisodeResult>> evaluate(const std::vector<std::vector<double>>& candidates,
                                                     std::span<const std::uint32_t> seeds) const;
    std::vector<EpisodeResult> evaluate_one(std::span<const double> params, std::span<const std::uint32_t> seeds) const;

private:
    EvaluatorFactory factory_;
    GameSetup setup_;
    int threads_;
    std::size_t num_params_;
};

double mean_lines(std::span<const EpisodeResult> games);
double mean_score(std::span<const EpisodeResult> games);

// One game as a sequence of decisions over afterstates. At each step the agent picks one of
// options(); reward is the lines (and points) that placement produced.
class AfterstateEnv {
public:
    explicit AfterstateEnv(GameSetup setup);

    void reset(std::uint32_t seed);
    bool done() const { return done_; }
    // The afterstates reachable now (current piece first, then hold); empty when done().
    const std::vector<Option>& options() const { return options_; }

    struct Outcome {
        int lines = 0;
        long long points = 0;
        bool done = false;
        bool capped = false;  // ended by setup.limits, not by topping out
    };
    Outcome step(std::size_t option_index);

    const Game& game() const { return *game_; }

private:
    void refresh();

    GameSetup setup_;
    PlacementSearch search_;
    std::unique_ptr<Game> game_;
    std::vector<Option> options_;
    bool done_ = true;
};

struct TrainContext {
    const RolloutEvaluator& rollouts;  // fitness for parameter vectors
    SeedStream& seeds;                 // fresh training seeds
    std::mt19937_64& rng;              // the trainer's randomness (seeded by the driver)
    EvaluatorFactory make_evaluator;   // e.g. for RL: a DifferentiableEvaluator to train
    GameSetup setup;                   // to build AfterstateEnvs
};

struct IterationReport {
    double best_fitness = 0;   // the trainer's own fitness of its incumbent this iteration
    double mean_fitness = 0;   // e.g. population mean
    long long games = 0;       // games played this iteration
    std::string notes;         // free-form, logged as is
};

class Trainer {
public:
    virtual ~Trainer() = default;
    virtual std::string name() const = 0;
    // One generation (GA, CEM) or one batch of episodes / updates (RL).
    virtual IterationReport iterate(TrainContext& ctx) = 0;
    // The parameters the trainer would submit to the benchmark right now.
    virtual std::vector<double> best_params() const = 0;
};

struct TrainLoopOptions {
    int iterations = 100;
    int validate_every = 5;       // 0 disables validation
    int validation_games = 20;    // fixed validation seeds (kValidationSeedBase + i)
    std::string best_weights_path;  // if set, the best-validated params are written here
    std::uint64_t rng_seed = 1;
    std::uint32_t train_seed_base = kTrainSeedBase;
};

// Runs `trainer`, logging one line per iteration to `log`. Validation plays best_params() on the
// same fixed seeds every time, so validation scores are comparable across iterations.
void run_training(Trainer& trainer, const RolloutEvaluator& rollouts, const TrainLoopOptions& options,
                  std::ostream& log);

}  // namespace tetris
