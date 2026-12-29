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

@test "opt-in lifecycle smoke cleans, rebuilds, verifies, then stops and starts" {
    run env LIFECYCLE_FIXTURE=1 bash "$runner" smoke-space --rebuild-and-restart
    [ "$status" -eq 0 ]
    [ "$(< "$CALLS")" = $'clean\nrebuild\nverify-create\nsnapshot\nstop\nstart\nverify-restart' ]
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
