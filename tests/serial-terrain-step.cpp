#include "desert.h"

#include <atomic>
#include <cstdio>
#include <thread>

namespace
{
constexpr int width = 3;
constexpr int height = 4;
constexpr float peak = 3.0f;

class BareTerrain : public DuneSediment
{
  public:
	BareTerrain()
	{
		nx = width;
		ny = height;
		box = Box2D(Vector2(0), Vector2(width - 1, height - 1));
		cellSize = 1.0f;
		sediments = ScalarField2D(nx, ny, box, 0.0f);
		bedrock = ScalarField2D(nx, ny, box, 0.0f);
		bedrock.Set(1, 1, peak);
		SetAbrasionMode(true);
	}
};

const BareTerrain *terrain = nullptr;
std::thread::id caller;
std::atomic<int> draws{0};
std::atomic<bool> usedWorker{false};
std::atomic<bool> maintainedDuringAttempts{false};
} // namespace

// On a bare grid each attempt draws only its two starting coordinates.
// Wrap rand in this test binary to count attempts without using a specific RNG sequence.
extern "C" int __wrap_rand()
{
	if (terrain != nullptr)
	{
		++draws;
		if (std::this_thread::get_id() != caller)
			usedWorker = true;
		if (terrain->Bedrock(1, 1) != peak)
			maintainedDuringAttempts = true;
	}
	return 0;
}

int main()
{
	BareTerrain dune;
	terrain = &dune;
	caller = std::this_thread::get_id();

	for (int step = 1; step <= 5; ++step)
	{
		draws = 0;
		dune.SimulationStepMultiThreadAtomic();
		if (draws != 2 * width * height || usedWorker)
		{
			std::fprintf(stderr, "step %d: expected %d attempts on the caller; got %d draws (worker used: %d)\n",
			             step, width * height, draws.load(), usedWorker.load());
			return 1;
		}
		const float elevation = dune.Bedrock(1, 1);
		if (maintainedDuringAttempts || (step < 5 ? elevation != peak : elevation >= peak))
		{
			std::fprintf(stderr, "step %d: expected the bedrock peak to stabilize only after the fifth step's attempts\n", step);
			return 1;
		}
	}
}
