# Offline review of Codespaces lifecycle evidence

**Verdict: pass for the offline checks only.** On 2026-12-29, `Desertscapes-Simulation-c70` reviewed `1e2ec7334738a398cc79d64fa117deca1778e518`, including the managed Doctor check (`rkm`) and executable comparison (`7hv`). No workspace was created, rebuilt, stopped or started. This review does not authorize a hosted run.

## What the fixtures proved

| Evidence supplied | Observed result |
| --- | --- |
| Fresh `devcontainer up`, creation hook, link, managed startup, successful outcome and zero exit | Create passed. An unchanged restart passed without the creation hook or link. |
| A second `up` before the remaining tool checks, outcome or exit | Both modes rejected the split log. An unrelated command could neither finish a partial run nor invalidate a completed one. |
| OpenMP alone, a missing or failed managed check, stale evidence, a pending exit, or `postCreateCommand` on restart | Rejected. Standalone Doctor still passed with the system-tool fixtures. |
| In-place edit, replacement with different bytes, or byte-identical replacement, all with preserved mtime | Restart rejected the changed executable. A changed device returned `2` (inconclusive) without polling to timeout. |
| Malformed, truncated or reordered snapshot fields | Each returned `2` before the simulated stop. Injecting the same three faults into the forwarded argument reached the verifier and returned `2` there. |

The [direct tests](../tests/bash/codespace-lifecycle-evidence.bats) run the real log parser for creation and restart. In the [runner tests](../tests/bash/codespace-smoke.bats), the [local `gh` substitute](../tests/bash/fixtures/codespace-gh) stubs the create check. It does **not** stub the restart check. It runs the [snapshot producer](../scripts/check-codespace-lifecycle.sh) from stdin against a temporary executable. The [runner](../scripts/check-codespace.sh) validates the tagged device, inode, mtime, birth time and SHA-256 fields plus a separate timestamp line. The fixture redirects the log path and passes the serialized restart arguments to the actual verifier. The two fault locations distinguish a rejected producer response from a rejected verifier argument.

[Doctor](../.devcontainer/doctor.sh) and the [Docker restart test](../tests/integration/devcontainer-lifecycle.bats) agree on the OpenMP probe and `OK: <tool> (mise):` markers for `node`, `pi`, `rg` and `fd`. Docker also rejects a repeated creation hook. The [offline Doctor test](../tests/bash/devcontainer.bats) feeds output from both Doctor modes to the verifier. Docker expectations were inspected, not executed.

## Reproduce the sensitivity checks

At the reviewed revision, `bats tests/bash` passed all 52 tests (Bats 1.13.0). `shellcheck scripts/check-codespace*.sh .devcontainer/doctor.sh` passed (ShellCheck 0.11.0). A fresh `release64` build also produced a readable executable snapshot.

For each row below, export a **separate** copy with `git archive 1e2ec73 scripts tests/bash` and extract it in an empty temporary directory. Change only `scripts/check-codespace-lifecycle.sh` in that copy. From the copy run `bats --print-output-on-failure tests/bash/codespace-{lifecycle-evidence,smoke}.bats` in Bash. A nonzero exit alone is not sufficient: check that the verifier printed a false `PASS` at the intended rejection assertions.

| Deliberate defect | Observed result in 37 focused tests |
| --- | --- |
| In the `devcontainer up` rule, insert `if (stage == "tools" \|\| stage == "exit") next` before `from = stamp`. | Exactly one test failed: `a later devcontainer up cannot supply the outcome or managed checks`. The verifier accepted the mixed create log. |
| In the restart comparison, remove the inode and birth-time inequalities, retaining the device guard, mtime and digest checks. | Exactly three tests failed: byte-identical replacement in the direct and SSH fixtures, plus unlink/recreate. Unchanged restart still passed and an in-place edit was still detected. The unlink test does not force inode reuse. |

As a separate check, synthetic CRLF logs for the fresh release binary inserted a second `up` before `rg`, before `Outcome: success`, or before the zero exit. In both modes the original rejected all three (status `1`), while the invocation mutant accepted all three (`0`). Complete logs passed and system-only logs failed with either verifier.

## Reviewer sign-off and limits

Two independent read-only Pi reviews (GPT-6.2 Sol and GPT-6.3 Astra, both at high reasoning) approved the offline checkpoint for `1e2ec73` after inspecting the scripts, fixtures, mutation patches and recorded results. These were evidence reviews, not independent test executions or human approval for hosted operations.

The fixtures assume the hosted UTC log format, SSH argument and exit-status forwarding, and stable, comparable filesystem identity across a restart. A remount can change the device number; absent birth time is inconclusive. Two snapshots cannot distinguish a replacement reproducing every field. No hosted permissions, provisioning, persistence or actual SSH behavior were verified.
