#include "ai/evaluator.h"

#include <cmath>
#include <stdexcept>

namespace tetris {

std::unique_ptr<ParametricEvaluator> ParametricEvaluator::clone_parametric() const {
    std::unique_ptr<Evaluator> e = clone();
    return std::unique_ptr<ParametricEvaluator>(static_cast<ParametricEvaluator*>(e.release()));
}

namespace {
void require_size(std::span<const double> p, std::size_t n, const char* who) {
    if (p.size() != n)
        throw std::invalid_argument(std::string(who) + ": expected " + std::to_string(n) + " parameters, got " +
                                    std::to_string(p.size()));
}

std::string feature_list(const std::vector<Feature>& fs) {
    std::string s;
    for (size_t i = 0; i < fs.size(); ++i) s += (i ? "," : "") + std::string(feature_name(fs[i]));
    return s;
}
}  // namespace

// ---- Linear ----------------------------------------------------------------------------------

LinearEvaluator::LinearEvaluator(std::vector<Feature> features, bool with_bias)
    : features_(std::move(features)), with_bias_(with_bias), params_(features_.size() + (with_bias ? 1 : 0), 0.0) {}

LinearEvaluator::LinearEvaluator(std::vector<Feature> features, std::vector<double> weights, bool with_bias)
    : LinearEvaluator(std::move(features), with_bias) {
    set_params(weights);
}

void LinearEvaluator::set_params(std::span<const double> p) {
    require_size(p, params_.size(), "LinearEvaluator");
    params_.assign(p.begin(), p.end());
}

double LinearEvaluator::evaluate(const Afterstate& s) const {
    const FeatureVector f = compute_features(s);
    double v = with_bias_ ? params_.back() : 0.0;
    for (size_t i = 0; i < features_.size(); ++i) v += params_[i] * get(f, features_[i]);
    return v;
}

double LinearEvaluator::value_and_gradient(const Afterstate& s, std::span<double> grad) const {
    if (grad.size() != params_.size()) throw std::invalid_argument("LinearEvaluator: gradient size");
    const FeatureVector f = compute_features(s);
    double v = with_bias_ ? params_.back() : 0.0;
    for (size_t i = 0; i < features_.size(); ++i) {
        grad[i] = get(f, features_[i]);
        v += params_[i] * grad[i];
    }
    if (with_bias_) grad.back() = 1.0;
    return v;
}

std::string LinearEvaluator::name() const { return "linear(" + feature_list(features_) + (with_bias_ ? ",bias)" : ")"); }

// ---- MLP -------------------------------------------------------------------------------------

namespace {
double activate(Activation a, double x) {
    switch (a) {
        case Activation::Identity: return x;
        case Activation::Tanh: return std::tanh(x);
        case Activation::ReLU: return x > 0 ? x : 0.0;
    }
    return x;
}
// Derivative expressed through the activation's output y.
double activate_grad(Activation a, double y) {
    switch (a) {
        case Activation::Identity: return 1.0;
        case Activation::Tanh: return 1.0 - y * y;
        case Activation::ReLU: return y > 0 ? 1.0 : 0.0;
    }
    return 1.0;
}
}  // namespace

MlpEvaluator::MlpEvaluator(std::vector<Feature> features, std::vector<int> hidden, Activation activation,
                           std::vector<InputScaling> scaling)
    : features_(std::move(features)), activation_(activation), scaling_(std::move(scaling)) {
    if (features_.empty()) throw std::invalid_argument("MlpEvaluator: no input features");
    if (scaling_.empty()) scaling_.assign(features_.size(), InputScaling{});
    if (scaling_.size() != features_.size()) throw std::invalid_argument("MlpEvaluator: scaling size");
    sizes_.push_back(static_cast<int>(features_.size()));
    for (int h : hidden) {
        if (h <= 0) throw std::invalid_argument("MlpEvaluator: hidden sizes must be positive");
        sizes_.push_back(h);
    }
    sizes_.push_back(1);
    size_t n = 0;
    for (size_t l = 0; l + 1 < sizes_.size(); ++l) n += static_cast<size_t>(sizes_[l + 1]) * (sizes_[l] + 1);
    params_.assign(n, 0.0);
}

void MlpEvaluator::set_params(std::span<const double> p) {
    require_size(p, params_.size(), "MlpEvaluator");
    params_.assign(p.begin(), p.end());
}

double MlpEvaluator::forward(const Afterstate& s, std::vector<std::vector<double>>* acts) const {
    const FeatureVector f = compute_features(s);
    std::vector<double> a(features_.size());
    for (size_t i = 0; i < features_.size(); ++i)
        a[i] = (get(f, features_[i]) - scaling_[i].offset) * scaling_[i].scale;
    if (acts) acts->assign(1, a);
    size_t off = 0;
    for (size_t l = 0; l + 1 < sizes_.size(); ++l) {
        const int in = sizes_[l], out = sizes_[l + 1];
        const bool last = l + 2 == sizes_.size();
        std::vector<double> z(out);
        const double* w = params_.data() + off;
        const double* b = w + static_cast<size_t>(out) * in;
        for (int o = 0; o < out; ++o) {
            double v = b[o];
            for (int i = 0; i < in; ++i) v += w[o * in + i] * a[i];
            z[o] = last ? v : activate(activation_, v);
        }
        off += static_cast<size_t>(out) * (in + 1);
        a = std::move(z);
        if (acts) acts->push_back(a);
    }
    return a[0];
}

double MlpEvaluator::evaluate(const Afterstate& s) const { return forward(s, nullptr); }

double MlpEvaluator::value_and_gradient(const Afterstate& s, std::span<double> grad) const {
    if (grad.size() != params_.size()) throw std::invalid_argument("MlpEvaluator: gradient size");
    std::vector<std::vector<double>> acts;
    const double value = forward(s, &acts);
    std::vector<double> delta{1.0};  // d value / d (pre-activation) of the current layer
    size_t off = params_.size();
    for (size_t l = sizes_.size() - 1; l-- > 0;) {
        const int in = sizes_[l], out = sizes_[l + 1];
        off -= static_cast<size_t>(out) * (in + 1);
        const double* w = params_.data() + off;
        double* gw = grad.data() + off;
        double* gb = gw + static_cast<size_t>(out) * in;
        const std::vector<double>& a_in = acts[l];
        std::vector<double> prev(in, 0.0);
        for (int o = 0; o < out; ++o) {
            gb[o] = delta[o];
            for (int i = 0; i < in; ++i) {
                gw[o * in + i] = delta[o] * a_in[i];
                prev[i] += delta[o] * w[o * in + i];
            }
        }
        if (l > 0)
            for (int i = 0; i < in; ++i) prev[i] *= activate_grad(activation_, a_in[i]);
        delta = std::move(prev);
    }
    return value;
}

std::string MlpEvaluator::name() const {
    std::string s = "mlp(" + feature_list(features_) + ";";
    for (size_t l = 1; l + 1 < sizes_.size(); ++l) s += (l > 1 ? "x" : "") + std::to_string(sizes_[l]);
    const char* act = activation_ == Activation::Tanh ? "tanh" : activation_ == Activation::ReLU ? "relu" : "identity";
    return s + ";" + act + ")";
}

// ---- v1 network --------------------------------------------------------------------------------

namespace {
// v1's tanh_func, kept verbatim: it differs from std::tanh in the last bits, which can flip ties.
double v1_tanh(double val) { return (std::exp(val) - std::exp(-val)) / (std::exp(val) + std::exp(-val)); }
}  // namespace

V1MlpEvaluator::V1MlpEvaluator(std::span<const double> params, bool use_tanh) : use_tanh_(use_tanh) {
    set_params(params);
}

void V1MlpEvaluator::set_params(std::span<const double> p) {
    require_size(p, kNumParams, "V1MlpEvaluator");
    params_.assign(p.begin(), p.end());
}

double V1MlpEvaluator::evaluate_raw(int holes_i, int aggregate_i, int lines_i, int bump_i) const {
    // Same expressions, in the same order, as src/ai.h MLP().
    double lines = lines_i;
    lines = 2 * lines / 4 - 1;
    double holes = holes_i;
    const double max_holes = 30, min_holes = 0;
    holes = 2 * (holes - min_holes) / (max_holes - min_holes) - 1;
    double aggregate = aggregate_i;
    aggregate = 2 * aggregate / 200 - 1;
    double bump = bump_i;
    const double max_bump = 500;
    bump = 2 * bump / max_bump - 1;
    const double* w1 = params_.data();
    const double* w2 = params_.data() + 25;
    double score = 0;
    for (int i = 0; i < 5; ++i) {
        const double* r = w1 + 5 * i;
        const double pre = r[0] * holes + r[1] * aggregate + r[2] * lines + r[3] * bump + r[4];
        score += w2[i] * (use_tanh_ ? v1_tanh(pre) : pre);
    }
    return use_tanh_ ? v1_tanh(score) : score;
}

double V1MlpEvaluator::evaluate(const Afterstate& s) const {
    const Board& b = s.board;
    const auto h = column_heights(b);
    int holes = 0, aggregate = 0, bump = 0;
    for (int x = 0; x < kBoardWidth; ++x) {
        aggregate += h[x];
        for (int y = 0; y < h[x]; ++y) holes += !b.filled(x, y);
    }
    for (int x = 0; x + 1 < kBoardWidth; ++x) bump += (h[x] - h[x + 1]) * (h[x] - h[x + 1]);
    return evaluate_raw(holes, aggregate, s.lines_cleared, bump);
}

}  // namespace tetris
