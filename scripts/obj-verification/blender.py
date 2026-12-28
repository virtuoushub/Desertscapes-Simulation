from pathlib import Path

import bpy

bpy.ops.wm.read_factory_settings(use_empty=True)
result = bpy.ops.wm.obj_import(
    filepath=str(Path("transverse.obj").resolve()),
    forward_axis="NEGATIVE_Z",
    up_axis="Y",
)
assert result == {"FINISHED"}, result
(obj,) = bpy.context.selected_objects
mesh = obj.data
assert (len(mesh.vertices), len(mesh.polygons)) == (65536, 130050)
assert mesh.has_custom_normals, "OBJ custom normals were not imported"
points = [obj.matrix_world @ vertex.co for vertex in mesh.vertices]
bounds = [(min(p[i] for p in points), max(p[i] for p in points)) for i in range(3)]
width, depth, relief = (high - low for low, high in bounds)
assert abs(width - 256) < 0.001 and abs(depth - 256) < 0.001, bounds
assert 0 < relief < min(width, depth), bounds
rotation = obj.matrix_world.to_3x3()
assert all((rotation @ face.normal).z > 0 for face in mesh.polygons), (
    "Non-upward face winding"
)
print(
    f"Blender {bpy.app.version_string}: {len(mesh.vertices)} vertices, "
    f"{len(mesh.polygons)} upward faces, custom normals, world XYZ bounds {bounds}"
)
