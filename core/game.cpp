#include "core/game.h"

#include <algorithm>
#include <stdexcept>

namespace tetris {

Game::Game(const Rules& rules, std::uint32_t seed) : Game(rules, PieceGenerator(rules.randomizer, seed)) {}

Game::Game(const Rules& rules, PieceGenerator generator, std::optional<Board> initial)
    : rules_(rules), generator_(std::move(generator)), board_(initial ? *initial : Board(rules.board_height)),
      level_(rules.start_level) {
    if (rules.spawn_top < 1 || rules.spawn_top >= rules.board_height)
        throw std::invalid_argument("spawn_top must be inside the board");
    if (board_.height() != rules.board_height) throw std::invalid_argument("initial board has the wrong height");
    const int n = std::max(1, rules_.preview);
    for (int i = 0; i < n; ++i) queue_.push_back(generator_.next());
    StepResult ignored;
    spawn(draw(), ignored);
}

PieceType Game::draw() {
    PieceType t = queue_.front();
    queue_.pop_front();
    queue_.push_back(generator_.next());
    return t;
}

void Game::spawn(PieceType type, StepResult& r) {
    PiecePose p = rules_.spawn_pose(type);
    gravity_counter_ = 0;
    if (!board_.fits(p)) {
        active_.reset();
        over_ = true;
        r.game_over = true;
        return;
    }
    active_ = p;
    r.spawned = true;
}

bool Game::shift(int dx) {
    if (!active_) return false;
    PiecePose p = *active_;
    p.x += dx;
    if (!board_.fits(p)) return false;
    active_ = p;
    return true;
}

bool Game::rotate(Rotation to) {
    if (!active_) return false;
    const PiecePose& a = *active_;
    for (const Offset& k : kicks(rules_.rotation, a.type, a.rot, to)) {
        PiecePose p{a.type, static_cast<Rotation>(to & 3), a.x + k.dx, a.y + k.dy};
        if (board_.fits(p)) {
            active_ = p;
            return true;
        }
    }
    return false;
}

bool Game::move_down() {
    if (!active_) return false;
    PiecePose p = *active_;
    --p.y;
    if (!board_.fits(p)) return false;
    active_ = p;
    return true;
}

StepResult Game::hold() {
    StepResult r;
    if (!hold_available()) return r;
    const PieceType current = active_->type;
    hold_used_ = true;
    r.held = true;
    if (hold_) {
        const PieceType swapped = *hold_;
        hold_ = current;
        spawn(swapped, r);
    } else {
        hold_ = current;
        spawn(draw(), r);
    }
    return r;
}

StepResult Game::lock() {
    StepResult r;
    board_.place(*active_);
    active_.reset();
    r.locked = true;
    const int n = board_.clear_full_rows();
    r.lines_cleared = n;
    stats_.pieces += 1;
    stats_.lines += n;
    stats_.clears[std::min(n, 4)] += 1;
    stats_.score += rules_.lock_points() + rules_.line_clear_points(n, level_, back_to_back_);
    if (n == 4) back_to_back_ = true;
    else if (n > 0) back_to_back_ = false;
    level_ = std::max(level_, rules_.level_for_lines(stats_.lines));
    hold_used_ = false;
    spawn_counter_ = 0;
    return r;
}

StepResult Game::hard_drop() {
    if (!active_) return {};
    active_->y = board_.drop_y(*active_);
    StepResult r = lock();
    StepResult s;
    spawn(draw(), s);
    r.spawned = s.spawned;
    r.game_over = s.game_over;
    return r;
}

StepResult Game::place(const PiecePose& pose) {
    if (!active_ || over_) throw std::invalid_argument("place: no active piece");
    if (pose.type != active_->type) throw std::invalid_argument("place: wrong piece type");
    if (!board_.fits(pose) || !board_.grounded(pose)) throw std::invalid_argument("place: pose is not lockable");
    active_ = pose;
    StepResult r = lock();
    StepResult s;
    spawn(draw(), s);
    r.spawned = s.spawned;
    r.game_over = s.game_over;
    return r;
}

StepResult Game::step(InputMask in) {
    StepResult r;
    const InputMask prev = prev_inputs_;
    prev_inputs_ = in;
    if (over_) return r;
    ++stats_.frames;
    if (!active_) {
        if (++spawn_counter_ <= rules_.spawn_delay_frames) return r;
        spawn(draw(), r);
        if (over_) return r;
    }
    const bool das = rules_.das_delay > 0;
    // With DAS, a rotate or hold key acts only on the frame it is pressed.
    const InputMask edge = das ? static_cast<InputMask>(in & ~prev) : in;
    if (edge & Key::Hold) {
        StepResult h = hold();
        r.held = h.held;
        r.spawned |= h.spawned;
        if (h.game_over) {
            r.game_over = true;
            return r;
        }
    }
    const Rotation rot = active_->rot;
    if (edge & Key::RotateCW) rotate(rotate_cw(rot));
    else if (edge & Key::RotateCCW) rotate(rotate_ccw(rot));
    else if (edge & Key::Rotate180) rotate(rotate_180(rot));

    const bool left = (in & Key::Left) && !(in & Key::Right);
    const bool right = (in & Key::Right) && !(in & Key::Left);
    if (left || right) {
        const int dx = left ? -1 : +1;
        if (!das) {
            shift(dx);
        } else {
            const InputMask key = left ? Key::Left : Key::Right;
            const bool was_held = (prev & key) && !(prev & (left ? Key::Right : Key::Left));
            bool attempt = true;
            if (!was_held) das_counter_ = 0;  // new press: shift now
            else if (++das_counter_ < rules_.das_delay) attempt = false;
            else das_counter_ = rules_.das_delay - rules_.das_repeat;  // auto-repeat
            if (attempt && !shift(dx)) das_counter_ = rules_.das_delay;  // blocked: fully charged
        }
    }

    const bool hard = rules_.hard_drop && (in & Key::HardDrop);
    if (hard) active_->y = board_.drop_y(*active_);
    if (!hard && ++gravity_counter_ < rules_.frames_per_row(level_) && !(in & Key::SoftDrop)) return r;
    gravity_counter_ = 0;
    if (!hard && move_down()) return r;

    StepResult l = lock();
    r.locked = true;
    r.lines_cleared = l.lines_cleared;
    if (rules_.spawn_delay_frames == 0) {
        spawn(draw(), r);
    }
    return r;
}

}  // namespace tetris
