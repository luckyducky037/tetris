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
    // Latency-limited: at most `inputs_per_row` shifts/rotations per row the piece falls.
    // Gravity drives the piece down; once it rests on the stack the next gravity tick locks it.
    InputsPerRow,
};

struct MovementModel {
    MovementKind kind = MovementKind::Unlimited;
    int inputs_per_row = 0;   // InputsPerRow only
    bool soft_drop = true;    // Unlimited only
    bool rotate_ccw = true;   // ignored by V1 (clockwise only)
    bool rotate_180 = false;  // ignored by V1

    static MovementModel v1() { return {MovementKind::V1, 0, false, false, false}; }
    static MovementModel unlimited(bool soft_drop = true) { return {MovementKind::Unlimited, 0, soft_drop, true, false}; }
    static MovementModel inputs_per_row_limit(int k) { return {MovementKind::InputsPerRow, k, true, true, false}; }

    // Parses "v1", "unlimited", "harddrop" (unlimited without soft drop) or "latency:K".
    // Throws std::invalid_argument otherwise.
    static MovementModel parse(const std::string& spec);
    std::string describe() const;
};

// One step of a path from the spawn pose to a placement.
enum class Move : std::uint8_t { Left, Right, RotateCW, RotateCCW, Rotate180, Down, HardDrop };
char to_char(Move m);  // L R C W F D H

}  // namespace tetris
