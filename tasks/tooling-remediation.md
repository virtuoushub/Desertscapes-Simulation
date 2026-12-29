# Implementation plan: Build, lifecycle verification and contributor guidance

**Proposed for review.** Source: independent tooling review of `beafe18` against `3829822` and its adversarial review. This plan coordinates with [simulator remediation](code-remediation.md) while keeping the [existing transport plan](plan.md) separate.

## Scope and design constraints

Make successful checks mean what they claim. The highest priority is evidence that can incorrectly pass: a synthetic hosted log combined Doctor output from one invocation with success from another, without any managed-tool checks. A different executable with the same whole-second mtime also passed restart verification. Neither result says a real hosted restart failed.

- **Bind evidence to one run.** Require successful managed-tool checks in the relevant `devcontainer up` invocation. A bare OpenMP marker or generic Doctor success is insufficient. Preserve the offline, non-mise Doctor path for system checks. Docker restart testing already checks the four managed tools; it is not hosted evidence.
- **Check identity and content.** Require a regular executable before and after restart. Compare a content digest and file identity independent of mtime (for example, device and inode if stable across restart). A byte-identical replacement can preserve both mtime and digest; an in-place edit can preserve identity. If the filesystem cannot supply comparable identity evidence, report the check as inconclusive rather than claiming no replacement.
- **Keep checks distinct.** Application builds do not run C++ assertions. Add the focused suite to ordinary CI, not an implicit hosted sanitizer workflow. A classifier self-test, serial probe and qualified overlapping ordered run answer different questions.
- **Preserve decision history.** [ADR-001](../docs/decisions/0001-defer-yarn-apt-repair.md) still conditions hook activation on fresh hosted evidence. The [incident record](../docs/codespaces-incident-analysis.md) describes a rebuild and a denied API stop; a separate Bead mentions a UI restart. Reconcile dates, exact refs and authority before updating the decision. Do not convert historical success into proof for the locked toolchain.

## Task index

Beads owns status, dependencies, estimates, likely files, acceptance criteria and verification commands. Use `bd ready --label tooling-remediation` and `bd show <id>`. **After** lists prerequisite ID suffixes; a dash means no blocker. The lifecycle and build workstreams can start independently after approval.

| Workstream | Bead | Work | After |
|---|---|---|---|
| Lifecycle | `Desertscapes-Simulation-rkm` | Require managed Doctor success within one invocation | — |
| Lifecycle | `Desertscapes-Simulation-7hv` | Reject executable replacement even with preserved mtime | rkm |
| **Checkpoint** | `Desertscapes-Simulation-c70` | Review positive, negative and mutation fixtures offline | 7hv |
| Build | `Desertscapes-Simulation-5ka` | Run `make -C tests` in routine CI | — |
| Build | `Desertscapes-Simulation-b6z` | Make clean builds independent of Make target order | — |
| Build | `Desertscapes-Simulation-7f8` | Handle spaced temporary paths in C++ quality checks | — |
| **Checkpoint** | `Desertscapes-Simulation-poa` | Verify build controls and reconcile sanitizer coverage with 843 | 5ka, b6z, 7f8 |
| Guidance | `Desertscapes-Simulation-b5v` | Point contributors to the actual CLI and event kernel | rpf (simulator) |
| Decisions | `Desertscapes-Simulation-2ex` | Reconcile ADR-001 with the enabled hooks and evidence | — |
| **Joint checkpoint** | `Desertscapes-Simulation-1mu` | Review the two plans on one integrated revision | c70, poa, b5v, 2ex, km2 (simulator) |

Sequence the two lifecycle fixes because they share the verifier and fixtures. For `7hv`, test the full snapshot handoff offline: substitute local transport for SSH, run the actual snapshot producer against a temporary executable and pass the runner’s serialized arguments to the actual verifier. At `c70`, require an unchanged file to pass and malformed, truncated or reordered fields to fail. Also reject changed bytes with preserved mtime and a byte-identical replacement with a different identity. Canned snapshots and call-order assertions alone cannot detect mismatched field order or encoding.

The build tasks are independent but must also work together: test a clean parallel build and custom evidence paths, not just incremental compilation. Coordinate README edits. The contributor guide (`b5v`) waits for the [field and event checkpoint](code-remediation.md#task-index), which can finish before `21g`. Document only implemented behavior. At `1mu`, recheck supported geometries, rejection boundaries and retry guidance against the approved policy and the integrated code, even if the guide was already reviewed.

## Existing work and authorization

The following are references, not new blockers. Check their current status with `bd show`; do not claim, resume, close or duplicate them from this plan.

| Bead | Separate responsibility |
|---|---|
| `Desertscapes-Simulation-4he` | Read-only handoff and caller/target preflight |
| `Desertscapes-Simulation-xtf` | Verify locked tools on the exact hosted revision, including restart |
| `Desertscapes-Simulation-0dw` | Verify authorized API stop/start on a dedicated test target |
| `Desertscapes-Simulation-843` | Ordered race qualification and parallel release decision under [ADR-002](../docs/decisions/0002-terrain-update-model.md) |
| `Desertscapes-Simulation-fp4` | Optional, deferred manual race workflow |

Use offline fixtures for this plan. Real creation, rebuild or stop/start requires separate authorization and an appropriate target. Never stop the workspace hosting the session. Read access is not lifecycle-write permission; do not expand token scope or inspect provider credentials. If hosted evidence is unavailable, document the gap rather than inventing approval. Review the unmerged `docs/parallel-transport-gate` work before proposing any additional sanitizer changes; do not count its results as checks on this branch.

## Joint review

`bd dep tree Desertscapes-Simulation-1mu` shows both tracks. At `poa` and `1mu`, follow the [integration checks](code-remediation.md#integration-checks): record `git rev-parse HEAD beafe18`, build from fresh outputs and run `bash scripts/check-cpp.sh beafe18`. Without an explicit base, formatting compares a clean checkout against itself.

At `1mu`, reconcile the build, focused C++, offline Bash, Python geometry, analyzer and simulator smoke evidence on one clean, named revision. Keep local results separate from hosted runs and require explicit human disposition of remaining risks. No checkpoint grants Git delivery, Beads sync, hosted operations or permission to change the default engine.
