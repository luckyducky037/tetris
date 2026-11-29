#include <cmath>
#include <random>

#include "ai/evaluator.h"
#include "ai/search.h"
#include "core/rules.h"
#include "tests/check.h"

using namespace tetris;

namespace {

std::vector<Afterstate> sample_afterstates(int n, unsigned seed) {
    std::mt19937 rng(seed);
    std::vector<Afterstate> out;
    PlacementSearch s(RotationSystem::NoKick, MovementModel::v1());
    while (static_cast<int>(out.size()) < n) {
        Board b(24);
        for (int x = 0; x < kBoardWidth; ++x) {
            const int h = static_cast<int>(rng() % 10);
            for (int y = 0; y < h; ++y)
                if (rng() % 4) b.set(x, y);
        }
        const PieceType t = kAllPieceTypes[rng() % 7];
        const auto& ps = s.run(b, Rules::v1().spawn_pose(t));
        if (ps.empty()) continue;
        out.push_back(make_afterstate(b, ps[rng() % ps.size()].pose));
    }
    return out;
}

std::vector<double> random_params(size_t n, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> u(-1, 1);
    std::vector<double> p(n);
    for (double& v : p) v = u(rng);
    return p;
}

void check_gradient(const DifferentiableEvaluator& proto) {
    std::unique_ptr<ParametricEvaluator> e = proto.clone_parametric();
    auto* d = dynamic_cast<DifferentiableEvaluator*>(e.get());
    REQUIRE(d != nullptr);
    for (const Afterstate& s : sample_afterstates(5, 9)) {
        std::vector<double> p(d->params().begin(), d->params().end()), g(p.size());
        const double v = d->value_and_gradient(s, g);
        CHECK(std::abs(v - d->evaluate(s)) < 1e-12);
        for (size_t i = 0; i < p.size(); ++i) {
            const double h = 1e-6, old = p[i];
            p[i] = old + h;
            d->set_params(p);
            const double up = d->evaluate(s);
            p[i] = old - h;
            d->set_params(p);
            const double down = d->evaluate(s);
            p[i] = old;
            d->set_params(p);
            const double numeric = (up - down) / (2 * h);
            CHECK(std::abs(numeric - g[i]) < 1e-5 * std::max(1.0, std::abs(numeric)));
        }
    }
}

}  // namespace

TEST_CASE(linear_evaluator) {
    LinearEvaluator e({Feature::Holes, Feature::LinesCleared}, {-2.0, 3.0});
    const Afterstate s{Board::from_rows(24, {"#.........", "..........", "#........."}), PiecePose{PieceType::O, 0, 0, 0}, 1, 0};
    CHECK_EQ(e.evaluate(s), -2.0 * 1 + 3.0 * 1);
    CHECK_EQ(e.num_params(), 2u);
    CHECK_THROWS(e.set_params(std::vector<double>{1.0}));
    LinearEvaluator biased({Feature::Holes}, {1.0, 5.0}, true);
    CHECK_EQ(biased.evaluate(s), 6.0);
}

TEST_CASE(linear_gradient) {
    LinearEvaluator e({Feature::Holes, Feature::AggregateHeight, Feature::WellSums}, true);
    e.set_params(random_params(e.num_params(), 1));
    check_gradient(e);
}

TEST_CASE(mlp_shape_and_gradient) {
    MlpEvaluator e({Feature::Holes, Feature::AggregateHeight, Feature::LinesCleared, Feature::BumpinessSquared}, {5},
                   Activation::Tanh, {{0, 1.0 / 30}, {0, 1.0 / 200}, {0, 0.25}, {0, 1.0 / 500}});
    CHECK_EQ(e.num_params(), 5u * (4 + 1) + 1u * (5 + 1));
    e.set_params(random_params(e.num_params(), 2));
    check_gradient(e);

    MlpEvaluator deep({Feature::Holes, Feature::MaxHeight}, {4, 3}, Activation::Tanh, {{0, 0.1}, {0, 0.1}});
    deep.set_params(random_params(deep.num_params(), 3));
    check_gradient(deep);
    CHECK_THROWS(MlpEvaluator({}, {3}, Activation::Tanh));
}

TEST_CASE(mlp_identity_equals_linear_composition) {
    // One hidden unit with identity activation: value = w2 * (w1 . x + b1) + b2.
    MlpEvaluator e({Feature::Holes}, {1}, Activation::Identity);
    e.set_params(std::vector<double>{2.0, 1.0, 3.0, 0.5});  // w1, b1, w2, b2
    const Afterstate s{Board::from_rows(24, {"#.........", ".........."}), PiecePose{PieceType::O, 0, 0, 0}, 0, 0};
    CHECK_EQ(e.evaluate(s), 3.0 * (2.0 * 1 + 1.0) + 0.5);
}

TEST_CASE(v1mlp_uses_v1_inputs) {
    const auto p = random_params(V1MlpEvaluator::kNumParams, 4);
    V1MlpEvaluator e(p);
    for (const Afterstate& s : sample_afterstates(50, 5)) {
        const FeatureVector f = compute_features(s);
        CHECK_EQ(e.evaluate(s), e.evaluate_raw(static_cast<int>(get(f, Feature::Holes)),
                                               static_cast<int>(get(f, Feature::AggregateHeight)), s.lines_cleared,
                                               static_cast<int>(get(f, Feature::BumpinessSquared))));
    }
    CHECK_THROWS(V1MlpEvaluator(std::vector<double>(29, 0.0)));
    V1MlpEvaluator lin(p, false);
    CHECK(lin.name() != e.name());
    // Without tanh the network is linear in its (scaled) inputs.
    const double a = lin.evaluate_raw(0, 0, 0, 0), b = lin.evaluate_raw(30, 0, 0, 0), c = lin.evaluate_raw(60, 0, 0, 0);
    CHECK(std::abs((c - b) - (b - a)) < 1e-12);
}
