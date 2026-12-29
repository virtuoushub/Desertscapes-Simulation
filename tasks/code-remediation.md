# Implementation plan: Simulator correctness and reproducibility

**Proposed for review.** Source: `Code/` review and independent adversarial review of `beafe18` against `3829822` (`origin/main` at review time). The [corrected serial baseline](../docs/serial-simulation-baseline.md) at `ad6c660` is a separate comparison point. This plan complements the [original transport plan](plan.md) and the [tooling plan](tooling-remediation.md); it does not replace either.

## Scope and design constraints

Preserve legacy serial transport as the no-flag default. Keep one event kernel, the direct event-local reference and the ordered opt-in. [ADR-002](../docs/decisions/0002-terrain-update-model.md) governs replay, maintenance and any future promotion. Do not resume the paused benchmark or change `Desertscapes-Simulation-843` as part of this plan.

- **Progress before parallelism.** The corrected diagonal distance can leave just one downhill recipient. Transferring an entire grain can then reverse indefinitely. The speculative budget only discards work; the owner may encounter the same cycle. Keep the correct distance and require a reviewed physical progress rule or explicit pre-mutation rejection. A test timeout is a guard, not a simulation policy.
- **Conservation before changing the model.** Reptation can credit one neighbor half a transfer while debiting the whole amount. Correct the accounting independently of whether to change neighbor ranking. Test controlled transfers, not universal conservation in the presence of abrasion.
- **Respect API boundaries.** A public 4×3 scalar field sampled at the upper corner can address index 14 of 12. Correct stride, inverse and edge calculations without promising rectangular simulation or OBJ support. Keep failure handling distinct from changes to physical behavior.
- **Preserve the original controls.** Compare pristine binaries before instrumentation. On the review host, no-flag Yardangs and Nabkha JPEGs differed between `ad6c660` and `beafe18`; Transverse and Barchan matched. Relinking with per-step checksums made the difference disappear. That result neither identifies a cause nor establishes pristine grid equality. Do not turn historical JPEG identity into a release criterion.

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

For behavior changes, first demonstrate the failure under a bounded test, then run `make -C tests` and a fresh `make -C G++`. Record the exact revision, test configuration, observed results and limitations in Beads. At integration run `bash scripts/check-cpp.sh`, decode all four no-flag images in an empty output directory and compare both terrain layers on matched direct/ordered fixtures. These checks are not a full race qualification or benchmark.

## Decisions still open

Which progress or rejection rule is valid for fine grids, including existing constructors? Should an exception on a path that becomes stale abort the batch or be reconsidered in commit order? What evidence can isolate the legacy difference without changing the executable under test? Record answers or explicit limitations at the relevant checkpoints. Do not treat a missing answer as approval for a model or API change.
