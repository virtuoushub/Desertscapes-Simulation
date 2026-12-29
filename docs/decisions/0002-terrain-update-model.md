# ADR-002: Keep serial transport as the default; trial ordered snapshot batches

## Status

Proposed — awaiting maintainer review (`Desertscapes-Simulation-woh`). No production change is part of this decision.

## Context

The corrected [serial baseline](../serial-simulation-baseline.md) runs 1,500 steps over the four default 256 × 256 scenarios in one process. Its recorded 79.901 s is a reference run, not a speedup target by itself. The former worker loop allowed ordinary reads to overlap writes to both terrain layers. Protecting individual increments does not make a lift, a landing, or a stabilization queue one consistent event.

The proposed contract is **ordered event semantics**: given the same initial state and per-attempt random inputs, the candidate must commit the same events and produce the same terrain as its serial reference, in attempt order, regardless of worker count. Batching must not silently change the simulation into a synchronous model where all hops see the start-of-batch terrain.

## Decision

Keep the current serial engine and public API as the default. If this proposal is accepted, trial **optimistic ordered batches** behind an explicit opt-in, not as a default change:

1. The owner takes an immutable snapshot of the two terrain layers for a bounded batch of attempts. Workers evaluate a **whole** attempt from that snapshot plus their own private writes, including any stabilization it triggers. Workers never read or write the live fields. Tasks share only immutable configuration, vegetation, and geometry.
2. Each worker records its attempt ID, layer-specific external reads, and final writes. Every cell that influences a decision is a dependency, not just cells that receive material. This includes both layers of a height sample, all bilinear corners and gradient neighbors read, and cells visited through secondary flows. An attempt reads its own writes. Record write targets too, including any that are written without first being read. Keep a checked path for terrain access; untracked direct array reads or writes invalidate the model.
3. Join all workers before commit. The owner commits in attempt order, checking the entire read/write set against cells written by earlier commits in the same batch, keyed by `(layer, cell)`. Apply the whole overlay once if there is no intersection. If there is an intersection or the speculation exceeded its scratch budget, discard the whole overlay and run that event once on the current live terrain before moving on. Record replay writes too. There are no concurrent live writers, partial commits, retries on different random draws, or artificial limits on the real stabilization queue.
4. The owner runs maintenance once after all `nx × ny` attempts are committed, with the existing every-fifth-step abrasion cadence. Callers must not step another terrain concurrently, mutate configuration, export, or query the live terrain while it is stepping. The existing maintenance counter is function-static across instances, and the legacy RNG is process-global; this proposal does not add support for concurrent callers.

### Access inventory

Source: [transport and maintenance](../../Code/Source/desert-simulation.cpp), [gravity flow](../../Code/Source/desert-flow.cpp), [terrain API](../../Code/Include/desert.h), and [field sampling and RNG](../../Code/Include/basics.h).

| Path | Reads and writes to account for |
| --- | --- |
| Start, wind, and lift | RNG chooses source and gate draws. The source sediment, gradient stencil, combined height samples along the wrapped shadow ray, and optional vegetation can prevent a lift. A rejected lift can still stabilize sediment. An accepted lift debits its source. |
| Saltation, abrasion, and deposition | Each hop reads wind and wrapped geometry, the current gradient and shadow samples, the destination sediment, and vegetation as applicable. Abrasion can debit bedrock at the destination; its noise table is read-only. Later decisions in that attempt must see the updated bedrock. Deposit once on acceptance or once at the last cell on exhaustion. |
| Reptation and sediment stabilization | Read both layers for neighbor eligibility and flow weights. Write source and neighbor sediment. Gravity stabilization can grow a queue beyond the hop path, so source/destination locks or a fixed tile halo are not sufficient. Include early shadow/vegetation stabilization, per-rejection and final reptation, and both final slope checks. |
| Bedrock maintenance | The owner reads bedrock across the whole grid to order cells, then reads and redistributes bedrock through its own evolving queues. Keep sorting and relaxation outside all worker batches; no worker evaluates against terrain that maintenance is changing. |
| Initialization, settings, queries, and export | Constructors initialize the fields and consume legacy RNG draws. Mode setters are owner-only outside stepping. `Height`, `Bedrock`, `Sediment`, OBJ gradients, and JPEG extrema and pixels read live state only between steps; do not expose a half-applied event. |

### Semantics and invariants

- The candidate and its serial reference use a documented event-local random stream keyed by seed, scenario, step, and attempt ID. Replays restart that event's stream from its beginning, even if a changed terrain decision consumes a different number of draws. Never use shared `rand()` in workers. Use identical initial terrain in candidate and reference comparisons. This is not a promise of the same libc random sequence or JPEG bytes as the legacy default.
- Within an event, keep the current hop limit, wrapping, draw thresholds, abrasion behavior, flow eligibility and weights, and operation order. A successful lift must lead to exactly one deposit; paired sediment transfers conserve mass up to floating-point rounding on controlled abrasion-free fixtures. Track bedrock loss from abrasion separately. Do not assert universal nonnegative heights or global mass conservation beyond the current model.
- A candidate run at different worker counts must match the candidate's serial reference in event results, both full terrain grids, and maintenance boundaries on the same build and scripted inputs. Check exact equality on deterministic fixtures; do not use a toleranced image comparison to excuse changed event ordering. The legacy serial implementation stays available as the fallback.

## Alternatives considered

- **One mutex around each whole event.** Covers the reads and writes if all terrain access and maintenance obey it, but the critical section is almost the whole workload. Lock-acquisition order would also change event order unless commits were explicitly ordered, which removes the expected speedup. Use serial as the reference instead of shipping a threaded mutex wrapper.
- **Apply all proposals computed from a frozen snapshot, or tile ownership with a fixed halo.** Unchecked snapshot deltas can double-spend the same source or make landings against stale terrain. Tiles require cross-tile coordination for wrapped wind-shadow rays, multi-hop travel, and cascading stabilization; a fixed halo cannot account for arbitrary queues. A true staged model could be valid with different simulation semantics, but those semantics are not accepted here.
- **Validated ordered snapshots (recommended for a trial).** Makes overlapping evaluation possible without live sharing and retains event ordering. Its likely costs are snapshot copying, logging and checking reads, serial commit, and replays. These may cost more than they save, especially in the abrasion-heavy scenario; measure before changing the default.

## Verification and release gate

- Use a test-only scripted fixture with two attempts on distinct workers. Start from a shared source and prescribe a wrapped destination; make the first attempt change a cell that the second reads. Use a barrier with a bounded wait after team-size verification so both attempts reach an instrumented pre-read checkpoint in the same batch. Assert two worker IDs, overlapping evaluation windows, an actual read/write-set intersection, one ordered stale-event replay, and no duplicate debit or deposit. Include a disjoint pair that commits without replay. Add fixtures for a shadow dependency through a bilinear corner, abrasion affecting a later decision, and a stabilization queue reaching beyond its first neighbors. Compare the grids to the serial reference and assert maintenance starts only after workers join and all attempts commit, including the fifth-step abrasion case. Missing workers or a timed-out barrier are not a passing concurrency test.
- Before any default change, require focused regressions, a fresh GNU Make build, all four default scenarios with valid 256 × 256 JPEGs, a source review for complete access tracking, and a qualified Clang/Archer run that actually exercises the overlapping fixture. The [current serial probe](../threadsanitizer-incident-analysis.md#rerun-the-check) does not count as parallel evidence.
- Benchmark all four scenarios at the baseline resolution and step counts with release builds on the same machine and fixed seed per paired run. Interleave at least seven runs per mode: legacy serial, event-local serial reference, and the candidate with two observed workers. Include initialization, snapshot/replay costs, maintenance and JPEG export in total wall time; also capture scenario times, attempted and replayed events, and peak memory. Require a **median total time at least 1.25× faster than the event-local serial reference** and at least **1.25× faster than the remeasured legacy serial baseline** (candidate median ≤ 80% of each), with no individual scenario median more than 10% slower than either serial control. Compare valid outputs, and use the event-local reference to confirm equivalent work; do not benchmark instrumented builds or compare against the lone historical timing.
- Rollback is to omit the candidate opt-in and start a fresh serial run. Keep the serial engine and output format intact. Do not attempt to rerun a partially committed step through the legacy engine. If any correctness, race, or performance gate fails, keep serial as the default and record the result rather than weakening the gate.

## Consequences and follow-ups

If approved, split the prototype before starting it: first extract the whole-event terrain-access and event-RNG seam with the serial reference tests; then add bounded snapshot/evaluate/validate/replay batches and deliberate-overlap fixtures. Keep both slices blocked on this decision. `Desertscapes-Simulation-843` remains the separate release gate and must depend on both slices if they proceed. If the trial is rejected or misses the gates, retain serial transport and record why instead of restoring the old dispatch.
