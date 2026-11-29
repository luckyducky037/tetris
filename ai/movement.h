// Movement models: which placements a player (human or AI) can actually reach.
#pragma once

#include <cstdint>
#include <string>

namespace tetris {

enum class MovementKind : std::uint8_t {
    // v1's planner: one row down, 0-3 clockwise rotations, then shifts, then hard drop.
    V1,
    // Any number of inputs before the piece falls. With soft_drop, the piece can also be moved
    // down and keep manoeuvring (tucks, slides, spins); without it, it manoeuvres one row below
    // the spawn (one gravity tick) and must then be hard dropped.
    Unlimited,
    // Latency-limited, counted in rows of fall (independent of gravity speed). Gravity drives the
    // piece down; once it rests on the stack the next gravity tick locks it. Shifts and rotations
    // count as inputs. rows_per_input == 1: at most `inputs_per_row` inputs per row. rows_per_input
    // == k > 1: one input, then the piece must fall k rows before the next.
    InputsPerRow,
    // NES controller, frame by frame under the level's gravity (no soft or hard drop: the piece
    // falls one row every frames_per_row frames and locks on the gravity tick after it lands).
    // A direction shifts when pressed, again after das_delay frames held, then every das_repeat
    // frames; a blocked shift charges DAS fully (as Game::step with Rules::das_delay). One rotation
    // per press, so never on two consecutive frames. Key-repeat speed is the limit: a direction
    // can be pressed again only once the DAS counter (which keeps counting while released)
    // reaches tap_interval, so tapping is never faster than holding when tap_interval >= das_delay.
    // Each piece starts with no key held and DAS ready. With das_precharged it may instead start
    // with either direction already held and fully charged (das_delay), as when a player keeps the
    // key held against the wall from the previous piece through the entry delay. That is optimistic:
    // the search does not check that the previous piece really ended charged.
    Das,
};

struct MovementModel {
    MovementKind kind = MovementKind::Unlimited;
    int inputs_per_row = 0;   // InputsPerRow only
    bool soft_drop = true;    // Unlimited only
    bool rotate_ccw = true;   // ignored by V1 (clockwise only)
    bool rotate_180 = false;  // ignored by V1 and Das
    int rows_per_input = 1;   // InputsPerRow only (> 1 requires inputs_per_row == 1)
    int das_delay = 16, das_repeat = 6, tap_interval = 16;  // Das only
    bool das_precharged = false;                           // Das only

    static MovementModel v1() { return {MovementKind::V1, 0, false, false, false}; }
    static MovementModel unlimited(bool soft_drop = true) { return {MovementKind::Unlimited, 0, soft_drop, true, false}; }
    static MovementModel inputs_per_row_limit(int k) { return {MovementKind::InputsPerRow, k, true, true, false}; }
    static MovementModel rows_per_input_limit(int k) {
        MovementModel m = inputs_per_row_limit(1);
        m.rows_per_input = k;
        return m;
    }
    static MovementModel das(int delay = 16, int repeat = 6, int tap = 16, bool precharged = false) {
        MovementModel m{MovementKind::Das, 0, false, true, false};
        m.das_delay = delay;
        m.das_repeat = repeat;
        m.tap_interval = tap;
        m.das_precharged = precharged;
        return m;
    }

    // Parses "v1", "unlimited", "harddrop" (unlimited without soft drop), "latency:K" (K inputs
    // per row), "latency:1/K" (one input per K rows), "nes" (DAS 16/6, taps no faster than DAS),
    // "nes-charged" (the same, precharged) or "das:D:R[:T]". Throws std::invalid_argument otherwise.
    static MovementModel parse(const std::string& spec);
    std::string describe() const;
};

// One step of a path from the spawn pose to a placement.
enum class Move : std::uint8_t { Left, Right, RotateCW, RotateCCW, Rotate180, Down, HardDrop };
char to_char(Move m);  // L R C W F D H

}  // namespace tetris
