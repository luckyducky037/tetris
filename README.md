# Tetris AI

An AI that plays Tetris, and the engine, search and benchmark to measure it fairly.

v2 is a rewrite in C++20 with no dependencies beyond the standard library, so the same code can compile to WebAssembly. It has:

- `core/`: a deterministic game engine with rulesets `v1`, `nes` and `modern`. Rules cover gravity by level, scoring, hold, previews, randomizers and NES controls (DAS, no hard drop).
- `ai/`: placement search under a movement model (what a player can physically reach), 13 board features, linear and MLP evaluators, and a policy with optional lookahead.
- `bench/`: `tetris_bench`, which plays N seeded games in parallel and reports the median and mean with 95% confidence intervals.
- `train/`: shared interfaces for the learning algorithms (GA, CEM, RL), which are next.
- `tests/`: unit tests, plus tests that check v2 against the v1 code itself.

See [`docs/V2_PLAN.md`](docs/V2_PLAN.md) for the design and status, and [`bench/README.md`](bench/README.md) for the benchmark protocol and full results.

## Build, test, benchmark

```bash
cmake -S . -B build && cmake --build build
ctest --test-dir build --output-on-failure

./build/tetris_bench --weights weights/best/champion-gen1-tanh.txt --games 20 --cap 30000
./build/tetris_bench --weights weights/best/champion-gen1-tanh.txt --rules nes --model nes --games 20
./build/tetris_bench --help    # rules, movement models, hold, lookahead, seeds, caps, TSV output
```

The v1 game in `src/` also builds when SFML 2 is found, through `SFML_DIR` or `CMAKE_PREFIX_PATH`. On macOS with Homebrew:

```bash
brew install sfml@2
cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix sfml@2)" && cmake --build build
```

Without SFML the game is skipped; turn it off explicitly with `-DTETRIS_BUILD_V1_APP=OFF`.

## Results

All numbers are lines cleared on fixed seeds (game *i* uses seed 1000 + *i*), so every run is reproducible.

### v1 vs v2

v2 reproduces v1 exactly: with v1's rules, planner and network, the champion's games are identical to v1's, piece for piece. Same 20 seeds, capped at 30,000 lines:

| Weights | v1 mean lines | v2 mean lines |
|---|---|---|
| champion (`weights/best/champion-gen1-tanh.txt`) | 30,000 (20/20 capped) | 30,000 (20/20 capped) |
| best of generation 0 | 20,223 | 20,223 |
| best of generation 4 | 18,991 | 30,000 |
| best of generation 29 | 2,985 | 14,385 |
| hand-tuned (`trialanderror.txt`) | 1,102 | 1,789 |

The later generations do better in v2 because v1 ran its plan one key per frame under gravity. On tall stacks, moves got blocked and pieces landed where the planner never chose. v2 only plans placements that it can actually reach. Capped at 1,000,000 lines, the champion reaches the cap in 7 of 10 games, with a median of 1,000,000 lines.

### NES rules

`--rules nes` is much harsher than v1's original game:

- no hold and one preview, on 20 rows;
- gravity speeds up every 10 lines, to one row per frame at level 29 (the "kill screen");
- scoring pays a tetris 1200 × (level + 1).

`--model nes` limits the AI to the NES controller's key-repeat speed (DAS: 16 frames, then every 6), frame by frame, at the current level's gravity. `--model latency:K` or `latency:1/K` instead limits the computer to K inputs per row, or one input per K rows.

| Setting | Best genome's median lines | Longest of 100 games |
|---|---|---|
| NES rules, unlimited movement | 1,908 | 8,280 |
| NES rules, NES DAS | 191 | 208 |
| NES rules, DAS precharged between pieces | 229 | 292 |
| NES rules, one input per row | 637 | 3,146 |

No existing strategy comes close to the 1,000,000-line cap under NES rules. Losing hold does most of the damage. With DAS, every game ends by level 29. Under v1 rules, the latency limit alone breaks the strategies only at one input per two or three rows. The champion still reaches 1,000,000 lines in 9 of 10 games with one input per row. NES scoring rewards tetrises, but none of these evaluators sees the score: they get 0–3% of their lines from tetrises. Details are in [`bench/README.md`](bench/README.md#nes-rules-and-latency-limits-2026-11-28).

## v1

The original project is preserved at tag [`v1`](../../tree/v1), and its sources are unchanged in `src/`. It had three modes:

- a playable game of Tetris (that gets unreasonably fast very quickly);
- training, which evolves a population of network weights with a genetic algorithm;
- playback, which loads a set of weights and lets the AI play.

Its weight files are in `weights/`. [`bench/legacy/`](bench/legacy/README.md) has a headless v1 benchmark and explains how the champion was recovered from the generation files.
