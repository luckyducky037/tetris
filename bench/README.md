# Benchmark protocol (v2)

`tetris_bench` plays N seeded games for one weight vector and configuration, in parallel.

- **Seeds.** Game *i* uses seed `seed_base + i`, default 1000 + *i*, the same as the legacy harness. Training and validation seeds are drawn from disjoint ranges (`bench/seeds.h`), so a trainer never sees a benchmark game.
- **Execution.** Each decision is applied exactly: hold, then lock at the chosen placement. The movement model decides which placements are reachable.
- **Statistics.** The headline number is the median lines with a distribution-free 95% CI from binomial order statistics. That CI stays valid when some games hit the line cap, as long as its bounds are below the cap. The mean comes with a percentile-bootstrap 95% CI (fixed RNG, so reports are reproducible). With capped games the mean is a lower bound, and the report always says how many games were capped.
- **Determinism.** Same seed, weights and configuration give the same games on every platform. `mt19937` is fully specified, no `std::` distributions are used, and FMA contraction is disabled.

```bash
cmake -S . -B build && cmake --build build
./build/tetris_bench --weights weights/best/champion-gen1-tanh.txt --games 100 --cap 30000
./build/tetris_bench --weights weights/tanh-t1/w30.txt --line all --games 20 --tsv     # every genome in a file
./build/tetris_bench --help                                                            # rules, models, hold, lookahead, ...
```

## v1 port: validation (2026-11-28)

The v1 configuration is `Rules::v1()` + `MovementModel::v1()` + `V1MlpEvaluator`, with lookahead 0, and it is the default of `tetris_bench`. `tests/legacy_equivalence.cpp` checks it against the v1 code itself, in three ways:

- **Rotation.** v1's `spin` and v2's rotation tables give the same cells for every piece, rotation and position, over two full turns.
- **Network.** `V1MlpEvaluator` equals v1's `MLP()` bit for bit on more than 5,000 placements per weight set, for 4 weight sets including tanh off.
- **Decisions.** Across 16,922 positions (4 weight sets × 4 seeds, from real games), v2 matches v1's `ai()` exactly in 16,912: same hold choice, same final cells, identical score. In the other 10, v1 picked a placement that can't physically be reached. Its planner rotates with `spin()`, which never checks for collisions. All 10 occur with the stack at 22 or more of 24 rows. No other differences.

## v1 port: strength

The same 20 seeds (1000–1019), capped at 30,000 lines, with the legacy harness (`bench/legacy`) and with `tetris_bench`:

| Weights | Legacy mean lines (capped) | v2 mean lines (capped) | Identical games |
|---|---|---|---|
| `champion-gen1-tanh` | 30,000 (20/20) | 30,000 (20/20) | 20/20 |
| gen 0 best (`tanh-t1/w1.txt` line 78) | 20,223 (6/20) | 20,223 (6/20) | 20/20 |
| gen 4 best (`tanh-t1/w5.txt` line 78) | 18,991 (6/20) | 30,000 (20/20) | 5/20 |
| gen 29 best (`tanh-t1/w30.txt` line 78) | 2,985 (0/20) | 14,385 (6/20) | 0/20 |
| `trialanderror` | 1,102 (0/20) | 1,789 (0/20) | 10/20 |

The champion reproduces exactly: every game is identical to v1 piece for piece. It also caps 100/100 games at 30,000 lines on seeds 1000–1099.

30,000 lines no longer separates anything at the top, so v2's baseline uses a higher cap. Capped at 1,000,000 lines (seeds 1000–1009), the champion reaches the cap in 7/10 games. The other three end at 284,038, 535,763 and 898,113 lines, for a median of 1,000,000 (95% CI [535,763, 1,000,000]). That took 94 s on 5 threads.

### Why some genomes differ: v1 executes its plan under gravity

v1 plans as if inputs were instant: one row down, rotate, shift, hard drop. Its game loop then plays the plan one key per frame, with gravity every second frame.

While the plan runs, the piece falls about one row per two keys. When the stack is tall, a shift or rotation the planner assumed can be blocked. The piece then lands somewhere v1 never chose, and if it locks mid-plan the leftover keys act on an empty piece. v2 applies the planned placement exactly.

Per-piece traces show the games stay identical until the stack gets within a few rows of the top. gen 29 diverges with its stack at 16–21 of 24 rows; the champion never stacks that high on these seeds.

So the legacy numbers measure the evaluator together with this execution artefact. Genomes that stack high (later generations) are penalised much more than the champion. That matters for the legacy takeaway that later generations get worse because of single-sequence overfitting: overfitting is real, but part of the measured drop comes from the executor, not the weights.

Reachability under real input limits is now an explicit movement model (`--model latency:K`, at most K inputs per row of fall). The planner then only chooses placements it can actually reach, instead of being silently corrupted.

## NES rules and latency limits (2026-11-28)

### What changed

- **`Rules::nes()`** (`--rules nes`): no hold, one preview, 20 visible rows (+2 hidden), uniform pieces, NES gravity by level (48 frames per row at level 0 down to 1 at level 29+, a level every 10 lines), NES scoring (40 / 100 / 300 / 1200 × (level + 1), so a tetris is worth 10× a single per line). NES controls in `Game::step`: DAS (a held direction shifts on press, again after 16 frames, then every 6), rotation only on the frame a key is pressed, no hard drop. Shapes are still SRS states without kicks, not NES's own rotation pivots.
- **`--model nes`**: reachability under those controls, frame by frame at the current level's gravity. No soft drop; the piece locks on the gravity tick after it lands; tapping is never faster than DAS. Every placement's per-frame keys are replayed through `Game::step` in `tests/test_nes.cpp` and lock exactly there. At level 29 a piece falls a row per frame, so it gets the press and one auto-repeat (frame 16) before landing: the walls are out of reach on an empty board. That is the kill screen.
- **`--model nes-charged`**: the same, but each piece may start with a direction already held and fully charged (a skilled player holding the key against the wall into the next piece). Optimistic: the search does not check that the previous piece really ended charged.
- **Latency setting**: `--model latency:K` allows K inputs (shifts or rotations) per row of fall; `--model latency:1/K` allows one input, then the piece must fall K rows before the next. Counted in rows, so independent of gravity speed.
- The report adds the median final level and the tetris rate (share of lines cleared by tetrises).

### Results

Seeds 1000–1019, capped at 30,000 lines. Median lines with 95% CI; capped games out of 20.

| Weights | NES rules, `unlimited` | NES, `nes` | NES, `nes-charged` | NES, `latency:1` | NES, `latency:1/2` |
|---|---|---|---|---|---|
| `champion-gen1-tanh` | 400 [195, 606] | 153 [117, 167] | 183 [159, 218] | 237 [163, 437] | 99 [53, 143] |
| gen 0 best (`w1` line 78) | 141 [99, 216] | 123 [90, 169] | 140 [103, 191] | 156 [85, 261] | 108 [48, 130] |
| gen 4 best (`w5` line 78) | 1,908 [669, 3,631] | 191 [190, 193] | 229 [203, 283] | 637 [377, 1,053] | 83 [46, 164] |
| gen 29 best (`w30` line 78) | 269 [221, 524] | 139 [123, 162] | 171 [146, 191] | 155 [76, 221] | 31 [25, 49] |
| `trialanderror` | 116 [72, 149] | 106 [72, 135] | 112 [72, 150] | 101 [68, 138] | 61 [28, 100] |
| Longest game | 8,280 | 208 | 292 | 3,146 | 521 |

No game under NES rules reached 30,000 lines (0/100 in every column, and also with `latency:2` and `latency:1/3`). These games all ended on their own, so a higher cap gives the same games: under NES rules, every existing strategy fails to reach 1M lines.

- **Hold matters most.** With v1 rules and only hold removed (`--rules v1 --no-hold`), the champion drops from capping 30,000 lines to a median of 395 [307, 643]. It was found with hold available, and it does not survive the uniform randomizer's droughts without it.
- **DAS ends games by level 19–29.** With strict DAS, the best genome (gen 4) dies at a median of 191 lines, right as level 19 (2 frames per row) begins, and no game passes 208 lines. With pre-charged DAS the hard ceiling is the kill screen: the longest games are 291–292 lines, within a few lines of level 29 (290 lines). Starting at level 19 with strict DAS, the champion's median is 9 lines.
- **NES scoring does not change play.** None of these evaluators sees the score. Their tetris rates stay at 0–3% under every NES setting, except settings where they die within a few dozen lines. They burn lines one or two at a time, which NES scoring pays poorly.

The latency setting with v1 rules (hold, 24 rows, no levels) separates latency from the NES rules. 30,000-line screen on seeds 1000–1019; then, for every configuration with a capped game, 1,000,000 lines on seeds 1000–1009:

| Weights | Model | 30k: median, capped/20 | 1M: median [95% CI], capped/10 |
|---|---|---|---|
| `champion-gen1-tanh` | `v1` (baseline) | 30,000, 20/20 | 1,000,000 [535,763, 1,000,000], 7/10 |
| `champion-gen1-tanh` | `latency:2` | 30,000, 20/20 | 1,000,000 [1,000,000, 1,000,000], 10/10 |
| `champion-gen1-tanh` | `latency:1` | 30,000, 20/20 | 1,000,000 [1,000,000, 1,000,000], 9/10 |
| `champion-gen1-tanh` | `latency:1/2` | 30,000, 20/20 | 256,860 [82,232, 1,000,000], 2/10 |
| `champion-gen1-tanh` | `latency:1/3` | 8,763, 3/20 | 7,475 [4,830, 21,499], 0/10 |
| gen 4 best | `latency:2` | 30,000, 17/20 | 582,675 [86,112, 1,000,000], 3/10 |
| gen 4 best | `latency:1` | 30,000, 20/20 | 245,764 [166,338, 580,158], 0/10 |
| gen 4 best | `latency:1/2` | 30,000, 12/20 | 50,000 [17,230, 106,858], 0/10 |
| gen 4 best | `latency:1/3` | 1,442, 0/20 | |
| gen 29 best | `latency:2` | 30,000, 11/20 | 37,435 [3,224, 94,596], 0/10 |
| gen 29 best | `latency:1` | 17,257, 6/20 | 16,028 [3,224, 55,449], 0/10 |
| gen 29 best | `latency:1/2` | 3,347, 0/20 | |
| gen 0 best | `latency:2`, `latency:1` | 16,537, 6/20 and 5/20 | 14,032 [3,553, 43,064], 0/10 |
| gen 0 best | `latency:1/2` | 16,536, 5/20 | 11,380 [2,572, 43,064], 0/10 |
| `trialanderror` | any latency | 476–868, 0/20 | |

- Per-row latency (`latency:1`, `latency:2`) does not break the champion. It caps at least as often as with the v1 model, since soft drop lets it tuck under overhangs, which v1's hard-drop planner cannot.
- One input per 2 rows cuts the champion to 2/10 at 1M; one input per 3 rows breaks every strategy (no 1M game, median under 10,000 lines).
- The champion is the only genome that reaches 1M lines in more than a few games under any latency limit.
