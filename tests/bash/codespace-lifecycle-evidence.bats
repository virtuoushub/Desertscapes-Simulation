#!/usr/bin/env bats

setup() {
    verifier="$BATS_TEST_DIRNAME/../../scripts/check-codespace-lifecycle.sh"
    sandbox=$(mktemp -d)
    log="$sandbox/creation.log"
    binary="$sandbox/Desertscape"
    since=$(date -u -d '2026-12-29 00:13:00' +%s)
    touch -d '2026-12-29 00:13:42 UTC' "$binary"
    chmod +x "$binary"
    printf '%s\n' \
        '2026-12-29 00:13:42.000Z: Running the postCreateCommand from devcontainer.json...' \
        '2026-12-29 00:13:42.100Z: Linking Desertscape' \
        '2026-12-29 00:13:43.000Z: Running the postStartCommand from devcontainer.json...' \
        '2026-12-29 00:13:44.000Z: OK: 64-bit C++14 and OpenMP compile, link and run.' \
        '2026-12-29 00:13:45.000Z: Outcome: success User: vscode' > "$log"
}

teardown() {
    rm -rf -- "$sandbox"
}

@test "accepts a newly linked executable and successful automatic Doctor" {
    run bash "$verifier" "$since" "$log" "$binary"
    [ "$status" -eq 0 ]
}

@test "rejects a no-op postCreateCommand even when Doctor passed" {
    grep -v 'Linking Desertscape' "$log" > "$sandbox/no-link.log"
    run bash "$verifier" "$since" "$sandbox/no-link.log" "$binary"
    [ "$status" -eq 1 ]
    [[ $output == *'No successful clean lifecycle run'* ]]
}

@test "rejects a stale executable even when the lifecycle log passes" {
    touch -d '2026-12-28 22:49:36 UTC' "$binary"
    run bash "$verifier" "$since" "$log" "$binary"
    [ "$status" -eq 1 ]
    [[ $output == *'Executable predates'* ]]
}

@test "old logs do not count toward this rebuild" {
    run bash "$verifier" "$((since + 120))" "$log" "$binary"
    [ "$status" -eq 1 ]
    [[ $output == *'No successful clean lifecycle run'* ]]
}

@test "restart runs Doctor without postCreate or a new executable" {
    grep -vE 'postCreateCommand|Linking Desertscape' "$log" > "$sandbox/restart.log"
    modified=$(stat -c %Y "$binary")
    run bash "$verifier" "$since" "$sandbox/restart.log" "$binary" restart "$modified"
    [ "$status" -eq 0 ]
    [[ $output == *'PASS: restart ran Doctor'* ]]
}

@test "restart rejects a rerun of postCreate" {
    modified=$(stat -c %Y "$binary")
    run bash "$verifier" "$since" "$log" "$binary" restart "$modified"
    [ "$status" -eq 1 ]
}

@test "Doctor output without a successful lifecycle outcome is insufficient" {
    grep -v 'Outcome: success' "$log" > "$sandbox/incomplete.log"
    run bash "$verifier" "$since" "$sandbox/incomplete.log" "$binary"
    [ "$status" -eq 1 ]
    [[ $output == *'No successful clean lifecycle run'* ]]
}
