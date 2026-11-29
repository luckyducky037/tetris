// Evaluators score afterstates (higher is better). The interfaces are layered so learning code can
// ask for only what it needs:
//
//   Evaluator                 evaluate(afterstate)                     -- what a Policy uses
//   ParametricEvaluator       + a flat parameter vector                 -- GA, CEM, any black-box search
//   DifferentiableEvaluator   + value_and_gradient(afterstate, grad)    -- TD / value-based RL
//
// evaluate() is const and must not mutate shared state, so one evaluator can be shared by many
// threads. set_params() is not thread-safe; give each worker its own clone() when training.
#pragma once

#include <memory>
#include <span>
#include <string>
#include <vector>

#include "ai/features.h"

namespace tetris {

class Evaluator {
public:
    virtual ~Evaluator() = default;
    virtual double evaluate(const Afterstate& s) const = 0;
    virtual std::unique_ptr<Evaluator> clone() const = 0;
    virtual std::string name() const = 0;
};

class ParametricEvaluator : public Evaluator {
public:
    virtual std::size_t num_params() const = 0;
    virtual std::span<const double> params() const = 0;
    // Throws std::invalid_argument if p.size() != num_params().
    virtual void set_params(std::span<const double> p) = 0;
    std::unique_ptr<ParametricEvaluator> clone_parametric() const;
};

class DifferentiableEvaluator : public ParametricEvaluator {
public:
    // Returns evaluate(s) and writes d evaluate(s) / d params into grad (size num_params()).
    virtual double value_and_gradient(const Afterstate& s, std::span<double> grad) const = 0;
};

// ---------------------------------------------------------------------------------------------

// sum_i w_i * feature_i (+ bias if enabled). Parameters: the weights in `features` order, then bias.
class LinearEvaluator final : public DifferentiableEvaluator {
public:
    explicit LinearEvaluator(std::vector<Feature> features, bool with_bias = false);
    LinearEvaluator(std::vector<Feature> features, std::vector<double> weights, bool with_bias = false);

    double evaluate(const Afterstate& s) const override;
    double value_and_gradient(const Afterstate& s, std::span<double> grad) const override;
    std::unique_ptr<Evaluator> clone() const override { return std::make_unique<LinearEvaluator>(*this); }
    std::string name() const override;
    std::size_t num_params() const override { return params_.size(); }
    std::span<const double> params() const override { return params_; }
    void set_params(std::span<const double> p) override;
    const std::vector<Feature>& features() const { return features_; }

private:
    std::vector<Feature> features_;
    bool with_bias_;
    std::vector<double> params_;
};

enum class Activation { Identity, Tanh, ReLU };

// Input i is (feature_i - offset_i) * scale_i.
struct InputScaling {
    double offset = 0.0;
    double scale = 1.0;
};

// Fully connected network over selected features with a single linear output.
// Parameters, layer by layer (input to output): weights row-major [out][in], then biases [out].
class MlpEvaluator final : public DifferentiableEvaluator {
public:
    MlpEvaluator(std::vector<Feature> features, std::vector<int> hidden, Activation activation,
                 std::vector<InputScaling> scaling = {});

    double evaluate(const Afterstate& s) const override;
    double value_and_gradient(const Afterstate& s, std::span<double> grad) const override;
    std::unique_ptr<Evaluator> clone() const override { return std::make_unique<MlpEvaluator>(*this); }
    std::string name() const override;
    std::size_t num_params() const override { return params_.size(); }
    std::span<const double> params() const override { return params_; }
    void set_params(std::span<const double> p) override;

private:
    double forward(const Afterstate& s, std::vector<std::vector<double>>* acts) const;

    std::vector<Feature> features_;
    std::vector<int> sizes_;  // input, hidden..., 1
    Activation activation_;
    std::vector<InputScaling> scaling_;
    std::vector<double> params_;
};

// Exact port of v1's network (src/ai.h, MLP): inputs holes, aggregate height, lines, bumpiness^2,
// each mapped to roughly [-1, 1] with v1's constants; 5 hidden units with weights W1[5][5]
// (4 inputs + bias); output sum W2[i] * hidden[i], no output bias. tanh on the hidden units and
// the output when use_tanh (v1 default), identity otherwise. 30 parameters: W1 row-major, W2.
// Uses v1's exp-based tanh and operation order, so scores match v1 bit for bit.
class V1MlpEvaluator final : public ParametricEvaluator {
public:
    static constexpr std::size_t kNumParams = 30;
    explicit V1MlpEvaluator(std::span<const double> params, bool use_tanh = true);

    double evaluate(const Afterstate& s) const override;
    // Score from v1's raw inputs (before clearing: `lines`; after clearing: the rest).
    double evaluate_raw(int holes, int aggregate_height, int lines, int bumpiness_sq) const;
    std::unique_ptr<Evaluator> clone() const override { return std::make_unique<V1MlpEvaluator>(*this); }
    std::string name() const override { return use_tanh_ ? "v1mlp" : "v1mlp-linear"; }
    std::size_t num_params() const override { return kNumParams; }
    std::span<const double> params() const override { return params_; }
    void set_params(std::span<const double> p) override;

private:
    std::vector<double> params_;
    bool use_tanh_;
};

}  // namespace tetris
