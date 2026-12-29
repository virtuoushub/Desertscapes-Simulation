#!/usr/bin/env bash
# Poll an existing Codespace, then run the project smoke checks over SSH.
set -euo pipefail

usage() {
    printf 'Usage: bash %s CODESPACE_NAME [--lifecycle-since EPOCH | --rebuild-and-restart]\n' "$0" >&2
    exit 2
}
if (( $# == 0 )) || [[ ! $1 =~ ^[a-z0-9][a-z0-9-]*$ ]]; then
    usage
fi
name=$1
since=
rebuild=false
if (( $# == 2 )) && [[ $2 == --rebuild-and-restart ]]; then
    rebuild=true
elif (( $# == 3 )) && [[ $2 == --lifecycle-since && $3 =~ ^[1-9][0-9]{0,11}$ ]]; then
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

ssh_command=(gh codespace ssh -c "$name" -- -o 'BatchMode=yes')
remote_root='cd /workspaces/Desertscapes-Simulation'
verifier="$(dirname -- "${BASH_SOURCE[0]}")/check-codespace-lifecycle.sh"

verify_lifecycle() {
    local mode=$1 args=
    if [[ $mode == restart ]]; then
        args="restart $2"
    fi
    "${ssh_command[@]}" \
        "$remote_root && git log -1 --oneline && bash -s -- $since /workspaces/.codespaces/.persistedshare/creation.log G++/Out/Desertscape $args" < "$verifier"
}

wait_for() {
    local target=$1
    shift
    local start=$SECONDS state elapsed remaining
    while :; do
        state=$(gh api "user/codespaces/$name" --jq '.state')
        elapsed=$((SECONDS - start))
        printf '%s UTC %s: %s (observed wait %ss)\n' "$(date -u +%H:%M:%S)" "$name" "$state" "$elapsed"
        if [[ $state == "$target" ]]; then
            if (( $# == 0 )) || "$@"; then
                return 0
            elif (( $? == 2 )); then
                # Invalid arguments or incomparable identity cannot be fixed by polling.
                return 2
            fi
        fi
        case $state in
            Failed | Unavailable | Archived | Deleted | '') return 1 ;;
            Shutdown) [[ $rebuild == true ]] || return 1 ;;
        esac
        remaining=$((wait_seconds - elapsed))
        if (( remaining <= 0 )); then
            printf 'Timed out waiting for %s: %s. Check its Codespaces creation log.\n' "$name" "$target" >&2
            return 1
        fi
        sleep "$((remaining < poll_seconds ? remaining : poll_seconds))"
    done
}

wait_for Available
if [[ $rebuild == true ]]; then
    since=$("${ssh_command[@]}" "$remote_root && make -C G++ clean >&2 && test ! -e G++/Out/Desertscape && date -u +%s")
    [[ $since =~ ^[1-9][0-9]{0,11}$ ]]
    gh codespace rebuild -c "$name" --full
    wait_for Available verify_lifecycle create
    # Bash command substitution drops NULs and trailing newlines. Make NULs
    # invalid and append a sentinel so the two-line response must match exactly.
    snapshot=$("${ssh_command[@]}" "$remote_root && bash -s -- snapshot G++/Out/Desertscape && date -u +since=%s:end" \
        < "$verifier" | LC_ALL=C tr '\000' '!' && printf '.')
    # Validate both lines before stopping the Codespace or interpolating SSH arguments.
    token='dev=[1-9][0-9]{0,19}:ino=[1-9][0-9]{0,19}:mtime=[1-9][0-9]{0,11}:born=[0-9]{23}:sha256=[0-9a-f]{64}'
    timestamp='since=([1-9][0-9]{0,11}):end'
    if [[ ! $snapshot =~ ^($token)$'\n'$timestamp$'\n.'$ ]]; then
        echo 'Invalid simulator snapshot; refusing to restart.' >&2
        exit 2
    fi
    before=${BASH_REMATCH[1]} since=${BASH_REMATCH[2]}
    gh codespace stop -c "$name"
    wait_for Shutdown
    gh api --method POST "user/codespaces/$name/start" --silent
    wait_for Available verify_lifecycle restart "$before"
    exit 0
fi
if [[ -n $since ]]; then
    verify_lifecycle create
    exit 0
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
