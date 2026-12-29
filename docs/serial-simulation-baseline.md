# Corrected serial simulation baseline

Validation for `Desertscapes-Simulation-znw`, run on 2026-12-29 at source revision `ad6c660634d40cadeb66d3a693ce6534a9abbe03`. This checkpoint changed no production code.

## What changed in the simulation

| Correction | Behavior to review |
| --- | --- |
| Serial transport (`n3p`) | Each public step makes `nx × ny` attempts on the caller and invokes maintenance once afterward. The public name, maintenance cadence, and compiler flags are unchanged. |
| Terrain wrapping (`5qj`) | Hop and shadow samples wrap relative to the actual terrain origin and extent, including translated bounds and multi-period displacements. |
| Hop exhaustion (`i2v`) | A grain that has not settled by the hop limit is deposited once in the last reachable cell. Earlier successful deposits still occur once. |
| Repose thresholds (`2kr`) | Sand and bedrock use height drop divided by the true neighbor distance to decide eligibility. Eligible neighbors still receive normalized flow shares. |

## Default scenario run

A fresh GNU Make `release64` build ran the original, unmodified `main()` once from an empty temporary directory on Ubuntu 26.04.1 LTS (x86-64, AMD EPYC 7763, 2 logical CPUs visible to the Codespace, glibc 2.43). GCC 15.2.0 used `-O3 -m64 -std=c++14 -fopenmp`. The run had a 15-minute guard and did not invoke a parallel transport path.

| Scenario | Steps | Wall time (s) | JPEG | Bytes |
| --- | ---: | ---: | --- | ---: |
| Transverse dunes | 300 | 20.193 | `transverse.jpg` | 37,468 |
| Barchan dunes | 300 | 18.134 | `barchan.jpg` | 34,888 |
| Yardangs | 600 | 27.530 | `yardangs.jpg` | 44,687 |
| Nabkha | 300 | 14.044 | `nabkha.jpg` | 31,385 |
| **Total** | **1,500** | **79.901** | | |

The simulator printed `Done 4/4` and exited `0`. Per-scenario times are wall-clock deltas between consecutive `Done` lines (from launch for the first scenario), including initialization and JPEG export. Pillow 13.0.0 verified and fully decoded all four files as nonblank 256 × 256 JPEGs. The images were not compared byte-for-byte to earlier output and are not checked into Git.

## Checks and limits

- `make -C tests` passed all five focused regressions; `make -C G++` linked a fresh executable.
- `bash scripts/check-cpp.sh` passed: clang-tidy emitted no diagnostics, and cppcheck reported five non-blocking constructor initialization-list advisories in `basics.h` and `desert.cpp`.
- All 25 `bats tests/bash` tests and ShellCheck on the devcontainer and Codespaces scripts passed.
- These are single-run reference times, not a benchmark distribution or a speedup claim. Successful image decoding does not establish physical fidelity. The serial run does not validate concurrent updates.

The [no-flag output investigation](legacy-output-drift.md) compares this revision with `beafe18`. Both repeated their own JPEGs, but Yardangs and Nabkha differed across revisions. Treat this baseline as a historical control, not a requirement for identical JPEGs.

## Reproduce locally

Start from a fresh worktree of the tested revision so that `G++/Out/Desertscape` will be built from scratch. Run the checks and then execute outside the checkout:

```bash
make -C tests
make -C G++
bash scripts/check-cpp.sh
simulator="$PWD/G++/Out/Desertscape"
out=$(mktemp -d)
(cd "$out" && time timeout --kill-after=10s 15m "$simulator")
```

Expect all four JPEGs above. Use the [dedicated JPEG-validation venv](parallel-transport-release-gate.md#default-smoke-and-jpeg-validation) to check their format, dimensions, and full decoding with pinned Pillow. If comparing performance, record the environment and measure multiple runs on the same workload and machine.
