#include "ai/policy.h"

#include <limits>
#include <stdexcept>

namespace tetris {

namespace {
constexpr double kLoss = -std::numeric_limits<double>::infinity();
}

Observation observe(const Game& game) {
    if (!game.active()) throw std::invalid_argument("observe: no active piece");
    Observation o{game.board(), *game.active(), game.hold_piece(), game.hold_available(), {},
                  game.rules().frames_per_row(game.level())};
    const auto& q = game.queue();
    const int n = std::min<int>(game.rules().preview, static_cast<int>(q.size()));
    o.preview.assign(q.begin(), q.begin() + n);
    return o;
}

Policy::Policy(const Evaluator& evaluator, const Rules& rules, MovementModel model, PolicyConfig config)
    : evaluator_(&evaluator), rules_(rules), config_(config), search_(rules.rotation, model),
      inner_search_(rules.rotation, model) {
    if (config.lookahead < 0 || config.lookahead > 1) throw std::invalid_argument("Policy: lookahead must be 0 or 1");
    if (model.kind == MovementKind::Das && config.want_path) search_.set_record_frames(true);
}

Policy::State Policy::to_state(const Observation& obs) {
    return State{obs.board, obs.current, obs.hold, obs.hold_available, obs.preview, obs.frames_per_row};
}

std::vector<Policy::Candidate> Policy::candidates(const State& s) const {
    std::vector<Candidate> out;
    if (s.current) out.push_back({false, *s.current});
    if (config_.use_hold && rules_.hold_enabled && s.hold_available) {
        if (s.hold) out.push_back({true, rules_.spawn_pose(*s.hold)});
        else if (s.current && !s.preview.empty()) out.push_back({true, rules_.spawn_pose(s.preview[0])});
    }
    return out;
}

Policy::State Policy::after(const State& s, const Candidate& c, const Afterstate& a) const {
    State n{a.board, std::nullopt, s.hold, true, {}, s.frames_per_row};
    size_t used = 0;  // previews consumed
    if (c.hold) {
        n.hold = s.current->type;
        if (!s.hold) used = 1;  // the placed piece came from the queue
    }
    if (used < s.preview.size()) {
        n.current = rules_.spawn_pose(s.preview[used]);
        n.preview.assign(s.preview.begin() + used + 1, s.preview.end());
    }
    return n;
}

double Policy::value(const State& s, int depth, const Afterstate& leaf) {
    if (depth == 0) return evaluator_->evaluate(leaf);
    if (s.current && !s.board.fits(*s.current)) return kLoss;  // the next piece cannot spawn
    const std::vector<Candidate> cands = candidates(s);
    if (cands.empty()) return evaluator_->evaluate(leaf);
    double best = kLoss;
    for (const Candidate& c : cands) {
        for (const Placement& p : inner_search_.run(s.board, c.start, s.frames_per_row)) {
            const double v = evaluator_->evaluate(make_afterstate(s.board, p.pose));
            if (v >= best) best = v;
        }
    }
    return best;  // kLoss if the next piece cannot even spawn
}

std::optional<Decision> Policy::decide(const Observation& obs) {
    const State s = to_state(obs);
    std::optional<Decision> best;
    for (const Candidate& c : candidates(s)) {
        std::optional<Decision> best_here;
        for (const Placement& p : search_.run(s.board, c.start, s.frames_per_row)) {
            const Afterstate a = make_afterstate(s.board, p.pose);
            const double v = config_.lookahead == 0 ? evaluator_->evaluate(a) : value(after(s, c, a), 1, a);
            if (!best_here || v >= best_here->value) best_here = Decision{c.hold, p.pose, v, {}, {}};
        }
        // Later candidates (hold) win ties, as in v1.
        if (best_here && (!best || best_here->value >= best->value)) best = std::move(best_here);
    }
    if (best && config_.want_path) {
        const PiecePose start = best->hold ? candidates(s).back().start : *s.current;
        for (const Placement& p : search_.run(s.board, start, s.frames_per_row)) {
            if (p.pose != best->pose) continue;
            if (search_.model().kind == MovementKind::Das) best->frames = search_.frame_inputs(p);
            else best->path = search_.path(p);
        }
    }
    return best;
}

std::vector<Option> Policy::options(const Observation& obs) {
    return enumerate_options(obs, rules_, config_.use_hold, search_);
}

std::vector<Option> enumerate_options(const Observation& obs, const Rules& rules, bool use_hold,
                                      PlacementSearch& search) {
    std::vector<std::pair<bool, PiecePose>> starts{{false, obs.current}};
    if (use_hold && rules.hold_enabled && obs.hold_available) {
        if (obs.hold) starts.push_back({true, rules.spawn_pose(*obs.hold)});
        else if (!obs.preview.empty()) starts.push_back({true, rules.spawn_pose(obs.preview[0])});
    }
    std::vector<Option> out;
    for (const auto& [hold, start] : starts)
        for (const Placement& p : search.run(obs.board, start, obs.frames_per_row))
            out.push_back(Option{hold, p.pose, make_afterstate(obs.board, p.pose)});
    return out;
}

EpisodeResult play_episode(Policy& policy, const Rules& rules, std::uint32_t seed, const EpisodeLimits& limits) {
    Game game(rules, seed);
    EpisodeResult r;
    while (!game.over()) {
        const GameStats& st = game.stats();
        if ((limits.max_lines > 0 && st.lines >= limits.max_lines) ||
            (limits.max_pieces > 0 && st.pieces >= limits.max_pieces)) {
            r.capped = true;
            break;
        }
        const std::optional<Decision> d = policy.decide(game);
        if (!d) break;
        if (d->hold) {
            game.hold();
            if (game.over()) break;
        }
        game.place(d->pose);
    }
    r.stats = game.stats();
    r.level = game.level();
    return r;
}

}  // namespace tetris
