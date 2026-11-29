#include "train/trainer.h"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <ostream>
#include <stdexcept>
#include <thread>

#include "ai/weights_io.h"

namespace tetris {

std::vector<std::uint32_t> SeedStream::next(int n) {
    std::vector<std::uint32_t> s(static_cast<size_t>(std::max(0, n)));
    for (auto& v : s) v = next_++;
    return s;
}

RolloutEvaluator::RolloutEvaluator(EvaluatorFactory factory, GameSetup setup, int threads)
    : factory_(std::move(factory)), setup_(std::move(setup)),
      threads_(threads > 0 ? threads : static_cast<int>(std::max(1u, std::thread::hardware_concurrency()))) {
    num_params_ = factory_()->num_params();
}

std::vector<std::vector<EpisodeResult>> RolloutEvaluator::evaluate(const std::vector<std::vector<double>>& candidates,
                                                                   std::span<const std::uint32_t> seeds) const {
    const size_t nc = candidates.size(), ns = seeds.size();
    std::vector<std::vector<EpisodeResult>> out(nc, std::vector<EpisodeResult>(ns));
    // Each candidate's evaluator is built once and shared (read-only) by the workers.
    std::vector<std::unique_ptr<ParametricEvaluator>> evals;
    for (const auto& c : candidates) {
        evals.push_back(factory_());
        evals.back()->set_params(c);
    }
    std::atomic<size_t> next{0};
    auto worker = [&] {
        std::vector<std::unique_ptr<Policy>> policies(nc);
        for (size_t job; (job = next++) < nc * ns;) {
            const size_t c = job / ns, s = job % ns;
            if (!policies[c]) policies[c] = std::make_unique<Policy>(*evals[c], setup_.rules, setup_.model, setup_.policy);
            out[c][s] = play_episode(*policies[c], setup_.rules, seeds[s], setup_.limits);
        }
    };
    const int nt = static_cast<int>(std::min<size_t>(threads_, std::max<size_t>(1, nc * ns)));
    std::vector<std::thread> pool;
    for (int t = 1; t < nt; ++t) pool.emplace_back(worker);
    worker();
    for (auto& t : pool) t.join();
    return out;
}

std::vector<EpisodeResult> RolloutEvaluator::evaluate_one(std::span<const double> params,
                                                          std::span<const std::uint32_t> seeds) const {
    return evaluate({std::vector<double>(params.begin(), params.end())}, seeds)[0];
}

double mean_lines(std::span<const EpisodeResult> games) {
    double s = 0;
    for (const auto& g : games) s += static_cast<double>(g.stats.lines);
    return games.empty() ? 0.0 : s / static_cast<double>(games.size());
}

double mean_score(std::span<const EpisodeResult> games) {
    double s = 0;
    for (const auto& g : games) s += static_cast<double>(g.stats.score);
    return games.empty() ? 0.0 : s / static_cast<double>(games.size());
}

// ---- AfterstateEnv ---------------------------------------------------------------------------

AfterstateEnv::AfterstateEnv(GameSetup setup) : setup_(std::move(setup)), search_(setup_.rules.rotation, setup_.model) {}

void AfterstateEnv::reset(std::uint32_t seed) {
    game_ = std::make_unique<Game>(setup_.rules, seed);
    done_ = false;
    refresh();
}

void AfterstateEnv::refresh() {
    options_.clear();
    const GameStats& st = game_->stats();
    const EpisodeLimits& lim = setup_.limits;
    if (game_->over() || (lim.max_lines > 0 && st.lines >= lim.max_lines) ||
        (lim.max_pieces > 0 && st.pieces >= lim.max_pieces)) {
        done_ = true;
        return;
    }
    options_ = enumerate_options(observe(*game_), setup_.rules, setup_.policy.use_hold, search_);
    if (options_.empty()) done_ = true;
}

AfterstateEnv::Outcome AfterstateEnv::step(std::size_t i) {
    if (done_ || i >= options_.size()) throw std::out_of_range("AfterstateEnv::step: invalid option");
    const Option& o = options_[i];
    const long long before = game_->stats().score;
    if (o.hold) game_->hold();
    Outcome out;
    if (!game_->over()) out.lines = game_->place(o.pose).lines_cleared;
    out.points = game_->stats().score - before;
    refresh();
    out.done = done_;
    out.capped = done_ && !game_->over();
    return out;
}

// ---- training loop -----------------------------------------------------------------------------

void run_training(Trainer& trainer, const RolloutEvaluator& rollouts, const TrainLoopOptions& opt, std::ostream& log) {
    SeedStream seeds(opt.train_seed_base);
    std::mt19937_64 rng(opt.rng_seed);
    TrainContext ctx{rollouts, seeds, rng, rollouts.factory(), rollouts.setup()};
    std::vector<std::uint32_t> validation(static_cast<size_t>(std::max(0, opt.validation_games)));
    for (size_t i = 0; i < validation.size(); ++i) validation[i] = kValidationSeedBase + static_cast<std::uint32_t>(i);

    double best_validation = -1;
    log << "# trainer=" << trainer.name() << " rules=" << rollouts.setup().rules.describe()
        << " model=" << rollouts.setup().model.describe() << '\n';
    for (int it = 1; it <= opt.iterations; ++it) {
        const IterationReport r = trainer.iterate(ctx);
        log << "iter=" << it << "\tbest=" << r.best_fitness << "\tmean=" << r.mean_fitness << "\tgames=" << r.games;
        if (!r.notes.empty()) log << '\t' << r.notes;
        if (opt.validate_every > 0 && !validation.empty() && it % opt.validate_every == 0) {
            const std::vector<double> p = trainer.best_params();
            const double v = mean_lines(rollouts.evaluate_one(p, validation));
            log << "\tvalidation_mean_lines=" << v;
            if (v > best_validation) {
                best_validation = v;
                if (!opt.best_weights_path.empty()) {
                    std::ofstream f(opt.best_weights_path);
                    if (!f) throw std::runtime_error("cannot write " + opt.best_weights_path);
                    write_weights(f, p);
                }
                log << " (best)";
            }
        }
        log << std::endl;
    }
}

}  // namespace tetris
