#include "desert.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
class ShiftedTerrain : public DuneSediment
{
  public:
	ShiftedTerrain()
	{
		nx = ny = 5;
		box = Box2D(Vector2(10, -8), Vector2(14, -4));
		bedrock = ScalarField2D(nx, ny, box, 0.0f);
		sediments = ScalarField2D(nx, ny, box, 0.0f);
	}

	bool CheckHop() const
	{
		// ArrayVertex returns (z, x): from (i=1, j=3) the hop crosses both seams.
		Vector2 sample = bedrock.ArrayVertex(1, 3) + Vector2(6, -6);
		SnapWorld(sample);
		int i, j;
		bedrock.CellInteger(sample, i, j);
		return i == 3 && j == 1 && bedrock.Inside(sample);
	}

	void AddUpwindRidge()
	{
		bedrock.Set(2, 3, 4.0f);
	}
};

bool CheckRectangularField(int nx, int ny)
{
	// Box coordinates are (x, z), but world samples are (z, x).
	ScalarField2D field(nx, ny, Box2D(Vector2(-12, -6), Vector2(0)));
	const auto plane = [](float x, float z)
	{ return 2 * x - 5 * z + 7; };
	int index = 0;
	for (int i = 0; i < nx; ++i)
		for (int j = 0; j < ny; ++j)
		{
			int row, column;
			field.ToIndex2D(index, row, column);
			if (row != i || column != j || field.ToIndex1D(i, j) != index || field.ToIndex1D(Vector2i(i, j)) != index)
			{
				std::fprintf(stderr, "%dx%d: index %d must map to and from (%d, %d)\n", nx, ny, index, i, j);
				return false;
			}
			field.Set(index++, plane(-12 + i * 12.0f / (nx - 1), -6 + j * 6.0f / (ny - 1)));
		}

	const float seam = std::nextafter(0.0f, -1.0f);
	for (const Vector2 &p : {Vector2(0), Vector2(-6, 0), Vector2(0, -12), Vector2(-6, -12),
	                         Vector2(seam, -2.5f), Vector2(-1.25f, seam), Vector2(-3.5f, -7.25f)})
	{
		const float sample = field.GetValueBilinear(p);
		if (!(std::fabs(sample - plane(p.y, p.x)) < 1e-5f))
		{
			std::fprintf(stderr, "%dx%d: wrong sample %g at (%g, %g)\n", nx, ny, sample, p.x, p.y);
			return false;
		}
	}

	// A column past the edge can alias the next row inside the flat vector.
	const auto checkedRead = [&](int i, int j)
	{
		if (!field.Inside(i, j))
		{
			std::fprintf(stderr, "%dx%d: gradient read outside field at (%d, %d)\n", nx, ny, i, j);
			std::exit(1);
		}
		return field.Get(i, j);
	};
	const Vector2 slope(2, -5);
	for (int i = 0; i < nx; ++i)
		for (int j = 0; j < ny; ++j)
			if (!(field.GradientFrom(i, j, checkedRead) == slope) || !(field.Gradient(i, j) == slope))
			{
				std::fprintf(stderr, "%dx%d: wrong gradient at (%d, %d)\n", nx, ny, i, j);
				return false;
			}
	return true;
}

bool CheckWrap(const DuneSediment &dune, Vector2 position, const Vector2 &expected)
{
	const Vector2 original = position;
	dune.SnapWorld(position);
	if (position == expected)
		return true;

	std::fprintf(stderr, "wrap (%g, %g): got (%g, %g), expected (%g, %g)\n",
	             original.x, original.y, position.x, position.y, expected.x, expected.y);
	return false;
}
} // namespace

int main()
{
	if (!CheckRectangularField(4, 3) || !CheckRectangularField(3, 4))
		return 1;

	ShiftedTerrain dune;
	if (!CheckWrap(dune, Vector2(-6.25f, 11.5f), Vector2(-6.25f, 11.5f)) ||
	    !CheckWrap(dune, Vector2(-8, 10), Vector2(-8, 10)) ||
	    !CheckWrap(dune, Vector2(-4, 14), Vector2(-8, 10)) ||
	    !CheckWrap(dune, Vector2(-8.5f, 14.25f), Vector2(-4.5f, 10.25f)) ||
	    !CheckWrap(dune, Vector2(-6 + 4000000, 11 - 4000000), Vector2(-6, 11)) ||
	    !CheckWrap(dune, Vector2(-8 - 4000000, 10 + 4000000), Vector2(-8, 10)))
		return 1;

	const DuneSediment unitTerrain(Box2D(Vector2(0), Vector2(1)), 0.0f, 0.0f, Vector2(1, 0));
	const float justBelowZero = std::nextafter(0.0f, -1.0f);
	if (!CheckWrap(unitTerrain, Vector2(justBelowZero, 0.5f), Vector2(std::nextafter(1.0f, 0.0f), 0.5f)))
		return 1;

	const ScalarField2D upperSeam(5, 5, Box2D(Vector2(-1), Vector2(0)), 2.0f);
	if (upperSeam.GetValueBilinear(Vector2(justBelowZero, -0.5f)) != 2.0f)
	{
		std::fputs("a sample rounded to the upper seam must use the last interpolation interval\n", stderr);
		return 1;
	}

	if (!dune.CheckHop())
	{
		std::fputs("wrapped hop sampled the wrong cell on the shifted grid\n", stderr);
		return 1;
	}

	const Vector2 wind(1, 0);
	if (dune.IsInShadow(2, 4, wind) != 0.0f)
	{
		std::fputs("an upper-edge vertex on flat terrain must not be shadowed\n", stderr);
		return 1;
	}
	dune.AddUpwindRidge();
	if (dune.IsInShadow(2, 0, wind) != 1.0f)
	{
		std::fputs("the ridge just across the seam must shadow the lower-edge vertex\n", stderr);
		return 1;
	}
}
