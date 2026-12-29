#include "desert.h"

#include <cmath>
#include <cstdio>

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
