// Policy: picks the next action (optionally hold, then a placement) from a game state.
//
// Options considered at the first placement:
//   current       place the current piece
//   hold          hold, then place the held piece (or, if the hold slot is empty, the next piece)
// With lookahead = 1 every option is also followed by the best second placement using only pieces
// that are known (current/hold/visible previews), e.g. "hold, place the held piece, then take the
// current piece back out of hold and place it" (hold-then-current). The option is scored by its
// best continuation.
//
// Ties: within a piece, the placement latest in Placement::order_key wins; between "current" and
// "hold", hold wins. Both match v1, so with MovementModel::v1(), lookahead 0 and V1MlpEvaluator
// this reproduces v1's decisions exactly (tests/test_legacy_equivalence.cpp).
#pragma once

#include <deque>
#include <optional>
#include <vector>

#include "ai/evaluator.h"
#include "ai/movement.h"
#include "ai/search.h"
#include "core/game.h"

namespace tetris {

struct PolicyConfig {
    bool use_hold = true;
    int lookahead = 0;  // 0 or 1 extra placements
    bool want_path = false;  // fill Decision::path (costs one extra search)
};

// What the policy may see. Build it from a Game with observe().
struct Observation {
    Board board;
    PiecePose current;  // the active piece where it is now (normally its spawn pose)
    std::optional<PieceType> hold;
    bool hold_available = false;
    std::vector<PieceType> preview;  // visible upcoming pieces, nearest first
    int frames_per_row = 1;  // gravity at the current level (reachability under MovementKind::Das)
};
Observation observe(const Game& game);

struct Decision {
    bool hold = false;
    PiecePose pose;       // where the piece that gets placed locks
    double value = 0.0;   // the evaluator's score of the chosen line
    std::vector<Move> path;  // from that piece's spawn pose, if PolicyConfig::want_path (not Das)
    std::vector<InputMask> frames;  // Das with want_path: keys per frame from the spawn to the lock
};

// One first-placement option with its afterstate (exposed for RL environments and tools).
struct Option {
    bool hold;
    PiecePose pose;
    Afterstate after;
};

// Every first-placement option from obs (current piece, then hold if allowed), in tie-break order.
std::vector<Option> enumerate_options(const Observation& obs, const Rules& rules, bool use_hold,
                                      PlacementSearch& search);

class Policy {
public:
    // The evaluator must outlive the policy. One Policy per thread (it owns search buffers).
    Policy(const Evaluator& evaluator, const Rules& rules, MovementModel model, PolicyConfig config = {});

    // Best action, or nullopt if no placement exists (the piece cannot even be dropped).
    std::optional<Decision> decide(const Observation& obs);
    std::optional<Decision> decide(const Game& game) { return decide(observe(game)); }

    // Every first-placement option (current piece, then hold if allowed), in tie-break order.
    std::vector<Option> options(const Observation& obs);

    const PolicyConfig& config() const { return config_; }
    const MovementModel& model() const { return search_.model(); }

private:
    // A state during lookahead: like Observation, but the current piece may be unknown.
    struct State {
        Board board;
        std::optional<PiecePose> current;
        std::optional<PieceType> hold;
        bool hold_available;
        std::vector<PieceType> preview;
        int frames_per_row;
    };
    struct Candidate {
        bool hold;
        PiecePose start;
    };
    std::vector<Candidate> candidates(const State& s) const;
    State after(const State& s, const Candidate& c, const Afterstate& a) const;
    // Value of having reached afterstate `leaf` (whose follow-up state is `s`), looking `depth`
    // further placements ahead.
    double value(const State& s, int depth, const Afterstate& leaf);
    static State to_state(const Observation& obs);

    const Evaluator* evaluator_;
    Rules rules_;
    PolicyConfig config_;
    PlacementSearch search_;
    PlacementSearch inner_search_;
};

// ---------------------------------------------------------------------------------------------

struct EpisodeLimits {
    long long max_lines = 0;   // stop (capped) once this many lines are cleared; 0 = no cap
    long long max_pieces = 0;  // stop (capped) after this many pieces; 0 = no cap
};

struct EpisodeResult {
    GameStats stats;
    int level = 0;
    bool capped = false;  // stopped by a limit rather than by topping out
};

// Plays one game with `policy`: each decision is applied directly (hold, then place) without
// frame timing. Line cap semantics match v1: checked before each new piece.
EpisodeResult play_episode(Policy& policy, const Rules& rules, std::uint32_t seed, const EpisodeLimits& limits);

}  // namespace tetris
