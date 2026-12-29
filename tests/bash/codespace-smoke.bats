#!/usr/bin/env bats

setup() {
    local root="$BATS_TEST_DIRNAME/../.."
    runner="$root/scripts/check-codespace.sh"
    fixture=$(mktemp -d)
    export CALLS="$fixture/calls"
    export PATH="$fixture:$PATH"
    export CODESPACE_POLL_SECONDS=1 CODESPACE_WAIT_SECONDS=5
    cp "$BATS_TEST_DIRNAME/fixtures/codespace-gh" "$fixture/gh"
    chmod +x "$fixture/gh"
}

teardown() {
    rm -rf -- "$fixture"
}

@test "polls until Available and returns the remote smoke status" {
    run env FIRST_STATE=Provisioning SSH_EXIT=7 bash "$runner" smoke-space
    [ "$status" -eq 7 ]
    [[ $output == *Provisioning*Available* ]]
    [ "$(grep -c '^api$' "$CALLS")" -eq 2 ]
    grep -qx ssh "$CALLS"
    grep -q 'bootstrap.sh' "$fixture/remote"
    grep -q 'doctor.sh' "$fixture/remote"
    grep -q 'bats tests/bash' "$fixture/remote"
}

lifecycle() {
    run env LIFECYCLE_FIXTURE=1 CODESPACE_WAIT_SECONDS=1 "$@" bash "$runner" smoke-space --rebuild-and-restart
}

@test "opt-in lifecycle smoke passes an unchanged executable through the real snapshot and verifier" {
    lifecycle
    [ "$status" -eq 0 ]
    [[ $output == *'PASS: restart ran Doctor'* ]]
    [ "$(< "$CALLS")" = $'clean\nrebuild\nverify-create\nsnapshot\nstop\nstart\nverify-restart' ]
}

@test "restart rejects a byte-identical replacement across the SSH handoff" {
    lifecycle CHANGE=replace
    [ "$status" -eq 1 ]
    [[ $output == *'executable changed on restart'* ]]
}

@test "restart rejects in-place edits and replacements with changed bytes and preserved mtime" {
    for change in edit replace-and-edit; do
        lifecycle CHANGE="$change"
        [ "$status" -eq 1 ]
        [[ $output == *'executable changed on restart'* ]]
    done
}

@test "bad snapshot fields stop the runner before any stop or start" {
    for fault in malformed truncated reordered partial-time nul extra-line; do
        : > "$CALLS"
        lifecycle SNAPSHOT_FAULT="$fault"
        [ "$status" -eq 2 ]
        [[ $output == *'Invalid simulator snapshot'* ]]
        [ "$(< "$CALLS")" = $'clean\nrebuild\nverify-create\nsnapshot' ]
    done
}

@test "incomparable identity stays inconclusive instead of timing out" {
    lifecycle ARGUMENT_FAULT=changed-device
    [ "$status" -eq 2 ]
    [[ $output == *'Inconclusive: Simulator device changed'* ]]
    [[ $output != *'Timed out'* ]]
    [ "$(grep -cx verify-restart "$CALLS")" -eq 1 ]
}

@test "a corrupt restart argument cannot pass the real verifier" {
    for fault in malformed truncated reordered; do
        lifecycle ARGUMENT_FAULT="$fault"
        [ "$status" -eq 2 ]
        [[ $output == *'Usage:'* ]]
        grep -qx verify-restart "$CALLS"
    done
}

@test "terminal failure never opens SSH" {
    run env FIRST_STATE=Failed bash "$runner" smoke-space
    [ "$status" -eq 1 ]
    [[ $output == *'Failed'* ]]
    [ "$(< "$CALLS")" = api ]
}

@test "provisioning timeout never opens SSH" {
    run env FIRST_STATE=Provisioning NEXT_STATE=Provisioning CODESPACE_WAIT_SECONDS=1 bash "$runner" smoke-space
    [ "$status" -eq 1 ]
    [[ $output == *'Timed out'* ]]
    if grep -qx ssh "$CALLS"; then return 1; fi
}
