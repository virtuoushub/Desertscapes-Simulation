#!/usr/bin/env bash
# Provision tools in the image, or run manually to refresh tools and build.
set -euo pipefail

script_dir=$(dirname -- "${BASH_SOURCE[0]}")
provision_only=false
if (($# == 1)) && [[ $1 == --provision-only ]]; then
    provision_only=true
elif (($# != 0)); then
    printf 'Usage: bash %s [--provision-only]\n' "$0" >&2
    exit 2
fi

root=()
if ((EUID != 0)); then
    root=(sudo -n)
fi

# The universal image provides curl and CA certificates. Scope the signing
# key to GitHub CLI's repository rather than trusting it for all of APT.
keyring=/etc/apt/keyrings/githubcli-archive-keyring.gpg
repo=https://cli.github.com/packages
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
curl -fsSL --retry 3 "$repo/githubcli-archive-keyring.gpg" -o "$tmp/keyring.gpg"
test -s "$tmp/keyring.gpg"
printf 'deb [arch=%s signed-by=%s] %s stable main\n' "$(dpkg --print-architecture)" "$keyring" "$repo" > "$tmp/github-cli.list"
"${root[@]}" install -D -m 0644 "$tmp/keyring.gpg" "$keyring"
"${root[@]}" install -D -m 0644 "$tmp/github-cli.list" /etc/apt/sources.list.d/github-cli.list

"${root[@]}" apt-get -o APT::Update::Error-Mode=any update || {
    status=$?
    echo 'APT update failed. Repair the failing source or disable it if unused, then retry bootstrap.' >&2
    exit "$status"
}

packages=(build-essential git gh shellcheck bats bear clang-format clang-tidy cppcheck libomp-dev python3)
if apt-cache show shfmt > /dev/null 2>&1; then
    packages+=(shfmt)
fi
"${root[@]}" env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-remove --no-install-recommends \
    "${packages[@]}"

# Focal does not package shfmt; the universal image already ships Go.
export PATH="$HOME/.local/bin:$PATH"
if ! command -v shfmt > /dev/null; then
    if ! command -v go > /dev/null; then
        echo 'shfmt is missing and Go is unavailable. Install shfmt or Go, then retry bootstrap.' >&2
        exit 1
    fi
    GOBIN="$HOME/.local/bin" go install mvdan.cc/sh/v3/cmd/shfmt@v3.11.0
fi

bash "$script_dir/install-beads.sh"

if [[ $provision_only == false ]]; then
    # Build as the workspace user; don't run the simulation during setup.
    cd "$script_dir/.."
    make -C G++
fi
