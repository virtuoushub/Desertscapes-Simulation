# Implementation plan: Simulator correctness and reproducibility

**Proposed for review.** Source: `Code/` review and independent adversarial review of `beafe18` against `3829822` (`origin/main` at review time). The [corrected serial baseline](../docs/serial-simulation-baseline.md) at `ad6c660` is a separate comparison point. This plan complements the [original transport plan](plan.md) and the [tooling plan](tooling-remediation.md); it does not replace either.

## Scope and design constraints

Preserve legacy serial transport as the no-flag default. Keep one event kernel, the direct event-local reference and the ordered opt-in. [ADR-002](../docs/decisions/0002-terrain-update-model.md) governs replay, maintenance and any future promotion. Do not resume the paused benchmark or change `Desertscapes-Simulation-843` as part of this plan.

- **Progress before parallelism.** The corrected diagonal distance can leave just one downhill recipient. Transferring an entire grain can then reverse indefinitely. The speculative budget only discards work; the owner may encounter the same cycle. Keep the correct distance and require a reviewed physical progress rule or explicit pre-mutation rejection. A test timeout is a guard, not a simulation policy.
- **Conservation before changing the model.** Reptation can credit one neighbor half a transfer while debiting the whole amount. Correct the accounting independently of whether to change neighbor ranking. Test controlled transfers, not universal conservation in the presence of abrasion.
- **Respect API boundaries.** A public 4×3 scalar field sampled at the upper corner can address index 14 of 12. Correct stride, inverse and edge calculations without promising rectangular simulation or OBJ support. Keep failure handling distinct from changes to physical behavior.
- **Preserve the original controls.** Compare pristine binaries before instrumentation. On the review host, no-flag Yardangs and Nabkha JPEGs differed between `ad6c660` and `beafe18`; Transverse and Barchan matched. Relinking with per-step checksums made the difference disappear. That result neither identifies a cause nor establishes pristine grid equality. Do not turn historical JPEG identity into a release criterion.

## Stabilization decision (`21g`)

Before approving either material’s rule, the maintainer must record two decisions:

1. **Where does rejection take effect?** If a geometry is unsupported, specify whether the guarantee covers a standalone stabilization call, a whole event or a whole step. A guard at stabilization entry can run after a sand debit or deposit, or after the fifth-step counter advances. For each affected entry point, specify and test what may change in both layers, earlier commits, RNG state and maintenance phase, and whether retry is safe. Under ADR-002, never restart a partially committed step on that terrain.
2. **What must the stale-cycle test prove?** [The existing fixture](../tests/ordered-terrain-batches.cpp) expects `OverBudget` because speculation cycles. A progress rule may end that cycle; rejecting the geometry may prevent the attempt entirely. Record the expected outcome of `StaleStabilizationCycleRunsOutOfWorkBudget` under the chosen rule. Keep independent tests for stale replay and for exceeding the cumulative speculative enqueue limit with a small pending queue. Neither limit applies to live stabilization or owner replay.

Check the rule against ADR-002’s flow eligibility, weights, operation order and failure guarantees. If any must change, obtain approval for a superseding ADR before implementing the conflicting behavior. Record the rationale even if the existing contract suffices.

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

Which progress or rejection rule is valid for fine grids, including existing constructors? Should an exception on a path that becomes stale abort the batch or be reconsidered in commit order? What evidence can isolate the legacy difference without changing the executable under test? Record answers or explicit limitations at the relevant checkpoints. Do not treat a missing answer as approval for a model or API change.
