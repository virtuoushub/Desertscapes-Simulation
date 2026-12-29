# Codespaces creation and bootstrap failures — 2026-12-28

[Documentation and contents](../README.md#documentation-and-contents) · [ADR-001: Defer Yarn APT repair](decisions/0001-defer-yarn-apt-repair.md)

**Status:** Manual provisioning, the simulator build, and the toolchain check passed in the existing Codespace. A fresh Codespace opened with the hooks disabled, but bootstrap reproduced the Yarn signature failure. The original creation failure is unexplained. The Ubuntu 26.04 follow-up below records the recovery and lifecycle verification.

## What happened

| Evidence | What it establishes |
| --- | --- |
| At 19:39:12 UTC, the creation log printed `Cloning...` and then `Container creation failed.` No underlying clone error or bootstrap output was recorded. The later recovery-container invocation included `--skip-post-create`. | The original failure occurred during the logged cloning phase. This log does not tie the failure to bootstrap or identify the cause. |
| Running `.devcontainer/bootstrap.sh` manually on the Ubuntu 20.04 (Focal) Codespace returned APT exit `100`. APT could not verify the inherited Yarn repository: `NO_PUBKEY 62D54FD4003F6525`. The GitHub CLI repository was reached without a signature error. | The failing bootstrap step was `apt-get update`, not GitHub CLI setup. [Thanos #9162](https://github.com/thanos-io/thanos/issues/9162) reports the same Yarn error in another Codespace; it does not establish a platform-wide outage. |
| Once the unused Yarn source was no longer queried, `apt-get update` completed. The next manual run still returned `100`: `Unable to locate package shfmt`. A simulated APT install resolved the remaining packages without `shfmt`. | The enabled Focal repositories did not provide `shfmt`. Fixing the Yarn source alone was not sufficient. |
| APT installed the other tools, Go installed `shfmt` v3.11.0, `make -C G++` succeeded, and `.devcontainer/doctor.sh` passed, including its C++14/OpenMP compile, link, and run probe. | The workaround restored the existing Codespace's toolchain. It did not verify fresh creation on the configured image. |

Two shell errors were separate from the incident: attempting to run the text log returned `126`, and spaces after a backslash broke a pasted multiline command. The log should be opened as text; the reproduction command below is on one line.

## Changes and safeguards

- `9f6860f` paused the `postCreateCommand` and `postStartCommand` hooks so the scripts can be tested manually.
- `0b95fe2` made bootstrap stop with guidance on APT update failures and use a pinned Go fallback when APT does not provide `shfmt`. It does not disable inherited sources or bypass signature verification. If Yarn is needed, repair its source using the publisher's instructions; otherwise it can be disabled in the affected container.
- `bats tests/bash` covers the Yarn and Focal regressions, bootstrap and doctor with command fixtures, and seeded path fuzz cases. The [Bash CI workflow](../.github/workflows/bash-tests.yml) also exercises real provisioning in a clean Ubuntu 24.04 container. The equivalent Docker check passed locally, but Ubuntu 24.04 is not the configured Codespaces image (`mcr.microsoft.com/devcontainers/universal:2`).

## Fresh Codespace follow-up

`redesigned-parakeet-gr5ppg7w4qcp75q` on revision `1d7af41` was first observed `Provisioning` at 22:33:44 UTC and first observed `Available` at 22:41:26 UTC on December 28: **7m42s between observations**, not a measurement from creation request to readiness. Bootstrap exited `100` on the same Yarn key error; doctor exited `1` for missing tools but passed its OpenMP probe; Bats exited `127` because it had not been installed. Creation success is not provisioning success.

From a machine with authenticated `gh` and SSH, create a Codespace on the pushed branch and pass its name to the smoke runner. Use the name shown by `gh codespace list` if you created it in the browser.

```bash
gh codespace create --repo virtuoushub/Desertscapes-Simulation --branch 'feat/github/codespaces/devcontainer@local' --status=false
bash scripts/check-codespace.sh CODESPACE_NAME
```

The runner polls every 15 seconds and waits up to 600 seconds by default, based on the observed wait plus headroom. Override with `CODESPACE_POLL_SECONDS` and `CODESPACE_WAIT_SECONDS`. Once available, it runs bootstrap, doctor, and Bats over SSH, reports each exit status, and prints the remote log path. It does not alter inherited APT sources or re-enable hooks.

## Verification procedure used before re-enabling the hooks

Run the smoke runner against a fresh Codespace with the hooks still disabled. If creation fails at `Cloning...` again, preserve the creation log and seek the underlying clone error rather than attributing it to bootstrap. For a manual run from the Codespace repository root:

```bash
bash -o pipefail -c 'bash .devcontainer/bootstrap.sh 2>&1 | tee /tmp/desertscapes-bootstrap.log'
bash .devcontainer/doctor.sh
bats tests/bash
```

Run doctor and Bats after bootstrap succeeds. Once all three pass in the fresh Codespace, re-enable the hooks and verify another create or rebuild with the hooks active. Keep raw creation logs local unless reviewed for sensitive details.

## Ubuntu 26.04 LTS full rebuild

`redesigned-parakeet-gr5ppg7w4qcp75q` reached `Available` at 23:11:47 UTC after a full rebuild on `feat/codespaces/ubuntu-26.04-lts`. In the browser terminal, `git log -1` confirmed revision `710d190` and `/etc/os-release` reported Ubuntu 26.04.1 LTS. The manual smoke run passed without a Yarn APT workaround: bootstrap completed, APT provided `shfmt` 3.12.0, Doctor passed its C++14/OpenMP compile, link, and run probe, and Bats reported 10 tests with zero failures. The startup hooks were still disabled. This verifies the full rebuild and manual provisioning, not a fresh creation with hooks enabled.

The automated runner was blocked before provisioning by `gh codespace ssh`: the slimmer `devcontainers/base:resolute` image lacks `sshd`. SSH needs to be provisioned and verified separately if the remote runner is required. The browser-terminal checks do not depend on SSH.

A separate terminal task installed `uv` 0.14.0 and `uvx` into `/home/vscode/.local/bin`, then used `uv python install` to install CPython 3.15.3. That task was not part of the smoke command. Doctor reported Python 3.14.4 from the environment it checked; the separate install does not show that Doctor or the repository switched to 3.15.

## Startup hooks restored

The full rebuild at `fdf05ce` passed the SSH-based smoke test with no manual SSH installation or APT source edits. After restoring both lifecycle hooks, a local Dev Containers CLI run on the Ubuntu 26.04 image verified that creation ran bootstrap and then Doctor, and that restarting ran Doctor without rerunning bootstrap. All 12 Bats tests and both C++ tests passed. A fresh GitHub Codespaces creation and restart with the restored hooks still need verification.

On a subsequent GitHub Codespaces full rebuild at `d506003`, the lifecycle log showed `postCreateCommand` start at 23:50:26 UTC and exit `100` at 23:51:04 UTC. APT downloaded packages, but APT and `dpkg` later could not open several `.deb` files in `/var/cache/apt/archives/`. The log does not identify what removed them. GitHub skipped subsequent user commands, so `postStartCommand` was not verified. The Codespace had already reported `Available` before bootstrap exited; the manual smoke runner was not run.

VS Code also displayed a “No Python found” prompt offering to download and run the Astral `uv` installer. The base image does not ship Python, and bootstrap is responsible for installing `python3`. The prompt is consistent with interpreter discovery before provisioning completes or after it fails; it does not establish that `uv` is required or that the prompt caused the APT failure.

The revised Containerfile runs bootstrap in provisioning-only mode at image build time. `postCreateCommand` now just builds the simulator from the checkout, and `postStartCommand` runs Doctor. This removes lifecycle-time APT from both commands without claiming to identify the process that removed the archives. Python is installed before the editor starts. Manual bootstrap still provisions tools and builds the simulator.

## Automated clean rebuild — 2026-12-29

The `--rebuild-and-restart` runner from local revision `d9b24c5` exercised `redesigned-parakeet-gr5ppg7w4qcp75q` at checked-out revision `a26a971`. It cleaned the generated simulator files and requested a full rebuild. The lifecycle log shows `postCreateCommand` at 00:32:46 UTC, a new `Desertscape` link at 00:32:49 UTC, and `postStartCommand` passing Doctor's OpenMP probe at 00:32:52 UTC. The runner verified a newly built executable and a successful lifecycle outcome without manually invoking either hook.

The restart phase was blocked: `gh codespace stop` returned HTTP `403` (`Resource not accessible by integration`). The Codespace remained `Available`; no start was attempted, so Doctor-on-restart is **not verified in GitHub Codespaces**. The local Dev Containers CLI restart test remains separate evidence. To verify the hosted restart, rerun the sequence with credentials authorized to stop and start that Codespace. The captured smoke log was `/tmp/desertscapes-full-lifecycle.7NMsBI` on the machine running the check.
