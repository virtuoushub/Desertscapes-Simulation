#!/usr/bin/env bash
set -euo pipefail

# Match the embedded database version used by this repository.
version=1.4.2
libc=$(getconf GNU_LIBC_VERSION)
if dpkg --compare-versions "${libc#glibc }" lt 2.34; then
	printf 'Skipping Beads %s: the release binary requires glibc 2.34 or newer.\n' "$version" >&2
	exit 0
fi

# Prefer the existing system installation when invoked manually after an image build.
if existing=$(bd --version 2>/dev/null) && [[ $existing == "bd version $version "* ]]; then
	exit 0
fi
arch=$(dpkg --print-architecture)
case $arch in
amd64 | arm64) ;;
*)
	printf 'Unsupported Beads release architecture: %s\n' "$arch" >&2
	exit 1
	;;
esac
archive="beads_${version}_linux_${arch}.tar.gz"
release="https://github.com/gastownhall/beads/releases/download/v$version"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cd "$tmp"
curl -fsSL --retry 3 "$release/$archive" -o "$archive"
curl -fsSL --retry 3 "$release/checksums.txt" -o checksums.txt
awk -v file="$archive" '$2 == file { print; found++ } END { if (found != 1) exit 1 }' checksums.txt | sha256sum --check --strict
tar -xzf "$archive" -- bd
./bd --version

destination="$HOME/.local/bin"
if ((EUID == 0)); then
	destination=/usr/local/bin
fi
install -D -m 0755 bd "$destination/bd"
