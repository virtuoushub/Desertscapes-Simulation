#!/usr/bin/env bats

setup() {
    local root="$BATS_TEST_DIRNAME/../.."
    sandbox=$(mktemp -d)
    workspace="$sandbox/workspace"
    mkdir -p "$workspace"
    cp -r "$root/"{.devcontainer,.python-version,mise.toml,mise.lock,G++,Code} "$workspace/"
    mkdir -p "$workspace/scripts"
    cp -r "$root/scripts/obj-verification" "$workspace/scripts/"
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

    "${cli[@]}" exec --workspace-folder "$workspace" mise lock --check
    "${cli[@]}" exec --workspace-folder "$workspace" node -e 'if (!process.release.lts) process.exit(1)'
    "${cli[@]}" exec --workspace-folder "$workspace" pi --version
    "${cli[@]}" exec --workspace-folder "$workspace" rg --version
    "${cli[@]}" exec --workspace-folder "$workspace" fd --version
    "${cli[@]}" exec --workspace-folder "$workspace" bd --version
    "${cli[@]}" exec --workspace-folder "$workspace" uvx --version
    "${cli[@]}" exec --workspace-folder "$workspace" uv run --no-project python -c \
        'from pathlib import Path; import platform; assert platform.python_version() == Path(".python-version").read_text().strip(), platform.python_version()'
    "${cli[@]}" exec --workspace-folder "$workspace" uv run --no-project python -m unittest discover -s scripts/obj-verification -p test_geometry.py

    docker stop "$container" >/dev/null
    if ! "${cli[@]}" up --workspace-folder "$workspace" > "$sandbox/restart.json" 2> "$sandbox/restart.log"; then
        tail -80 "$sandbox/restart.log"
        return 1
    fi
    [ "$(jq -er .containerId "$sandbox/restart.json")" = "$container" ]
    grep -F 'Running the postStartCommand from devcontainer.json' "$sandbox/restart.log"
    grep -F 'OK: 64-bit C++14 and OpenMP compile, link and run.' "$sandbox/restart.log"
    for tool in node pi rg fd; do
        grep -F "OK: $tool (mise):" "$sandbox/restart.log"
    done
    if grep -F 'Running the postCreateCommand' "$sandbox/restart.log"; then
        echo 'postCreateCommand must not rerun on restart' >&2
        return 1
    fi
}
