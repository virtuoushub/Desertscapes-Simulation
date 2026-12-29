# Parallel terrain transport release gate

**Decision: keep legacy serial as the default.** Ordered batches remain available behind `--ordered-batches` on OpenMP builds. This is the `Desertscapes-Simulation-843` checkpoint on 2026-12-29, testing the simulator at `beafe18d02700b38ed0e5daa8dc57afc64087af8`. The [ADR-002 release criteria](decisions/0002-terrain-update-model.md#verification-and-release-gate) are unchanged. This checkpoint adds a repeatable parallel probe and records a no-go; it does not change simulator behavior.

| Check | Result |
| --- | --- |
| `make -C tests` and fresh GNU Make `release64` build | Passed. The ordered fixture exercises actual post-read worker overlap, read-only conflicts, new replay writes, abrasion, and fifth-step owner maintenance. `scripts/check-cpp.sh` passed with five existing cppcheck advisories. |
| Complete default scenario smoke test | Passed. All 1,500 steps completed and the four default JPEGs fully decoded as nonblank 256 × 256 images. This is a serial smoke test, not a parallel race probe or a performance comparison. |
| Source review of the ordered event path | No untracked mutable terrain access found in the reviewed path, under ADR-002's single-owner constraint. See below. |
| Qualified parallel ThreadSanitizer / Archer | **Inconclusive.** The Clang 21 harness linked its empty TSan executable, then failed empty-program qualification with a TSan address-layout error. It did not build or run the OpenMP/Archer control or the ordered fixture. |
| Release benchmark and full-workload parallel/event-local comparison | **Not run.** The race prerequisite was already inconclusive. Neither the historical serial baseline nor the shorter `o5t` smoke comparison establishes the ≥1.25× target against both controls or the per-scenario ceiling. |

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

On this runner the installed Ubuntu Clang `21.1.8 (6ubuntu1)` initially lacked `libclang_rt.tsan*.a`. The checkpoint set `TSAN_CXX` to `/tmp/desert-843-gate.2AI9Th/clang-tsan`, a wrapper that passed Clang 21 `-resource-dir` pointing into the locally extracted `libclang-rt-21-dev`, and set `TSAN_LLVM_LIBDIR=/usr/lib/llvm-21/lib`. The empty program linked, but `empty-1` exited `99` with “encountered an incompatible memory layout but was unable to disable ASLR.” A rerun with the stricter classifier also stopped during empty-program qualification (one clean startup, then the same failure on `empty-2`; logs in `/tmp/desert-tsan.l6zQ41/`). Neither run reported a data race or changed host security settings.

Separately, the original ordered fixture linked using the same wrapper, the harness's `-std=c++14 -O1 -g -fsanitize=thread -no-pie -fopenmp` flags and LLVM 21 headers and libraries. See `/tmp/desert-843-gate.2AI9Th/build-ordered-tsan.log` and `ordered-tsan` in the same directory. That was a build-only check, not a qualified execution. An uninstrumented Clang/OpenMP fixture did pass; that is functional evidence only.

Local evidence: `/tmp/desert-843-gate.2AI9Th/` (fresh build, smoke JPEGs, focused tests and maintenance mutation), `/tmp/desert-cpp-quality.40A05z/` (fresh release build and static analysis), and `/tmp/desert-tsan.cpC0Ac/` (qualification logs and command statuses). Temporary paths may not survive the workspace. To reconsider the default, repeat the qualified parallel run and execute the complete, matched, interleaved [ADR-002 benchmark and full-workload comparison](decisions/0002-terrain-update-model.md#verification-and-release-gate). Until then, rollback from the opt-in is a fresh run without `--ordered-batches`.
