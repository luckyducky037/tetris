// The game as a deterministic state machine. Two ways to drive it:
//  - step(inputs): one frame at a time, with gravity, locking and spawn delay (humans, replays);
//  - shift / rotate / hold / place: direct actions without time (AI rollouts, search).
// No globals, no I/O, no clocks: the same seed and inputs always give the same game.
#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <optional>

#include "core/board.h"
#include "core/generator.h"
#include "core/rules.h"

namespace tetris {

// Inputs pressed during one frame (bitwise-or of Key values).
using InputMask = std::uint16_t;
namespace Key {
inline constexpr InputMask None = 0;
inline constexpr InputMask Left = 1 << 0;
inline constexpr InputMask Right = 1 << 1;
inline constexpr InputMask RotateCW = 1 << 2;
inline constexpr InputMask RotateCCW = 1 << 3;
inline constexpr InputMask Rotate180 = 1 << 4;
inline constexpr InputMask SoftDrop = 1 << 5;
inline constexpr InputMask HardDrop = 1 << 6;
inline constexpr InputMask Hold = 1 << 7;
}  // namespace Key

struct GameStats {
    long long score = 0;
    long long lines = 0;
    long long pieces = 0;  // pieces locked
    long long frames = 0;  // step() calls
    std::array<long long, 5> clears{};  // clears[n] = number of n-line clears
};

// What happened during one step() or direct action.
struct StepResult {
    bool locked = false;
    int lines_cleared = 0;
    bool spawned = false;
    bool held = false;
    bool game_over = false;
};

class Game {
public:
    Game(const Rules& rules, std::uint32_t seed);
    // A game with a given piece source and, optionally, a starting board (puzzles, tests, or a
    // human taking over a position). If the first piece cannot spawn the game starts over().
    Game(const Rules& rules, PieceGenerator generator, std::optional<Board> initial = std::nullopt);

    const Rules& rules() const { return rules_; }
    const Board& board() const { return board_; }
    const std::optional<PiecePose>& active() const { return active_; }
    std::optional<PieceType> hold_piece() const { return hold_; }
    bool hold_available() const { return rules_.hold_enabled && active_ && !hold_used_; }
    // Upcoming pieces, nearest first. Always holds max(1, rules().preview) pieces; only the
    // first rules().preview are meant to be visible.
    const std::deque<PieceType>& queue() const { return queue_; }
    bool over() const { return over_; }
    int level() const { return level_; }
    bool back_to_back() const { return back_to_back_; }
    const GameStats& stats() const { return stats_; }

    // ---- frame-driven play ----
    // One frame: hold, rotation, shift, then gravity (a gravity tick on a grounded piece locks it).
    // `inputs` are the keys held this frame; with Rules::das_delay > 0 they go through NES DAS.
    StepResult step(InputMask inputs);
    // As if `held` (Key::Left or Key::Right) had been held against a wall until now: the next
    // step() continues that hold with DAS fully charged. For replays that start charged.
    void charge_das(InputMask held) {
        prev_inputs_ = held;
        das_counter_ = rules_.das_delay;
    }

    // ---- direct actions on the active piece (return false and do nothing if impossible) ----
    bool shift(int dx);
    bool rotate(Rotation to);  // uses the ruleset's kicks
    bool move_down();
    // Swap with the hold slot (or stash and spawn the next piece if it is empty).
    StepResult hold();
    // Drop straight down and lock.
    StepResult hard_drop();
    // Lock the active piece at `pose`, which must fit and be resting on something. The next piece
    // spawns immediately. Throws std::invalid_argument if the pose is not lockable.
    StepResult place(const PiecePose& pose);

private:
    PieceType draw();
    StepResult lock();
    void spawn(PieceType type, StepResult& r);

    Rules rules_;
    PieceGenerator generator_;
    Board board_;
    std::optional<PiecePose> active_;
    std::optional<PieceType> hold_;
    bool hold_used_ = false;
    std::deque<PieceType> queue_;
    bool over_ = false;
    int level_ = 0;
    bool back_to_back_ = false;
    int gravity_counter_ = 0;
    int spawn_counter_ = 0;
    InputMask prev_inputs_ = Key::None;  // step(): keys held on the previous frame
    int das_counter_ = 0;                // step() with Rules::das_delay > 0; kept across pieces, as on the NES
    GameStats stats_;
};

}  // namespace tetris
