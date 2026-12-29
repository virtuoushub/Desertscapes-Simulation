/*
	This is an example implementation of some of the results described in the paper "Desertscapes Simulation".

	No real time visualization in order to reduce dependencies. Running the program will output 4 heightfields (jpg files).

	If you have any questions, you can contact me at:
	axel(dot)paris(at)liris(dot)cnrs(dot)fr
*/

#define _CRT_SECURE_NO_WARNINGS

#include "desert.h"

#include <cstdlib>
#include <exception>
#include <string>

namespace
{
enum class TransportMode
{
	LegacySerial,
	OrderedBatches
};

struct RunOptions
{
	TransportMode mode = TransportMode::LegacySerial;
	TerrainBatchOptions batch;
};

void Usage(std::ostream &out)
{
	out << "Usage: Desertscape [--ordered-batches [--workers N]]\n"
	    << "Without flags, use legacy serial transport. Ordered batches are experimental; N is 1 to 64 (default 2).\n";
}

bool ParseOptions(int argc, char **argv, RunOptions &options)
{
	if (argc == 1)
		return true;
	if (std::string(argv[1]) != "--ordered-batches")
		return false;
	options.mode = TransportMode::OrderedBatches;
	if (argc == 2)
		return true;
	if (argc != 4 || std::string(argv[2]) != "--workers")
		return false;

	char *end = nullptr;
	const long count = std::strtol(argv[3], &end, 10);
	if (*end != '\0' || count < 1 || count > 64)
		return false;
	options.batch.workers = int(count);
	return true;
}

void Advance(DuneSediment &dune, int steps, std::uint64_t scenario, const RunOptions &options)
{
	if (options.mode == TransportMode::OrderedBatches)
	{
		// Ordered transport uses its own seed and does not consume the constructor's RNG.
		constexpr std::uint64_t transportSeed = 42;
		for (int step = 0; step < steps; ++step)
			dune.SimulationStepOrderedBatches(transportSeed, scenario, step, options.batch);
	}
	else
		for (int step = 0; step < steps; ++step)
			dune.SimulationStepMultiThreadAtomic();
}

/*!
\brief Running this program will export some
meshes similar to the ones seen in the paper.
*/
void Run(const RunOptions &options)
{
	// Transverse dunes are created under unimodal wind, as well as medium to high sand supply.
	// They are basically the default dune type obtained by any basic simulation scenario.
	std::cout << "Transverse dunes" << std::endl;
	DuneSediment dune = DuneSediment(Box2D(Vector2(0), Vector2(256)), 3.0, 5.0, Vector2(3, 0));
	Advance(dune, 300, 0, options);
	dune.ExportJPG("transverse.jpg");
	std::cout << "Done 1/4" << std::endl << std::endl;

	// Barchan dunes appears under similar wind conditions, but lower sand supply.
	std::cout << "Barchan dunes" << std::endl;
	dune = DuneSediment(Box2D(Vector2(0), Vector2(256)), 0.5, 2.0, Vector2(5, 0));
	Advance(dune, 300, 1, options);
	dune.ExportJPG("barchan.jpg");
	std::cout << "Done 2/4" << std::endl << std::endl;

	// Yardangs are created by abrasion, activated with a specific flag in our simulation.
	// Note: for more rounded yardangs, a turbulent wind is neccesary.
	std::cout << "Yardangs" << std::endl;
	dune = DuneSediment(Box2D(Vector2(0), Vector2(256)), 0.5, 0.5, Vector2(6, 0));
	dune.SetAbrasionMode(true);
	Advance(dune, 600, 2, options);
	dune.ExportJPG("yardangs.jpg");
	std::cout << "Done 3/4" << std::endl << std::endl;

	// Nabkha are created under the influence of vegetation, also a flag to turn on.
	std::cout << "Nabkha" << std::endl;
	dune = DuneSediment(Box2D(Vector2(0), Vector2(256)), 2.0, 5.0, Vector2(3, 0));
	dune.SetVegetationMode(true);
	Advance(dune, 300, 3, options);
	dune.ExportJPG("nabkha.jpg");
	std::cout << "Done 4/4" << std::endl << std::endl;
}
} // namespace

int main(int argc, char **argv)
{
	if (argc == 2 && std::string(argv[1]) == "--help")
	{
		Usage(std::cout);
		return 0;
	}
	RunOptions options;
	if (!ParseOptions(argc, argv, options))
	{
		Usage(std::cerr);
		return 2;
	}
#ifndef _OPENMP
	if (options.mode == TransportMode::OrderedBatches)
	{
		std::cerr << "Ordered terrain batches require an OpenMP build.\n";
		return 1;
	}
#endif
	try
	{
		Run(options);
	}
	catch (const std::exception &error)
	{
		std::cerr << "Simulation failed: " << error.what() << '\n';
		return 1;
	}
	return 0;
}
