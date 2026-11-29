# train/: interfaces for the learning algorithms

The algorithms (fixed GA, CEM, RL) are yours to write. This folder only has what they share,
declared in [`trainer.h`](trainer.h):

| Piece | Use it for |
|---|---|
| `Trainer` | Subclass it. `iterate(ctx)` runs one generation or batch; `best_params()` returns the current incumbent. |
| `RolloutEvaluator` | Black-box fitness (GA, CEM). `evaluate(candidates, seeds)` plays every candidate on every seed in parallel. All candidates get the same seeds (common random numbers). |
| `SeedStream` | Fresh training seeds that never repeat and never overlap benchmark or validation seeds (`bench/seeds.h`). Use `ctx.seeds.next(n)` each generation, so you never fit one sequence's luck. |
| `AfterstateEnv` | Value-based RL. `options()` lists the reachable afterstates (current piece, then hold); `step(i)` plays one and returns lines and points. |
| `run_training` | Driver loop. It logs every iteration and validates `best_params()` on fixed validation seeds every few iterations. It writes the best-validated weights to a file. |

Evaluators (`ai/evaluator.h`) come in three layers, so take only what you need:

- `Evaluator::evaluate(afterstate)`: what a `Policy` calls.
- `ParametricEvaluator`: a flat parameter vector (`num_params`, `params`, `set_params`). GA and CEM search over this. Available as `LinearEvaluator`, `MlpEvaluator` and `V1MlpEvaluator`.
- `DifferentiableEvaluator::value_and_gradient(afterstate, grad)`: for TD learning. Available as `LinearEvaluator` and `MlpEvaluator`; the gradients are tested against finite differences.

Minimal skeleton:

```cpp
#include "train/trainer.h"
using namespace tetris;

class MyCem final : public Trainer {
public:
    std::string name() const override { return "cem"; }
    IterationReport iterate(TrainContext& ctx) override {
        auto seeds = ctx.seeds.next(8);                         // fresh games every generation
        auto results = ctx.rollouts.evaluate(population_, seeds);  // [candidate][seed]
        // ... update the sampling distribution from mean_lines(results[c]) ...
        return {best_fitness, mean_fitness, games_played, ""};
    }
    std::vector<double> best_params() const override { return mean_; }
    // ...
};

int main() {
    GameSetup setup;  // Rules::v1(), MovementModel::v1() by default
    setup.limits.max_lines = 5000;
    RolloutEvaluator rollouts([] { return std::make_unique<LinearEvaluator>(std::vector<Feature>{
        Feature::Holes, Feature::AggregateHeight, Feature::LinesCleared, Feature::Bumpiness}); }, setup);
    MyCem t;
    run_training(t, rollouts, TrainLoopOptions{.iterations = 50, .best_weights_path = "cem.txt"}, std::cout);
}
```

Then score the result with the benchmark: `tetris_bench --eval linear --features ... --weights cem.txt`.
