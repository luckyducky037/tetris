// Placement search: every distinct resting place of a piece reachable under a movement model.
#pragma once

#include <cstdint>
#include <vector>

#include "ai/movement.h"
#include "core/board.h"

namespace tetris {

struct Placement {
    PiecePose pose;            // where the piece locks
    std::uint32_t node;        // search node, for path()
    // Canonical order for deterministic tie-breaking: the largest (rotation, x, y) among the poses
    // that occupy these same cells. Under the v1 model this reproduces v1's choice on ties.
    std::uint32_t order_key;
};

// Reusable search (keeps its buffers between runs). Not thread-safe: use one per thread.
class PlacementSearch {
public:
    PlacementSearch(RotationSystem rotation, MovementModel model);

    // Distinct placements (by occupied cells) of start.type reachable from `start`, sorted by
    // order_key. Empty if `start` does not fit. The reference is valid until the next run().
    const std::vector<Placement>& run(const Board& board, const PiecePose& start);

    // Moves from the start pose to `p`, which must come from the latest run().
    std::vector<Move> path(const Placement& p) const;

    const MovementModel& model() const { return model_; }
    RotationSystem rotation() const { return rotation_; }

private:
    static constexpr int kXOff = 3, kXSpan = 16, kYOff = 3, kYSpan = kMaxBoardHeight + 6;
    static constexpr std::uint32_t kNone = 0xffffffffu;

    std::uint32_t index(const PiecePose& p, int layer) const;
    PiecePose decode(std::uint32_t idx, int* layer) const;
    // Marks the node visited; returns false if it already was.
    bool visit(std::uint32_t idx, std::uint32_t parent, Move m);
    // Registers (or finds) the node for p and returns its index.
    std::uint32_t reach(const PiecePose& p, int layer, std::uint32_t parent, Move m);
    void emit(const PiecePose& resting, std::uint32_t node);
    // Lands p with a hard drop (if needed) and emits it.
    void emit_hard_drop(const PiecePose& p, std::uint32_t node);
    bool try_rotate(const PiecePose& p, Rotation to, PiecePose* out) const;

    void run_v1(const PiecePose& start);
    void run_bfs(const PiecePose& start);

    RotationSystem rotation_;
    MovementModel model_;
    int layers_;
    const Board* board_ = nullptr;
    PieceType type_ = PieceType::I;

    std::uint32_t epoch_ = 0;
    std::vector<std::uint32_t> stamp_, parent_;
    std::vector<Move> move_;
    std::vector<std::uint32_t> queue_;
    std::vector<std::uint64_t> keys_;
    std::vector<Placement> out_;
};

}  // namespace tetris
