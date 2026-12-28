import unittest
from io import StringIO

from geometry import verify

HEIGHTFIELD = "2 2 0 0 1 1\n0\n3\n1\n4\n"
FACE = "f 1//1 2//2 4//4"
OBJ = f"""g Obj
v 0 0 0
v 0 3 1
v 1 1 0
v 1 4 1
vn -0.267261 0.534522 -0.801784
vn -0.267261 0.534522 -0.801784
vn -0.267261 0.534522 -0.801784
vn -0.267261 0.534522 -0.801784
f 4//4 3//3 1//1
{FACE}
"""


class GeometryTest(unittest.TestCase):
    def test_accepts_matching_grid(self):
        self.assertIn(
            "4 vertices, 2 faces", verify(StringIO(HEIGHTFIELD), StringIO(OBJ))
        )

    def test_accepts_either_cell_diagonal(self):
        mesh = OBJ.replace("f 4//4 3//3 1//1", "f 1//1 2//2 3//3").replace(
            FACE, "f 2//2 4//4 3//3"
        )
        verify(StringIO(HEIGHTFIELD), StringIO(mesh))

    def test_rejects_corruption(self):
        for mesh, reason in (
            (OBJ.replace("v 1 4 1", "v 1 4.01 1"), "vertex 4"),
            (OBJ.replace("v 1 4 1", "v 1 nan 1"), "vertex 4"),
            (OBJ.replace(FACE, ""), "coverage"),
            (OBJ.replace(FACE, "f 3//3 1//1 4//4"), "coverage"),
            (OBJ.replace(FACE, "f 1//1 2//2 3//3"), "coverage"),
            (OBJ.replace(FACE, "f 4//4 2//2 1//1"), "winding"),
            (OBJ.replace(FACE, "f 1//1 2//2 5//5"), "index"),
            (OBJ.replace(FACE, "f 1//2 2//2 4//4"), "index"),
            (OBJ.replace("0.534522 -0.801784", "-0.801784 0.534522"), "normal 1"),
        ):
            with (
                self.subTest(reason=reason, mesh=mesh),
                self.assertRaisesRegex(ValueError, reason),
            ):
                verify(StringIO(HEIGHTFIELD), StringIO(mesh))

    def test_rejects_mismatched_heightfield(self):
        with self.assertRaisesRegex(ValueError, "vertex 4"):
            verify(StringIO(HEIGHTFIELD.replace("4\n", "4.01\n")), StringIO(OBJ))

    def test_rejects_truncated_heightfield(self):
        with self.assertRaisesRegex(ValueError, "heightfield.*sample"):
            verify(StringIO(HEIGHTFIELD.removesuffix("4\n")), StringIO(OBJ))


if __name__ == "__main__":
    unittest.main()
