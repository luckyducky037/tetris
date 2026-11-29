# Legacy (v1) benchmark

A headless replica of the original `src/engine.cpp` main loop in AI mode, used to measure v1 weights
and to serve as the baseline that v2 must beat.

Faithful to v1: one key per loop iteration, gravity every 2nd iteration, same scoring, hold rules,
spawn positions and game-over check. Only SFML/rendering is removed, and the piece RNG is a seeded
`mt19937`, so every game is reproducible (seed = 1000 + game index).

`ai_switchable.h` is a copy of `src/ai.h` with one change: a global `g_use_tanh` flag so the
"no-activation" weights can be evaluated. `src/` itself is untouched.

## Build and run

```bash
g++ -std=c++17 -O2 -pthread -w bench.cpp -o bench
# usage: bench <tanh 0|1> <games> <line_cap>   (reads "label<TAB>30 weights" lines from stdin)
./bench 1 10 30000 < tanh_candidates.tsv
printf "champion\t%s\n" "$(cat ../../weights/best/champion-gen1-tanh.txt)" | ./bench 1 10 30000
```

## How the champion was found

`src/train.cpp` never saved scores, but each generation file encodes them through its ordering.
With population $N = 100$: the bottom 40% are dropped, ranks 41–90 are written once (mutated), and
the top 10% are written in ascending fitness as triples (unmutated original, mutant, mutant).
So line $50 + 3 \cdot 9 + 1 = 78$ of `weights/tanh-t1/w{g}.txt` is the unmutated best genome of
generation $g-1$. `tanh_candidates.tsv` lists line 78 of `w1` … `w36`.

## Results (2026-11-28)

Screen: 4 games each, capped at 3,000 lines. Top candidates then re-run with 10 games, capped at 30,000.

| Weights | Mean lines (10 games, cap 30,000) | Median | Min | Capped |
|---|---|---|---|---|
| `tanh-t1/w2.txt` line 78, best of gen 1 → `weights/best/champion-gen1-tanh.txt` | **30,000** | 30,000 | 30,000 | 10/10 |
| `tanh-t1/w1.txt` line 78, best of gen 0 | 20,357 | 21,968 | 2,101 | 2/10 |
| `tanh-t1/w5.txt` line 78, best of gen 4 | 17,163 | 24,308 | 597 | 3/10 |
| `tanh-t1/w30.txt` line 78, best of gen 29 | 3,100 | 3,427 | 400 | 0/10 |
| `best/trialanderror.txt` (hand-tuned) | 1,162 | 1,269 | 28 | 0/10 |
| `best/1121220 (no-activation).txt`, tanh off | ~131 (4 games, screen only) | | | |

Takeaways:

- The best genomes are from generations 0–1, essentially lucky random initialisations; later
  generations get worse (screen means trend from ~3,000 down to a few hundred).
- Cause: every genome in a generation was scored on **one shared piece sequence**. Lines cleared
  is extremely high-variance from game to game, so selection fitted one sequence's luck
  (the "miracle shot, then overfit" behaviour).
- The no-activation weights were likely trained against an older version of the network inputs,
  so their score here probably isn't representative.
- Update (v2 port, see [`../README.md`](../README.md)): with the same weights and seeds, v2 plays
  the champion and gen 0 identically to this harness, but gen 4 and gen 29 do much better
  (gen 29: 14,385 vs 2,985 mean lines). v1 runs its plan one key per frame under gravity, so on
  tall stacks moves get blocked and pieces land where the planner never chose. Part of the
  later-generation drop above is this executor, not the weights.
