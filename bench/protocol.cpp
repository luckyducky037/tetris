#include "bench/protocol.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <random>
#include <sstream>
#include <thread>

namespace tetris {

namespace {

// Largest k such that P(Binomial(n, 1/2) <= k - 1) <= alpha / 2; the CI is [x_(k), x_(n+1-k)]
// (1-indexed order statistics). Returns 0 if even [min, max] has coverage below 1 - alpha.
int median_ci_rank(int n, double alpha = 0.05) {
    double cdf = 0;
    int k = 0;
    const double logp = -n * std::log(2.0);
    for (int j = 0; j < n; ++j) {
        cdf += std::exp(std::lgamma(n + 1.0) - std::lgamma(j + 1.0) - std::lgamma(n - j + 1.0) + logp);
        if (cdf > alpha / 2) break;
        k = j + 1;
    }
    return k;
}

double quantile_sorted(const std::vector<double>& v, double q) {
    const double pos = q * (static_cast<double>(v.size()) - 1);
    const size_t lo = static_cast<size_t>(std::floor(pos));
    const size_t hi = std::min(v.size() - 1, lo + 1);
    return v[lo] + (v[hi] - v[lo]) * (pos - static_cast<double>(lo));
}

}  // namespace

Summary summarize(std::vector<double> v) {
    Summary s;
    s.n = static_cast<int>(v.size());
    if (v.empty()) return s;
    std::sort(v.begin(), v.end());
    s.min = v.front();
    s.max = v.back();
    double sum = 0;
    for (double x : v) sum += x;
    s.mean = sum / s.n;
    s.median = quantile_sorted(v, 0.5);
    const int k = median_ci_rank(s.n);
    s.median_lo = k > 0 ? v[k - 1] : v.front();
    s.median_hi = k > 0 ? v[s.n - k] : v.back();

    std::mt19937_64 rng(12345);
    const int resamples = 2000;
    std::vector<double> means(resamples);
    for (double& m : means) {
        double t = 0;
        for (int i = 0; i < s.n; ++i) t += v[rng() % static_cast<std::uint64_t>(s.n)];
        m = t / s.n;
    }
    std::sort(means.begin(), means.end());
    s.mean_lo = quantile_sorted(means, 0.025);
    s.mean_hi = quantile_sorted(means, 0.975);
    return s;
}

BenchReport run_bench(const Evaluator& evaluator, const BenchSpec& spec) {
    BenchReport r;
    r.evaluator = evaluator.name();
    r.spec = spec;
    r.games.resize(static_cast<size_t>(std::max(0, spec.games)));
    const auto t0 = std::chrono::steady_clock::now();

    std::atomic<int> next{0};
    auto worker = [&] {
        Policy policy(evaluator, spec.rules, spec.model, spec.policy);
        for (int g; (g = next++) < spec.games;)
            r.games[g] = play_episode(policy, spec.rules, spec.seed_base + static_cast<std::uint32_t>(g), spec.limits);
    };
    int nt = spec.threads > 0 ? spec.threads : static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    nt = std::max(1, std::min(nt, spec.games));
    std::vector<std::thread> pool;
    for (int t = 1; t < nt; ++t) pool.emplace_back(worker);
    worker();
    for (auto& t : pool) t.join();

    r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::vector<double> lines, score, pieces, level;
    long long total_lines = 0, tetris_lines = 0;
    for (const auto& g : r.games) {
        total_lines += g.stats.lines;
        tetris_lines += 4 * g.stats.clears[4];
        level.push_back(g.level);
        lines.push_back(static_cast<double>(g.stats.lines));
        score.push_back(static_cast<double>(g.stats.score));
        pieces.push_back(static_cast<double>(g.stats.pieces));
        r.capped += g.capped;
    }
    r.lines = summarize(lines);
    r.score = summarize(score);
    r.pieces = summarize(pieces);
    r.level = summarize(level);
    r.tetris_rate = total_lines > 0 ? static_cast<double>(tetris_lines) / static_cast<double>(total_lines) : 0.0;
    return r;
}

namespace {
std::string ci(const Summary& s, bool median) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(0);
    if (median) o << s.median << " [" << s.median_lo << ", " << s.median_hi << "]";
    else o << s.mean << " [" << s.mean_lo << ", " << s.mean_hi << "]";
    return o.str();
}

std::string config(const BenchReport& r) {
    const BenchSpec& s = r.spec;
    std::ostringstream o;
    o << "model=" << s.model.describe() << " hold=" << s.policy.use_hold << " lookahead=" << s.policy.lookahead
      << " games=" << s.games << " seeds=" << s.seed_base << ".." << s.seed_base + s.games - 1
      << " cap_lines=" << s.limits.max_lines << " | " << s.rules.describe();
    return o.str();
}
}  // namespace

std::string format_report(const BenchReport& r, const std::string& label) {
    std::ostringstream o;
    o << label << "  (" << r.evaluator << ")\n"
      << "  " << config(r) << "\n"
      << "  lines   median " << ci(r.lines, true) << "   mean " << ci(r.lines, false) << "   min "
      << static_cast<long long>(r.lines.min) << "  max " << static_cast<long long>(r.lines.max) << "\n"
      << "  score   median " << ci(r.score, true) << "   mean " << ci(r.score, false) << "\n"
      << "  level   median " << r.level.median << "  max " << r.level.max << "   tetris rate " << std::fixed
      << std::setprecision(1) << 100 * r.tetris_rate << "% of lines\n"
      << "  capped  " << r.capped << "/" << r.games.size() << "   time " << std::fixed << std::setprecision(1)
      << r.seconds << "s\n";
    return o.str();
}

std::string format_tsv(const BenchReport& r, const std::string& label) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(1);
    o << label << "\tmedian_lines=" << r.lines.median << "\tmedian_ci=[" << r.lines.median_lo << "," << r.lines.median_hi
      << "]\tmean_lines=" << r.lines.mean << "\tmean_ci=[" << r.lines.mean_lo << "," << r.lines.mean_hi
      << "]\tmin=" << r.lines.min << "\tmax=" << r.lines.max << "\tcapped=" << r.capped << "/" << r.games.size()
      << "\tmedian_score=" << r.score.median << "\tmedian_level=" << r.level.median
      << "\ttetris_rate=" << 100 * r.tetris_rate << "%\t" << config(r);
    return o.str();
}

}  // namespace tetris
