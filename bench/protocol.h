// The benchmark protocol: N seeded games per configuration (game i uses seed_base + i), played in
// parallel, summarised with the median and 95% confidence intervals.
//
//  - Median CI: distribution-free, from binomial order statistics (exact coverage >= 95%).
//    It stays valid when some games hit the line cap, as long as the bounds are below the cap.
//  - Mean CI: percentile bootstrap (fixed RNG seed, so reports are reproducible). With capped
//    games the mean is a lower bound; the report says how many games were capped.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ai/evaluator.h"
#include "ai/movement.h"
#include "ai/policy.h"
#include "bench/seeds.h"
#include "core/rules.h"

namespace tetris {

struct BenchSpec {
    Rules rules = Rules::v1();
    MovementModel model = MovementModel::v1();
    PolicyConfig policy{};
    EpisodeLimits limits{};
    int games = 100;
    std::uint32_t seed_base = kBenchSeedBase;
    int threads = 0;  // 0 = hardware concurrency
};

struct Summary {
    int n = 0;
    double mean = 0, mean_lo = 0, mean_hi = 0;
    double median = 0, median_lo = 0, median_hi = 0;
    double min = 0, max = 0;
};

// Summary statistics of a sample (empty sample -> all zeros).
Summary summarize(std::vector<double> values);

struct BenchReport {
    std::string evaluator;
    BenchSpec spec;
    std::vector<EpisodeResult> games;  // games[i] used seed spec.seed_base + i
    Summary lines, score, pieces, level;
    double tetris_rate = 0;  // share of all lines cleared by tetrises (pooled over games)
    int capped = 0;
    double seconds = 0;
};

BenchReport run_bench(const Evaluator& evaluator, const BenchSpec& spec);

// Multi-line human-readable report.
std::string format_report(const BenchReport& r, const std::string& label);
// One tab-separated line: label, medians/means with CIs, capped count, configuration.
std::string format_tsv(const BenchReport& r, const std::string& label);

}  // namespace tetris
