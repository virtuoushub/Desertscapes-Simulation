"""Compare Desertscapes' square-grid OBJ records with a same-run height snapshot."""

import argparse
from collections import defaultdict
from math import dist, hypot, isclose, isfinite
from pathlib import Path


def read_heightfield(source):
    nx, ny, x0, z0, x1, z1 = source.readline().split()
    nx, ny = int(nx), int(ny)
    x0, z0, x1, z1 = map(float, (x0, z0, x1, z1))
    if (
        nx != ny
        or nx < 2
        or not (x1 > x0 and z1 > z0 and all(map(isfinite, (x0, z0, x1, z1))))
    ):
        raise ValueError(
            "heightfield must be a square sample grid with increasing bounds"
        )
    heights = [float(sample) for sample in source.read().split()]
    if len(heights) != nx * ny or not all(map(isfinite, heights)):
        raise ValueError(f"heightfield must contain {nx * ny} finite samples")
    return nx, (x0, z0, x1, z1), heights


def read_mesh(source):
    positions, normals, faces = [], [], []
    for line_number, line in enumerate(source, 1):
        fields = line.split()
        if not fields or fields[0] == "g":
            continue
        kind, *values = fields
        if len(values) != 3 or kind not in {"v", "vn", "f"}:
            raise ValueError(f"unsupported OBJ record on line {line_number}")
        if kind == "f":
            face = []
            for corner in values:
                vertex, normal = map(int, corner.split("//"))
                if not (
                    0 < vertex <= len(positions) and vertex == normal <= len(normals)
                ):
                    raise ValueError(
                        f"invalid OBJ vertex or normal index on line {line_number}"
                    )
                face.append(vertex - 1)
            faces.append(face)
        else:
            (positions if kind == "v" else normals).append(tuple(map(float, values)))
    return positions, normals, faces


def verify_faces(size, positions, faces):
    cells = defaultdict(list)
    for number, face in enumerate(faces, 1):
        a, b, c = (positions[v] for v in face)
        y = (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2])
        if not y > 0:
            raise ValueError(f"face {number} does not have upward winding")
        grid = [divmod(v, size) for v in face]
        i, j = min(x for x, _ in grid), min(z for _, z in grid)
        corners = {(x - i, z - j) for x, z in grid}
        missing = {(0, 0), (0, 1), (1, 0), (1, 1)} - corners
        if len(missing) != 1:
            raise ValueError(f"invalid grid coverage at face {number}")
        cells[i, j].append(missing.pop())
    if len(cells) != (size - 1) ** 2:
        raise ValueError("incomplete face coverage of the heightfield")
    for cell, omitted in cells.items():
        # Two triangles tile a cell only when they omit opposite corners.
        if len(omitted) != 2 or any(a == b for a, b in zip(*omitted)):
            raise ValueError(f"incorrect face coverage at grid cell {cell}")


def verify(heightfield, mesh):
    size, (x0, z0, x1, z1), heights = read_heightfield(heightfield)
    positions, normals, faces = read_mesh(mesh)
    if len(positions) != len(normals) or len(positions) != len(heights):
        raise ValueError(f"expected {len(heights)} vertices and normals")
    dx, dz = (x1 - x0) / (size - 1), (z1 - z0) / (size - 1)
    max_height_error = 0.0
    for index, (position, height) in enumerate(zip(positions, heights)):
        i, j = divmod(index, size)
        expected = (x0 + i * dx, height, z0 + j * dz)
        # The exporter writes six significant digits, plus float arithmetic error.
        if not all(
            isclose(a, b, rel_tol=5.1e-6, abs_tol=1e-6)
            for a, b in zip(position, expected)
        ):
            raise ValueError(f"vertex {index + 1}: got {position}, expected {expected}")
        max_height_error = max(max_height_error, abs(position[1] - height))
    for index, normal in enumerate(normals):
        i, j = divmod(index, size)
        il, ir = max(i - 1, 0), min(i + 1, size - 1)
        jl, jr = max(j - 1, 0), min(j + 1, size - 1)
        gx = (heights[ir * size + j] - heights[il * size + j]) / ((ir - il) * dx)
        gz = (heights[i * size + jr] - heights[i * size + jl]) / ((jr - jl) * dz)
        # Preserve the exporter's vertical weight; verify direction and length.
        length = hypot(gx, 2, gz)
        expected_normal = (-gx / length, 2 / length, -gz / length)
        if not (normal[1] > 0 and dist(normal, expected_normal) < 1e-5):
            raise ValueError(
                f"normal {index + 1}: got {normal}, expected {expected_normal}"
            )
    verify_faces(size, positions, faces)
    return (
        f"{size}x{size}: {len(positions)} vertices, {len(faces)} faces, "
        f"{len(normals)} Y-up normals; maximum elevation error {max_height_error:.6g}"
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("heightfield", type=Path)
    parser.add_argument("obj", type=Path)
    args = parser.parse_args()
    try:
        with args.heightfield.open() as source, args.obj.open() as mesh:
            print(verify(source, mesh))
    except (OSError, ValueError) as error:
        parser.exit(1, f"OBJ geometry check failed: {error}\n")


if __name__ == "__main__":
    main()
