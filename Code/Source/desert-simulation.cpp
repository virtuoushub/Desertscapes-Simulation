#include "desert.h"
#include "live-terrain-access.h"
#include "noise.h"

#ifdef _OPENMP
#include "ordered-terrain-access.h"
#endif

#include <cmath>
#include <limits>
#include <stdexcept>

namespace
{
constexpr int maxBounce = 3;
constexpr float abrasionEpsilon = 0.5f;
constexpr std::uint64_t splitMixIncrement = 0x9e3779b97f4a7c15ULL;

std::uint64_t Mix(std::uint64_t value)
{
	value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
	value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
	return value ^ (value >> 31);
}

class LegacyEventRandom final : public TerrainEventRandom
{
  public:
	int Index(int extent) override
	{
		return Random::Integer() % extent;
	}
	float Uniform() override
	{
		return Random::Uniform();
	}
};
} // namespace

EventLocalRandom::EventLocalRandom(const TerrainEventId &id)
    : state(Mix(Mix(Mix(Mix(id.seed + splitMixIncrement) ^ id.scenario) ^ id.step) ^ id.attempt))
{
}

std::uint64_t EventLocalRandom::Next()
{
	state += splitMixIncrement;
	return Mix(state);
}

int EventLocalRandom::Index(int extent)
{
	return int(Next() % std::uint64_t(extent));
}

float EventLocalRandom::Uniform()
{
	// The high 24 bits map exactly to floats in [0, 1).
	return float(Next() >> 40) / 16777216.0f;
}

/*!
\brief Perform a serial simulation step, retaining the historical public name.
*/
void DuneSediment::SimulationStepMultiThreadAtomic()
{
	// Attempts read and write overlapping terrain cells and must run in order.
	LiveTerrainAccess terrain(bedrock, sediments);
	LegacyEventRandom random;
	const auto attempts = std::uint64_t(nx) * ny;
	for (std::uint64_t attempt = 0; attempt < attempts; ++attempt)
		TransportAttempt(terrain, random);
	EndSimulationStep();
}

void DuneSediment::SimulationStepEventLocal(std::uint64_t seed, std::uint64_t scenario, std::uint64_t step)
{
	LiveTerrainAccess terrain(bedrock, sediments);
	const auto attempts = std::uint64_t(nx) * ny;
	for (std::uint64_t attempt = 0; attempt < attempts; ++attempt)
	{
		EventLocalRandom random({seed, scenario, step, attempt});
		TransportAttempt(terrain, random);
	}
	EndSimulationStep();
}

TerrainBatchStats DuneSediment::SimulationStepOrderedBatches(std::uint64_t seed, std::uint64_t scenario, std::uint64_t step,
                                                             const TerrainBatchOptions &options)
{
	const auto stats = RunOrderedTransport({seed, scenario, step, 0}, std::uint64_t(nx) * ny, options);
	EndSimulationStep();
	return stats;
}

TerrainBatchStats DuneSediment::RunOrderedTransport(const TerrainEventId &first, std::uint64_t attempts,
                                                    const TerrainBatchOptions &options, TerrainBatchObserver *observer)
{
#ifndef _OPENMP
	(void)first;
	(void)attempts;
	(void)options;
	(void)observer;
	throw std::runtime_error("ordered terrain batches require an OpenMP build");
#else
	using namespace ordered_terrain;
	if (nx < 2 || nx != ny || nx > std::numeric_limits<int>::max() / nx)
		throw std::invalid_argument("ordered terrain batches require square terrain with at least two samples per axis");
	if (options.workers < 1 || options.workers > 64 || options.attemptsPerBatch < 1 || options.attemptsPerBatch > 256 ||
	    options.maxCellsPerAttempt == 0 || options.maxCellsPerAttempt > 4096 ||
	    options.maxPendingPerAttempt == 0 || options.maxPendingPerAttempt > 4096)
		throw std::invalid_argument("ordered terrain batch options exceed supported bounds");

	TerrainBatchStats stats;
	if (attempts == 0)
		return stats;
	Snapshot snapshot(nx * ny, bedrock, sediments);
	OwnerTerrain owner(snapshot, bedrock, sediments);
	const auto eventId = [&](std::uint64_t ordinal)
	{
		return TerrainEventId{first.seed, first.scenario, first.step, first.attempt + ordinal};
	};
	const auto run = [&](TerrainEventAccess &terrain, const TerrainEventId &id)
	{
		if (observer)
			if (auto scripted = observer->ScriptedRandom(id))
				return RunTransportEvent(terrain, *scripted);
		EventLocalRandom random(id);
		return RunTransportEvent(terrain, random);
	};

	while (stats.attempts < attempts)
	{
		const auto start = stats.attempts;
		const int count = int(std::min(attempts - start, std::uint64_t(options.attemptsPerBatch)));
		const int requestedTeam = std::min(options.workers, count);
		int actualTeam = 0;
		std::vector<Evaluation> evaluated(count);

#pragma omp parallel num_threads(requestedTeam)
		{
#pragma omp single
			actualTeam = omp_get_num_threads();
			if (requestedTeam == 1 || actualTeam > 1)
			{
#pragma omp for schedule(static, 1)
				for (int i = 0; i < count; ++i)
				{
					auto &event = evaluated[i];
					const auto id = eventId(start + i);
					SpeculativeTerrain terrain(snapshot, event, options, id, observer);
					try
					{
						event.result = run(terrain, id);
					}
					catch (const BudgetExceeded &)
					{
						event.overBudget = true;
					}
					catch (...)
					{
						event.error = std::current_exception();
					}
				}
			}
		}
		// All workers have joined. Neither errors nor partial overlays may reach live terrain.
		if (requestedTeam > 1 && actualTeam < 2)
			throw std::runtime_error("OpenMP provided only one worker for a multi-worker terrain batch");
		for (const auto &event : evaluated)
			if (event.error)
				std::rethrow_exception(event.error);

		owner.BeginCommit();
		for (auto &event : evaluated)
		{
			const auto id = eventId(stats.attempts);
			auto disposition = TerrainBatchDisposition::Validated;
			if (event.overBudget)
			{
				++stats.overBudget;
				disposition = TerrainBatchDisposition::OverBudget;
			}
			else if (std::any_of(event.overlay.begin(), event.overlay.end(),
			                     [&](const auto &entry)
			                     { return owner.WrittenThisBatch(entry.first); }))
			{
				++stats.stale;
				disposition = TerrainBatchDisposition::Stale;
			}

			if (disposition == TerrainBatchDisposition::Validated)
			{
				for (const auto &entry : event.overlay)
					if (entry.second.written)
						owner.Write(entry.first, entry.second.value);
			}
			else
			{
				ReplayTerrain replay(owner);
				event.result = run(replay, id);
				replay.Commit();
			}

			++stats.attempts;
			if (observer)
				observer->Committed(id, event.result, disposition);
		}
	}
	return stats;
#endif
}

/*!
\brief Some operations are performed every five iteration
to improve computation time.
*/
void DuneSediment::EndSimulationStep()
{
	static int simulationStepCount = 0;

#pragma omp atomic
	simulationStepCount++;

	if (simulationStepCount % 5 == 0)
	{
		// Bedrock stabilization is required if abrasion is turned on
		// To avoid unrealistic bedrock shapes. However, the repose angle of the material
		// Can be changed (we use 68 degrees, see desert.h static variables).
		if (abrasionOn)
			StabilizeBedrockAll();
	}
}

/*!
\brief Main simulation entry point. This function performs
a single simulation step at a random cell in the terrain.
*/
void DuneSediment::SimulationStepWorldSpace()
{
	LiveTerrainAccess terrain(bedrock, sediments);
	LegacyEventRandom random;
	TransportAttempt(terrain, random);
}

TerrainEventResult DuneSediment::RunTransportEvent(TerrainEventAccess &terrain, TerrainEventRandom &random) const
{
	return TransportAttempt(terrain, random);
}

template <class Terrain>
TerrainEventResult DuneSediment::TransportAttempt(Terrain &terrain, TerrainEventRandom &random) const
{
	Vector2 windDir;

	// (1) Select a random grid position (Lifting)
	const int startI = random.Index(nx);
	const int startJ = random.Index(ny);
	const Vector2i source(startI, startJ);
	const int start1D = ToIndex1D(source);

	// Compute wind at start cell
	ComputeEventWind(terrain, startI, startJ, windDir);

	// No sediment to move
	if (terrain.Read(TerrainLayer::Sediment, start1D) <= 0.0)
		return {TerrainEventOutcome::NoSediment, source, source, 0};
	// Wind shadowing probability
	if (random.Uniform() < EventShadow(terrain, startI, startJ, windDir))
	{
		StabilizeEventSediment(terrain, startI, startJ);
		return {TerrainEventOutcome::Shadowed, source, source, 0};
	}
	// Vegetation can retain sediments in the lifting process
	if (vegetationOn && random.Uniform() < vegetation.Get(start1D))
	{
		StabilizeEventSediment(terrain, startI, startJ);
		return {TerrainEventOutcome::Vegetation, source, source, 0};
	}

	// (2) Lift grain at start cell
	terrain.Add(TerrainLayer::Sediment, start1D, -matterToMove);

	// (3) Jump downwind by saltation hop length (wind direction). Repeat until sand is deposited.
	int destI = startI;
	int destJ = startJ;
	Vector2 pos = bedrock.ArrayVertex(destI, destJ);
	int bounce = 0;
	while (bounce < maxBounce)
	{
		// Compute wind at the current cell
		ComputeEventWind(terrain, destI, destJ, windDir);

		// Compute new world position and new grid position (after wind addition)
		pos = pos + windDir;
		SnapWorld(pos);
		bedrock.CellInteger(pos, destI, destJ);

		// Conversion to 1D index to speed up computation
		int destID = ToIndex1D(destI, destJ);

		// Abrasion of the bedrock occurs with low sand supply, weak bedrock and a low probability.
		if (abrasionOn && random.Uniform() < 0.2 && terrain.Read(TerrainLayer::Sediment, destID) < 0.5)
			Abrade(terrain, destI, destJ, windDir);

		const float p = random.Uniform();

		// Shadowed cell
		if (p < EventShadow(terrain, destI, destJ, windDir))
			break;

		// Sandy cell - 60% chance of deposition (if vegetation == 0.0)
		const float sand = terrain.Read(TerrainLayer::Sediment, destID);
		if (sand > 0.0 && p < 0.6 + (vegetationOn ? (vegetation.Get(destID) * 0.4) : 0.0))
			break;
		// Empty cell - 40% chance of deposition (if vegetation == 0.0)
		if (sand <= 0.0 && p < 0.4 + (vegetationOn ? (vegetation.Get(destID) * 0.6) : 0.0))
			break;

		// Perform reptation at each bounce
		bounce++;
		if (random.Uniform() < 1.0 - vegetation.Get(start1D))
			Reptate(terrain, destI, destJ, bounce);
	}
	// Both an accepted hop and exhaustion of the hop limit deposit exactly once.
	terrain.Add(TerrainLayer::Sediment, ToIndex1D(destI, destJ), matterToMove);

	// Perform reptation after deposition.
	if (random.Uniform() < 1.0 - vegetation.Get(start1D))
		Reptate(terrain, destI, destJ, bounce);

	// (4) Check for the angle of repose on the original cell
	StabilizeEventSediment(terrain, startI, startJ);

	// (5) Check for the angle of repose on the destination cell
	StabilizeEventSediment(terrain, destI, destJ);
	return {TerrainEventOutcome::Deposited, source, Vector2i(destI, destJ), bounce};
}

/*!
\brief Performs the reptation process as described in the paper.
Although some observations have been made in geomorphology about the impact
of reptation, we didn't find any particular change with or without reptation activated.
Still, implementation is provided if someone wants to try it.
*/
void DuneSediment::PerformReptationOnCell(int i, int j, int bounce)
{
	LiveTerrainAccess terrain(bedrock, sediments);
	Reptate(terrain, i, j, bounce);
}

template <class Terrain>
void DuneSediment::Reptate(Terrain &terrain, int i, int j, int bounce) const
{
	// Compute amount of sand to creep; function of number of bounce.
	int b = Math::Clamp(bounce, 0, 3);
	float t = float(b) / 3.0f;
	float se = Math::Lerp(matterToMove / 2.0f, matterToMove, t);
	float rReptationSquared = 2.0 * 2.0;
	Vector2 p = bedrock.ArrayVertex(i, j);

	// Distribute sand at the 2-steepest neighbours
	Vector2i nei[8];
	float nslope[8];
	int n = Math::Min(2, EventSedimentFlow(terrain, Vector2i(i, j), tanThresholdAngleSediment, nei, nslope));
	int nEffective = 0;
	for (int k = 0; k < n; k++)
	{
		Vector2i next = nei[k];
		float sei = se / n;

		// We don't perform reptation if the grid discretization is too low.
		// (If cells are too far away from each other in world space)
		Vector2 pk = bedrock.ArrayVertex(next.x, next.y);
		if (SquaredMagnitude(p - pk) > rReptationSquared)
			continue;

		// Distribute sediment to neighbour
		terrain.Add(TerrainLayer::Sediment, ToIndex1D(next), sei);

		// Count the amount of neighbour which received sand from the current cell (i, j)
		nEffective++;
	}

	// Remove sediment at the current cell
	if (n > 0 && nEffective > 0)
		terrain.Add(TerrainLayer::Sediment, ToIndex1D(i, j), -se);
}

/*!
\brief Compute the wind direction at a given cell.
\param i cell coordinate
\param j cell coordinate
\param windDir wind direction
*/
void DuneSediment::ComputeWindAtCell(int i, int j, Vector2& windDir) const
{
	ComputeEventWind(LiveTerrainRead(bedrock, sediments), i, j, windDir);
}

template <class Terrain>
void DuneSediment::ComputeEventWind(const Terrain &terrain, int i, int j, Vector2 &windDir) const
{
	// Base wind direction
	windDir = wind;

	// Modulate wind strength with sediment layer: increase velocity on slope in the direction of the wind
	Vector2 g = sediments.GradientFrom(i, j, [&](int x, int y)
	                                   { return terrain.Read(TerrainLayer::Sediment, ToIndex1D(x, y)); });
	float similarity = 0.0f;
	float slope = 0.0f;
	if (g != Vector2(0.0f) && windDir != Vector2(0.0f))
	{
		similarity = Math::Clamp(Dot(Normalize(g), Normalize(windDir)));
		slope = Math::Clamp(Magnitude(g));
	}

	// Wind velocity is doubled in the best case
	float t = (similarity + slope) / 2.0f;
	windDir = Math::Lerp(windDir, 2.0f * windDir, t);
}

/*!
\brief This functions performs the abrasion algorithm described in the paper,
which is responsible for the creation of yardang features.
\param i cell i
\param j cell j
\param windDir wind direction at this cell
*/
void DuneSediment::PerformAbrasionOnCell(int i, int j, const Vector2& windDir)
{
	LiveTerrainAccess terrain(bedrock, sediments);
	Abrade(terrain, i, j, windDir);
}

template <class Terrain>
void DuneSediment::Abrade(Terrain &terrain, int i, int j, const Vector2 &windDir) const
{
	int id = ToIndex1D(i, j);

	// Vegetation protects from abrasion
	float v = vegetationOn ? vegetation.Get(id) : 0.0f;

	// Bedrock resistance [0, 1] (1.0 equals to weak, 0.0 equals to hard)
	// Here with a simple sin() function, but anything could be used: texture, noise, construction trees...
	// In the paper, we used various noises octaves combined with each other.
	// Note: To get a more interesting look on the yardangs, turbulent wind is required. It is not provided
	// In this implementation.
	const Vector2 p = bedrock.ArrayVertex(i, j);
	const float freq = 0.08f;
	const float warp = 15.36f;
	float h = (sinf((p.y * freq) + (warp * PerlinNoise::GetValue(0.05f * p))) + 1.0f) / 2.0f;

	// Wind strength
	float w = Math::Clamp(Magnitude(windDir), 0.0f, 2.0f);

	// Abrasion strength, function of vegetation, hardness and wind speed.
	float si = abrasionEpsilon * (1.0f - v) * (1.0f - h) * w;
	if (si == 0.0)
		return;

	// Transform bedrock into dust
	terrain.Add(TerrainLayer::Bedrock, id, -si);
}

/*!
\brief Check if a given grid vertex is in the wind shadow.
Use the threshold angle described in geomorphology papers, ie. ~[5, 15]°.
\param i x coordinate
\param j y coordinate
\param unitWindDir unit wind direction.
\returns true of the vertex is in shadow, false otherwise.
*/
float DuneSediment::IsInShadow(int i, int j, const Vector2& windDir) const
{
	return EventShadow(LiveTerrainRead(bedrock, sediments), i, j, windDir);
}

template <class Terrain>
float DuneSediment::EventShadow(const Terrain &terrain, int i, int j, const Vector2 &windDir) const
{
	const auto height = [&](const Vector2 &sample)
	{
		return bedrock.BilinearFrom(sample, [&](int x, int y)
		                            { return terrain.Read(TerrainLayer::Bedrock, ToIndex1D(x, y)); }) +
		       sediments.BilinearFrom(sample, [&](int x, int y)
		                              { return terrain.Read(TerrainLayer::Sediment, ToIndex1D(x, y)); });
	};
	const float windStepLength = 1.0;
	const Vector2 windStep = Vector2(
		windDir[0] > 0.0f ? windStepLength : windDir[0] < 0.0f ? -windStepLength : 0.0f,
		windDir[1] > 0.0f ? windStepLength : windDir[1] < 0.0f ? -windStepLength : 0.0f
	);
	Vector2 p = bedrock.ArrayVertex(i, j);
	Vector2 pShadow = p;
	float rShadow = 10.0f;
	float hp = height(p);
	float ret = 0.0;
	while (true)
	{
		pShadow = pShadow - windStep;
		if (pShadow == p)
			break;
		Vector2 pShadowSnapped = pShadow;
		SnapWorld(pShadowSnapped);

		float d = Magnitude(p - pShadow);
		if (d > rShadow)
			break;

		float step = height(pShadowSnapped) - hp;
		float t = (step / d);
		float s = Math::Step(t, tanThresholdAngleWindShadowMin, tanThresholdAngleWindShadowMax);
		ret = Math::Max(ret, s);
	}
	return ret;
}

/*!
\brief Wraps a world point into the half-open terrain bounds.
*/
void DuneSediment::SnapWorld(Vector2& p) const
{
	const Vector2 lower = box.BottomLeft();
	const Vector2 upper = box.TopRight();
	for (int axis = 0; axis < 2; ++axis)
	{
		// World points follow ArrayVertex's (z, x) order, opposite to the box.
		const float lo = lower[1 - axis];
		const float hi = upper[1 - axis];
		if (p[axis] >= lo && p[axis] < hi)
			continue;

		const double period = double(hi) - lo;
		const double offset = std::fmod(double(p[axis]) - lo, period);
		const float wrapped = float(offset < 0.0 ? hi + offset : lo + offset);
		// A point just below the seam can round to the excluded upper edge.
		p[axis] = wrapped == hi ? std::nextafter(hi, lo) : wrapped;
	}
}
