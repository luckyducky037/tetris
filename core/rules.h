// Everything that varies between rulesets: board size, spawning, rotation, hold, preview,
// randomizer, gravity, levels and scoring. Presets: Rules::v1(), Rules::nes(), Rules::modern().
#pragma once

#include <cstdint>
#include <string>

#include "core/board.h"
#include "core/piece.h"

namespace tetris {

enum class Randomizer : std::uint8_t {
    Uniform,  // independent uniform draws, bit-compatible with v1 (mt19937() % 7, order OTJLZSI)
    Bag7,     // shuffled bags of all seven pieces
};

enum class Scoring : std::uint8_t {
    V1,   // +1 per piece; 100 / 300 / 500 / 800 for 1-4 lines; consecutive tetrises x1.5
    NES,  // 40 / 100 / 300 / 1200 for 1-4 lines, times (level + 1)
};

enum class Gravity : std::uint8_t {
    Fixed,  // fixed_frames_per_row at every level
    NES,    // NES frames-per-row table by level
};

struct Rules {
    int board_height = 24;
    int spawn_top = 23;  // board row the spawn-state piece's top cells occupy
    RotationSystem rotation = RotationSystem::SRS;
    bool hold_enabled = true;
    int preview = 1;  // number of upcoming pieces visible
    Randomizer randomizer = Randomizer::Bag7;

    Gravity gravity = Gravity::NES;
    int fixed_frames_per_row = 2;
    int start_level = 0;
    int lines_per_level = 10;  // 0 disables levelling
    int spawn_delay_frames = 0;  // frames between a lock and the next spawn (step() only)

    // Controls for step(). das_delay = 0: a held direction shifts every frame and a held rotate key
    // rotates every frame. das_delay > 0 (NES): a direction shifts when pressed, again after
    // das_delay frames held, then every das_repeat frames; a blocked shift charges the counter to
    // das_delay. Rotations happen only on the frame a rotate key is pressed.
    int das_delay = 0;
    int das_repeat = 0;
    bool hard_drop = true;  // NES has no hard drop: Key::HardDrop is ignored when false

    Scoring scoring = Scoring::NES;

    // v1: 24 rows, no kicks, uniform pieces, v1 scoring. In v1's AI loop gravity acts every
    // second iteration, so Fixed gravity of 2 frames per row with one input per frame.
    static Rules v1();
    // NES-style gravity, levels and scoring on 20 visible rows (+2 hidden for rotating at the
    // top), no hold, one preview, uniform pieces, DAS 16/6, no hard drop. Shapes are still SRS
    // states without kicks (not NES's own rotation pivots).
    static Rules nes();
    // Guideline-flavoured: SRS, 7-bag, hold, 5 previews, NES gravity curve.
    static Rules modern();

    // Where `type` appears: spawn rotation, origin column 4, top cells on `spawn_top`.
    PiecePose spawn_pose(PieceType type) const;
    int level_for_lines(long long lines) const;
    int frames_per_row(int level) const;
    // Points for clearing `lines` rows at `level`. `back_to_back` means the previous clear was a tetris.
    long long line_clear_points(int lines, int level, bool back_to_back) const;
    long long lock_points() const { return scoring == Scoring::V1 ? 1 : 0; }

    std::string describe() const;
};

// NES frames per row at 60 fps (levels 29+ give 1).
int nes_frames_per_row(int level);

}  // namespace tetris
