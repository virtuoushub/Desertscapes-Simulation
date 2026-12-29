# ThreadSanitizer startup failure: RCA, STAMP and STPA

[Documentation and contents](../README.md#documentation-and-contents)

This incident analysis covers `Desertscapes-Simulation-uzn`. The bead closed after the original race probe ran successfully with a different toolchain in the same Codespace. That recovered the check; it did not repair GCC's ThreadSanitizer (TSan) startup or establish that the simulation is race-free.

## Root-cause analysis

| Evidence | What it establishes |
| --- | --- |
| The GCC 13.3 simulation probe emitted `FATAL: ThreadSanitizer: unexpected memory mapping` on Linux `6.8.0-1073-azure` x86-64. The command piped combined output through `head -40`. | TSan did not complete the check. Without `pipefail` or explicit status capture, the pipeline's status is `head`'s, not the probe's. The original probe exit status was not recorded. |
| An empty C++ program built with GCC TSan and `-no-pie`, without project code or OpenMP, returned `0`, `0`, then `66` with the same fatal error. | The startup failure was intermittent and did not require Desertscapes code or OpenMP. |
| Ubuntu Clang 18.1.3 passed 30 empty-program checks. With matching LLVM OpenMP and Archer loaded, five two-thread OpenMP smoke checks passed. | The alternate toolchain initialized successfully in the same Codespace in these runs, without changes to host security settings. |
| The original probe, built from a `Code/` snapshot that matched the checkout, exited `0` in five runs of `race` with no TSan reports. | No race was reported for the exercised path and schedules. This is not a race-free guarantee. |

**Supported cause:** the GCC TSan runtime could not initialize with the process memory layout it encountered. The original session did not capture the mapping source; the follow-up below identifies it in the empty reproducer. The one-off Clang probe build downgraded an existing C++14 narrowing diagnostic to a warning; `Desertscapes-Simulation-c7v` tracks fixing that in [`desert-flow.cpp`](../Code/Source/desert-flow.cpp). The separately reported cybersecurity flag (`Desertscapes-Simulation-0tf`) is not explained by this evidence; sequence alone does not establish causation.

### Follow-up: the rejected range came from TSan itself

`Desertscapes-Simulation-ww1` traced the same non-PIE empty program in the same Codespace. It was built with GCC 13.3 and dynamically linked to Ubuntu `libtsan2` package `14.2.0-4ubuntu2~24.04.2` (build ID `5fc0f2e673f5b4be0aad3d8655c5e64df1182c0e`). Of 12 traced runs, three exited `0`, seven exited `66` with `unexpected memory mapping`, and two segfaulted earlier in startup without that diagnostic. These counts describe the traced sample, not the probability of failure under normal execution.

In all seven exit-`66` runs, the rejected range began at a 3,727,360-byte anonymous allocation made by `libtsan` during `InitializeInterceptors()`. The range also covered an adjacent 1 MiB retained from an internal allocator mapping. A separate GDB run caught exit `66` and confirmed the full range was a single anonymous read/write entry in the process map. For example, in one traced failure Linux placed the interceptor allocation at `0x7805f1c72000`, inside a range TSan reserves as inaccessible in passing runs (`0x730000002000` through `0x7a0000000000`, end exclusive). In the passing runs the same allocation landed elsewhere, and TSan completed startup.

This identifies the immediate incompatibility: `libtsan` lets the kernel choose the address for its own startup allocation, then rejects the resulting mapping when it falls outside its accepted layout. The investigation did not pin this to a specific kernel change or test a GCC runtime fix. ASLR remained enabled; no host security settings changed. Clang/Archer remains the verified way to run the project check in this Codespace. Evidence, if still present: `/tmp/desert-gcc-tsan-map.BPSffu/` (`statuses.txt`, `trace-1.log`, `trace-2.log`, `stack-1.log`, and `maps-2.log`).

### Follow-up: the earlier segfault overwrote `libtsan` itself

`Desertscapes-Simulation-ht2` reran the empty non-PIE probe with the same `libtsan` build under GDB 15.1. ASLR stayed enabled (`kernel.randomize_va_space=2`, GDB `set disable-randomization off`). The bounded sample stopped after capturing all three outcomes: three normal exits, 13 layout rejections (exit `66`), and one startup `SIGSEGV`. These are debugger-sample counts, not failure-rate estimates.

GDB stopped before and after the allocator's fixed `mmap`. In the segfault run, the call succeeded and replaced the range `[0x720000000000, 0x730000002000)` with a `PROT_NONE` mapping. Before the call, that range contained `libtsan`'s executable mapping (`0x727fdff35000`–`0x727fe0006000`), including the syscall return PC (`0x727fdffcac39`). After the call, the executable mapping was gone. The process reported `SIGSEGV` at that PC (`SI_KERNEL`), before reaching `main` or emitting the layout diagnostic. In the passing run, `libtsan` was outside the reservation, remained executable, and startup reached `main` before exiting normally. The two earlier `strace` failures likewise show the reservation covering `libtsan`'s executable mapping immediately before `SIGSEGV`.

| Outcome | Selected GDB frames (most recent first) |
| --- | --- |
| Pass (`gdb-6.log`) | At the reservation: `internal_mmap` → `MmapNamed` → `MmapFixedNoAccess` → `ReservedAddressRange::Init` → allocator initialization → `__tsan::Initialize` → `_dl_init`. Later: `main`, then normal exit. |
| Segfault (`gdb-17.log`) | At `SIGSEGV`: `internal_mmap` (`sanitizer_linux.cpp:219`) → `MmapNamed` → `MmapFixedNoAccess` → `ReservedAddressRange::Init` → allocator initialization → `__tsan::Initialize` → `_dl_init`. |

Both failures are GCC TSan address-layout incompatibilities, but the immediate mechanisms differ: exit `139` is an early fixed allocator reservation replacing an existing mapping, while exit `66` is a later validation check rejecting an interceptor allocation. No host settings changed and no runtime fix was tested. Clang/Archer remains the verified review path. Full backtraces, before/after maps, the GDB command file and run outcomes are in `/tmp/desert-gcc-tsan-startup.Pdv7SJ/` if still present (`gdb-1.log` is the exit-`66` comparison). The original failures are `trace-3.log` and `trace-6.log` in the preceding evidence directory.

## STAMP: how the review could lose control of the result

The review goal is to make a defensible statement about concurrency behavior for a named revision and scenario. The loss is a false assurance decision or an inability to audit the result. The system-level hazard is **treating an unobserved or incomplete probe as a completed clean check**. There is no evidence that this happened in the incident; the fatal message was noticed.

The control loop is: **reviewer → command/harness → compiler and runner → TSan/OpenMP/Archer and simulation → harness evidence → reviewer**. The reviewer selects the revision, scenario, runtime and acceptance criteria. The harness starts and times the probe. Build diagnostics, instrumentation startup, execution output and exit status are feedback. The original pipeline was suitable for a preview but did not preserve the probe status, and the initial run did not independently qualify TSan startup. Either gap can leave the reviewer with an incorrect picture of what ran. Logs under `/tmp` are useful during diagnosis but can disappear with the workspace.

## STPA: unsafe control actions and constraints

| Control action | Unsafe context | Required constraint and verification |
| --- | --- | --- |
| Start or accept a race probe | The runner or required OpenMP instrumentation has not been checked, or the checked setup differs from the probe setup. | Run repeated empty-program and threaded OpenMP smoke checks with the selected toolchain; verify Archer registration for the probe configuration. If qualification fails, classify the probe as **inconclusive**. |
| Publish a clean result | The probe fails to build or start, times out, or only the preview command's status is available. | Save combined output and the probe's own status before previewing logs. Test the harness with a command that prints a line and exits nonzero; the preview must not turn it into a pass. |
| Publish or reuse a result | The result is issued before evidence is collected, or reused after the revision, probe, runtime or runner changes. | Bind the result to the source revision, probe input, toolchain and runtime versions, settings and run count. Requalify after relevant changes. Use **race reported**, **no race reported in the exercised run**, or **inconclusive**; avoid an unqualified “race-free.” |
| Stop or keep retrying | The check stops before it exercises the intended path, or retries hide intermittent failures by retaining only the last success. | Bound execution and retries, preserve each outcome, and report the pass/fail counts. A timeout or startup failure is not a clean run. |

`Desertscapes-Simulation-8ti` tracks making these checks repeatable and retaining their evidence. Local incident artifacts, if still present, are `/tmp/desert-tsan-smoke.d2nbIE/run-3.log` and `/tmp/desert-tsan-runner.3NN86Z/` (smoke logs, probe logs and separately captured probe statuses). The toolchain choice here records a verified recovery, not a project-wide decision to replace GCC.

## Rerun the check

The original incident predates the serial transport safeguard (`Desertscapes-Simulation-n3p`). The rerun harness still checks that Archer initializes with a separate two-thread OpenMP smoke test, but the default simulation step now runs transport on its caller. A clean simulation probe therefore covers the exercised serial path only; it does not validate concurrent terrain updates. Use the separate [`--ordered-batches` probe](parallel-transport-release-gate.md#qualified-parallel-rerun) to check the opt-in parallel path.

On Linux x86-64, use Bash, GNU coreutils, and Clang 18 with its ThreadSanitizer runtime and matching LLVM OpenMP and Archer. On Ubuntu 24.04 these are provided by `clang-18`, `libclang-rt-18-dev`, and `libomp-18-dev` with its runtime dependencies. The script does not install packages or change host security settings. `TSAN_CXX` overrides `clang++-18`; `TSAN_LLVM_LIBDIR` overrides `/usr/lib/llvm-18/lib` (for example, to use locally extracted packages).

```bash
bash scripts/check-threadsanitizer.sh --self-test
bash scripts/check-threadsanitizer.sh
```

The self-test needs no sanitizer. It verifies that a failed command keeps its nonzero status and the unpreviewed tail of its log. The review run performs three empty-program startup checks and three two-thread OpenMP/Archer checks, then attempts five runs of one fixed-seed simulation step. It stops at the first failed check or reported race rather than retrying until a run passes. The script returns `0` for **no race reported in the exercised runs**, `1` for **race reported**, and `2` for **inconclusive** (including setup or build failures, missing Archer startup, and timeouts). TSan ignores accesses from non-instrumented modules in this configuration; the result is not a claim about those modules or unexercised simulation paths.

Archive the printed evidence directory with the review. It contains full combined logs, command lines and separate exit statuses, the generated probe inputs, the Git revision and status, a patch of tracked source changes, and compiler/runtime information. Use a clean checkout for results that need to be reproduced from the revision alone.
