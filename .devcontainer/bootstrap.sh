#!/usr/bin/env bash
# Run once on creation, or manually to refresh the development tools.
set -euo pipefail
cd "$(dirname -- "${BASH_SOURCE[0]}")/.."

root=()
if (( EUID != 0 )); then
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

"${root[@]}" apt-get -o APT::Update::Error-Mode=any update
"${root[@]}" env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-remove --no-install-recommends \
    build-essential git gh shellcheck shfmt \
    bear clang-format clang-tidy cppcheck libomp-dev python3

# Build as the workspace user; don't run the long simulation during setup.
make -C G++
