# Plan: Repeatable transverse OBJ geometry verification

Source: [OBJ mesh export spike](../docs/ideas/obj-mesh-export.md). Task tracking is in Beads; this file records the design and implementation order.

## Goal and scope

Extend `bash scripts/check-obj-viewers.sh` so one run checks the transverse OBJ against the exact heightfield that produced it, then reports browser and Blender compatibility separately. Do not change the exporter API, the simulator's default JPEG outputs, or support for square grids only. Do not add a standalone viewer or try to build a general-purpose OBJ parser.

## Design decisions

- Capture sample counts, horizontal bounds, and `Height(i, j)` at float round-trip precision in the existing transverse probe. Capture the reference and export the OBJ after the same 300 simulation steps with no intervening changes. Never compare against a checked-in mesh, a JPEG, or a second simulation run.
- Use a standalone standard-library Python checker for the OBJ records this exporter emits. Compare sample positions and elevations using explicit tolerances for OBJ text rounding. Require valid vertex and normal indices and full upward coverage of every cell by two nonoverlapping triangles. Compare unit Y-up normals to finite differences of the reference heights using the exporter's existing vertical weighting; do not change that weighting.
- Run the checker in the existing Docker tool image and save the reference and geometry report in the evidence directory. After a successful export, keep the geometry, browser, and Blender results independent: a failing check must make the overall run fail, but should not suppress the other reports.

## Implementation order

1. `Desertscapes-Simulation-d5d` — Same-run capture and standalone checker. Add focused tests with a small valid square fixture and cases that alter an elevation, break topology, or swap normal axes. Verify the tests and a fresh transverse capture locally before involving Docker.
2. `Desertscapes-Simulation-stp` — Docker integration and usage documentation. Depends on `Desertscapes-Simulation-d5d`. Run the full command and verify that it preserves the reference and report in addition to the existing viewer evidence. Exercise a corrupted reference separately and verify that the checker rejects it.

## Risks and verification

The threaded simulation need not be byte-for-byte reproducible; the two artifacts must come from the same run. Tolerances must accommodate text rounding without hiding an intentionally wrong elevation. Counts alone can miss duplicated triangles or missing cells, so check coverage and winding. A successful viewer import does not establish geometry correctness.

At the final checkpoint, run the focused checker tests, `make -C tests`, `make -C G++`, applicable formatter/linter checks, and `bash scripts/check-obj-viewers.sh`. Review the evidence and confirm that the regular executable and default outputs were not modified.
