#!/usr/bin/env bats

setup() {
    local root="$BATS_TEST_DIRNAME/../.."
    sandbox=$(mktemp -d)
    workspace="$sandbox/workspace"
    mkdir -p "$workspace"
    cp -r "$root/"{.devcontainer,G++,Code} "$workspace/"
    rm -rf -- "$workspace/G++/Out"
    cli=(npx --yes @devcontainers/cli@0.93.0)
}

teardown() {
    docker ps -aq --filter "label=devcontainer.local_folder=$workspace" |
        xargs -r docker rm -f >/dev/null
    rm -rf -- "$sandbox"
}

@test "clean creation builds the simulator and restart runs only Doctor" {
    if ! "${cli[@]}" up --workspace-folder "$workspace" > "$sandbox/create.json" 2> "$sandbox/create.log"; then
        tail -80 "$sandbox/create.log"
        return 1
    fi
    grep -F 'Running the postCreateCommand from devcontainer.json' "$sandbox/create.log"
    [ -x "$workspace/G++/Out/Desertscape" ]
    grep -F 'Running the postStartCommand from devcontainer.json' "$sandbox/create.log"
    grep -F 'OK: 64-bit C++14 and OpenMP compile, link and run.' "$sandbox/create.log"
    container=$(jq -er .containerId "$sandbox/create.json")

    docker stop "$container" >/dev/null
    if ! "${cli[@]}" up --workspace-folder "$workspace" > "$sandbox/restart.json" 2> "$sandbox/restart.log"; then
        tail -80 "$sandbox/restart.log"
        return 1
    fi
    [ "$(jq -er .containerId "$sandbox/restart.json")" = "$container" ]
    grep -F 'Running the postStartCommand from devcontainer.json' "$sandbox/restart.log"
    grep -F 'OK: 64-bit C++14 and OpenMP compile, link and run.' "$sandbox/restart.log"
    if grep -F 'Running the postCreateCommand' "$sandbox/restart.log"; then
        echo 'postCreateCommand must not rerun on restart' >&2
        return 1
    fi
}
