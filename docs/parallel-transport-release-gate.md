# Parallel terrain transport release gate

**Decision: keep legacy serial as the default.** Ordered batches remain available behind `--ordered-batches` on OpenMP builds. This is the `Desertscapes-Simulation-843` checkpoint on 2026-12-29, testing the simulator at `beafe18d02700b38ed0e5daa8dc57afc64087af8`. The [ADR-002 release criteria](decisions/0002-terrain-update-model.md#verification-and-release-gate) are unchanged. This checkpoint adds a repeatable parallel probe and records a no-go; it does not change simulator behavior.

| Check | Result |
| --- | --- |
| `make -C tests` and fresh GNU Make `release64` build | Passed. The ordered fixture exercises actual post-read worker overlap, read-only conflicts, new replay writes, abrasion, and fifth-step owner maintenance. `scripts/check-cpp.sh` passed with five existing cppcheck advisories. |
| Complete default scenario smoke test | Passed. All 1,500 steps completed and the four default JPEGs fully decoded as nonblank 256 × 256 images. This is a serial smoke test, not a parallel race probe or a performance comparison. |
| Source review of the ordered event path | No untracked mutable terrain access found in the reviewed path, under ADR-002's single-owner constraint. See below. |
| Qualified parallel ThreadSanitizer / Archer | **Passed in a two-vCPU Linux guest.** All five instrumented runs of the overlapping fixture completed without a race report. Native TSan startup on this host remains inconclusive. |
| Full-workload event and grid comparison | **Passed.** The direct event-local and two-worker ordered traces matched byte for byte. Legacy serial is a timing control, not the event oracle. |
| [Native performance](#native-release-comparison) | **Failed.** Ordered batches took 8.61× the legacy median time and 8.72× the direct median time. Keep parallel transport opt-in. |

## Source review and order checks

- [Transport and sampling](../Code/Source/desert-simulation.cpp): `TransportAttempt` uses layer-and-cell access for source and landing sediment, gradient neighbors, both layers of bilinear shadow samples, and abrasion debits. Reptation uses the same sediment slope and transfer paths. Direct accesses on the worker path are to immutable geometry, wind, configuration or vegetation. RNG draws are local to the event identity, including on replay.
- [Gravity and maintenance](../Code/Source/desert-flow.cpp): sediment availability, height comparisons and all queued credits/debits use the event adapter. Speculation limits pending and cumulative queue insertions. Bedrock sorting and relaxation operate on live terrain only in maintenance. The step calls maintenance after `RunOrderedTransport` returns, not inside the worker or commit loops.
- [Adapters and owner commit](../Code/Source/ordered-terrain-access.h): the workers read a copy of both layers and read their own private writes. The OpenMP region ends before footprint validation; the owner publishes accepted writes and successful replay writes, stamps both by layer and cell, and updates the copy before the next batch. Replay reads the current live state and keeps writes private until it succeeds.
- [Focused fixture](../tests/ordered-terrain-batches.cpp): a bounded rendezvous checks two distinct worker IDs after real tracked reads and before the first commit. The fifth-step test places the only lift and decisive abrasion in the final attempt of a multi-batch step. Moving maintenance immediately before the final commit in a scratch copy failed the assertion that the peak must not spread. The test does not add instrumentation to release builds.

These checks do not authorize simultaneous callers, exports during stepping, or claims about unexercised paths. The existing maintenance phase is process-wide.

## Default smoke and JPEG validation

The fresh GCC 15.2.0/OpenMP build ran without arguments in an empty directory on Linux `6.8.0-1073-azure` (x86-64, two logical CPUs visible, AMD EPYC 7763). It printed `Done 4/4` and exited `0`. The images were not compared byte-for-byte to a historical build.

| Image | Steps | Bytes |
| --- | ---: | ---: |
| `transverse.jpg` | 300 | 37,468 |
| `barchan.jpg` | 300 | 34,888 |
| `yardangs.jpg` | 600 | 46,215 |
| `nabkha.jpg` | 300 | 31,479 |

From the repository root, use a fresh executable and a separate, temporary JPEG-validation venv. The [validation requirements](../scripts/validation/requirements.txt) pin Pillow to `13.0.0`. Pillow and `uv` are only needed for this optional validation, not for the simulator, the C++ test suite, or the devcontainer.

```bash
(
    set -euo pipefail
    out=$(mktemp -d)
    make -C G++ "OBJDIR=$out/obj" "TARGETDIR=$out/bin"
    mkdir "$out/images"
    (cd "$out/images" && timeout -k 10 360 "$out/bin/Desertscape")

    uv venv "$out/jpeg-validation"
    uv pip sync --python "$out/jpeg-validation/bin/python" scripts/validation/requirements.txt
    "$out/jpeg-validation/bin/python" scripts/validation/check-scenario-jpegs.py "$out/images"
)
```

The validator checks each expected filename, format and dimensions, fully decodes the image, and rejects a uniform image. It does not assess physical fidelity or pixel equivalence. The checkpoint also verified that a uniform JPEG returns a nonzero status.

## Qualified parallel rerun

Use Clang with its matching compiler-rt, libomp and Archer on a runner where sanitizer startup qualifies:

```bash
bash scripts/check-threadsanitizer.sh --self-test
bash scripts/check-threadsanitizer.sh --ordered-batches
```

The self-test checks status preservation, requires Archer's TSan startup diagnostic in addition to generic OMPT registration, and rejects an ordered run without the fixture's completion marker. The ordered mode qualifies empty-program and OpenMP/Archer startup before running the fixture. All five runs must be clean and include both startup diagnostics and the completion marker. A simulation race report exits `1` even if registration or completion is missing; failed qualification or an incomplete simulation run without a race report exits `2`. The no-argument mode still exercises serial transport and cannot qualify the parallel path.

### Guest result

A clean clone of `7b138d7e68027246a68e15221b89473f36af0b49` ran the committed harness in a [network-isolated QEMU guest](parallel-transport-guest.md) with two virtual CPUs, 2 GiB RAM, Ubuntu Linux `7.0.0-56-generic` and Clang `18.1.8` with matching compiler-rt, libomp and Archer. LLVM 18 can append Archer's startup message to libomp's tool-search line. The harness now matches the full Archer diagnostic anywhere on that line while still requiring OMPT registration. Its self-test failed before that correction and passed afterward.

The first guest run of this commit passed startup but timed out compiling the fixture while native tests were running (compiler status `124`, harness `2`). After stopping competing work, a separate run with unchanged timeouts passed end to end. All three empty controls, three OpenMP/Archer controls and five simulation processes exited `0`. Each simulation log contained both startup diagnostics and the post-read overlap completion marker. No TSan race was reported; the harness returned `0`. The guest revision and harness and fixture hashes matched the checkout. The two console captures are `/tmp/desert-843-resume.HTo61L/guest.log` and `isolated.log` respectively.

A separate sensitivity check in the same guest setup deliberately wrote to a shared local integer from two OpenMP workers without synchronization. TSan reported conflicting writes and exited `99`; the classifier returned `1`. This control was not part of the five simulation runs. Its log is `/tmp/desert-843-guest.3iG5lf/sensitivity.log`. The clean result covers only the exercised simulation paths and does not predict native performance.

### Native startup failures

On this runner the installed Ubuntu Clang `21.1.8 (6ubuntu1)` initially lacked `libclang_rt.tsan*.a`. The checkpoint set `TSAN_CXX` to `/tmp/desert-843-gate.2AI9Th/clang-tsan`, a wrapper that passed Clang 21 `-resource-dir` pointing into the locally extracted `libclang-rt-21-dev`, and set `TSAN_LLVM_LIBDIR=/usr/lib/llvm-21/lib`. The empty program linked, but `empty-1` exited `99` with “encountered an incompatible memory layout but was unable to disable ASLR.” A rerun with the stricter classifier also stopped during empty-program qualification (one clean startup, then the same failure on `empty-2`; logs in `/tmp/desert-tsan.l6zQ41/`). Neither run reported a data race or changed host security settings.

A follow-up used Ubuntu Clang `18.1.8 (20ubuntu8)` with matching compiler-rt, libomp and Archer extracted under `/tmp`, without installing packages or changing host security settings. The empty executable linked, but `empty-1` exited `139` after a TSan runtime check failed; the harness returned `2` (inconclusive). A separate `strace -e trace=personality` run of that empty executable showed the initial personality query succeeding and `personality(PER_LINUX|ADDR_NO_RANDOMIZE)` returning `-1 EPERM (Operation not permitted)` before the process received `SIGSEGV`. This confirms that the runner denied TSan's attempt to disable ASLR; it provides no evidence about simulator races. See `/tmp/desert-tsan.BmRbHJ/` for the harness logs and `/tmp/desert-843-tsan-triage.AFl8zb/clang18-personality.trace` for the trace.

Separately, the original ordered fixture linked using the same Clang 21 wrapper, the harness's `-std=c++14 -O1 -g -fsanitize=thread -no-pie -fopenmp` flags and LLVM 21 headers and libraries. See `/tmp/desert-843-gate.2AI9Th/build-ordered-tsan.log` and `ordered-tsan` in the same directory. That was a build-only check, not a qualified execution. An uninstrumented Clang/OpenMP fixture did pass; that is functional evidence only.

Ubuntu LLVM `22.1.2` also failed the first native empty control with the layout error (status `99`, harness `2`; `/tmp/desert-tsan.BIc7cv/`). Local evidence paths in this report are temporary and may not survive the workspace.

## Native release comparison

**No-go: the ordered implementation missed both time limits.** The fresh comparison at `dbd85947d2947069d0f729df99dfe133dc48eea6` ran from 16:30:05 to 18:17:14 UTC on 2026-12-29. It used GCC 15.2.0, Linux `6.8.0-1073-azure`, two visible AMD EPYC 7763 logical CPUs, `OMP_DYNAMIC=FALSE` and `OMP_THREAD_LIMIT=2`. All 21 timed processes and both untimed checks completed on one boot. None of the five measurements from the earlier interrupted comparison were reused. The runner returned `1` (completed, speed target missed), not `2` (inconclusive).

Times are in seconds. Each total is the median of seven **whole runs**, not the sum of the scenario medians. Peak RSS is the highest reported process high-water mark across the seven timed runs of that mode.

| Mode | Transverse | Barchan | Yardangs | Nabkha | Median total | Peak KiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Legacy serial | 18.406 | 17.266 | 25.301 | 13.303 | 74.374 | 6,896 |
| Direct event-local | 18.239 | 17.035 | 25.123 | 13.110 | 73.417 | 6,884 |
| Ordered, two workers | 152.812 | 153.019 | 217.417 | 116.474 | 640.165 | 8,008 |

The ordered median had to be at most 59.499 s against legacy and 58.733 s against direct. Even the fastest ordered run (634.392 s) took longer than the slowest control (80.492 s). Every scenario exceeded the 10% regression limit against both controls. Each run made 98,304,000 attempts. Each ordered run replayed 959,895 stale attempts and none for budget exhaustion. These counts do not identify the cause of the slowdown.

All 23 processes started from matching initial fields, and all 92 JPEGs decoded as nonblank 256 × 256 images. Both untimed traces contained the same event results and both post-maintenance grids for all 1,500 steps. The ordered check observed both workers on tracked reads in the first batch of every step. Each trace was 3,145,728,000 bytes (SHA-256 `bd409e507d856744f72e0f0caaf9879a79847d3e1aedbf77db1f2326c7105760`). This comparison covers the tested workload, not all possible terrains or worker counts.

The run used driver SHA-256 `2607783b44454876335b279b48500e1dd5e8db250c8ab6256cbcf7f3621012d1`. The local evidence directory `/workspaces/desert-843-benchmark.pkEE0Z/` contains `benchmark-metadata.txt`, `native.log`, `native.status`, `native/checkpoint.json` and per-process `native/*/report.csv` files. These workspace artifacts are not required to repeat the comparison.

### Reproduce the comparison

Run on an otherwise idle Linux x86-64 host, **not** under emulation or sanitizers. Use Python 3.11 or newer. Allow several hours and at least 7 GiB free for the two full traces and supporting files, plus space for any interrupted traces. From the repository root in Codespaces (elsewhere substitute a persistent directory for `/workspaces`):

```bash
(
    set -euo pipefail
    out=$(mktemp -d /workspaces/desert-benchmark.XXXXXX)
    echo "Native evidence: $out"
    uv venv "$out/validation"
    uv pip sync --python "$out/validation/bin/python" scripts/validation/requirements.txt
    g++ -std=c++14 -m64 -O3 -mtune=native -march=native -flto -g -fopenmp \
        -ICode/Include -ICode/Source scripts/validation/transport-benchmark.cpp \
        Code/Source/{desert,desert-flow,desert-simulation}.cpp -s -o "$out/benchmark"
    "$out/validation/bin/python" -u scripts/validation/run-transport-benchmark.py \
        "$out/benchmark" "$out/native" 2>&1 | tee "$out/native.log"
)
```

The [runner](../scripts/validation/run-transport-benchmark.py) rotates the starting mode across seven rounds of legacy, direct event-local and ordered execution. Each process runs the four scenarios in the same order with 300, 300, 600 and 300 steps, starting at maintenance count zero. Each scenario therefore starts at phase zero modulo five. Constructor seeds are `200` through `203`; event-local transport uses seed `42` and scenario IDs `0` through `3`. The runner compares SHA-256 hashes of the initial bedrock, sediment and vegetation fields, validates all JPEGs, and compares final event-local grids byte for byte.

The [driver](../scripts/validation/transport-benchmark.cpp) times initialization, transport including replay, maintenance and JPEG export. It excludes field dumps and validation. Each `report.csv` row records scenario, seconds, attempts, stale replays, budget replays and process peak RSS so far in KiB (`VmHWM`, excluding the Python launcher). Total time is the sum of the four scenario times. The ordered engine requests two workers for every full 64-attempt batch and rejects smaller teams. The two additional untimed processes record every event outcome, source, destination, rejected hop count and both complete grids after each step. The ordered trace also requires both worker IDs on tracked reads in the first batch of every step.

A pass requires equal full traces and the [ADR-002 thresholds](decisions/0002-terrain-update-model.md#verification-and-release-gate): ordered median total time at most 80% of **each** control's median and no scenario median more than 10% slower than either control. Exit `0` means pass, `1` means the completed comparison missed the speed target and `2` indicates an incomplete or invalid comparison. Never infer a pass from partial CSV files. Rollback from the opt-in is a fresh run without `--ordered-batches`.

### Resume an interrupted native comparison

Save the printed evidence path. The runner atomically replaces `native/checkpoint.json` **after** each complete, validated process. A CSV row marks a scenario, not a checkpoint. A second runner cannot acquire the same output lock while the first runner or its driver is active. If interrupted, set `out` to the original evidence directory and run from the repository root:

```bash
(
    set -euo pipefail
    : "${out:?Set out to the saved native evidence directory}"
    if [[ ! -x "$out/validation/bin/python" ]]; then
        uv venv --allow-existing "$out/validation"
    fi
    uv pip sync --python "$out/validation/bin/python" scripts/validation/requirements.txt
    "$out/validation/bin/python" -u scripts/validation/run-transport-benchmark.py \
        --resume "$out/benchmark" "$out/native" 2>&1 | tee -a "$out/resume.log"
)
```

Resume rechecks file hashes, JPEGs, reports and fields before reusing a contiguous sequence of completed runs. It moves uncheckpointed output to `incomplete-*/` and restarts that entire process, preserving the original interleaving and maintenance history. Both untimed verification runs follow the same rules. Old output directories without a manifest cannot be resumed automatically.

The driver digest, workload, OpenMP settings, CPU affinity, kernel and Linux boot ID must match. A container restart on the same host boot may qualify; a reboot or replacement VM requires a new comparison, even if `/workspaces` survived. If recorded evidence changed or the machine is incompatible, preserve the old directory and start fresh. Do not edit the manifest to force a match.
