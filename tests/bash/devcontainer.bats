#!/usr/bin/env bats

setup() {
    ORIGINAL_PATH=$PATH
    source_dir="$BATS_TEST_DIRNAME/../../.devcontainer"
    SANDBOX=$(mktemp -d)
    export SANDBOX
    export CHECKOUT="$SANDBOX/checkout"
    export COMMAND_LOG="$SANDBOX/commands"
    export HOME="$SANDBOX/home"
    export TMPDIR="$SANDBOX/tmp"
    mkdir -p "$SANDBOX/bin" "$CHECKOUT/.devcontainer" "$CHECKOUT/G++" "$HOME" "$TMPDIR"
    cp "$source_dir/"{bootstrap,doctor}.sh "$CHECKOUT/.devcontainer/"
    cp "$source_dir/post-create.sh" "$CHECKOUT/.devcontainer/"
    printf '%s\n' 'echo install-beads >> "$COMMAND_LOG"' > "$CHECKOUT/.devcontainer/install-beads.sh"
    for command in sudo curl dpkg install apt-cache apt-get go make git gh g++ \
        shellcheck bats bear clang-format clang-tidy cppcheck python3 git-clang-format mise node pi rg fd; do
        cp "$BATS_TEST_DIRNAME/fixtures/devcontainer-command" "$SANDBOX/bin/$command"
        chmod +x "$SANDBOX/bin/$command"
    done
    for command in bash chmod cp dirname env grep ln ls mkdir mktemp mv rm touch; do
        ln -s "/usr/bin/$command" "$SANDBOX/bin/$command"
    done
    export PATH="$SANDBOX/bin"
    cd "$SANDBOX"
}

teardown() {
    export PATH="$ORIGINAL_PATH"
    rm -rf -- "$SANDBOX"
}

@test "creation installs locked mise tools from the checkout before building" {
    run bash "$CHECKOUT/.devcontainer/post-create.sh"
    [ "$status" -eq 0 ]
    [ "$(<"$COMMAND_LOG")" = $'mise install --locked\nmake -C G++' ]
}

@test "creation does not build after a locked install fails" {
    run env MISE_INSTALL_EXIT=7 bash "$CHECKOUT/.devcontainer/post-create.sh"
    [ "$status" -eq 7 ]
    [ ! -e "$SANDBOX/built" ]
}

@test "unit: doctor names a missing tool and still runs the OpenMP probe" {
    ln -s "$SANDBOX/bin/git" "$SANDBOX/bin/shfmt"
    run env MISSING_TOOL=clang-tidy bash "$CHECKOUT/.devcontainer/doctor.sh"
    [ "$status" -eq 1 ]
    [[ $output == *'FAIL: clang-tidy is missing or cannot run.'* ]]
    [[ $output == *'OK: 64-bit C++14 and OpenMP compile, link and run.'* ]]
    [[ $output != *'extra version line'* ]]
}

@test "doctor checks the mise-managed tools without installing anything" {
    ln -s "$SANDBOX/bin/git" "$SANDBOX/bin/shfmt"
    run bash "$CHECKOUT/.devcontainer/doctor.sh" --with-mise
    [ "$status" -eq 0 ]
    for tool in node pi rg fd; do
        [[ $output == *"OK: $tool (mise): fixture $tool"* ]]
    done
}

@test "only managed Doctor output qualifies a hosted restart" {
    ln -s "$SANDBOX/bin/git" "$SANDBOX/bin/shfmt"
    local verifier="$BATS_TEST_DIRNAME/../../scripts/check-codespace-lifecycle.sh"
    local log="$SANDBOX/creation.log" binary="$SANDBOX/bin/git"
    local before mode line
    before=$(PATH="$ORIGINAL_PATH" bash "$verifier" snapshot "$binary")
    for mode in '' --with-mise; do
        run bash "$CHECKOUT/.devcontainer/doctor.sh" ${mode:+"$mode"}
        [ "$status" -eq 0 ]
        {
            echo '$ devcontainer up'
            echo 'Running the postStartCommand from devcontainer.json...'
            printf '%s\n' "$output"
            echo 'Outcome: success User: vscode'
            echo 'devcontainer process exited with exit code 0'
        } | while IFS= read -r line; do
            printf '2026-12-29 00:13:44.000Z: %s\n' "$line"
        done > "$log"
        run env PATH="$ORIGINAL_PATH" bash "$verifier" 1 "$log" "$binary" restart "$before"
        if [[ -z $mode ]]; then
            [ "$status" -eq 1 ]
        else
            [ "$status" -eq 0 ]
        fi
    done
}

@test "doctor rejects a missing managed tool even if a system copy exists" {
    ln -s "$SANDBOX/bin/git" "$SANDBOX/bin/shfmt"
    run env MISE_MISSING_TOOL=pi bash "$CHECKOUT/.devcontainer/doctor.sh" --with-mise
    [ "$status" -eq 1 ]
    [[ $output == *'FAIL: mise-managed pi is missing or cannot run.'* ]]
    [[ $output == *'OK: 64-bit C++14 and OpenMP compile, link and run.'* ]]
}

@test "unit: doctor rejects a probe that compiles but fails at runtime" {
    ln -s "$SANDBOX/bin/git" "$SANDBOX/bin/shfmt"
    run env OPENMP_EXIT=7 bash "$CHECKOUT/.devcontainer/doctor.sh"
    [ "$status" -eq 1 ]
    [[ $output == *'FAIL: C++14/OpenMP toolchain check failed.'* ]]
}

@test "regression: empty key download never reaches APT or writes a source" {
    run env KEY_EMPTY=1 bash "$CHECKOUT/.devcontainer/bootstrap.sh"
    [ "$status" -eq 1 ]
    [ ! -e "$SANDBOX/github-cli.list" ]
    if grep -q '^apt-get ' "$COMMAND_LOG"; then return 1; fi
    [ -z "$(ls -A "$TMPDIR")" ]
}

@test "regression: inherited Yarn signature failure stops bootstrap before install or build" {
    run env APT_UPDATE_FAIL=1 bash "$CHECKOUT/.devcontainer/bootstrap.sh"
    [ "$status" -eq 100 ]
    [[ $output == *'NO_PUBKEY 62D54FD4003F6525'* ]]
    [[ $output == *'APT update failed'* ]]
    if grep -q '^apt-get install ' "$COMMAND_LOG"; then return 1; fi
    [ ! -e "$SANDBOX/built" ]
}

@test "integration: Focal without apt shfmt provisions Bats, builds, and passes doctor" {
    run env APT_SHFMT=0 bash "$CHECKOUT/.devcontainer/bootstrap.sh"
    [ "$status" -eq 0 ]
    [ -x "$HOME/.local/bin/shfmt" ]
    [ -e "$SANDBOX/built" ]
    grep -Eq '^apt-get install .* bats ' "$COMMAND_LOG"
    grep -Fxq 'deb [arch=amd64 signed-by=/etc/apt/keyrings/githubcli-archive-keyring.gpg] https://cli.github.com/packages stable main' "$SANDBOX/github-cli.list"
    run bash "$CHECKOUT/.devcontainer/doctor.sh"
    [ "$status" -eq 0 ]
    [[ $output == *'OK: fixture shfmt'* ]]
}

@test "integration: image provisioning installs tools without a workspace build" {
    mkdir -p "$SANDBOX/image"
    cp "$CHECKOUT/.devcontainer/"{bootstrap,install-beads}.sh "$SANDBOX/image/"
    run bash "$SANDBOX/image/bootstrap.sh" --provision-only
    [ "$status" -eq 0 ]
    grep -Eq '^apt-get install .* bats ' "$COMMAND_LOG"
    grep -qx install-beads "$COMMAND_LOG"
    if grep -q '^make ' "$COMMAND_LOG"; then return 1; fi
}

@test "integration: an available distro shfmt requires no Go install" {
    run bash "$CHECKOUT/.devcontainer/bootstrap.sh"
    [ "$status" -eq 0 ]
    grep -Eq '^apt-get install .* shfmt( |$)' "$COMMAND_LOG"
    if grep -q '^go ' "$COMMAND_LOG"; then return 1; fi
}

@test "fuzz: seeded checkout and temporary paths survive bootstrap and doctor" {
    local charset=$'aZ09 _-[]*?\t\n\'"\\$;()' suffix next i j pick
    RANDOM=32428
    for ((i = 0; i < 16; i++)); do
        suffix=
        for ((j = 0; j < 12; j++)); do
            pick=$((RANDOM % ${#charset}))
            suffix+=${charset:pick:1}
        done
        next="$SANDBOX/checkout-$i-$suffix"
        mv -f -- "$CHECKOUT" "$next"
        export CHECKOUT="$next" TMPDIR="$next/tmp-$suffix"
        mkdir -p -- "$TMPDIR"
        run bash "$CHECKOUT/.devcontainer/bootstrap.sh"
        [ "$status" -eq 0 ] || { printf 'bootstrap path=%q: %s\n' "$CHECKOUT" "$output"; return 1; }
        run bash "$CHECKOUT/.devcontainer/doctor.sh"
        [ "$status" -eq 0 ] || { printf 'doctor path=%q: %s\n' "$CHECKOUT" "$output"; return 1; }
        [ -z "$(ls -A "$TMPDIR")" ]
    done
}
