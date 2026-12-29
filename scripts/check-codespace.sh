#!/usr/bin/env bash
# Poll an existing Codespace, then run the project smoke checks over SSH.
set -euo pipefail

usage() {
    printf 'Usage: bash %s CODESPACE_NAME [--lifecycle-since EPOCH]\n' "$0" >&2
    exit 2
}
if (( $# == 0 )) || [[ ! $1 =~ ^[a-z0-9][a-z0-9-]*$ ]]; then
    usage
fi
name=$1
since=
if (( $# == 3 )) && [[ $2 == --lifecycle-since && $3 =~ ^[1-9][0-9]{0,11}$ ]]; then
    since=$3
elif (( $# != 1 )); then
    usage
fi
wait_seconds=${CODESPACE_WAIT_SECONDS:-600}
poll_seconds=${CODESPACE_POLL_SECONDS:-15}
if [[ ! $wait_seconds =~ ^[1-9][0-9]{0,5}$ || ! $poll_seconds =~ ^[1-9][0-9]{0,5}$ ]]; then
    echo 'CODESPACE_WAIT_SECONDS and CODESPACE_POLL_SECONDS must be positive integers (max 999999).' >&2
    exit 2
fi

start=$SECONDS
while :; do
    state=$(gh api "user/codespaces/$name" --jq '.state')
    elapsed=$((SECONDS - start))
    printf '%s UTC %s: %s (observed wait %ss)\n' "$(date -u +%H:%M:%S)" "$name" "$state" "$elapsed"
    case $state in
        Available) break ;;
        Failed | Unavailable | Shutdown | Archived | Deleted | '') exit 1 ;;
    esac
    remaining=$((wait_seconds - elapsed))
    if (( remaining <= 0 )); then
        printf 'Timed out waiting for %s after %ss. Check its Codespaces creation log.\n' "$name" "$elapsed" >&2
        exit 1
    fi
    sleep "$((remaining < poll_seconds ? remaining : poll_seconds))"
done

if [[ -n $since ]]; then
    verifier="$(dirname -- "${BASH_SOURCE[0]}")/check-codespace-lifecycle.sh"
    exec gh codespace ssh -c "$name" -- -o BatchMode=yes \
        "cd /workspaces/Desertscapes-Simulation && git log -1 --oneline && bash -s -- $since /workspaces/.codespaces/.persistedshare/creation.log G++/Out/Desertscape" < "$verifier"
fi

gh codespace ssh -c "$name" -- -o BatchMode=yes 'bash -s' <<'REMOTE'
set -uo pipefail
cd /workspaces/Desertscapes-Simulation || exit 1
git log -1 --format='Smoke test revision: %h %s' || exit 1
log=$(mktemp /tmp/desertscapes-codespace-smoke.XXXXXX) || exit 1
printf 'Remote smoke log: %s\n' "$log"
failed=0
check() {
    local stage=$1 result=0
    shift
    printf '\n=== %s ===\n' "$stage" | tee -a "$log" || return 1
    "$@" 2>&1 | tee -a "$log" || result=$?
    printf '%s exit: %s\n' "$stage" "$result" | tee -a "$log" || return 1
    (( result == 0 )) || failed=1
}
check bootstrap bash .devcontainer/bootstrap.sh || exit 1
check doctor bash .devcontainer/doctor.sh || exit 1
check Bats bats tests/bash || exit 1
exit "$failed"
REMOTE
