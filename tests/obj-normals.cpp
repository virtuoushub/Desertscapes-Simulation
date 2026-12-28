#include "desert.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

class SlopedTerrain : public DuneSediment
{
public:
    SlopedTerrain()
    {
        nx = ny = 3;
        box = Box2D(Vector2(0), Vector2(2));
        bedrock = ScalarField2D(nx, ny, box, 0.0f);
        sediments = ScalarField2D(nx, ny, box, 0.0f);
        for (int i = 0; i < nx; ++i)
            for (int j = 0; j < ny; ++j)
                bedrock.Set(i, j, static_cast<float>(i + 3 * j));
    }
};

int main()
{
    const SlopedTerrain terrain;
    terrain.ExportObj("sloped.obj");
    std::ifstream obj("sloped.obj");
    std::vector<Vector3> positions;
    int normals = 0;
    int faces = 0;
    // Y is up; X and Z have different slopes. Keep the exporter's vertical weight of two.
    const double length = std::sqrt(14.0);
    const double tolerance = 1e-6;
    for (std::string line; std::getline(obj, line);)
    {
        std::istringstream row(line);
        std::string kind;
        row >> kind;
        if (kind == "v" || kind == "vn")
        {
            Vector3 value(0);
            if (!(row >> value.x >> value.y >> value.z))
                return 1;
            if (kind == "v")
                positions.push_back(value);
            else
            {
                ++normals;
                if (!(std::abs(value.x + 1.0 / length) < tolerance &&
                      std::abs(value.y - 2.0 / length) < tolerance &&
                      std::abs(value.z + 3.0 / length) < tolerance))
                {
                    std::fprintf(stderr, "Expected a unit Y-up slope normal, got (%g, %g, %g)\n",
                                 value.x, value.y, value.z);
                    return 1;
                }
            }
        }
        else if (kind == "f")
        {
            int indices[3];
            for (int& index : indices)
            {
                char first, second;
                int normal;
                if (!(row >> index >> first >> second >> normal) || first != '/' || second != '/' ||
                    index < 1 || static_cast<std::size_t>(index) > positions.size() ||
                    normal != index || normal > normals)
                    return 1;
            }
            ++faces;
            const auto ab = positions[indices[1] - 1] - positions[indices[0] - 1];
            const auto ac = positions[indices[2] - 1] - positions[indices[0] - 1];
            if (!(ab.z * ac.x - ab.x * ac.z > 0))
            {
                std::fputs("Expected an upward face winding\n", stderr);
                return 1;
            }
        }
    }
    if (positions.size() != 9 || normals != 9 || faces != 8)
    {
        std::fprintf(stderr, "Expected 9 vertices, 9 normals and 8 faces, got %zu, %d and %d\n",
                     positions.size(), normals, faces);
        return 1;
    }
}
