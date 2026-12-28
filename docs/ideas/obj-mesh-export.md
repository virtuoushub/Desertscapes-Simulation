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
