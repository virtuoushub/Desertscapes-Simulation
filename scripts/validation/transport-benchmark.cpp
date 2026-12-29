// ADR-002: one fresh Linux process per complete workload. Run in an empty directory.
#include "desert.h"
#include "live-terrain-access.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
using Clock = std::chrono::steady_clock;
constexpr int cells = 256 * 256;
constexpr int steps[] = {300, 300, 600, 300};
constexpr float low[] = {3, 0.5, 0.5, 2};
constexpr float high[] = {5, 2, 0.5, 5};
constexpr float wind[] = {3, 5, 6, 3};
const char *names[] = {"transverse", "barchan", "yardangs", "nabkha"};

// Linux ru_maxrss can include the Python launcher before exec. VmHWM belongs to this image.
long PeakRSSKiB()
{
	std::ifstream status("/proc/self/status");
	std::string key;
	long peak = 0;
	while (status >> key)
		if (key == "VmHWM:" && status >> peak && peak > 0)
			return peak;
	throw std::runtime_error("missing process high-water mark");
}

class Trace final : public TerrainBatchObserver
{
  public:
	std::ofstream file;
	int committed = 0;
	mutable std::atomic<unsigned> workers{0};

	void AfterFirstRead(const TerrainEventId &id, int worker, int team) const override
	{
		if (id.attempt < 64 && team == 2)
			workers.fetch_or(1u << worker, std::memory_order_relaxed);
	}

	void Committed(const TerrainEventId &id, const TerrainEventResult &result, TerrainBatchDisposition) override
	{
		if (id.attempt != std::uint64_t(committed))
			throw std::runtime_error("unexpected commit order");
		const int fields[] = {int(result.outcome), result.source.x, result.source.y, result.destination.x,
		                      result.destination.y, result.rejectedHops};
		file.write(reinterpret_cast<const char *>(fields), sizeof(fields));
		++committed;
	}
};

class Scenario final : public DuneSediment
{
  public:
	using DuneSediment::DuneSediment;

	void WriteFields(std::ostream &file, bool includeVegetation) const
	{
		if (nx != 256 || ny != 256)
			throw std::runtime_error("unexpected grid size");
		for (int cell = 0; cell < cells; ++cell)
		{
			const float values[] = {bedrock.Get(cell), sediments.Get(cell), vegetation.Get(cell)};
			file.write(reinterpret_cast<const char *>(values), (includeVegetation ? 3 : 2) * sizeof(float));
		}
	}

	// Untimed only: capture outcomes before maintenance and compare both grids after it.
	void VerifyStep(TerrainEventId id, bool ordered, Trace &trace, TerrainBatchStats &total)
	{
		trace.committed = 0;
		if (ordered)
		{
			trace.workers = 0;
			const auto stats = RunOrderedTransport(id, cells, {}, &trace);
			if (trace.workers != 3)
				throw std::runtime_error("expected tracked reads from both workers");
			total.stale += stats.stale;
			total.overBudget += stats.overBudget;
		}
		else
		{
			class Access final : public TerrainEventAccess
			{
			  public:
				LiveTerrainAccess live;
				explicit Access(Scenario &dune) : live(dune.bedrock, dune.sediments)
				{
				}
				float Read(TerrainLayer layer, int cell) const override
				{
					return live.Read(layer, cell);
				}
				void Add(TerrainLayer layer, int cell, float delta) override
				{
					live.Add(layer, cell, delta);
				}
			} terrain(*this);
			for (; id.attempt < cells; ++id.attempt)
			{
				EventLocalRandom random(id);
				trace.Committed(id, RunTransportEvent(terrain, random), TerrainBatchDisposition::Validated);
			}
		}
		if (trace.committed != cells)
			throw std::runtime_error("incomplete trace");
		EndSimulationStep();
		WriteFields(trace.file, false);
	}
};
} // namespace

int main(int argc, char **argv)
{
	const std::string mode = argc == 2 ? argv[1] : "";
	const bool verify = mode == "verify-direct" || mode == "verify-ordered";
	const bool ordered = mode == "ordered" || mode == "verify-ordered";
	if (!verify && !ordered && mode != "legacy" && mode != "direct")
		return 2;
	Trace trace;
	std::ofstream initial, final;
	for (auto stream : {&initial, &final, &trace.file})
		stream->exceptions(std::ios::badbit | std::ios::failbit);
	initial.open("initial.bin", std::ios::binary);
	final.open("final.bin", std::ios::binary);
	if (verify)
		trace.file.open("trace.bin", std::ios::binary);
	for (unsigned s = 0; s < 4; ++s)
	{
		const auto start = Clock::now();
		std::srand(200 + s);
		Scenario dune(Box2D(Vector2(0), Vector2(256)), low[s], high[s], Vector2(wind[s], 0));
		dune.SetAbrasionMode(s == 2);
		dune.SetVegetationMode(s == 3);
		const auto initialized = Clock::now();
		dune.WriteFields(initial, true);
		initial.flush();
		TerrainBatchStats total;
		const auto resume = Clock::now();
		for (int step = 0; step < steps[s]; ++step)
		{
			if (verify)
				dune.VerifyStep({42, s, std::uint64_t(step), 0}, ordered, trace, total);
			else if (ordered)
			{
				// Every batch requests exactly two workers and the engine throws on a smaller team.
				const auto stats = dune.SimulationStepOrderedBatches(42, s, step);
				if (stats.attempts != cells)
					throw std::runtime_error("incomplete ordered step");
				total.stale += stats.stale;
				total.overBudget += stats.overBudget;
			}
			else if (mode == "direct")
				dune.SimulationStepEventLocal(42, s, step);
			else
				dune.SimulationStepMultiThreadAtomic();
		}
		dune.ExportJPG(std::string(names[s]) + ".jpg");
		const std::chrono::duration<double> elapsed = (initialized - start) + (Clock::now() - resume);
		dune.WriteFields(final, false);
		std::cout << names[s] << ',' << std::setprecision(12) << elapsed.count() << ',' << steps[s] * cells << ','
		          << total.stale << ',' << total.overBudget << ',' << PeakRSSKiB() << std::endl;
	}
	initial.close();
	final.close();
	if (verify)
		trace.file.close();
}
