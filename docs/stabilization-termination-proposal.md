# Fine-grid stabilization: termination proposal

**For human review, not an accepted policy.** `Desertscapes-Simulation-7xl` supplies evidence for [the `21g` decision](../tasks/code-remediation.md#stabilization-decision-21g). I recommend keeping both fine-grid cases and limiting **how much** gravity moves, not which neighbors qualify or how long the queue may run. The alternative is to reject unsupported geometry before any work. Neither is implemented here. [ADR-002](decisions/0002-terrain-update-model.md) remains in force; serial stays the default.

## Reproducing the two cycles

Use a fresh process per call. Let A = `(2,1)`, B = `(2,2)` and C = `(3,0)`. Save this standalone driver as `pit.cpp` outside the checkout. The derived fixture replaces the default fields; it is not a CLI scenario.

```cpp
#include <cstdio>
#include <string>
#include "desert.h"

struct Pit : DuneSediment {
    explicit Pit(bool sand) {
        nx = ny = 17;
        matterToMove = 0.1f;
        cellSize = sand ? 0.125f : 0.03f;
        box = Box2D(Vector2(0), Vector2(16 * cellSize));
        bedrock = ScalarField2D(nx, ny, box, sand ? 1.0f : 0.1f);
        sediments = vegetation = ScalarField2D(nx, ny, box, 0.0f);
        bedrock.Set(2, 2, 0);
        bedrock.Set(3, 0, 0);
        if (sand) {
            bedrock.Set(2, 1, 0);
            sediments.Set(2, 1, matterToMove);
        }
    }
};

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const bool sand = std::string(argv[1]) == "sand";
    Pit d(sand);
    auto show = [&] {
        Vector2i to[8]; float w[8];
        for (auto p : {Vector2i(2,1), Vector2i(2,2), Vector2i(3,0)}) {
            int n = sand ? d.CheckSedimentFlowRelative(p, 0.6f, to, w)
                         : d.CheckBedrockFlowRelative(p, 2.5f, to, w);
            std::printf("(%d,%d) rock/sand %.9g/%.9g ->", p.x, p.y,
                        d.Bedrock(p.x,p.y), d.Sediment(p.x,p.y));
            for (int i=0; i<n; ++i) std::printf(" (%d,%d):%.9g", to[i].x, to[i].y, w[i]);
            std::puts("");
        }
        std::fflush(stdout);
    };
    show();
    if (sand) d.StabilizeSedimentRelative(2,1);
    else d.StabilizeBedrockRelative(2,1);
    show();
}
```

From the repository root, with `driver` set to the absolute path of `pit.cpp`:

```bash
: "${driver:?Set driver to the absolute path of pit.cpp}"
set -o pipefail
for ref in 3829822 beafe18 31167f9; do
    dir=$(mktemp -d) || exit 1
    git archive "$ref" Code | tar -x -C "$dir" || exit 1
    (cd "$dir" && g++ -std=c++14 -O2 -fopenmp -include cstdint -ICode/Include \
        "$driver" Code/Source/{desert,desert-flow,desert-simulation}.cpp -o pit) || exit 1
    for material in sand rock; do
        rc=0; timeout 5s "$dir/pit" "$material" || rc=$?
        printf '%s %s: %d\n' "$ref" "$material" "$rc"
    done
    rm -rf -- "$dir"
done
```

### Observed on GCC 15.2.0, 2026-12-29

The forced include supplies `uint8_t` for the old exporter; no archived source edits were needed. Both calls start with `(0.1, 0, 0)` at A/B/C in the moving layer. Only A initially has an eligible neighbor among these three sources.

| Source | Eligible from A, in order (normalized weights) | Sand / rock exit | Moving layer at A/B/C on return |
| --- | --- | --- | --- |
| `3829822` | B (0.585786402), C (0.414213568) | 0 / 0 | `(0, 0.0585786402, 0.0414213575)` in each case; no eligible exits at A/B/C |
| `beafe18` | B (1) | 124 / 124 | No return |
| `31167f9` | B (1) | 124 / 124 | No return |

Full-grid checks on the returning runs found only those three cells changed. Summing stored floats in double, sand went from 0.10000000149 to 0.09999999776 with rock fixed at 286; rock went from 28.7000004277 to 28.7000004239 with sand fixed at zero. The old bedrock method returned `false` because it moved material, not because it failed. These are local relaxations, not proof of global repose.

[Gravity flow](../Code/Source/desert-flow.cpp) compares total height for sand (positive sediment required) and rock alone for bedrock. With spacing `h`, the strict threshold on a drop is `T × h × L`, where `L` is 1 or √2. Both pits have `T × h ≈ 0.075` (`0.60 × 0.125` or `2.5 × 0.03`). A drop of 0.1 clears the cardinal threshold but not the diagonal ≈0.106066. The old eligibility test multiplied slope by `L` instead of dividing, admitting C at ≈0.053033. Its split happened to settle both calls. **Do not restore that distance error.**

A timeout is not a post-state. In separate instrumented `31167f9` copies, log the first four transfers immediately after each source debit. For both materials the moving layer alternates `(0, 0.1, 0)` and `(0.1, 0, 0)` twice, with the other layer unchanged. B sees only A downhill; C is not adjacent to B. Sand pops before sending and leaves one pending item. Rock keeps the sender at the front until a no-flow recheck removes it (two entries just after each send). After two sends and the rock recheck the fields and worklist repeat exactly. Neither loop needs random input.

## Where a late guard would fail

Additional diagnostic runs on `31167f9` used fresh processes and the same five-second guard. These are traces, not proposed tests of success.

- **Retained source:** set wind to zero, enable vegetation and set it to 1 at A in the sand pit. Run legacy (`srand(42)`), direct or ordered steps (event-local seed 42, scenario 0, zero-based step, default batch options). All three timed out in step zero. [Transport](../Code/Source/desert-simulation.cpp) already drew a source, shadow and vegetation before this stabilization, even without a lift. The shadow exit can also stabilize. On a depositing path the lift debit, possible abrasion and bounce reptation, single accepted or fallback deposit and final reptation precede source stabilization; destination stabilization follows it. Live writes are immediate.
- **Ordered:** logging worker/owner transfers, the replay branch and owner-side fields showed attempt 200 exceeding the speculative budget, then repeating A ↔ B on the owner. Earlier attempts had committed. The worker overlay was discarded; [replay](../Code/Source/ordered-terrain-access.h) restarts the same identity, reads current terrain plus its private writes, and publishes only on success. Live A still held the grain. Neither a stale nor a budget replay has a real queue limit. A thrown replay leaves earlier commits, no failed-event writes and no end-of-step maintenance. Worker exceptions currently surface after join before that batch commits; `pql` owns the separate stale-error question.
- **Maintenance:** enable abrasion on the rock pit with empty sand. Run `SimulationStepEventLocal(42,0,step)` for steps 0–4. Four returned; the fifth timed out. `EndSimulationStep` had advanced the process-wide counter to five after all 289 attempts. Ascending `StabilizeBedrockAll` reached `(3,2)` ↔ B here, **not** necessarily A first (equal-height sort ties). Earlier transport, including any abrasion in a nonempty case, and earlier maintenance writes could already be live. The RNG step key does not control this counter.

### A hard cutoff also breaks valid work

Two additional standalone controls finished within five seconds on `31167f9` (128², spacing 1, grain 0.125, initially zero sand, background rock 10000):

- **Sand:** carve a descending path starting at rock height 5000, decreasing by one per cell. Traverse rows `i = 1 + 3r`, `r = 0…32`, alternating `j = 1…126` and `126…1`. Connect consecutive rows through the two intervening rows at `j = 127` on the right or `0` on the left. Stabilize one grain at `(1,1)`. Only the next path cell qualifies; the entire grain reached `(97,126)` after 4,221 sends. This is not an isolated test of the speculative enqueue limit: the cell budget can trip first.
- **Rock:** set `(1,1)` to 1027 and `(1,2)` to 0. Stabilizing `(1,1)` left 514.75 and 512.25 respectively: 4,098 full sends between just two cells, ending at equality with the strict slope threshold. Seeing the same cell again does not prove a cycle.

## Preconditions proposed for both options

Require matching square fields with at least two samples per axis, representable flat indices, finite positive grain `g`, finite square box and finite positive stored spacing `h = cellSize`. Require equal physical extents on both axes and identical field/model bounds; test rejection of equal-sized but offset fields because wrapping uses the model box while sampling uses the field box. Check that both axes' generated adjacent coordinates strictly increase and their gaps agree with `h` to a proposed relative `1e-4` for float rounding. Reject a 256×1 box or a translated box with collapsed vertices before work, using the entry boundaries below. The model distances remain `h` and `h√2`; this is not an anisotropic-grid proposal.

Check finite layer inputs and comparison heights **before** using them, including before deciding no flow or nonpositive supply. Validate all rock keys before sorting. Check drops, slope divisions and normalization for overflow, underflow to zero on positive quantities or invalid results; NaN is not evidence of repose. For worker reads use the tracked accessor, not a live scan.

## Option A — recommended for both materials: conservative progress

Retain the strict test, neighbor order and normalized `drop / L` weights. For each nonempty fan-out propose a common debit **`q = min(g, smallest eligible drop / 2)`**. Credit `q × weight` in the existing order and rounding, then debit `q` once. Keep the sand availability gate, recipient FIFO and rock front recheck. Do not add source requeues or claim global relaxation. This limits gravity only, not lift, abrasion or reptation. It retains the existing possibility of a sand debit exceeding a positive sub-grain supply; clamping to supply would be a separate physics decision. Rock has no supply gate.

- In either pit predict `(0.05, 0.05, 0)` after one send. In exact arithmetic even the highest recipient cannot overtake the sender. Where every eligible drop is at least `2g`, amounts stay unchanged. Smaller drops can change subsequent events, including timings and legacy draws; do not infer image parity.
- **Finite-precision progress condition:** before writing, check the actual rounded candidate values using the same arithmetic as publication. Require finite positive weights and `q`, finite results, strict decrease of the source's comparison height and every recipient's new comparison height strictly below the **old** source height. For sand recompute rounded rock plus sand, not just the sand delta. Require **each** recipient's stored moving layer to increase. For example, with rock 1024 above cardinal neighbors 1023.75 and 0, `h = 0.0625` and `g = 0.1`, the smaller credit rounds away even though aggregate mass nearly balances. Fail explicitly rather than drop that credit or label the move stable. Include every consulted layer/cell in speculative dependencies.
- **Why this terminates:** sort the finite vector of comparison heights descending as a proof device only. Each accepted send removes one occurrence of the old source height, introduces none at or above it and leaves all larger entries alone. The vector strictly decreases lexicographically over a finite set of float states. No-flow iterations remove work; each send adds at most eight items. This proves finish or explicit failure for a finite queue seed, not a practical time bound, a global equilibrium or progress of unrelated wind traversal.
- **Proposed checks for `21g`:** on each isolated pit require absolute moving-layer sum drift ≤ `1e-6` (double sums), other layer bitwise unchanged, and A/B/C within `1e-6` of prediction. For long controlled cascades record every paired debit/credit. Propose rejecting a transfer if actual stored gains differ from the stored loss by more than 1% of `q`, or either side differs from `q` by more than 1%; this is a gross-loss guard, not a regression tolerance. For conservation tests bound cumulative absolute residual by the sum of measured weight-normalization, product and storage rounding errors, not a percentage of total terrain. Separate abrasion loss; do not excuse missing reptation credits (`kjv`).

## Option B — reject fine geometry before mutation

Keep fixed grains. As a sufficient **real-arithmetic** screen for each material require `T × h ≥ g` (every eligible drop then strictly exceeds a whole grain). This excludes some harmless inputs and does not by itself handle rounded no-ops; still require the same rounded progress, mass and failure checks. Use the stored model spacing after validating both axes.

- **Boundary:** preflight `StabilizeSedimentRelative`, `StabilizeBedrockRelative` and `StabilizeBedrockAll` before their first transfer; `SimulationStepWorldSpace`, `RunTransportEvent` and `RunOrderedTransport` before any draw or batch; and each of the three public full-step methods before attempt zero. Require sand for transport and rock for abrasion-enabled full steps, even off the fifth step. Check rock before a standalone abrasion-enabled `EndSimulationStep` increments the counter. Return a distinct error (not the rock method's `false`). No writes to either layer, no new commits, no legacy or supplied draws, no phase advance within a rejected boundary. Previously completed calls, including separately invoked transport before an explicit end call, remain intact. Only a wholly rejected unit is safe to resubmit after correcting its inputs; never rerun prior work.
- **Compatibility cost:** both pits fail their respective screen. With `g = 0.1`, minimum spacings are about 0.16667 for sand and 0.04 for rock. The [default constructor](../Code/Source/desert.cpp) uses a 256² radius-one box (≈2/255), so even flat terrain would fail both screens. The box constructor accepts small boxes and consumes legacy draws during initialization; rejecting a later call cannot undo them. The [four CLI scenarios](../Code/Source/main.cpp) use width 256 (≈256/255), passing both screens. Keep construction and queries available, including fixture subclasses that replace geometry. This broad loss of usable inputs is why I prefer A.

## Numerical failure after work starts (either option)

This proposal covers errors detected **in gravity flow and stabilization**, not general transport arithmetic. It assumes valid inputs and finite intermediate results outside that scope. In particular `TransportAttempt` computes wind before checking supply. Overflow in a gradient can invalidate a later hop or `CellInteger` conversion even before gravity starts. Neither the spacing screen nor a gravity check protects that path.

A geometry preflight cannot catch every lossy gravity update. Propose a distinct numerical error with these guarantees:

- Restore the failing standalone call, whole transport attempt (both layers) or whole maintenance pass, retaining earlier completed events. A failed attempt skips maintenance; a failed maintenance pass retains all transport and the advanced phase. Already consumed draws are not rewound. A rolled-back standalone event may be retried only after correcting the cause and restoring its original random inputs (recreate the event stream or reset the supplied source to its saved cursor). Without a restorable stream, including uncheckpointed legacy `rand()`, start a fresh run instead. Never resume or retry a partially executed step on that terrain. Live paths would need recoverable writes, including staging or a transactional contract for caller-supplied accessors. This is **not** a guarantee of today's live adapter. Inject failure after earlier writes to test each boundary.
- Treat a worker's numerical failure as provisional, not an unconditional batch exception. After join, process earlier attempts first. At the failed attempt's turn discard its overlay and re-evaluate once on the owner from the same random identity. For a retained-source stabilization error, if a prior commit drained the source and pre-supply work succeeds, require `NoSediment`. If the error persists, require the exact direct committed prefix, no failed or later writes, and no maintenance. Test both even with an incomplete dependency log. These predictions assume **no competing unrelated worker exception**. Today even a later such exception can abort the batch before its first commit. Mixed-error precedence and any stronger prefix guarantee remain open at `pql`; coordinate before changing worker failure handling.

## Verification and decision requested

1. For each material approve or revise the amount rule, supported geometry, numerical limits and failure boundary. Test both constructors, exact/below/above cardinal and diagonal thresholds, both pits, multi-recipient slopes and long terminating cascades beyond a fixed halo. Use timeouts only as test guards. Check retained-source and depositing paths, forced owner replay with the source **still full**, packed and partial batches, and actual fifth-step maintenance. Assert layer snapshots, earlier commits, draw cursors and shared phase on success and failure. Compare direct and ordered events and both grids exactly at 1/2/4 workers from matched phase and IDs.
2. [Stale-cycle fixture](../tests/ordered-terrain-batches.cpp): its grain is **0.125**, spacing 0.125 and third hole `(2,9)`. Under A, predict a 0.0625 split in stale speculation, then `Validated, Stale` rather than `Validated, OverBudget`: attempt one drains A into `(2,9)`, so the second replays to `NoSediment`. Under B reject before attempt one and replace the stale case on supported geometry. Keep independent read-only conflict and replay-write tests either way.
3. Separately exercise the real cumulative enqueue counter: with one pending item and no cell pressure, accept checks 1–4096 and throw `BudgetExceeded` on 4097 in one speculative attempt. Also force that failure after a private write via a test seam; require overlay discard, one same-ID replay and exact direct results. Retain independent pending/cell limits and an uncapped live/replay cascade. No wall clock, visited-cell shortcut or arbitrary work cap in real relaxation.
4. ADR-002 protects eligibility, weights, order, whole-event replay and failure semantics. A changes the amount and may require live undo bookkeeping incompatible with the direct control; B narrows supported calls. **Require an approved superseding ADR before any conflicting change**, including altered access, ordering or failure guarantees. Do not use this proposal as permission to change physics, worker exception ordering, the serial default or the release gate. `21g` also needs `8vo` and a human decision.
