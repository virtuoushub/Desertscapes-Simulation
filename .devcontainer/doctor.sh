#!/usr/bin/env bash
# Offline startup check. No sudo, package changes, or GitHub login required.
set -euo pipefail

if (($# > 1)) || [[ $# == 1 && $1 != --with-mise ]]; then
    printf 'Usage: bash %s [--with-mise]\n' "$0" >&2
    exit 2
fi

export PATH="$HOME/.local/bin:$PATH"
failed=0
for tool in git gh make g++ shellcheck shfmt bats bear clang-format clang-tidy cppcheck python3; do
    if version=$("$tool" --version 2>/dev/null); then
        printf 'OK: %s\n' "${version%%$'\n'*}"
    else
        printf 'FAIL: %s is missing or cannot run.\n' "$tool" >&2
        failed=1
    fi
done

# The clang-format package supplies this helper without a --version option.
if git-clang-format -h >/dev/null 2>&1; then
    echo 'OK: git-clang-format'
else
    echo 'FAIL: git-clang-format is missing or cannot run.' >&2
    failed=1
fi

# Check the compiler, OpenMP headers, linker and runtime independently of
# the current checkout (which may contain work-in-progress source edits).
if command -v g++ >/dev/null; then
    tmp=$(mktemp -d)
    trap 'rm -rf -- "$tmp"' EXIT
    if g++ -std=c++14 -m64 -fopenmp -x c++ -o "$tmp/probe" - <<'CPP' && "$tmp/probe"; then
#include <omp.h>
int main() { return omp_get_max_threads() > 0 ? 0 : 1; }
CPP
        echo 'OK: 64-bit C++14 and OpenMP compile, link and run.'
    else
        echo 'FAIL: C++14/OpenMP toolchain check failed.' >&2
        failed=1
    fi
fi

if [[ ${1:-} == --with-mise ]]; then
    cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
    export MISE_OFFLINE=1 MISE_AUTO_INSTALL=0 MISE_LOCKED=1
    if ! command -v mise > /dev/null; then
        echo 'FAIL: mise is missing. Rebuild the devcontainer or install mise.' >&2
        failed=1
    else
        for tool in node pi rg fd; do
            if binary=$(mise which "$tool" 2>/dev/null) && version=$(mise exec -- "$binary" --version 2>/dev/null); then
                printf 'OK: %s (mise): %s\n' "$tool" "${version%%$'\n'*}"
            else
                printf 'FAIL: mise-managed %s is missing or cannot run. Run mise install --locked.\n' "$tool" >&2
                failed=1
            fi
        done
    fi
fi

if (( failed )); then
    echo 'Run bash .devcontainer/bootstrap.sh from the repository root and retry.' >&2
    exit 1
fi
