# Implementation plan: Correct terrain transport before restoring parallelism

Source: `Code/` review at `af125ad`. Beads is the task tracker; this document records implementation order, design decisions, and review gates.

## Goal and scope

Address the unsafe shared-grid access, incorrect periodic wrapping, diagonal repose threshold, and lost grain at the saltation hop limit. Ship a correct serial baseline before deciding whether to restore parallel transport. Preserve the existing public entry point and output formats. Rectangular-grid support, broader sediment-model changes, and reproducing historical JPEGs byte for byte are out of scope.

## Design decisions

- Contain the race at the simulation entry point, not in GNU Make flags, so all builds get the safeguard. Preserve the number of transport attempts and the existing maintenance cadence. Keep OpenMP available to test a future parallel implementation. The review found unsynchronized accesses by inspection; its five clean sanitizer runs do not establish safety.
- Use the configured origin and extent for periodic wrapping. Keep the field's existing axis convention and square-grid assumptions; test both direct wrapping and its use by transport and shadow sampling.
- Use the actual neighbor distance in both repose checks. Preserve normalized flow shares. Test at nonzero thresholds because the existing weighting test cannot detect this bug.
- Proposed saltation policy: if no hop accepts deposition, place the lifted grain at the final reachable cell, exactly once, before final stabilization. Use a deterministic test that isolates saltation from secondary sediment movement; do not use a libc-specific seed as the regression contract.

## Task index

| Phase | Bead | Work |
|---|---|---|
| Correctness | `Desertscapes-Simulation-n3p` | Contain the race with serial terrain transport. Start here. |
| Correctness | `Desertscapes-Simulation-5qj` | Correct wrapping at translated boundaries and across multiple periods. |
| Correctness | `Desertscapes-Simulation-2kr` | Correct diagonal slope eligibility in sediment and bedrock. Independent of the simulation-loop edits. |
| Correctness | `Desertscapes-Simulation-i2v` | Conserve lifted sand at the hop limit. Depends on the serial safeguard and wrapping fix. |
| Baseline checkpoint | `Desertscapes-Simulation-znw` | Run the focused tests, fresh build, applicable C++ quality checks, and all four default scenarios. Record valid JPEG outputs and timing; review the corrected serial baseline before proceeding. |
| Concurrency decision | `Desertscapes-Simulation-woh` | Compare update models against the serial baseline and agree on required semantics, verification, and a speedup target. |
| Parallel release gate | `Desertscapes-Simulation-843` | Restore parallel transport only after design approval and verification; split implementation into focused beads once the design is known. Otherwise document why serial remains the default. |
| Deferred follow-up | `Desertscapes-Simulation-6q5` | Profile ordered transport before choosing an optimization. The benchmark measures the slowdown, not its cause. This work does not block `843`. |

The repose fix can run alongside the simulation work. The safeguard and wrapping both edit `Code/Source/desert-simulation.cpp`; land the safeguard first or coordinate those edits. Run the focused tests and build after every slice. For the baseline smoke run, use a temporary output directory and a timeout appropriate to four complete scenarios, not the review's 35-second smoke budget.

## Risks and open decisions

| Risk | Mitigation |
|---|---|
| Serial execution reduces throughput. | Measure the corrected baseline and keep it as the fallback; do not trade correctness for an unmeasured speedup. |
| Rendered terrain changes after correctness fixes. | Verify targeted invariants and validate output files; do not use byte-identical JPEGs as an acceptance criterion. |
| A sanitizer run passes without exercising concurrent updates. | Require a test that confirms multiple workers exercise overlapping terrain access, including abrasion and maintenance as applicable. Record sanitizer qualification and pair runtime evidence with a review of synchronization and transfer invariants. |

Confirm the proposed final-cell fallback during plan review. Defer the parallel update strategy, acceptable changes in event ordering, and the throughput target to the concurrency decision. Implementation awaits plan approval.
