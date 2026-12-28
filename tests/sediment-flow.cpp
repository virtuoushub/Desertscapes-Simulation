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
}
