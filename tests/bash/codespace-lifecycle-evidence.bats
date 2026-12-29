#!/usr/bin/env bats

setup() {
    verifier="$BATS_TEST_DIRNAME/../../scripts/check-codespace-lifecycle.sh"
    sandbox=$(mktemp -d)
    log="$sandbox/creation.log"
    binary="$sandbox/Desertscape"
    since=$(date -u -d '2026-12-29 00:13:00' +%s)
    touch -d '2026-12-29 00:13:42 UTC' "$binary"
    chmod +x "$binary"
    before=$(bash "$verifier" snapshot "$binary")
    printf '%s\n' \
        '2026-12-29 00:13:41.500Z: $ devcontainer up --workspace-folder /workspace' \
        '2026-12-29 00:13:42.000Z: Running the postCreateCommand from devcontainer.json...' \
        '2026-12-29 00:13:42.100Z: Linking Desertscape' \
        '2026-12-29 00:13:43.000Z: Running the postStartCommand from devcontainer.json...' \
        '2026-12-29 00:13:44.000Z: OK: 64-bit C++14 and OpenMP compile, link and run.' \
        '2026-12-29 00:13:44.100Z: OK: node (mise): v22' \
        '2026-12-29 00:13:44.200Z: OK: pi (mise): 1.12.0' \
        '2026-12-29 00:13:44.300Z: OK: rg (mise): ripgrep 15' \
        '2026-12-29 00:13:44.400Z: OK: fd (mise): fd 10' \
        '2026-12-29 00:13:45.000Z: Outcome: success User: vscode' \
        '2026-12-29 00:13:45.123Z: devcontainer process exited with exit code 0' > "$log"
}

teardown() {
    rm -rf -- "$sandbox"
}

# Exercise the same broken Doctor evidence with and without creation hooks.
reject_both() {
    run bash "$verifier" "$since" "$sandbox/bad.log" "$binary"
    [ "$status" -eq 1 ]
    grep -vE 'postCreateCommand|Linking Desertscape' "$sandbox/bad.log" > "$sandbox/restart.log"
    run bash "$verifier" "$since" "$sandbox/restart.log" "$binary" restart "$before"
    [ "$status" -eq 1 ]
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
    run bash "$verifier" "$since" "$sandbox/restart.log" "$binary" restart "$before"
    [ "$status" -eq 0 ]
    [[ $output == *'PASS: restart ran Doctor'* ]]
}

@test "restart rejects different bytes written in place with the original mtime" {
    grep -vE 'postCreateCommand|Linking Desertscape' "$log" > "$sandbox/restart.log"
    touch -r "$binary" "$sandbox/time"
    printf 'changed' > "$binary"
    touch -r "$sandbox/time" "$binary"
    run bash "$verifier" "$since" "$sandbox/restart.log" "$binary" restart "$before"
    [ "$status" -eq 1 ]
    [[ $output == *'executable changed'* ]]
}

@test "restart rejects a byte-identical replacement with the original mtime" {
    grep -vE 'postCreateCommand|Linking Desertscape' "$log" > "$sandbox/restart.log"
    cp -fp "$binary" "$sandbox/replacement"
    mv -f "$sandbox/replacement" "$binary"
    run bash "$verifier" "$since" "$sandbox/restart.log" "$binary" restart "$before"
    [ "$status" -eq 1 ]
    [[ $output == *'executable changed'* ]]
}

@test "unlink and recreate is a replacement even if the inode is immediately reused" {
    grep -vE 'postCreateCommand|Linking Desertscape' "$log" > "$sandbox/restart.log"
    cp -fp "$binary" "$sandbox/saved"
    rm -f "$binary"
    cp -fp "$sandbox/saved" "$binary"
    run bash "$verifier" "$since" "$sandbox/restart.log" "$binary" restart "$before"
    [ "$status" -eq 1 ]
    [[ $output == *'executable changed'* ]]
}

@test "unavailable birth time cannot establish file identity" {
    mkdir -p "$sandbox/bin"
    printf '%s\n' '#!/bin/bash' 'printf "dev=1:ino=2:mtime=123:born=-\\n"' > "$sandbox/bin/stat"
    chmod +x "$sandbox/bin/stat"
    run env PATH="$sandbox/bin:$PATH" bash "$verifier" snapshot "$binary"
    [ "$status" -eq 2 ]
    [[ $output == *'Inconclusive'* ]]
}

@test "creation rejects a directory even when it has execute permission" {
    run bash "$verifier" "$since" "$log" "$sandbox"
    [ "$status" -eq 1 ]
    [[ $output == *'regular executable'* ]]
}

@test "snapshot and restart require a regular executable at the path" {
    grep -vE 'postCreateCommand|Linking Desertscape' "$log" > "$sandbox/restart.log"
    mv -f "$binary" "$sandbox/original"
    touch "$sandbox/plain"
    ln -s "$sandbox/original" "$binary"
    for target in "$sandbox/missing" "$sandbox/plain" "$sandbox" "$binary"; do
        run bash "$verifier" snapshot "$target"
        [ "$status" -eq 1 ]
        run bash "$verifier" "$since" "$sandbox/restart.log" "$target" restart "$before"
        [ "$status" -eq 1 ]
        [[ $output == *'regular executable'* ]]
    done
}

@test "a changed device makes restart identity inconclusive" {
    grep -vE 'postCreateCommand|Linking Desertscape' "$log" > "$sandbox/restart.log"
    run bash "$verifier" "$since" "$sandbox/restart.log" "$binary" restart "dev=9${before#dev=}"
    [ "$status" -eq 2 ]
    [[ $output == *'Inconclusive'* ]]
}

@test "a malformed, truncated or reordered restart token is not evidence" {
    grep -vE 'postCreateCommand|Linking Desertscape' "$log" > "$sandbox/restart.log"
    IFS=: read -r device inode mtime born digest <<< "$before"
    for bad in "$before;true" "${before%?}" "$inode:$device:$mtime:$born:$digest" "$mtime"; do
        run bash "$verifier" "$since" "$sandbox/restart.log" "$binary" restart "$bad"
        [ "$status" -eq 2 ]
    done
}

@test "restart rejects a rerun of postCreate" {
    run bash "$verifier" "$since" "$log" "$binary" restart "$before"
    [ "$status" -eq 1 ]
}

@test "accepts a complete invocation after setup-only runs with CRLF logs" {
    {
        echo '2026-12-29 00:13:39.000Z: $ devcontainer up --skip-post-create'
        echo '2026-12-29 00:13:40.000Z: Outcome: success User: vscode'
        echo '2026-12-29 00:13:40.100Z: devcontainer process exited with exit code 0'
        cat "$log"
        printf '%080d\n' 0 | tr 0 =
        echo '2026-12-29 00:13:46.000Z: Finished configuring codespace.'
    } | awk '{printf "%s\r\n", $0}' > "$sandbox/multiple.log"
    run bash "$verifier" "$since" "$sandbox/multiple.log" "$binary"
    [ "$status" -eq 0 ]
}

@test "a later devcontainer up cannot supply the outcome or managed checks" {
    for boundary in 'OK: rg' 'Outcome:' 'devcontainer process exited'; do
        awk -v boundary="$boundary" 'index($0, boundary) {print $1, $2, "$ devcontainer up"} 1' \
            "$log" > "$sandbox/bad.log"
        reject_both
    done
}

@test "a different devcontainer command cannot supply the missing process exit" {
    awk '/devcontainer process exited/ {print $1, $2, "$ devcontainer read-configuration"} 1' \
        "$log" > "$sandbox/bad.log"
    reject_both
}

@test "a later unrelated command does not undo a completed up" {
    printf '%s\n' \
        '2026-12-29 00:13:46.000Z: $ devcontainer read-configuration' \
        '2026-12-29 00:13:46.100Z: Outcome: success' \
        '2026-12-29 00:13:46.200Z: devcontainer process exited with exit code 0' >> "$log"
    run bash "$verifier" "$since" "$log" "$binary"
    [ "$status" -eq 0 ]
}

@test "managed results cannot carry over when the next invocation runs Doctor again" {
    {
        grep -vE 'Outcome:|devcontainer process exited' "$log"
        grep -v 'OK: pi' "$log"
    } > "$sandbox/bad.log"
    reject_both
}

@test "a new incomplete invocation supersedes an earlier success" {
    cp -f "$log" "$sandbox/bad.log"
    echo '2026-12-29 00:13:46.000Z: $ devcontainer up --skip-post-create' >> "$sandbox/bad.log"
    reject_both
}

@test "system-only Doctor and generic success cannot qualify managed startup" {
    awk '/Outcome:/ {print "2026-12-29 00:13:44.900Z: OK: Doctor passed"} !/\(mise\)/' "$log" > "$sandbox/bad.log"
    reject_both
}

@test "requires OpenMP and each distinct managed tool after postStart" {
    for check in '64-bit' node pi rg fd; do
        awk -v check="$check" 'index($0, "OK: " check) {sub(/OK: .*/, "OK: " (check == "pi" ? "fd" : "pi") " (mise): duplicate")} 1' \
            "$log" > "$sandbox/bad.log"
        reject_both
    done
}

@test "failures invalidate the invocation even if followed by success" {
    for failure in 'FAIL: mise-managed pi is missing or cannot run.' 'postStartCommand failed with exit code 1' 'Outcome: error'; do
        awk -v failure="$failure" '/Outcome:/ {print "2026-12-29 00:13:44.900Z: " failure} 1' \
            "$log" > "$sandbox/bad.log"
        reject_both
    done
}

@test "a process exit ends the invocation and a nonzero exit invalidates success" {
    awk '/Outcome:/ {print "2026-12-29 00:13:44.900Z: devcontainer process exited with exit code 0"} 1' \
        "$log" > "$sandbox/bad.log"
    reject_both
    awk '/devcontainer process exited/ {sub(/code 0/, "code 1")} 1' "$log" > "$sandbox/bad.log"
    reject_both
}

@test "polling cannot accept an outcome before the process exits" {
    grep -v 'devcontainer process exited' "$log" > "$sandbox/bad.log"
    reject_both
}

@test "rejects missing or stale invocation starts and untimestamped tool evidence" {
    grep -v 'devcontainer up' "$log" > "$sandbox/bad.log"
    reject_both
    awk '/devcontainer up/ {sub(/00:13/, "00:12")} 1' "$log" > "$sandbox/bad.log"
    reject_both
    awk '/OK: fd/ {sub(/^.*Z: /, "")} 1' "$log" > "$sandbox/bad.log"
    reject_both
}

@test "evidence predating the selected invocation by a millisecond is stale" {
    awk '/OK: fd/ {sub(/00:13:44[.]400/, "00:13:41.499")} 1' "$log" > "$sandbox/bad.log"
    reject_both
}

@test "Doctor output without a successful lifecycle outcome is insufficient" {
    grep -v 'Outcome: success' "$log" > "$sandbox/incomplete.log"
    run bash "$verifier" "$since" "$sandbox/incomplete.log" "$binary"
    [ "$status" -eq 1 ]
    [[ $output == *'No successful clean lifecycle run'* ]]
}
