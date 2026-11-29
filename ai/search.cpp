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

const std::vector<Placement>& PlacementSearch::run(const Board& board, const PiecePose& start) {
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

        if (!limited || used < budget) {
            const int next_layer = limited ? used + 1 : 0;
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
            if (limited || model_.soft_drop) push(below, 0, Move::Down);  // a row of fall resets the budget
            else emit_hard_drop(p, n);
        }
    }
}

std::vector<Move> PlacementSearch::path(const Placement& p) const {
    std::vector<Move> moves;
    for (std::uint32_t n = p.node; parent_[n] != kNone; n = parent_[n]) moves.push_back(move_[n]);
    std::reverse(moves.begin(), moves.end());
    return moves;
}

}  // namespace tetris
