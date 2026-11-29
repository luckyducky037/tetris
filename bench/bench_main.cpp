// tetris_bench: run the benchmark protocol on weight files.
//
//   tetris_bench --weights weights/best/champion-gen1-tanh.txt --games 10 --cap 30000
//   tetris_bench --weights weights/tanh-t1/w30.txt --line all --games 50 --tsv
//   tetris_bench --eval linear --features holes,aggregate_height,lines,bumpiness --weights w.txt
//
// Run with --help for every option.
#include <cstdlib>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "ai/evaluator.h"
#include "ai/weights_io.h"
#include "bench/protocol.h"

using namespace tetris;

namespace {

const char* kUsage = R"(usage: tetris_bench --weights FILE [options]
  --eval v1mlp|linear     evaluator (default v1mlp)
  --no-tanh               v1mlp without tanh (v1 "no-activation" weights)
  --features a,b,...      linear: feature names (lines, holes, aggregate_height, bumpiness,
                          bumpiness_sq, max_height, well_sums, row_transitions, col_transitions,
                          rows_with_holes, hole_depth, landing_height, eroded_cells)
  --line N|all            which line of FILE (1-based, default 1), or every line
  --rules v1|nes|modern   ruleset (default v1)
  --model M               v1 | unlimited | harddrop | latency:K | latency:1/K | nes | das:D:R[:T]
                          (default v1). latency:K = K inputs per row of fall, latency:1/K = one
                          input per K rows; nes = NES DAS 16/6 under the level's gravity
  --start-level N         starting level (NES gravity and scoring; default 0)
  --no-hold               never hold
  --lookahead 0|1         extra placements to search over known pieces (default 0)
  --games N               games (default 100); game i uses seed seed_base + i
  --seed-base S           default 1000 (the legacy harness's seeds)
  --cap L                 stop a game once L lines are cleared (default 0 = no cap)
  --threads T             default: all cores
  --per-game              also print lines for every game
  --tsv                   one tab-separated line per weight vector
  --label NAME            label for the report (default FILE[:line])
)";

[[noreturn]] void fail(const std::string& msg) {
    std::cerr << "tetris_bench: " << msg << "\n\n" << kUsage;
    std::exit(2);
}

std::vector<Feature> parse_features(const std::string& csv) {
    std::vector<Feature> out;
    std::stringstream ss(csv);
    for (std::string name; std::getline(ss, name, ',');) {
        const Feature f = feature_from_name(name);
        if (f == Feature::Count) fail("unknown feature: " + name);
        out.push_back(f);
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    std::string eval = "v1mlp", weights_path, line = "1", features, label;
    bool tanh = true, per_game = false, tsv = false;
    int start_level = -1;
    BenchSpec spec;
    try {
        for (int i = 1; i < argc; ++i) {
            const std::string a = argv[i];
            auto value = [&]() -> std::string {
                if (i + 1 >= argc) fail("missing value for " + a);
                return argv[++i];
            };
            if (a == "--help" || a == "-h") {
                std::cout << kUsage;
                return 0;
            } else if (a == "--eval") eval = value();
            else if (a == "--weights") weights_path = value();
            else if (a == "--no-tanh") tanh = false;
            else if (a == "--features") features = value();
            else if (a == "--line") line = value();
            else if (a == "--rules") {
                const std::string r = value();
                if (r == "v1") spec.rules = Rules::v1();
                else if (r == "nes") spec.rules = Rules::nes();
                else if (r == "modern") spec.rules = Rules::modern();
                else fail("unknown rules: " + r);
            } else if (a == "--model") spec.model = MovementModel::parse(value());
            else if (a == "--start-level") start_level = std::stoi(value());
            else if (a == "--no-hold") spec.policy.use_hold = false;
            else if (a == "--lookahead") spec.policy.lookahead = std::stoi(value());
            else if (a == "--games") spec.games = std::stoi(value());
            else if (a == "--seed-base") spec.seed_base = static_cast<std::uint32_t>(std::stoul(value()));
            else if (a == "--cap") spec.limits.max_lines = std::stoll(value());
            else if (a == "--threads") spec.threads = std::stoi(value());
            else if (a == "--per-game") per_game = true;
            else if (a == "--tsv") tsv = true;
            else if (a == "--label") label = value();
            else fail("unknown option: " + a);
        }
    } catch (const std::exception& e) {
        fail(e.what());
    }
    if (start_level >= 0) spec.rules.start_level = start_level;
    if (weights_path.empty()) fail("--weights is required");
    if (spec.games <= 0) fail("--games must be positive");

    std::vector<std::vector<double>> all;
    try {
        all = read_weight_file(weights_path);
    } catch (const std::exception& e) {
        fail(e.what());
    }
    if (all.empty()) fail("no weights in " + weights_path);
    std::vector<size_t> lines;
    if (line == "all") {
        for (size_t i = 0; i < all.size(); ++i) lines.push_back(i);
    } else {
        const size_t n = std::stoul(line);
        if (n < 1 || n > all.size()) fail("--line out of range");
        lines.push_back(n - 1);
    }

    for (size_t li : lines) {
        std::unique_ptr<Evaluator> e;
        try {
            if (eval == "v1mlp") e = std::make_unique<V1MlpEvaluator>(all[li], tanh);
            else if (eval == "linear") e = std::make_unique<LinearEvaluator>(parse_features(features), all[li]);
            else fail("unknown evaluator: " + eval);
        } catch (const std::invalid_argument& ex) {
            fail(ex.what());
        }
        const BenchReport r = run_bench(*e, spec);
        std::string name = label.empty() ? weights_path : label;
        if (lines.size() > 1 || line != "1") name += ":" + std::to_string(li + 1);
        std::cout << (tsv ? format_tsv(r, name) + "\n" : format_report(r, name));
        if (per_game) {
            std::cout << "  per-game lines:";
            for (const auto& g : r.games) std::cout << ' ' << g.stats.lines << (g.capped ? "+" : "");
            std::cout << "\n";
        }
        std::cout.flush();
    }
    return 0;
}
