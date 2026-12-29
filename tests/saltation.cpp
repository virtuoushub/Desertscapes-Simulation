#include "desert.h"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <vector>

namespace
{
constexpr int gridSize = 6;
constexpr int startRow = 2;
constexpr int startColumn = 1;
constexpr float grain = 0.125f;
constexpr int reject = RAND_MAX;
constexpr int accept = RAND_MAX / 4;
std::vector<int> draws;
std::size_t drawIndex = 0;

class FlatTerrain : public DuneSediment
{
  public:
	FlatTerrain()
	{
		nx = ny = gridSize;
		box = Box2D(Vector2(0), Vector2(gridSize - 1));
		cellSize = 1.0f;
		wind = Vector2(1, 0);
		matterToMove = grain;
		bedrock = ScalarField2D(nx, ny, box, 0.0f);
		vegetation = ScalarField2D(nx, ny, box, 0.0f);
		sediments = ScalarField2D(nx, ny, box, 0.0f);
		sediments.Set(startRow, startColumn, grain);
	}
};

bool RunCase(const char *label, std::initializer_list<int> hopDraws, int destination)
{
	FlatTerrain dune;
	// Select the source cell and let it lift. Subsequent draws control deposition
	// and suppress reptation. A single small grain on a flat grid cannot avalanche.
	draws = {startRow, startColumn, reject};
	draws.insert(draws.end(), hopDraws);
	drawIndex = 0;
	dune.SimulationStepWorldSpace();
	if (drawIndex != draws.size())
	{
		std::fprintf(stderr, "%s: expected %zu random draws, got %zu\n", label, draws.size(), drawIndex);
		return false;
	}

	float total = 0.0f;
	for (int i = 0; i < gridSize; ++i)
		for (int j = 0; j < gridSize; ++j)
			total += dune.Sediment(i, j);

	const float source = dune.Sediment(startRow, startColumn);
	const float deposit = dune.Sediment(startRow, destination);
	if (source == 0.0f && deposit == grain && total == grain)
		return true;

	std::fprintf(stderr, "%s: expected an empty source and %g at column %d; got source=%g, deposit=%g, total=%g\n",
	             label, grain, destination, source, deposit, total);
	return false;
}
} // namespace

extern "C" int __wrap_rand()
{
	const std::size_t index = drawIndex++;
	return index < draws.size() ? draws[index] : reject;
}

int main()
{
	const bool early = RunCase("first hop accepts", {accept, reject}, startColumn + 1);
	const bool last = RunCase("last hop accepts", {reject, reject, reject, reject, accept, reject}, startColumn + 3);
	const bool exhausted = RunCase("all hops reject", {reject, reject, reject, reject, reject, reject, reject}, startColumn + 3);
	return early && last && exhausted ? 0 : 1;
}
