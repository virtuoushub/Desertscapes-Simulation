# Where the no-flag serial runs diverge

`Desertscapes-Simulation-8vo` · Evidence for [the `21g` review](../tasks/code-remediation.md#stabilization-decision-21g), not a change to the model or [ADR-002](decisions/0002-terrain-update-model.md).

**The first different exported image is Yardangs.** In a diagnostic that reproduced both sets of images, the first recorded difference was one float step in the input to the abrasion `sinf` call, before the streams disagreed on which decision consumed a random draw. This bounds the divergence in those traces. It does **not** identify the first different terrain cell or establish a unique cause of the final images.

## Unmodified controls

Two clean `git archive` extractions, one build per revision, two fresh processes per executable. Both rounds ran on the same boot, 2026-12-29 21:13:11–21:17:05 UTC by the guest clock. The paired runs used sibling logical CPUs 0 (A) and 1 (B) of core 0, AMD EPYC 7763, x86-64 Linux `6.8.0-1073-azure`, glibc 2.43, GNU Make 4.4.1, Ubuntu GCC 15.2.0 (`15.2.0-16ubuntu1`), GNU ld 2.46. These are output controls, not timings for the parallel release gate.

| Label | Source revision | SHA-256 of `G++/Out/Desertscape` | Exits |
| --- | --- | --- | --- |
| A · [corrected serial baseline](serial-simulation-baseline.md) | `ad6c660634d40cadeb66d3a693ce6534a9abbe03` | `1353ddfae6697fec5501c7066298d3eebc4cce531be071b8b778a2ee0af0e3f8` | 0, 0 |
| B · reviewed revision | `beafe18d02700b38ed0e5daa8dc57afc64087af8` | `1c377190fd6e16e981e91f2a67ad26c4e50d45815169229c26d864c0af66ab8d` | 0, 0 |

The verbose `g++` commands matched. Both used `-MMD -MP -I. -I../Code/Include -I/usr/include -O3 -m64 -mtune=native -march=native -std=c++14 -w -flto -g -fopenmp` (`native` resolved to `znver3`, contraction default `fast`). Link order: `desert-flow.o desert-simulation.o desert.o main.o`, flags `-s -m64 -L/usr/lib64 -fopenmp -flto -g`. Both executables retained their hashes. The focused tests at A (5) and B (7) passed.

Reproduce from the repository root with Bash on the same CPU layout. Keep the default scenario order and shared RNG/maintenance history; no seed override, driver replacement or simulator arguments.

```bash
set -euo pipefail
out=$(mktemp -d)
printf 'Evidence: %s\n' "$out"
for ref in ad6c660 beafe18; do
    mkdir "$out/$ref"
    git archive "$ref" | tar -x -C "$out/$ref"
    make -C "$out/$ref/G++" config=release64 verbose=1
    sha256sum "$out/$ref/G++/Out/Desertscape"
done
run() {
    local dest="$out/$1-$3" rc=0
    mkdir "$dest"
    (cd "$dest" && taskset -c "$2" timeout --kill-after=10s 15m \
        "$out/$1/G++/Out/Desertscape") > "$dest.log" 2>&1 || rc=$?
    printf '%s %s exit %d\n' "$1" "$3" "$rc"
    test "$rc" = 0
    grep -q 'Done 4/4' "$dest.log"
    sha256sum "$dest"/*.jpg
}
for pass in 1 2; do
    run ad6c660 0 "$pass" & a=$!
    run beafe18 1 "$pass" & b=$!
    wait "$a"; wait "$b"
done
```

All 16 pristine files verified and decoded as nonblank 256×256 RGB JPEGs with [pinned Pillow](../scripts/validation/requirements.txt) 13.0.0 (libjpeg-turbo 3.2.0). Each repeat was byte-identical to its own first run. For each pair take `ImageChops.difference(A, B)` and count pixels with any nonzero channel. The three absolute-difference channels were identical; peak and mean absolute error below use one channel over all 65,536 pixels, in 8-bit levels.

| File | Bytes A / B | Changed pixels | Peak | Mean absolute error |
| --- | ---: | ---: | ---: | ---: |
| `transverse.jpg` | 37,468 / 37,468 | 0 | 0 | 0 |
| `barchan.jpg` | 34,888 / 34,888 | 0 | 0 | 0 |
| `yardangs.jpg` | 44,687 / 46,215 | 64,963 | 88 | 19.0559 |
| `nabkha.jpg` | 31,385 / 31,479 | 60,704 | 49 | 6.7813 |

| JPEG | Revision | SHA-256, both passes |
| --- | --- | --- |
| Transverse | A and B | `50afa657739b35b423493e6811e38e6439782a4df4c8382ba1de6d72825cc2f4` |
| Barchan | A and B | `274d14c3c77f984a3c8fc5ab844b581de1dd05e75486a892ab69339441b7b81c` |
| Yardangs | A | `ff14edb43af1275728c193d24022fd42ab6b0e740a8355118928efe82db2cb04` |
| Yardangs | B | `b28a38222ab3eb15f9d688e41d7632c409c9a48bb44dfe74197a3f7a840050ff` |
| Nabkha | A | `54ee9e874a2de58f0cace347f35a86b1337ca9452895bcbe24ab445590b0c03b` |
| Nabkha | B | `75387221e7bd7b5b51585dfd7d92abb0597eaa7811150ec3f381e0f47fed43ef` |

## A diagnostic that retained the split

The [earlier checksum driver](../tasks/code-remediation.md) matched 1,504 pairs of layer checksums but lost the JPEG split. It cannot establish pristine grid equality. Here the original `main.o` stayed in the link. In separate diagnostic links, omit `-s`, append a non-LTO logging object (`g++ -std=c++14 -O2 -fno-lto -c`) and `-Wl,--wrap=rand,--wrap=sinf`. No scenario or seed changes. Each wrapper calls its real function once and returns its result unchanged. **Before comparing records**, require all four diagnostic JPEGs to match their own pristine hashes, not merely differ between A and B. Both links passed, exited 0, and repeated with logical CPU assignments reversed, including byte-identical traces within each revision.

To reconstruct the record format, map each `rand` return address relative to the executable base to its inlined call site using `objdump -dC` and `addr2line -i` on that diagnostic link. Reject unknown sites. Emit one ASCII tag followed by the four little-endian result bytes, no padding. For abrasion emit `X` and the binary32 input, then `Y` and the binary32 output. Compare complete records in order. The source lines below refer to the pinned versions, not current HEAD.

| `rand` tags in semantic order | A lines | B lines |
| --- | --- | --- |
| `C` constructor (`desert.cpp`) | 59 | 59 |
| `I J S V` source row, column, shadow, vegetation (`desert-simulation.cpp`) | 60, 61, 71, 77 | 257, 258, 269, 275 |
| `A D R F` abrasion gate, deposition, bounce reptation, final reptation | 106, 110, 136, 147 | 303, 306, 322, 329 |

| Diagnostic | Executable SHA-256 | Records | Trace SHA-256 |
| --- | --- | ---: | --- |
| A | `c6e4c755cb4e831a7387a6342e912e09c216973234bf0c1690781249fe473311` | 399,329,103 | `94de225b031025cfef5490db47b31305d95a2506232e47d081ddf5edc69e3264` |
| B | `e6ead860643e5edc2464076e5610d86279ad8a4a23da9ce04ac2a830353cbd13` | 399,174,314 | `9ad2c609377410f2d74476e0e9afac85da53b644e654a6ca1306f57671dca581` |

### Earliest observations, not a causal chain

Indices are zero-based. Each trace has 98,304,000 `I,J` pairs and four blocks of 65,536 constructor draws. Count `I` tags since the scenario constructor and divide the current attempt ordinal by 65,536 to get step and within-step attempt.

1. **First unequal value: Yardangs step 0, attempt 375**, source `(188,97)`. The first 174,733,347 records agree, including the abrasion draw `100689474`. The first `sinf` argument differs by one ULP (`0x4136e51b` A vs `0x4136e51c` B); results are `0xbf681eb3` vs `0xbf681eac`. The difference is present *before* the library evaluates the sine. This does not establish that earlier unobserved arithmetic, positions or layer values matched.
2. **First unequal tag: Yardangs step 2, attempt 63,410**, source `(158,190)`. Following shadow draw `2013773995`, record 175,996,025 uses `88334355` for A's abrasion gate but B's **next source row**. With vegetation disabled, this is consistent with B exiting on shadow while A proceeds to a hop. Earlier corresponding `rand()` values agree; 4,364 sine inputs already differ. This is not a different random number at the same draw ordinal.
3. **Nabkha starts at a different RNG offset.** The fourth constructor begins after 319,632,457 vs 319,574,616 `rand()` calls (57,841 apart); its first draws are `1771960216` vs `1666801635`. Initialization consumes the same process-global stream as transport. Nabkha therefore is not an independent matched-input test of vegetation behavior.

## Candidate mechanism: which product rounds first

For the abrasion expression `p.y * 0.08f + 15.36f * noise` (A line 252, B line 452), A rounds the position product then fuses the noise product with the addition. B rounds the noise product then fuses the position product. Noise itself is inlined in A versus a call in B. These observations concern the no-flag path, not B's ordered kernel.

For symbols, relink the same four objects with only `-s` omitted, **without** the wrappers. `objcopy --dump-section .text=...` followed by `cmp` returned 0 within each pair. SHA-256 of the stripped and symbol-bearing `.text` sections respectively matched at `6fdd84a4516310ead3828a259e45d1f68c56489184276c89225d10ee3b7dd197` (A) and `7082e692098ec8126d375f4bad73b93def022e9ceb6312dc50f4445c26c5df56` (B). This is not a claim that the logging builds have identical machine code.

Annotated `objdump -dC` excerpt: hex offsets in the symbol link / wrapped link, AT&T operand order, with `.rodata` references written as float constants. Both links per revision show the same contraction choice.

```text
A  8b1e / 8d1e   vmulss      [0.08f],  %xmm2, %xmm6   # round p.y * freq
   8b47 / 8d47   vmovss      %xmm6, 0x58(%rsp)
   8c2b / 8e2b   vmovss      0x58(%rsp), %xmm6
   8eed / 90ed   vfmadd132ss [15.36f], %xmm6, %xmm0   # noise * warp + rounded product
   8ef6 / 90f6   call        sinf / __wrap_sinf
B  fa48 / fc48   call        PerlinNoise::GetValue
   fa4d / fc4d   vmulss      [15.36f], %xmm0, %xmm0   # round noise * warp
   fa55 / fc55   vmovss      -0xfc(%rbp), %xmm3       # reload p.y
   fa5d / fc5d   vfmadd231ss [0.08f],  %xmm3, %xmm0   # p.y * freq + rounded product
   fa66 / fc66   call        sinf / __wrap_sinf
```

A standalone calculation at grid cell `(188,102)` with `p.y` bits `0x433cbcbd` and noise bits `0xbe748951` reproduces the two input words by explicitly evaluating those two `std::fma` forms. That noise value came from a separate grid scan compiled with `-ffp-contract=off`; `fast` in the scan instead gave `0xbe748959` and neither target word. The trace did not measure the actual destination or the intermediate noise bits. This demonstrates sensitivity, **not proof** that contraction alone explains the split.

## What to test next

Capture destination, position and noise bits immediately before the first unequal call. Before interpreting them, require each capture-only build to reproduce **both** its four pristine JPEG hashes and its existing trace through the first unequal `X/Y` pair (records 0–174,733,348 inclusive, excluding new side-channel data). Matching JPEGs alone cannot identify the event.

If inputs match, test both explicit contraction orders in isolation. Then vary only that expression in disposable builds. Check generated code and the recorded operands up to that call for unintended LTO changes, particularly in noise generation. Reject a confounded comparison. Track the first `X`, the first tag change, the fourth constructor offset and both final image sets. Different incoming operands point upstream; agreement at one call alone cannot explain a whole run. Avoid a global compiler-flag change as the sole intervention.

**Recommendation for `21g`:** keep A as a pinned historical control, not a JPEG golden test. Compare future changes against a fresh same-toolchain, pre-change control, preserve the unseeded no-argument run as a separate observation, and match initialization, draw inputs and maintenance phase for event/grid claims. Keep exact direct-versus-ordered checks. Neither image agreement nor this investigation establishes pristine layer parity or warrants changing the serial default, physics or release flags.
