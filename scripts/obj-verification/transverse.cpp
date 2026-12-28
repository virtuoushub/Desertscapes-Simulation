#include "desert.h"

int main()
{
    DuneSediment dune(Box2D(Vector2(0), Vector2(256)), 3.0f, 5.0f, Vector2(3, 0));
    for (int step = 0; step < 300; ++step)
        dune.SimulationStepMultiThreadAtomic();
    dune.ExportObj("transverse.obj");
}
