#!/usr/bin/env bats

setup() {
    installer="$BATS_TEST_DIRNAME/../../.devcontainer/install-sshd.sh"
    sandbox=$(mktemp -d)
    export CALLS="$sandbox/calls"
    original_path=$PATH
    export PATH="$sandbox:$PATH"
    printf '%s\n' '#!/bin/bash' 'echo "apt-get $* ${DEBIAN_FRONTEND:-}" >> "$CALLS"' 'if [[ ${*: -1} == update ]]; then exit "${UPDATE_EXIT:-0}"; fi' > "$sandbox/apt-get"
    printf '%s\n' '#!/bin/bash' 'echo "rm $*" >> "$CALLS"' > "$sandbox/rm"
    chmod +x "$sandbox/apt-get" "$sandbox/rm"
}

teardown() {
    export PATH="$original_path"
    rm -rf -- "$sandbox"
}

@test "installs openssh-server noninteractively and clears APT lists" {
    run env -u DEBIAN_FRONTEND bash "$installer"
    [ "$status" -eq 0 ]
    [[ $(< "$CALLS") == *'apt-get install -y --no-install-recommends openssh-server noninteractive'* ]]
    grep -q '^rm -rf -- /var/lib/apt/lists/' "$CALLS"
}

@test "a failed APT update stops before installing or cleaning" {
    run env -u DEBIAN_FRONTEND UPDATE_EXIT=100 bash "$installer"
    [ "$status" -eq 100 ]
    [[ $(< "$CALLS") == 'apt-get -o APT::Update::Error-Mode=any update ' ]]
}
