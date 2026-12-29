#include "desert.h"

#include <cmath>
#include <cstdio>

class EqualDropTerrain : public DuneSediment
{
public:
    EqualDropTerrain()
    {
        sediments.Fill(1.0f);
        sediments.Set(11, 10, 0.0f); // East of (10, 10).
        sediments.Set(11, 9, 0.0f);  // Southeast of (10, 10).
    }
};

class ReposeTerrain : public DuneSediment
{
  public:
	ReposeTerrain(bool sand, float spacing)
	{
		nx = ny = 3;
		box = Box2D(Vector2(0), Vector2(2 * spacing));
		cellSize = spacing;
		bedrock = ScalarField2D(nx, ny, box, 0.0f);
		sediments = ScalarField2D(nx, ny, box, 0.0f);
		ScalarField2D &layer = sand ? sediments : bedrock;
		layer.Fill(1.0f);
		layer.Set(2, 1, 0.0f);        // Unit drop to a cardinal neighbor.
		layer.Set(0, 2, 0.0f);        // Unit drop to a diagonal neighbor.
		layer.Set(1, 2, 1.0f - 0.6f); // At threshold for a unit cardinal distance.
		layer.Set(2, 2, 1.0f - 0.6f); // Below threshold for a unit-grid diagonal.
	}
};

static bool CheckReposeThreshold(bool sand)
{
	const auto flow = sand ? &DuneSediment::CheckSedimentFlowRelative : &DuneSediment::CheckBedrockFlowRelative;
	const char *material = sand ? "sediment" : "bedrock";
	const ReposeTerrain unitGrid(sand, 1.0f);
	Vector2i neighbors[8];
	float weights[8];
	const int count = (unitGrid.*flow)(Vector2i(1, 1), 0.6f, neighbors, weights);
	bool cardinal = false;
	bool diagonal = false;
	for (int i = 0; i < count; ++i)
	{
		cardinal |= neighbors[i].x == 2 && neighbors[i].y == 1;
		diagonal |= neighbors[i].x == 0 && neighbors[i].y == 2;
	}
	if (count != 2 || !cardinal || !diagonal)
	{
		std::fprintf(stderr, "%s: expected only the unit-drop cardinal and diagonal neighbors, got %d neighbors\n", material, count);
		return false;
	}

	const ReposeTerrain wideGrid(sand, 2.0f);
	if ((wideGrid.*flow)(Vector2i(1, 1), 0.6f, neighbors, weights) != 0)
	{
		std::fprintf(stderr, "%s: doubling cell spacing should make all slopes ineligible\n", material);
		return false;
	}
	return true;
}

int main()
{
    const EqualDropTerrain terrain;
    Vector2i neighbors[8];
    float weights[8];
    const int count = terrain.CheckSedimentFlowRelative(Vector2i(10, 10), 0.0f, neighbors, weights);
    if (count != 2)
    {
        std::fprintf(stderr, "Expected two downhill neighbors, got %d\n", count);
        return 1;
    }

    float east = -1.0f;
    float southeast = -1.0f;
    for (int i = 0; i < count; ++i)
    {
        if (neighbors[i].x == 11 && neighbors[i].y == 10)
            east = weights[i];
        if (neighbors[i].x == 11 && neighbors[i].y == 9)
            southeast = weights[i];
    }

    // Equal drops give inverse-distance weights, normalized to sum to one.
    // The diagonal should get less than half, not the half a unit distance gives it.
    const double diagonalShare = 1.0 / (1.0 + std::sqrt(2.0));
    const double tolerance = 1e-6;
    if (!(std::abs(southeast - diagonalShare) < tolerance &&
          std::abs(east - (1.0 - diagonalShare)) < tolerance))
    {
        std::fprintf(stderr, "Expected east %.7f and southeast %.7f, got %.7f and %.7f\n",
                     1.0 - diagonalShare, diagonalShare, east, southeast);
        return 1;
    }

	const bool sediment = CheckReposeThreshold(true);
	const bool bedrock = CheckReposeThreshold(false);
	return sediment && bedrock ? 0 : 1;
}
