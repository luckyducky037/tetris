#include "core/rules.h"

#include <algorithm>
#include <sstream>

namespace tetris {

Rules Rules::v1() {
    Rules r;
    r.board_height = 24;
    r.spawn_top = 23;
    r.rotation = RotationSystem::NoKick;
    r.hold_enabled = true;
    r.preview = 1;
    r.randomizer = Randomizer::Uniform;
    r.gravity = Gravity::Fixed;
    r.fixed_frames_per_row = 2;
    r.lines_per_level = 0;
    r.spawn_delay_frames = 1;
    r.scoring = Scoring::V1;
    return r;
}

Rules Rules::nes() {
    Rules r;
    r.board_height = 22;
    r.spawn_top = 19;
    r.rotation = RotationSystem::NoKick;
    r.hold_enabled = false;
    r.preview = 1;
    r.randomizer = Randomizer::Uniform;
    r.gravity = Gravity::NES;
    r.lines_per_level = 10;
    r.spawn_delay_frames = 10;
    r.das_delay = 16;
    r.das_repeat = 6;
    r.hard_drop = false;
    r.scoring = Scoring::NES;
    return r;
}

Rules Rules::modern() {
    Rules r;
    r.board_height = 24;
    r.spawn_top = 21;
    r.rotation = RotationSystem::SRS;
    r.hold_enabled = true;
    r.preview = 5;
    r.randomizer = Randomizer::Bag7;
    r.gravity = Gravity::NES;
    r.lines_per_level = 10;
    r.spawn_delay_frames = 0;
    r.scoring = Scoring::NES;
    return r;
}

PiecePose Rules::spawn_pose(PieceType type) const {
    int top_dy = -100;
    for (const Offset& o : shape(type, 0)) top_dy = std::max<int>(top_dy, o.dy);
    return PiecePose{type, 0, 4, spawn_top - top_dy};
}

int Rules::level_for_lines(long long lines) const {
    if (lines_per_level <= 0) return start_level;
    return start_level + static_cast<int>(lines / lines_per_level);
}

int nes_frames_per_row(int level) {
    static constexpr int kTable[] = {48, 43, 38, 33, 28, 23, 18, 13, 8, 6};
    if (level < 0) level = 0;
    if (level <= 9) return kTable[level];
    if (level <= 12) return 5;
    if (level <= 15) return 4;
    if (level <= 18) return 3;
    if (level <= 28) return 2;
    return 1;
}

int Rules::frames_per_row(int level) const {
    return gravity == Gravity::Fixed ? fixed_frames_per_row : nes_frames_per_row(level);
}

long long Rules::line_clear_points(int lines, int level, bool back_to_back) const {
    if (lines <= 0) return 0;
    lines = std::min(lines, 4);
    if (scoring == Scoring::V1) {
        static constexpr long long kV1[] = {0, 100, 300, 500, 800};
        return lines == 4 && back_to_back ? 1200 : kV1[lines];
    }
    static constexpr long long kNes[] = {0, 40, 100, 300, 1200};
    return kNes[lines] * (level + 1);
}

std::string Rules::describe() const {
    std::ostringstream s;
    s << "height=" << board_height << " spawn_top=" << spawn_top
      << " rotation=" << (rotation == RotationSystem::SRS ? "srs" : "nokick") << " hold=" << hold_enabled
      << " preview=" << preview << " randomizer=" << (randomizer == Randomizer::Bag7 ? "bag7" : "uniform")
      << " gravity=" << (gravity == Gravity::NES ? "nes" : "fixed:" + std::to_string(fixed_frames_per_row))
      << " start_level=" << start_level << " lines_per_level=" << lines_per_level
      << " scoring=" << (scoring == Scoring::V1 ? "v1" : "nes");
    if (das_delay > 0) s << " das=" << das_delay << "/" << das_repeat;
    if (!hard_drop) s << " hard_drop=0";
    return s.str();
}

}  // namespace tetris
