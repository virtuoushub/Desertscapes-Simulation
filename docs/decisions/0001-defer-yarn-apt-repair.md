# ADR-001: Disable the unused Yarn APT source and defer its repair

## Status

Accepted — 2026-12-28

## Context

The configured Codespaces image, `mcr.microsoft.com/devcontainers/universal:2`, inherited a Yarn APT source that failed signature verification (`NO_PUBKEY 62D54FD4003F6525`). APT stopped before bootstrap could install the simulator’s development tools. Desertscapes bootstrap does not use Yarn. This explains the reproduced provisioning failure, not the earlier creation log that stopped at `Cloning...`. See the [incident analysis](../codespaces-incident-analysis.md) and the matching report in [Thanos #9162](https://github.com/thanos-io/thanos/issues/9162).

## Decision

Disable only the inherited Yarn APT source in affected Codespaces where it is not needed. In the smoke-test Codespace, we renamed `/etc/apt/sources.list.d/yarn.list` to `yarn.list.disabled` rather than deleting it. Bootstrap, Doctor, and all seven Bats tests on that revision passed afterward.

Do not bypass APT signature verification, make bootstrap modify inherited sources, or maintain a Yarn keyring in this repository for an unused dependency. This is a reversible, per-container workaround. Keep the automatic startup hooks disabled until a fresh Codespace can pass the smoke checks without manual APT edits.

## Alternatives considered

- **Refresh the official Yarn keyring now.** This would preserve Yarn upgrades through APT, but adds work for an unused source. If Yarn through APT becomes a requirement, use Yarn’s official keyring instructions before re-enabling the source.
- **Move to a newer Ubuntu LTS devcontainer.** Prefer an LTS image for the durable fix, but defer the migration until a fresh Codespace verifies the toolchain. `devcontainers/base:resolute` was confirmed locally to be Ubuntu 26.04.1 LTS with no configured Yarn APT source. `devcontainers/universal:6-noble` is an Ubuntu 24.04 LTS candidate if we need the Universal toolset. Neither candidate has passed our fresh Codespaces smoke test.

## Consequences

Disabling the source does not uninstall Yarn, but APT will no longer install or update Yarn from it. New containers on the unchanged image can still inherit the failing source. Revisit this decision when Yarn becomes a project dependency or when an LTS replacement passes bootstrap, Doctor, and Bats in a fresh Codespace without manual source changes. Supersede this ADR when that replacement is adopted.
