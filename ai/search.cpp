#include "ai/search.h"

#include <algorithm>
#include <stdexcept>

namespace tetris {

namespace {

std::uint64_t cell_key(const PiecePose& p) {
    std::array<std::uint32_t, 4> idx{};
    const auto cells = cells_of(p);
    for (int i = 0; i < 4; ++i) idx[i] = static_cast<std::uint32_t>(cells[i].y * kBoardWidth + cells[i].x);
    std::sort(idx.begin(), idx.end());
    return (std::uint64_t{idx[0]} << 48) | (std::uint64_t{idx[1]} << 32) | (std::uint64_t{idx[2]} << 16) | idx[3];
}

std::uint32_t order_key_of(const PiecePose& p) {
    return (std::uint32_t{p.rot} << 16) | (static_cast<std::uint32_t>(p.x + 8) << 8) | static_cast<std::uint32_t>(p.y + 8);
}

}  // namespace

PlacementSearch::PlacementSearch(RotationSystem rotation, MovementModel model)
    : rotation_(rotation), model_(model),
      layers_(model.kind == MovementKind::InputsPerRow ? model.inputs_per_row + 1 : 1) {
    if (model.kind == MovementKind::InputsPerRow && model.inputs_per_row < 0)
        throw std::invalid_argument("inputs_per_row must be >= 0");
    if (model.kind == MovementKind::InputsPerRow && model.rows_per_input < 1)
        throw std::invalid_argument("rows_per_input must be >= 1");
    if (model.kind == MovementKind::InputsPerRow && model.rows_per_input > 1) {
        if (model.inputs_per_row != 1) throw std::invalid_argument("rows_per_input > 1 needs inputs_per_row == 1");
        layers_ = model.rows_per_input + 1;  // layer = rows still to fall before the next input
    }
    if (model.kind == MovementKind::Das) {
        if (model.das_delay < 1 || model.das_repeat < 1 || model.das_repeat > model.das_delay || model.tap_interval < 1)
            throw std::invalid_argument("bad DAS parameters");
        das_c_ = std::max(model.das_delay, model.tap_interval);
        das_stamp_.assign(static_cast<size_t>(4) * kXSpan * 3 * (das_c_ + 1) * 2, 0);
    }
    const size_t n = static_cast<size_t>(4) * kYSpan * kXSpan * layers_;
    stamp_.assign(n, 0);
    parent_.assign(n, kNone);
    move_.assign(n, Move::Down);
}

std::uint32_t PlacementSearch::index(const PiecePose& p, int layer) const {
    return static_cast<std::uint32_t>(((p.rot * kYSpan + (p.y + kYOff)) * kXSpan + (p.x + kXOff)) * layers_ + layer);
}

PiecePose PlacementSearch::decode(std::uint32_t idx, int* layer) const {
    *layer = static_cast<int>(idx % layers_);
    idx /= layers_;
    const int x = static_cast<int>(idx % kXSpan) - kXOff;
    idx /= kXSpan;
    const int y = static_cast<int>(idx % kYSpan) - kYOff;
    const auto rot = static_cast<Rotation>(idx / kYSpan);
    return PiecePose{type_, rot, x, y};
}

bool PlacementSearch::visit(std::uint32_t idx, std::uint32_t parent, Move m) {
    if (stamp_[idx] == epoch_) return false;
    stamp_[idx] = epoch_;
    parent_[idx] = parent;
    move_[idx] = m;
    return true;
}

std::uint32_t PlacementSearch::reach(const PiecePose& p, int layer, std::uint32_t parent, Move m) {
    const std::uint32_t idx = index(p, layer);
    visit(idx, parent, m);
    return idx;
}

void PlacementSearch::emit(const PiecePose& resting, std::uint32_t node) {
    const std::uint64_t key = cell_key(resting);
    const std::uint32_t order = order_key_of(resting);
    for (size_t i = 0; i < keys_.size(); ++i) {
        if (keys_[i] == key) {
            out_[i].order_key = std::max(out_[i].order_key, order);
            return;
        }
    }
    keys_.push_back(key);
    out_.push_back(Placement{resting, node, order});
}

void PlacementSearch::emit_hard_drop(const PiecePose& p, std::uint32_t node) {
    PiecePose landed = p;
    landed.y = board_->drop_y(p);
    if (landed.y != p.y) node = reach(landed, 0, node, Move::HardDrop);
    emit(landed, node);
}

bool PlacementSearch::try_rotate(const PiecePose& p, Rotation to, PiecePose* out) const {
    for (const Offset& k : kicks(rotation_, p.type, p.rot, to)) {
        PiecePose q{p.type, static_cast<Rotation>(to & 3), p.x + k.dx, p.y + k.dy};
        if (board_->fits(q)) {
            *out = q;
            return true;
        }
    }
    return false;
}

const std::vector<Placement>& PlacementSearch::run(const Board& board, const PiecePose& start, int frames_per_row) {
    board_ = &board;
    type_ = start.type;
    out_.clear();
    keys_.clear();
    if (++epoch_ == 0) {  // stamp wrap-around: reset
        std::fill(stamp_.begin(), stamp_.end(), 0);
        epoch_ = 1;
    }
    if (board.fits(start)) {
        if (model_.kind == MovementKind::V1) run_v1(start);
        else if (model_.kind == MovementKind::Das) run_das(start, std::max(1, frames_per_row));
        else run_bfs(start);
    }
    std::sort(out_.begin(), out_.end(), [](const Placement& a, const Placement& b) { return a.order_key < b.order_key; });
    return out_;
}

// v1 (src/ai.h generate_move): move down one row, rotate clockwise r = 0..3 times, then shift
// left/right as far as possible and hard drop at every column on the way.
void PlacementSearch::run_v1(const PiecePose& start) {
    PiecePose p = start;
    std::uint32_t node = reach(p, 0, kNone, Move::Down);
    if (board_->fits({p.type, p.rot, p.x, p.y - 1})) {
        --p.y;
        node = reach(p, 0, node, Move::Down);
    }
    for (int r = 0; r < 4; ++r) {
        if (r > 0) {
            PiecePose q;
            if (!try_rotate(p, rotate_cw(p.rot), &q)) break;
            p = q;
            node = reach(p, 0, node, Move::RotateCW);
        }
        emit_hard_drop(p, node);
        for (int dir : {-1, +1}) {
            PiecePose q = p;
            std::uint32_t qn = node;
            while (board_->fits({q.type, q.rot, q.x + dir, q.y})) {
                q.x += dir;
                qn = reach(q, 0, qn, dir < 0 ? Move::Left : Move::Right);
                emit_hard_drop(q, qn);
            }
        }
    }
}

void PlacementSearch::run_bfs(const PiecePose& start) {
    const bool limited = model_.kind == MovementKind::InputsPerRow;
    const int budget = limited ? model_.inputs_per_row : 0;
    // rows_per_input = k > 1: the layer counts rows still to fall before the next input.
    const int cooldown = limited && model_.rows_per_input > 1 ? model_.rows_per_input : 0;
    queue_.clear();
    std::uint32_t root = index(start, 0);
    visit(root, kNone, Move::Down);
    if (!limited && !model_.soft_drop) {
        // Hard drop only: manoeuvre one row below the spawn (one gravity tick, as v1 does), so
        // pieces that would poke through the ceiling when rotated at the spawn row can rotate.
        const PiecePose lower{start.type, start.rot, start.x, start.y - 1};
        if (board_->fits(lower)) {
            const std::uint32_t idx = index(lower, 0);
            visit(idx, root, Move::Down);
            root = idx;
        }
    }
    queue_.push_back(root);

    for (size_t head = 0; head < queue_.size(); ++head) {
        const std::uint32_t n = queue_[head];
        int used = 0;
        const PiecePose p = decode(n, &used);
        const PiecePose below{p.type, p.rot, p.x, p.y - 1};
        const bool can_fall = board_->fits(below);
        if (!can_fall) emit(p, n);

        auto push = [&](const PiecePose& q, int layer, Move m) {
            const std::uint32_t idx = index(q, layer);
            if (visit(idx, n, m)) queue_.push_back(idx);
        };

        if (cooldown ? used == 0 : !limited || used < budget) {
            const int next_layer = cooldown ? cooldown : limited ? used + 1 : 0;
            for (int dx : {-1, +1}) {
                const PiecePose q{p.type, p.rot, p.x + dx, p.y};
                if (board_->fits(q)) push(q, next_layer, dx < 0 ? Move::Left : Move::Right);
            }
            PiecePose q;
            if (try_rotate(p, rotate_cw(p.rot), &q)) push(q, next_layer, Move::RotateCW);
            if (model_.rotate_ccw && try_rotate(p, rotate_ccw(p.rot), &q)) push(q, next_layer, Move::RotateCCW);
            if (model_.rotate_180 && try_rotate(p, rotate_180(p.rot), &q)) push(q, next_layer, Move::Rotate180);
        }
        if (can_fall) {
            // A row of fall resets the per-row budget, or counts down the cooldown.
            if (limited || model_.soft_drop) push(below, cooldown ? std::max(0, used - 1) : 0, Move::Down);
            else emit_hard_drop(p, n);
        }
    }
}

std::vector<Move> PlacementSearch::path(const Placement& p) const {
    if (model_.kind == MovementKind::Das) throw std::logic_error("path: use frame_inputs() for the Das model");
    std::vector<Move> moves;
    for (std::uint32_t n = p.node; parent_[n] != kNone; n = parent_[n]) moves.push_back(move_[n]);
    std::reverse(moves.begin(), moves.end());
    return moves;
}

// Das: frame-by-frame search. There is no soft drop, and every gravity tick either moves the
// piece down a row or locks it, so on frame t every live piece is on row start.y - t / fpr. A
// frame's state is therefore (rotation, column, held direction, DAS counter c, rotated last
// frame). c is the DAS counter while a direction is held; while none is, it keeps counting (capped)
// and gates new presses (c >= tap_interval). Within a row the transition is the same every frame,
// so once a frame's set equals the previous one, nothing changes until the gravity tick and the
// search jumps there (not while recording frames, whose paths must be frame-exact).
void PlacementSearch::run_das(const PiecePose& start, int fpr) {
    const int C = das_c_, D = model_.das_delay, R = model_.das_repeat, T = model_.tap_interval;
    enum { kNoDir = 0, kLeft = 1, kRight = 2 };
    auto encode = [&](int rot, int xi, int dir, int c, int rb) {
        return static_cast<std::uint32_t>(((((rot * kXSpan + xi) * 3 + dir) * (C + 1) + c) * 2) + rb);
    };
    // Per-row tables: fit[rot][xi] at y and at y - 1; rot_to[rot][xi][cw/ccw] = new column or -1
    // (a rotation whose first fitting kick moves the piece vertically is treated as unavailable).
    bool fit[4][kXSpan], fit_below[4][kXSpan];
    int rot_to[4][kXSpan][2];
    int y = start.y;
    auto build_row = [&] {
        for (int r = 0; r < 4; ++r)
            for (int xi = 0; xi < kXSpan; ++xi) {
                const PiecePose p{type_, static_cast<Rotation>(r), xi - kXOff, y};
                fit[r][xi] = board_->fits(p);
                fit_below[r][xi] = board_->fits({p.type, p.rot, p.x, y - 1});
                for (int d = 0; d < 2; ++d) {
                    rot_to[r][xi][d] = -1;
                    PiecePose q;
                    if (fit[r][xi] && (d == 0 || model_.rotate_ccw) &&
                        try_rotate(p, d == 0 ? rotate_cw(p.rot) : rotate_ccw(p.rot), &q) && q.y == y)
                        rot_to[r][xi][d] = q.x + kXOff;
                }
            }
    };
    auto fits_at = [&](int r, int xi) { return xi >= 0 && xi < kXSpan && fit[r][xi]; };

    frame_nodes_.clear();
    das_cur_.clear();
    das_cur_node_.clear();
    ++das_epoch_;
    for (int dir : {kNoDir, kLeft, kRight}) {
        if (dir != kNoDir && !model_.das_precharged) break;
        const std::uint32_t s = encode(start.rot, start.x + kXOff, dir, dir == kNoDir ? C : D, 0);
        das_stamp_[s] = das_epoch_;
        das_cur_.push_back(s);
        if (record_frames_) {  // a root node's keys: what is held (charged) before frame 0
            das_cur_node_.push_back(static_cast<std::uint32_t>(frame_nodes_.size()));
            frame_nodes_.push_back({kNone, dir == kLeft ? Key::Left : dir == kRight ? Key::Right : Key::None});
        }
    }
    build_row();
    bool emitted[4][kXSpan];

    for (long long t = 0; !das_cur_.empty(); ++t) {
        const bool tick = (t + 1) % fpr == 0;
        const std::uint64_t old_epoch = das_epoch_++;
        das_next_.clear();
        das_next_node_.clear();
        size_t carried = 0;  // states of next that were also in cur
        if (tick) std::fill(&emitted[0][0], &emitted[0][0] + 4 * kXSpan, false);

        for (size_t i = 0; i < das_cur_.size(); ++i) {
            std::uint32_t s = das_cur_[i];
            const int rb = static_cast<int>(s % 2);
            s /= 2;
            const int c = static_cast<int>(s % (C + 1));
            s /= (C + 1);
            const int dir = static_cast<int>(s % 3);
            s /= 3;
            const int xi = static_cast<int>(s % kXSpan);
            const int rot = static_cast<int>(s / kXSpan);
            const std::uint32_t parent_node = record_frames_ ? das_cur_node_[i] : 0;

            for (int rc = 0; rc < 3; ++rc) {  // none, cw, ccw
                int r2 = rot, x2 = xi;
                if (rc > 0) {
                    if (rb) break;
                    x2 = rot_to[rot][xi][rc - 1];
                    if (x2 < 0) continue;
                    r2 = rc == 1 ? rotate_cw(static_cast<Rotation>(rot)) : rotate_ccw(static_cast<Rotation>(rot));
                }
                for (int nd = 0; nd < 3; ++nd) {
                    int x3 = x2, c3;
                    if (nd == kNoDir) {
                        c3 = std::min(c + 1, C);
                    } else {
                        const int dx = nd == kLeft ? -1 : +1;
                        bool attempt = true;
                        if (nd != dir) {  // new press
                            if (c < T) continue;
                            c3 = 0;
                        } else if (c + 1 < D) {
                            attempt = false;
                            c3 = c + 1;
                        } else {
                            c3 = D - R;
                        }
                        if (attempt) {
                            if (fits_at(r2, x2 + dx)) x3 = x2 + dx;
                            else c3 = D;
                        }
                    }
                    const InputMask keys = static_cast<InputMask>(
                        (rc == 1 ? Key::RotateCW : rc == 2 ? Key::RotateCCW : Key::None) |
                        (nd == kLeft ? Key::Left : nd == kRight ? Key::Right : Key::None));
                    if (tick && !fit_below[r2][x3]) {  // the gravity tick locks it here
                        if (emitted[r2][x3] && !record_frames_) continue;
                        emitted[r2][x3] = true;
                        std::uint32_t node = 0;
                        if (record_frames_) {
                            node = static_cast<std::uint32_t>(frame_nodes_.size());
                            frame_nodes_.push_back({parent_node, keys});
                        }
                        emit(PiecePose{type_, static_cast<Rotation>(r2), x3 - kXOff, y}, node);
                        continue;
                    }
                    const std::uint32_t ns = encode(r2, x3, nd, c3, rc > 0 ? 1 : 0);
                    if (das_stamp_[ns] == das_epoch_) continue;
                    if (das_stamp_[ns] == old_epoch) ++carried;
                    das_stamp_[ns] = das_epoch_;
                    das_next_.push_back(ns);
                    if (record_frames_) {
                        das_next_node_.push_back(static_cast<std::uint32_t>(frame_nodes_.size()));
                        frame_nodes_.push_back({parent_node, keys});
                    }
                }
            }
        }
        std::swap(das_cur_, das_next_);
        std::swap(das_cur_node_, das_next_node_);
        if (tick) {
            --y;
            build_row();
        } else if (!record_frames_ && carried == das_cur_.size() && das_next_.size() == das_cur_.size()) {
            // Fixpoint: the same set until this row's gravity tick (frame t2 with (t2 + 1) % fpr == 0).
            const long long tick_frame = (t / fpr + 1) * fpr - 1;
            t = tick_frame - 1;  // the loop's ++t lands on the tick frame
        }
    }
}

InputMask PlacementSearch::frame_precharge(const Placement& p) const {
    if (model_.kind != MovementKind::Das || !record_frames_) throw std::logic_error("frame_precharge: Das with record_frames only");
    std::uint32_t n = p.node;
    while (frame_nodes_[n].parent != kNone) n = frame_nodes_[n].parent;
    return frame_nodes_[n].keys;
}

std::vector<InputMask> PlacementSearch::frame_inputs(const Placement& p) const {
    if (model_.kind != MovementKind::Das || !record_frames_) throw std::logic_error("frame_inputs: Das with record_frames only");
    std::vector<InputMask> keys;
    for (std::uint32_t n = p.node; frame_nodes_[n].parent != kNone; n = frame_nodes_[n].parent) keys.push_back(frame_nodes_[n].keys);
    std::reverse(keys.begin(), keys.end());
    return keys;
}

}  // namespace tetris
