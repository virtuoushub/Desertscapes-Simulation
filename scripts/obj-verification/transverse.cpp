#include "desert.h"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>

class VerificationTerrain : public DuneSediment
{
public:
    using DuneSediment::DuneSediment;

    bool WriteHeightfield(const char* path) const
    {
        std::ofstream out(path);
        if (!out)
            return false;
        out << std::setprecision(std::numeric_limits<float>::max_digits10);
        out << nx << ' ' << ny << ' ' << box[0][0] << ' ' << box[0][1] << ' '
            << box[1][0] << ' ' << box[1][1] << '\n';
        for (int i = 0; i < nx; ++i)
            for (int j = 0; j < ny; ++j)
                out << Height(i, j) << '\n';
        out.close();
        return static_cast<bool>(out);
    }
};

int main()
{
    VerificationTerrain dune(Box2D(Vector2(0), Vector2(256)), 3.0f, 5.0f, Vector2(3, 0));
    for (int step = 0; step < 300; ++step)
        dune.SimulationStepMultiThreadAtomic();
    if (!dune.WriteHeightfield("transverse.heights"))
    {
        std::cerr << "Could not write transverse.heights\n";
        return 1;
    }
    dune.ExportObj("transverse.obj");
}
