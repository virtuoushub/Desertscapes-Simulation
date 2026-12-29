#!/usr/bin/env bash
# Install the reviewed CLI versions as the workspace user, then build.
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
mise install --locked
make -C G++
