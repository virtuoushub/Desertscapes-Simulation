#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
command -v docker >/dev/null || {
    echo 'Docker is required to verify the OBJ viewers.' >&2
    exit 1
}

out=$(mktemp -d "${TMPDIR:-/tmp}/desert-obj-check.XXXXXX")
out=$(cd -- "$out" && pwd -P)
printf 'OBJ verification evidence: %s\n' "$out"
docker build --progress=plain --iidfile "$out/image-id.txt" "$root/scripts/obj-verification" \
    2>&1 | tee "$out/image-build.log"
image=$(<"$out/image-id.txt")
git -C "$root" rev-parse HEAD >"$out/revision.txt"
git -C "$root" status --short >"$out/git-status.txt"

docker run --rm --init --network none --shm-size=256m \
    --user "$(id -u):$(id -g)" -e HOME=/tmp \
    --mount "type=bind,source=$root/Code,target=/src/Code,readonly" \
    --mount "type=bind,source=$out,target=/evidence" \
    "$image"
