# Tetris AI v2 plan

v1 is preserved at tag `v1`. v2 is developed on the `v2` branch.

## Decisions (2026-11-28)

1. **Ownership:** Claude builds the engine, placement search, benchmark harness and tests.
   Leonardo writes the learning algorithms (fixed GA, CEM, RL agent).
2. **Stack:** all C++20 (fast; the same code compiles to WebAssembly for leonardozhou.ca).
   Python bindings can be added later for deep RL.
3. **Repo:** same repo, `v1` tag + `v2` branch, so the improvement is visible.

## Goals

- Clean OOP design (no globals, deterministic, testable).
- Better move search: current piece, hold piece, or hold then current piece.
- Fix training: score genomes over many seeded games with fresh seeds each generation;
  re-evaluate elites; compare GA vs CEM vs RL under one benchmark protocol.
- Make the game harder for the computer: latency-limited input (at most $k$ inputs per row of fall,
  or NES-style DAS), so reachable placements depend on gravity.
- Make the game fairer for humans: NES gravity. Frames per row at 60 fps by level:
  0: 48, 1: 43, 2: 38, 3: 33, 4: 28, 5: 23, 6: 18, 7: 13, 8: 8, 9: 6, 10–12: 5, 13–15: 4,
  16–18: 3, 19–28: 2, 29+: 1. Level up every 10 lines.

## Architecture

- `core/`: `Board` (bit rows), `Piece` + rotation tables, `Rules` (scoring, levels, hold, gravity),
  `PieceGenerator` (seeded; uniform like v1, or 7-bag), `Game` (pure `step(input)` state machine).
- `ai/`: `MovementModel` (unlimited = v1-equivalent; latency-limited), `PlacementSearch`
  (BFS over (column, row, rotation) reachable under the movement model), `Features`
  (v1's holes / aggregate height / lines / bumpiness, plus wells and row/column transitions),
  `Evaluator` (linear, MLP), `Policy` (best of current / hold / hold-then-current).
- `train/`: `Trainer` interface → GA (fixed), cross-entropy method, value-based RL on afterstates.
- `bench/`: fixed protocol: N seeded games per ruleset, report median and confidence intervals.
  `bench/legacy/` is the v1 baseline (see its README for results).
- `app/`: thin SFML desktop front-end.
- `web/`: Emscripten build → `<TetrisAI>` component on the website (AI plays at a watchable speed,
  visitors can take over with the arrow keys, pauses off-screen).

## First steps

1. ~~`core/` + unit tests (line clears, rotations, spawn/game-over, hold rules).~~ Done.
2. ~~Port v1's evaluator into the new engine and check it reproduces the legacy champion's strength.~~
   Done: identical decisions and identical champion games (see `bench/README.md`).
3. ~~`bench/` protocol~~ Done; training interfaces in `train/` (see `train/README.md`), algorithms next.

## Status (2026-11-28)

| Area | State |
|---|---|
| `core/` | `Board` (bit rows), SRS shapes + kicks (or none, as v1), `Rules` presets `v1` / `nes` / `modern` (NES gravity table, levels every 10 lines, v1 and NES scoring, hold, preview; `nes` also has NES controls: DAS 16/6, rotation on press only, no hard drop), `PieceGenerator` (v1-compatible uniform, 7-bag, scripted), `Game` (`step(inputs)` per frame, or direct `hold` / `place` for AI). |
| `ai/` | Movement models `v1`, `unlimited` (soft drop: tucks, slides, spins), `harddrop`, `latency:K` (K inputs per row), `latency:1/K` (one input per K rows), `nes` / `nes-charged` (frame-exact NES DAS under the current level's gravity, so reach shrinks level by level to the level-29 kill screen); BFS `PlacementSearch` with input paths (per-frame keys for DAS, checked against `Game::step`); 13 features; `LinearEvaluator`, `MlpEvaluator` (with gradients), `V1MlpEvaluator` (exact v1); `Policy` (current / hold, optional 1-piece lookahead incl. hold-then-current). |
| `bench/` | `tetris_bench`: seeded parallel games, median and mean with 95% CIs. |
| `train/` | Interfaces only: `Trainer`, `RolloutEvaluator`, `SeedStream`, `AfterstateEnv`, `run_training`. GA / CEM / RL to be written. |
| `tests/` | 85 unit tests + 3 tests against the v1 code itself; run by CI via `ctest`. |
| Not yet | `app/` (SFML front-end), `web/` (Emscripten), lock delay, NES rotation pivots (NRS), DAS charge carried over between pieces as a checked state. |
