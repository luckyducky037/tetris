// Placement search: every distinct resting place of a piece reachable under a movement model.
#pragma once

#include <cstdint>
#include <vector>

#include "ai/movement.h"
#include "core/board.h"
#include "core/game.h"

namespace tetris {

struct Placement {
    PiecePose pose;            // where the piece locks
    std::uint32_t node;        // search node, for path() / frame_inputs()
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
    // `frames_per_row` is the current gravity; only MovementKind::Das depends on it.
    const std::vector<Placement>& run(const Board& board, const PiecePose& start, int frames_per_row = 1);

    // Moves from the start pose to `p`, which must come from the latest run(). Not for Das
    // (throws std::logic_error): use frame_inputs().
    std::vector<Move> path(const Placement& p) const;

    // Das only, after a run() with record_frames on: the keys held on each frame from the spawn
    // until the frame `p` locks. Fed to Game::step (NES rules, no key held before) they put the
    // piece exactly at p.pose.
    void set_record_frames(bool on) { record_frames_ = on; }
    std::vector<InputMask> frame_inputs(const Placement& p) const;
    // Das with das_precharged: the direction (Key::Left / Key::Right) that must already be held and
    // charged when the piece spawns for frame_inputs(p) to work, or Key::None.
    InputMask frame_precharge(const Placement& p) const;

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
    void run_das(const PiecePose& start, int frames_per_row);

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

    // Das: per-frame state sets (see run_das) and, if recording, one node per (frame, state).
    bool record_frames_ = false;
    int das_c_ = 0;  // DAS counter values 0..das_c_
    std::uint64_t das_epoch_ = 0;  // 64-bit: never wraps
    std::vector<std::uint64_t> das_stamp_;
    std::vector<std::uint32_t> das_cur_, das_next_, das_cur_node_, das_next_node_;
    struct FrameNode {
        std::uint32_t parent;
        InputMask keys;
    };
    std::vector<FrameNode> frame_nodes_;
};

}  // namespace tetris
