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
