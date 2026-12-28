# OBJ mesh export for simulated dunes

Tracking: `Desertscapes-Simulation-mvq`

## Problem Statement

How might we let the maintainer inspect simulated dunes in 3D and give researchers a way to verify the exported geometry, without changing the default JPEG workflow? Blender is the first compatibility target for people who eventually want to work with the meshes outside the simulator.

## Recommended Direction

Run a local spike with the existing `DuneSediment::ExportObj()` API. Export the transverse dune beside `transverse.jpg`, before the next scenario replaces the terrain. Compare the OBJ with the heightfield from that same simulation state, rather than treating the JPEG as the numeric reference.

Require both geometry verification and visual inspection. A parser can catch a mesh that looks plausible but has incorrect elevations, topology, or normals. For quick inspection, open the OBJ in an existing browser viewer running locally. Start with orbit and zoom; use an axis indicator and wireframe if available to spot flipped terrain or missing triangles. Separately, try one import of the same OBJ in Blender as the first downstream compatibility check. If Blender is unavailable, record the browser viewer used and leave Blender compatibility unverified.

## Key Assumptions to Validate

- The exporter represents the heightfield faithfully. Check the real transverse OBJ for grid dimensions and extents, vertex elevations, triangle coverage and winding, and vertex normal direction. Use a small non-square fixture to expose indexing errors that a square grid can hide.
- The mesh is useful for inspection without manual repair. Open the same transverse OBJ in the local browser viewer and check whether the terrain is upright and whether the ridges, boundaries, and shading look right. Record the viewer version, import settings, and any adjustments required. Record the Blender import result separately.

## MVP Scope

Generate one transverse OBJ and inspect it using both checks above. Record how to reproduce the experiment, what passed or failed, and whether the existing API is ready to document as a supported workflow or needs a fix first. Consider an opt-in export option only if the experiment shows that requiring a rebuild is a barrier for the intended users.

## Not Doing

- No new CLI flag or changes to default JPEG outputs.
- No exporter fixes bundled into the experiment; record findings and track fixes separately.
- No custom viewer, live reload, or simulation playback in the spike. If repeated exports make manual reopening a bottleneck, consider a local reload button that preserves the camera before automating it.
- No new format or mandatory viewer dependency.

## Spike Results

A temporary C++14/OpenMP driver ran the same 300 transverse steps as [`main.cpp`](../../Code/Source/main.cpp), then wrote the JPEG, the OBJ, and a full-precision `Height(i, j)` dump from that single terrain state. It linked `desert.cpp`, `desert-flow.cpp`, and `desert-simulation.cpp` with `g++ -std=c++14 -O2 -fopenmp -ICode/Include`. The parser compared the OBJ to the dump, not the JPEG. Run the driver in a temporary working directory; the simulation's normal entry point does not need to change. Exact heights below describe this run, not a required byte-for-byte result of rerunning the threaded simulation.

| Check | Finding |
| --- | --- |
| Transverse positions | All 65,536 vertices matched the 256 × 256 source grid within OBJ text precision. Both horizontal axes span 0–256; the elevation range was approximately 0.708–5.856, with a maximum absolute elevation error of 0.0000051. |
| Transverse triangles | All 130,050 triangles wound upward, with two per grid cell and no unreferenced vertices. |
| Transverse vertex normals | At the time of the spike, the exporter wrote normal components in X/Z/Y order but positions in X/Y/Z order (Y-up). All 65,536 normals matched the swapped finite-difference reference within `1e-5`, using the exporter's vertical weight to isolate the axis change. Of those, 32,301 had a negative Y component despite the upward face winding. |
| Non-square fixture | A test-only 3 × 4 subclass exposed unsupported grid assumptions: 10 distinct positions for 12 vertex records, no valid coverage in the last strip, plus two downward and one degenerate projected triangle. The public constructors create square grids; this does not show a problem with the transverse topology. |
| Local browser | Online 3D Viewer 0.16.0, served on loopback, loaded all vertices and triangles in headless Chromium 141. Orbit and zoom worked; screenshots showed recognizable transverse ridges and an intact boundary, but the visual check did not validate the shading normals. |
| Blender | Blender 4.5.3 imported the same OBJ in background mode with Forward `-Z` and Up `Y`. Counts matched, the elevation mapped to world Z, all face normals pointed up, and the mesh retained custom normals. No interactive Blender shading check was performed. |

**Recommendation:** keep OBJ experimental. It is useful for local inspection of square terrain, but fix the normal axes before recommending it to researchers or adding an opt-in export flag (`Desertscapes-Simulation-r23`). Track the square-grid constraint separately (`Desertscapes-Simulation-4vh`). There is no demonstrated need for a custom viewer or another format.

Local evidence, if still present: `/tmp/desert-obj-spike.yQvaHU/` contains `probe.cpp`, `check_obj.py`, `transverse.obj`, `transverse.heights`, the JPEG, browser screenshots and test harness, and Blender import results. The probe, tools, and generated meshes are not part of the repository.

## Normal-Axis Fix

Commit `7794a5e` (2019-09-04) moved vertex elevation from Z to Y and began writing normal components in X/Z/Y order. But [`Vector2::ToVector3()`](../../Code/Include/vec.h) already put the normal's vertical component in Y. Commit `8186825` (2019-10-24) flipped the sign of the computed normal without changing the write order. In that version, a flat patch had an upward computed normal `(0, 1, 0)` but was written as `vn 0 0 1`, sideways relative to the mesh. The history shows an extra swap, not a missing conversion; it does not establish the original author's intent.

Commit `af40006` (`Desertscapes-Simulation-r23`) removed only the extra swap. Normals now use the same X/Y/Z order as positions, with Y up. The gradient calculation, vertical weight of `2`, vertex positions, and face winding are unchanged. `make -C tests` checks an asymmetrically sloped 3 × 3 grid for the expected unit normals and upward face winding; the test failed on the original serializer and passed after the fix.

A fresh transverse export had all 65,536 normals match the Y-up finite-difference reference within `1e-5`, with none pointing downward. Every vertex still matched the source grid within OBJ text precision, and all 130,050 triangles wound upward and covered the grid. The same OBJ loaded in Online 3D Viewer 0.16.0 and imported in Blender 4.5.3 with Forward `-Z` and Up `Y`. Local rerun evidence is in `/tmp/desert-obj-normals.SZ1MMi/` if still present. This fix does not add rectangular-grid support (`Desertscapes-Simulation-4vh`), an export flag, or new default outputs.

## Repeat the Viewer Checks

OBJ export remains a research and verification tool. There is no OBJ command-line option, and the normal simulator still writes only JPEGs.

From a checkout with Docker and a running local Linux-container engine:

```bash
bash scripts/check-obj-viewers.sh
```

The first run builds a tool image and downloads dependencies; it can take several minutes. The image supplies the compiler, headless Chromium, Online 3D Viewer, and Blender. No host browser, GPU, Blender installation, or files from an earlier spike are needed. The export and both viewer checks run with networking disabled; the browser reads the OBJ from a loopback server inside the container.

The command prints a new evidence directory. It saves `transverse.obj`, `transverse.heights` (grid dimensions, horizontal bounds, and round-trip precision elevations from the same run), `geometry.log`, browser screenshots before and after orbit and zoom, `browser.log`, `blender.log`, build logs, and the Git revision and image ID. The geometry check compares positions and elevations within OBJ text precision, verifies that upward faces tile every cell, and checks the exported Y-up normals against finite differences of the recorded heights. The viewer checks separately verify mesh counts, browser camera movement, and Blender orientation and custom-normal import. Inspect the screenshots for visual quality. A geometry failure makes the command exit nonzero even if the viewers both succeed.

To recheck a saved OBJ and snapshot pair without Docker:

```bash
python3 scripts/obj-verification/geometry.py /path/to/transverse.heights /path/to/transverse.obj
```

Run the checker tests with `python3 -B -m unittest discover -s scripts/obj-verification -p test_geometry.py`; `make -C tests` still covers the C++ normal-axis regression. Use `ruff check` and `ruff format` for the Python scripts, and `npx --yes @biomejs/biome@latest check --write scripts/obj-verification/browser.cjs` for the JavaScript check. Neither formatter is needed to run verification.
