# Codespaces creation and bootstrap failures — 2026-12-28

[Documentation and contents](../README.md#documentation-and-contents)

**Status:** Manual provisioning, the simulator build, and the toolchain check passed in the existing Codespace. The original creation failure is unexplained, and the startup hooks remain disabled pending a fresh Codespaces check.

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

## Verify before re-enabling the hooks

Create a fresh Codespace with the hooks still disabled. If creation fails at `Cloning...` again, preserve the creation log and seek the underlying clone error rather than attributing it to bootstrap. If the workspace opens, run these from the repository root:

```bash
bash -o pipefail -c 'bash .devcontainer/bootstrap.sh 2>&1 | tee /tmp/desertscapes-bootstrap.log'
bash .devcontainer/doctor.sh
bats tests/bash
```

Run doctor and Bats after bootstrap succeeds. Once all three pass in the fresh Codespace, re-enable the hooks and verify another create or rebuild with the hooks active. Keep raw creation logs local unless reviewed for sensitive details.
