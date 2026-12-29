# Implementation plan: Simulator correctness and reproducibility

**Proposed for review.** Source: `Code/` review and independent adversarial review of `beafe18` against `3829822` (`origin/main` at review time). The [corrected serial baseline](../docs/serial-simulation-baseline.md) at `ad6c660` is a separate comparison point. This plan complements the [original transport plan](plan.md) and the [tooling plan](tooling-remediation.md); it does not replace either.

## Scope and design constraints

Preserve legacy serial transport as the no-flag default. Keep one event kernel, the direct event-local reference and the ordered opt-in. [ADR-002](../docs/decisions/0002-terrain-update-model.md) governs replay, maintenance and any future promotion. Do not resume the paused benchmark or change `Desertscapes-Simulation-843` as part of this plan.

- **Progress before parallelism.** The corrected diagonal distance can leave just one downhill recipient. Transferring an entire grain can then reverse indefinitely. The speculative budget only discards work; the owner may encounter the same cycle. Keep the correct distance and require a reviewed physical progress rule or explicit pre-mutation rejection. A test timeout is a guard, not a simulation policy.
- **Conservation before changing the model.** Reptation can credit one neighbor half a transfer while debiting the whole amount. Correct the accounting independently of whether to change neighbor ranking. Test controlled transfers, not universal conservation in the presence of abrasion.
- **Respect API boundaries.** A public 4×3 scalar field sampled at the upper corner can address index 14 of 12. Correct stride, inverse and edge calculations without promising rectangular simulation or OBJ support. Keep failure handling distinct from changes to physical behavior.
- **Preserve the original controls.** Compare pristine binaries before instrumentation. On the review host, no-flag Yardangs and Nabkha JPEGs differed between `ad6c660` and `beafe18`; Transverse and Barchan matched. Relinking with per-step checksums made the difference disappear. That result neither identifies a cause nor establishes pristine grid equality. Do not turn historical JPEG identity into a release criterion.

## Stabilization decision (`21g`)

**Maintainer approved 2026-12-29 against `4081a8b`; not yet implemented.** Use [Option A and its numerical and failure safeguards](../docs/stabilization-termination-proposal.md) for both sediment and bedrock. Move `min(grain, smallest eligible drop / 2)` under gravity only. This prevents the two-cell reversal without excluding even flat default-constructor terrain as Option B would. Preserve true-distance eligibility, normalized weights, credit/debit order, the existing sand supply gate (not a supply clamp), FIFO and bedrock front rechecks.

- **Geometry and conservation.** Require matching square fields and model bounds, finite positive grain and spacing, representable indices and strictly increasing coordinates with relative gap error ≤ `1e-4`. Check finite inputs and rounded progress at the source and every recipient. In each isolated pit expect `(0.05, 0.05, 0)` within `1e-6`, moving-layer sum drift ≤ `1e-6` and the other layer bitwise unchanged. Bound cascade residuals by measured rounding errors. Reject a transfer if any two of the total stored gain, stored loss and intended amount differ by more than `1%` of the intended amount. This guard is not a conservation tolerance.
- **Rejection and recovery.** Apply the proposal’s entry-point checks before any writes, commits, draws or phase advance in the affected call, event or full step. Keep earlier work. After correcting geometry, resubmit only the wholly rejected unit. For a later gravity numerical failure restore both layers for the failing call, whole event or maintenance pass. Retain earlier commits and consumed draws. Failed transport skips maintenance; failed maintenance retains transport and the advanced phase. Retry a rolled-back standalone event only after correction and exact draw restoration. Never restart a partial step.
- **Replay.** If a worker reports a gravity numerical error, discard its overlay and re-evaluate that event once on the owner at its turn with the same random identity. Without competing errors, require the direct committed prefix on persistent failure. In [the stale-cycle fixture](../tests/ordered-terrain-batches.cpp) expect `Validated, Stale` then `NoSediment`, not `OverBudget`. Separately test stale replay with a retained source and speculative enqueues 1–4096 versus 4097 with one pending item and no cell pressure. Verify private writes are discarded and replay matches direct execution. Never cap live or replay work.
- **Reptation.** Debit only the sum of shares actually credited. Do not rerank, replace skipped neighbors or redistribute their shares.
- **Legacy comparisons.** [The observed drift](../docs/legacy-output-drift.md) makes `ad6c660` historical context, not a JPEG golden or proof of pristine grid parity. Use fresh same-toolchain controls. Keep unseeded no-flag runs separate from exact direct/ordered comparisons of events and both grids with matched initialization, draws and maintenance phase.

**ADR-002 remains in force.** Preserving eligibility, weights, operation order and whole-event replay does not settle compatibility of new transfer amounts, domain restrictions, live rollback costs or failure handling. Document compatibility before implementation and obtain an approved superseding ADR **before any conflicting change**. Serial remains the default; the release gate is unchanged.

## Task index

Beads owns status, dependencies, estimates, fixtures, likely files, acceptance criteria and verification commands. Use `bd ready --label code-remediation` and `bd show <id>`. **After** lists prerequisite ID suffixes; a dash means no blocker. Rows are ordered within a workstream, not a requirement to serialize independent work.

| Workstream | Bead | Work | After |
|---|---|---|---|
| Controls | `Desertscapes-Simulation-7xl` | Propose a termination rule for both materials | — |
| Controls | `Desertscapes-Simulation-8vo` | Investigate the pristine serial output difference | — |
| **Decision** | `Desertscapes-Simulation-21g` | Obtain human approval for the policy and control limits | 7xl, 8vo |
| Transfers | `Desertscapes-Simulation-k3m` | Prevent sediment oscillation in live and replay paths | 21g |
| Transfers | `Desertscapes-Simulation-bdj` | Prevent bedrock oscillation during maintenance | 21g |
| Transfers | `Desertscapes-Simulation-kjv` | Conserve mixed-range reptation transfers | 21g |
| **Checkpoint** | `Desertscapes-Simulation-h9u` | Review integrated progress, mass and maintenance evidence | k3m, bdj, kjv |
| Boundaries | `Desertscapes-Simulation-t92` | Correct rectangular field indexing and sampling | — |
| Boundaries | `Desertscapes-Simulation-8ep` | Guarantee wind-shadow progress at large offsets | — |
| Boundaries | `Desertscapes-Simulation-pql` | Characterize stale speculative exceptions versus replay failure | — |
| **Checkpoint** | `Desertscapes-Simulation-rpf` | Review field safety and event failure boundaries | t92, 8ep, pql |
| Export | `Desertscapes-Simulation-qrp` | Define finite zero-range JPEG output | — |
| Export | `Desertscapes-Simulation-8yh` | Surface failed JPEG and OBJ writes to callers | qrp |
| **Simulator checkpoint** | `Desertscapes-Simulation-km2` | Verify the integrated release build and four scenarios | h9u, rpf, 8yh |

## Coordination and evidence

Start the two controls together, using pinned revisions. Field safety, shadow traversal, exception characterization and exporter work can proceed separately once the plan is approved. Coordinate edits to `desert-flow.cpp`, `desert-simulation.cpp` and `tests/Makefile`; use isolated worktrees and rerun shared fixtures after integration. The field checkpoint feeds the contributor guide (`b5v`); the simulator checkpoint feeds the [joint review](tooling-remediation.md#joint-review) (`1mu`).

## Integration checks

For behavior changes, demonstrate the failure under a bounded test first. Run `make -C tests` and build with `make -C G++` in a new worktree, or run `make -C G++ clean && make -C G++` in a disposable checkout. Clean Git status alone does not exclude ignored objects or binaries.

At each integration checkpoint, record the clean revision and the pre-remediation comparison base with `git rev-parse HEAD beafe18`. From the repository root run `bash scripts/check-cpp.sh beafe18` to include committed C++ changes. The no-argument form compares against `HEAD` and is for working-tree changes only. If history changes, verify and record an equivalent pre-remediation ancestor rather than silently narrowing the comparison.

At `km2`, run the newly built executable without flags from an empty output directory:

```bash
simulator="$PWD/G++/Out/Desertscape"
out=$(mktemp -d) && (cd -- "$out" && timeout 15m "$simulator")
```

Require a zero exit before decoding all four images in `$out`. Compare both terrain layers on matched direct/ordered fixtures. Record the configuration, results and limitations in Beads. These checks are not a full race qualification or benchmark.

## Decisions still open

`pql` still covers unrelated speculative exceptions and mixed-error precedence; the gravity decision does not settle those cases. The first pristine terrain divergence and the cause of the legacy output difference remain unproven. Neither limitation authorizes a model or API change.
