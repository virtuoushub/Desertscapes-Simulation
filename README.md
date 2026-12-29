## Desertscape Simulation

<img src="https://aparis69.github.io/public_html/imgs/deserts_representative.jpg"
     alt="Deserts - representative image"
     style="float: left; margin: 5px;" />

Source code for some results shown in the paper "Desertscapes Simulation" published in Computer Graphics Forum in 2019
and presented at Pacific Graphics 2019. This is aimed at researchers, students or profesionnals who may want to reproduce **some** of the results described in the paper.

[Project Page](https://aparis69.github.io/public_html/projects/paris2019_Deserts.html).

[Paper](https://drive.google.com/file/d/1-655HLtI1zV6aHD13GYZEqdJ_Zkoa-lB/view)

This implementation has been labelled by the GRSI (Graphics Replicability Stamp Initiative), see [here](http://www.replicabilitystamp.org/) for more details.

### Documentation and contents

- [Repository overview](docs/repository-overview.md) — [Architecture](docs/repository-overview.md#3-architecture-and-data-model) · [Entry points](docs/repository-overview.md#4-main-entry-points) · [Reading path](docs/repository-overview.md#6-recommended-reading-path) · [Where to make changes](docs/repository-overview.md#7-where-to-make-changes)
- [Build and run](docs/repository-overview.md#5-how-to-build-and-run) — [Codespaces and Dev Containers](#codespaces-and-dev-containers) · [Testing](#testing) · [C++ quality checks](#c-quality-checks) · [Example heightmaps](Results/)
- [GCC 13 compatibility: why the JPEG exporter includes `<cstdint>`](docs/gcc-13-header-dependencies.md)
- [Corrected serial simulation baseline](docs/serial-simulation-baseline.md) — default scenario timings and JPEG verification
- [ThreadSanitizer startup failure: incident analysis](docs/threadsanitizer-incident-analysis.md)
- [Important notes](#important-notes) · [Citation](#citation) · [Missing features](#missing)

### Important notes
* This code is **not** the one which produced the scenes seen in the paper. Everything has been *recoded* on my side to make sure it is free to use. The original code from the paper is dependent on internal libraries of my team.
Hence, the results as well as the timings may differ from the ones in the paper.
* This is **research** code provided without any warranty. However, if you have any problem you can still send me an email or create an issue.

### Codespaces and Dev Containers

The devcontainer image installs system tools and mise at build time. On creation, `postCreateCommand` installs the locked workspace tools with mise and builds `G++/Out/Desertscape`. On each start, `postStartCommand` runs `.devcontainer/doctor.sh --with-mise` offline. Neither hook runs APT. Manual bootstrap refreshes the system tools and builds the simulator. It needs network access and passwordless sudo and uses an available Go toolchain to install pinned `shfmt` into `$HOME/.local/bin` if APT does not provide it.

[mise.toml](mise.toml) selects the current Node.js LTS and the latest stable Pi, ripgrep (`rg`), and `fd`. [mise.lock](mise.lock) records the exact versions and checksums for Linux x64 and arm64. In an existing Codespace, install [mise](https://mise.jdx.dev/getting-started.html) if it isn't already present, then run `mise install --locked` from the repository root. If your shell isn't set up for mise, run `mise exec -- pi`; otherwise run `pi`. Use `/login` inside Pi to connect your provider. Provisioning never reads or writes provider credentials.

To refresh the pins, run `mise lock --bump` with the mise release pinned in [`.devcontainer/Containerfile`](.devcontainer/Containerfile). Review the `mise.lock` diff, run `mise install --locked`, and open a PR. The lifecycle workflow validates lockfile changes, installs the locked tools in a clean devcontainer, and checks that they still run after restart. Restarting or rebuilding against the same lockfile does not advance the pins.

Bootstrap also installs the pinned, checksum-verified Beads CLI on supported Linux images. It does not initialize or sync the issue database. After the source workspace publishes its database with `bd dolt push origin`, use `bd bootstrap --dry-run` on a fresh checkout and confirm that it plans to clone Dolt data from Git origin before running `bd bootstrap`. Later updates use `bd dolt pull origin` to receive issues and `bd dolt push origin` to publish them. Git branch pushes do not transfer issues, and a Dolt push publishes the database, not just one issue. If the push reports that it cannot read the GitHub username, configure a non-interactive Git credential helper for the Dolt remote rather than adding a token to the remote URL.

For a private, single-user checkout, `chmod 700 .beads` applies Beads' recommended owner-only permissions. Check whether another user or process needs group access before changing it. Set the Git-local role that matches the checkout's purpose. In Parakeet's maintainer checkout, `git config --local beads.role maintainer` made `bd ready` use the project database instead of trying to open the contributor routing path from the original workspace (`/home/codespace/.beads-planning`). A contributor checkout should configure its own valid planning route rather than assume that machine-specific path exists.

An APT source that fails signature verification (such as an inherited Yarn source with a missing key) stops bootstrap before package installation. Repair that source using its publisher's instructions or disable it if unused; do not bypass verification. Doctor checks the tools and compiles and runs a small C++14/OpenMP test offline. From the repository root:

```bash
bash .devcontainer/bootstrap.sh            # Set up system tools and build
bash .devcontainer/doctor.sh               # Check system tools offline
bash .devcontainer/doctor.sh --with-mise   # Also check the locked workspace tools
```

To run manual smoke checks from an authenticated machine, run `bash scripts/check-codespace.sh CODESPACE_NAME`. To verify the automatic hooks instead, record `since=$(date -u +%s)` before creating a fresh Codespace or triggering a full rebuild. For a rebuild of an existing workspace, first run `make -C G++ clean` inside that Codespace to remove the previous executable and objects. Then run `bash scripts/check-codespace.sh CODESPACE_NAME --lifecycle-since "$since"` from the machine where you recorded the timestamp. This read-only check requires a new link and executable; it does not run bootstrap or either hook. For both creation and restart, the latest `devcontainer up` since the recorded timestamp must show `postStartCommand`, the OpenMP probe, successful mise checks for `node`, `pi`, `rg` and `fd`, a successful outcome and process exit code 0. A manual Doctor run without `--with-mise` cannot satisfy this check. If configuration is still running when the Codespace becomes available, rerun the check after the lifecycle log finishes. To automate the whole sequence on a dedicated test Codespace, run `bash scripts/check-codespace.sh CODESPACE_NAME --rebuild-and-restart`. This **cleans the generated simulator files, requests a full rebuild (clearing cached Docker images), then stops and starts the Codespace**. It waits for automatic lifecycle evidence and checks that the restart runs Doctor without rerunning `postCreateCommand` or replacing the executable. It uses the currently checked-out revision and does not pull changes. See the [incident write-up](docs/codespaces-incident-analysis.md) for the provisioning baseline and recovery steps.

The restart check compares the regular executable’s device, inode, birth time, modification time and SHA-256 digest. It rejects symlinks. A changed device number (for example, after a remount) or unavailable identity, including missing birth time, makes the result inconclusive. Use this check only where these identifiers are stable across restarts. Birth time helps detect inode reuse, but two snapshots cannot detect a replacement that reproduces every field or a change undone between snapshots.

### Pi issue workflow

From the repository root in a trusted Pi session, run `/reload` if needed, then use:

```text
/implement Desertscapes-Simulation-woh
```

[`/implement`](.pi/prompts/implement.md) is a Pi shortcut for the portable [`implement-bead` Agent Skill](.agents/skills/implement-bead/SKILL.md), which uses the incremental implementation skill. It checks and claims one ready Bead, works in a sibling Git worktree, runs the relevant checks, and makes a Conventional Commit. Invoking `/implement` authorizes merging the verified result into the current non-default branch and pushing both branches to `origin`; loading the skill directly does not grant that permission. A dirty or out-of-date checkout or a failed check stops delivery. If the bead calls for maintainer approval, Pi stops at that gate; `woh`, for example, is a design review, not a request to enable parallel transport. Beads sync remains a separate action.

When editing the skill, run `skills-ref validate .agents/skills/implement-bead` using the [Agent Skills reference validator](https://agentskills.io/specification#validation). That checks `SKILL.md`; Pi separately discovers and expands the slash-command template.

### Testing

Run the devcontainer Bash tests with `bats tests/bash` (install `bats` through APT if needed). The suite uses controlled command fixtures for unit, regression, and bootstrap/doctor integration tests, including Focal's missing `shfmt` package and the Yarn signing-key error. A fixed-seed fuzz test exercises checkout and temporary paths containing spaces and shell metacharacters. The suite does not need sudo or network access. [GitHub Actions](.github/workflows/bash-tests.yml) also runs bootstrap and doctor against a clean Ubuntu 24.04 container; this does not replace checking a fresh Codespace on its configured image.

The [lifecycle integration workflow](.github/workflows/devcontainer-lifecycle.yml) runs on changes to the devcontainer, mise configuration or lockfile, build inputs, or lifecycle test, and on manual dispatch. To run it locally with Docker, Node/npm, `jq`, and Bats, use `bats tests/integration/devcontainer-lifecycle.bats`. It builds, starts, and restarts a real devcontainer without needing a GitHub Codespace.

The devcontainer includes `uv` and `uvx`. For the standalone Python checks, `uv run --no-project python -m unittest discover -s scripts/obj-verification -p test_geometry.py` uses the Python version pinned in `.python-version`, downloading it on first use if needed. These tests need no project virtual environment or pip dependencies. Ubuntu's `python3` is unchanged for Doctor and existing shell scripts; Blender's `bpy` runs in Blender's own Python environment.

Running the program will output 4 .jpg files (heightmaps/elevation maps) in the current directory. Tests have been made on:
* Visual Studio 2017: double click on the solution in ./VS2017/ and Ctrl + F5 to run
* Visual Studio 2019: double click on the solution in ./VS2019/ and Ctrl + F5 to run
* Visual Studio 2022: double click on the solution in ./VS2022/ and Ctrl + F5 to run
* Ubuntu 16.04: cd ./G++/ && make && ./Out/Desertscape

The simulator uses legacy serial transport by default. To try [experimental ordered terrain batches](docs/decisions/0002-terrain-update-model.md#running-the-opt-in-prototype), run `./Out/Desertscape --ordered-batches` from `G++`, optionally followed by `--workers N` (default `2`). This mode requires OpenMP. To return to legacy behavior, start a fresh run without the flag.

If you can't compile or run the code, the four example heightmaps are available in [Results/](Results/).

### C++ quality checks

To install or refresh these tools in an existing Codespace without rebuilding it, run `bash .devcontainer/bootstrap.sh`. On Ubuntu 24.04 outside the Dev Container, install `bear clang-format clang-tidy cppcheck libomp-dev python3` with APT.

From the repository root:

```bash
bash scripts/check-cpp.sh          # check tracked and staged C++ changes since HEAD
bash scripts/check-cpp.sh HEAD~1   # include the last commit in the formatting comparison
```

Stage new C++ files before checking them. `git clang-format` uses [`.clang-format`](.clang-format) to show a patch for changed lines without rewriting files. Formatting differences fail the command. To apply the patch to the changed lines yourself, use `git clang-format HEAD -- Code tests scripts/obj-verification ':(exclude)Code/Include/stb_image_write.h'` and review the result.

Bear records a fresh GNU Make build in the printed evidence directory rather than overwriting the normal build. Its `compile_commands.json` records the actual compiler arguments for the application sources and can also be used by editors. The check runs clang-tidy with [`.clang-tidy`](.clang-tidy) and cppcheck with a copy of that database that omits the explicit system include path (`-I/usr/include`), letting cppcheck use its library models. Vendored `stb_image_write.h` is excluded from formatting checks and cppcheck diagnostics. Analyzer findings are **advisory**; read `clang-tidy.log` and `cppcheck.log` even on success. Formatting differences, build failures, and analyzer tool failures return a nonzero status. Run `make -C tests` separately for the C++ regression tests.

### Citation
If you use this code in any way, please credit the original article:
```
@article {Paris2019Desert,
    author = {Paris, Axel and Galin, Eric and Peytavie,
              Adrien and Guérin, Eric and Argudo, Oscar},
    title = {Desertscapes Simulation},
    journal = {Computer Graphics Forum},
    volume = {38},
    number = {7},
    year = {2019},
  }
```	

### Missing
There is still some things missing from the paper implementation. They might be added in the future if someone is interested. What is not in the code:
* Interactive tools showcased in the video
* Complex wind scenario and wind roses
