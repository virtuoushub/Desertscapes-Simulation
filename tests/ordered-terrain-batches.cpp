#include "desert.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <set>
#include <utility>
#include <vector>

namespace
{
constexpr int size = 17;
constexpr float grain = 0.125f;
using Cell = std::pair<TerrainLayer, int>;

void Require(bool condition, const char *message)
{
	if (!condition)
	{
		std::fprintf(stderr, "%s\n", message);
		std::exit(1);
	}
}

class Fixture : public DuneSediment
{
  public:
	explicit Fixture(float spacing = 1.0f)
	{
		nx = ny = size;
		box = Box2D(Vector2(0), Vector2((size - 1) * spacing));
		cellSize = spacing;
		matterToMove = grain;
		wind = Vector2(1, 0);
		bedrock = ScalarField2D(nx, ny, box, 0.0f);
		sediments = ScalarField2D(nx, ny, box, 0.0f);
		vegetation = ScalarField2D(nx, ny, box, 0.0f);
	}

	void Sand(int i, int j, float value = grain)
	{
		sediments.Set(i, j, value);
	}
	void Rock(int i, int j, float value)
	{
		bedrock.Set(i, j, value);
	}
	void Plant(int i, int j, float value)
	{
		vegetation.Set(i, j, value);
	}
	using DuneSediment::RunOrderedTransport;
};

class ScratchTerrain final : public TerrainEventAccess
{
  public:
	explicit ScratchTerrain(const Fixture &dune)
	{
		for (int i = 0; i < size; ++i)
			for (int j = 0; j < size; ++j)
			{
				const int cell = dune.ToIndex1D(i, j);
				values[0][cell] = dune.Bedrock(i, j);
				values[1][cell] = dune.Sediment(i, j);
			}
	}

	float Read(TerrainLayer layer, int cell) const override
	{
		reads.emplace(layer, cell);
		return values.at(static_cast<int>(layer)).at(cell);
	}
	void Add(TerrainLayer layer, int cell, float delta) override
	{
		writes.emplace(layer, cell);
		values.at(static_cast<int>(layer)).at(cell) += delta;
	}
	void Compare(const Fixture &actual) const
	{
		for (int i = 0; i < size; ++i)
			for (int j = 0; j < size; ++j)
			{
				const int cell = actual.ToIndex1D(i, j);
				Require(values[0][cell] == actual.Bedrock(i, j), "bedrock grids differ");
				Require(values[1][cell] == actual.Sediment(i, j), "sediment grids differ");
			}
	}

	mutable std::set<Cell> reads;
	std::set<Cell> writes;

  private:
	std::array<std::array<float, size * size>, 2> values;
};

struct Script
{
	int row;
	int col;
	std::vector<float> draws{1.0f, 0.0f, 1.0f}; // lift, accept first hop, skip reptation
	bool failAfterLift = false;
};

struct InjectedReplayFailure
{
};

class ScriptRandom final : public TerrainEventRandom
{
  public:
	explicit ScriptRandom(const Script &script) : script(script)
	{
	}
	int Index(int extent) override
	{
		const int index = coordinate++ == 0 ? script.row : script.col;
		Require(index >= 0 && index < extent && coordinate <= 2, "scripted start is invalid");
		return index;
	}
	float Uniform() override
	{
		if (script.failAfterLift && draw == 1)
			throw InjectedReplayFailure{};
		return script.draws.at(draw++);
	}

  private:
	const Script &script;
	int coordinate = 0;
	std::size_t draw = 0;
};

class ResultObserver : public TerrainBatchObserver
{
  public:
	explicit ResultObserver(int expectedTeam) : expectedTeam(expectedTeam)
	{
	}

	void AfterFirstRead(const TerrainEventId &, int, int team) const override
	{
		Require(team == expectedTeam, "test did not observe the requested team size");
	}

	void Committed(const TerrainEventId &id, const TerrainEventResult &result, TerrainBatchDisposition disposition) override
	{
		Require(id.attempt == results.size(), "events did not commit in attempt order");
		results.push_back(result);
		dispositions.push_back(disposition);
	}

	std::vector<TerrainEventResult> results;
	std::vector<TerrainBatchDisposition> dispositions;

  private:
	int expectedTeam;
};

class ScriptObserver final : public ResultObserver
{
  public:
	ScriptObserver(const std::vector<Script> &scripts, bool rendezvous, int expectedTeam)
	    : ResultObserver(expectedTeam), scripts(scripts), rendezvous(rendezvous)
	{
	}

	std::unique_ptr<TerrainEventRandom> ScriptedRandom(const TerrainEventId &id) const override
	{
		return std::make_unique<ScriptRandom>(scripts.at(id.attempt));
	}

	void AfterFirstRead(const TerrainEventId &id, int worker, int team) const override
	{
		ResultObserver::AfterFirstRead(id, worker, team);
		if (!rendezvous || id.attempt > 1)
			return;
		std::unique_lock<std::mutex> lock(mutex);
		workers.at(id.attempt) = worker;
		++arrived;
		ready.notify_all();
		Require(ready.wait_for(lock, std::chrono::seconds(3), [&]
		                       { return arrived == 2; }),
		        "attempts did not overlap after a real terrain read");
		Require(workers[0] != workers[1], "the two attempts reached the rendezvous on the same worker");
	}

	void Committed(const TerrainEventId &id, const TerrainEventResult &result, TerrainBatchDisposition disposition) override
	{
		if (rendezvous && id.attempt == 0)
			Require(arrived == 2, "commit started before speculative reads overlapped");
		ResultObserver::Committed(id, result, disposition);
	}

  private:
	const std::vector<Script> &scripts;
	bool rendezvous;
	mutable std::mutex mutex;
	mutable std::condition_variable ready;
	mutable int arrived = 0;
	mutable std::array<int, 2> workers{{-1, -1}};
};

void CompareResult(const TerrainEventResult &actual, const TerrainEventResult &expected)
{
	Require(actual.outcome == expected.outcome && actual.rejectedHops == expected.rejectedHops &&
	            actual.source.x == expected.source.x && actual.source.y == expected.source.y &&
	            actual.destination.x == expected.destination.x && actual.destination.y == expected.destination.y,
	        "event result differs from direct execution");
}

std::vector<TerrainBatchDisposition> RunScripts(const Fixture &initial, const std::vector<Script> &scripts,
                                                TerrainBatchOptions options, bool overlap = false)
{
	Fixture batch = initial;
	ScratchTerrain serial(initial);
	ScriptObserver observer(scripts, overlap, std::min(options.workers, int(scripts.size())));
	const auto stats = batch.RunOrderedTransport({42, 1, 0, 0}, scripts.size(), options, &observer);
	Require(stats.attempts == scripts.size() && observer.results.size() == scripts.size(), "missing committed attempt");
	Require(stats.stale == std::uint64_t(std::count(observer.dispositions.begin(), observer.dispositions.end(), TerrainBatchDisposition::Stale)) &&
	            stats.overBudget == std::uint64_t(std::count(observer.dispositions.begin(), observer.dispositions.end(), TerrainBatchDisposition::OverBudget)),
	        "reported replay counts do not match committed dispositions");
	for (std::size_t i = 0; i < scripts.size(); ++i)
	{
		ScriptRandom random(scripts[i]);
		CompareResult(observer.results[i], initial.RunTransportEvent(serial, random));
	}
	serial.Compare(batch);
	return observer.dispositions;
}

using Disposition = TerrainBatchDisposition;

void SharedSourceWrapsWithoutDoubleSpending()
{
	Fixture dune;
	dune.Sand(2, size - 1);
	Require(RunScripts(dune, {{2, size - 1}, {2, size - 1}}, {}, true) ==
	            std::vector<Disposition>{Disposition::Validated, Disposition::Stale},
	        "shared-source attempt did not replay");
}

void ReadOnlyDependencyReplaysWithDisjointWrites()
{
	Fixture dune;
	dune.Sand(2, 3);
	dune.Sand(2, 10);
	const std::vector<Script> scripts{{2, 3}, {2, 10}};
	ScratchTerrain early(dune);
	ScratchTerrain later(dune);
	ScriptRandom first(scripts[0]);
	ScriptRandom second(scripts[1]);
	dune.RunTransportEvent(early, first);
	dune.RunTransportEvent(later, second);
	const Cell farShadowCell{TerrainLayer::Sediment, dune.ToIndex1D(2, 4)};
	Require(early.writes.count(farShadowCell) && later.reads.count(farShadowCell), "fixture lacks an upwind dependency");
	for (const Cell &cell : early.writes)
		Require(!later.writes.count(cell), "read-only fixture has overlapping write sets");
	Require(RunScripts(dune, scripts, {}, true) == std::vector<Disposition>{Disposition::Validated, Disposition::Stale},
	        "a read-only conflict did not replay");
}

void ReplayWritesInvalidateTheNextAttempt()
{
	Fixture dune;
	dune.Sand(2, 1);
	// On replay, the second attempt skips its first landing and reaches a
	// cell beyond its old lift-gradient footprint.
	const std::vector<Script> scripts{{2, 1}, {2, 2, {1.0f, 1.0f, 1.0f, 0.0f, 1.0f}}, {3, 4}};
	ScratchTerrain first(dune);
	ScratchTerrain oldSecond(dune);
	ScratchTerrain third(dune);
	ScriptRandom a(scripts[0]);
	ScriptRandom b(scripts[1]);
	ScriptRandom c(scripts[2]);
	dune.RunTransportEvent(first, a);
	dune.RunTransportEvent(oldSecond, b);
	dune.RunTransportEvent(third, c);
	for (const Cell &cell : first.writes)
		Require(!third.reads.count(cell) && !third.writes.count(cell), "first attempt already conflicts with the third");
	first.writes.clear();
	ScriptRandom replay(scripts[1]);
	dune.RunTransportEvent(first, replay);
	const Cell deposit{TerrainLayer::Sediment, dune.ToIndex1D(2, 4)};
	Require(!oldSecond.reads.count(deposit) && !oldSecond.writes.count(deposit),
	        "replay deposit was already in the old speculative footprint");
	Require(first.writes.count(deposit) && third.reads.count(deposit),
	        "second attempt's replay did not write a new dependency of the third");
	Require(RunScripts(dune, scripts, {}, true) ==
	            std::vector<Disposition>{Disposition::Validated, Disposition::Stale, Disposition::Stale},
	        "new replay writes did not invalidate the third attempt");
}

void DisjointAttemptsCommitAcrossWorkerCounts()
{
	Fixture dune;
	const std::vector<Script> scripts{{2, 3}, {6, 3}, {10, 3}, {14, 3}};
	for (const auto &script : scripts)
		dune.Sand(script.row, script.col);
	for (int workers : {1, 2, 4})
	{
		TerrainBatchOptions options;
		options.workers = workers;
		Require(RunScripts(dune, scripts, options, workers > 1) ==
		            std::vector<Disposition>(scripts.size(), Disposition::Validated),
		        "disjoint attempts should commit without replay");
	}
}

void AbrasionAffectsTheNextLift()
{
	Fixture dune;
	dune.SetAbrasionMode(true);
	dune.Sand(3, 2);
	dune.Rock(3, 3, 0.4f);
	dune.Sand(3, 4);
	const std::vector<Script> scripts{{3, 2, {1.0f, 0.0f, 0.0f, 1.0f}}, {3, 4, {0.5f, 1.0f, 0.0f, 1.0f}}};
	ScratchTerrain frozen(dune);
	ScriptRandom second(scripts[1]);
	Require(dune.RunTransportEvent(frozen, second).outcome == TerrainEventOutcome::Shadowed,
	        "second lift must be shadowed before abrasion");
	ScratchTerrain serial(dune);
	ScriptRandom first(scripts[0]);
	dune.RunTransportEvent(serial, first);
	Require(serial.Read(TerrainLayer::Bedrock, dune.ToIndex1D(3, 3)) < 0.0f, "first attempt did not erode the shadowing rock");
	ScriptRandom retry(scripts[1]);
	Require(dune.RunTransportEvent(serial, retry).outcome == TerrainEventOutcome::Deposited,
	        "the shadow must clear after abrasion");
	Require(RunScripts(dune, scripts, {}, true) == std::vector<Disposition>{Disposition::Validated, Disposition::Stale},
	        "the second lift must replay after abrasion");
}

void BudgetDiscardRestartsWithoutPartialWrites()
{
	Fixture dune;
	dune.SetVegetationMode(true);
	dune.Plant(2, 1, 1.0f);
	dune.Rock(2, 1, 4.0f);
	dune.Rock(2, 2, 2.0f);
	dune.Sand(2, 1);
	const Script script{2, 1, {1.0f, 0.0f}};
	ScratchTerrain serial(dune);
	ScriptRandom random(script);
	Require(dune.RunTransportEvent(serial, random).outcome == TerrainEventOutcome::Vegetation &&
	            serial.Read(TerrainLayer::Sediment, dune.ToIndex1D(2, 3)) > 0.0f,
	        "the fixture must stabilize beyond the first neighbors");
	Require(RunScripts(dune, {script}, {}) == std::vector<Disposition>{Disposition::Validated},
	        "the default budget must allow a cascading event to commit");
	TerrainBatchOptions options;
	options.maxCellsPerAttempt = 1;
	Require(RunScripts(dune, {script}, options) == std::vector<Disposition>{Disposition::OverBudget},
	        "cell budget did not discard speculation");
	options = {};
	options.maxPendingPerAttempt = 1;
	Require(RunScripts(dune, {script}, options) == std::vector<Disposition>{Disposition::OverBudget},
	        "stabilization queue budget did not discard speculation");
}

void StaleStabilizationCycleRunsOutOfWorkBudget()
{
	Fixture dune(0.125f);
	for (int i = 0; i < size; ++i)
		for (int j = 0; j < size; ++j)
			dune.Rock(i, j, 1.0f);
	dune.Rock(2, 1, 0.0f);
	dune.Rock(2, 2, 0.0f);
	dune.Rock(2, 9, 0.0f);
	dune.Sand(2, 1);
	dune.Plant(2, 1, 0.5f);
	dune.SetVegetationMode(true);
	const std::vector<Script> scripts{{2, 1, {1.0f, 1.0f, 0.0f, 1.0f}}, {2, 1, {1.0f, 0.0f}}};
	ScratchTerrain serial(dune);
	ScriptRandom first(scripts[0]);
	ScriptRandom second(scripts[1]);
	Require(dune.RunTransportEvent(serial, first).destination.y == 9 &&
	            dune.RunTransportEvent(serial, second).outcome == TerrainEventOutcome::NoSediment,
	        "the first attempt must empty the cycling source before owner replay");
	// On the stale snapshot, vegetation blocks the second lift and the one-grain
	// stabilization queue oscillates with only one pending entry at a time.
	Require(RunScripts(dune, scripts, {}, true) == std::vector<Disposition>{Disposition::Validated, Disposition::OverBudget},
	        "speculation must abandon a cycling stabilization queue and replay");
}

void FailedReplayLeavesEarlierEventsCommitted()
{
	Fixture dune;
	dune.SetAbrasionMode(true);
	dune.Sand(3, 2);
	const std::vector<Script> scripts{{3, 2, {1.0f, 0.0f, 0.0f, 1.0f}}, {3, 3, {1.0f}, true}};
	ScratchTerrain serial(dune);
	ScriptRandom first(scripts[0]);
	const auto expected = dune.RunTransportEvent(serial, first);
	Require(expected.outcome == TerrainEventOutcome::Deposited && expected.destination.y == 3 &&
	            serial.Read(TerrainLayer::Bedrock, dune.ToIndex1D(3, 3)) < 0.0f,
	        "the earlier complete event must deposit and abrade at the replay source");

	// The second attempt sees an empty source during speculation. On replay its
	// first draw allows the lift, then the next draw throws after the debit.
	ScriptObserver observer(scripts, false, 2);
	bool threw = false;
	try
	{
		dune.RunOrderedTransport({42, 1, 0, 0}, scripts.size(), {}, &observer);
	}
	catch (const InjectedReplayFailure &)
	{
		threw = true;
	}
	Require(threw && observer.dispositions == std::vector<Disposition>{Disposition::Validated},
	        "failure must propagate without reporting a partial event as committed");
	CompareResult(observer.results[0], expected);
	serial.Compare(dune);
}

void EventLocalResultsMatchAcrossWorkerCounts()
{
	Fixture initial;
	initial.SetAbrasionMode(true);
	for (int i = 0; i < size; ++i)
		for (int j = 0; j < size; ++j)
			initial.Sand(i, j);
	ScratchTerrain direct(initial);
	const TerrainEventId first{42, 1, 7, 0};
	constexpr int attemptsPerBatch = 13;
	constexpr int attempts = 8 * attemptsPerBatch;
	std::vector<TerrainEventResult> expected;
	for (std::uint64_t attempt = 0; attempt < attempts; ++attempt)
	{
		EventLocalRandom random({first.seed, first.scenario, first.step, attempt});
		expected.push_back(initial.RunTransportEvent(direct, random));
	}
	for (int workers : {1, 2, 4})
	{
		Fixture batch = initial;
		TerrainBatchOptions options;
		options.workers = workers;
		options.attemptsPerBatch = attemptsPerBatch;
		ResultObserver observer(workers); // Observe commits without replacing the production RNG.
		const auto stats = batch.RunOrderedTransport(first, attempts, options, &observer);
		Require(stats.stale > 0 && stats.attempts == attempts && observer.results.size() == expected.size(),
		        "fixture must report all event-local results including at least one stale replay");
		for (std::size_t i = 0; i < expected.size(); ++i)
			CompareResult(observer.results[i], expected[i]);
		direct.Compare(batch);
	}
}

void FullStepsMatchDirectSerialAndMaintenance()
{
	Fixture initial;
	initial.SetAbrasionMode(true);
	initial.Rock(1, 1, 3.0f);
	for (int i = 2; i < size; ++i)
		initial.Sand(i, 3);
	Fixture direct = initial;
	std::vector<Fixture> serial;
	// Every run starts in the same phase of the shared process-wide maintenance counter.
	for (std::uint64_t step = 0; step < 5; ++step)
	{
		direct.SimulationStepEventLocal(42, 1, step);
		serial.push_back(direct);
	}
	Require(serial[3].Bedrock(1, 1) == 3.0f && serial[4].Bedrock(1, 1) < 3.0f,
	        "fixture did not exercise fifth-step maintenance");
	for (int workers : {1, 2, 4})
	{
		Fixture batch = initial;
		TerrainBatchOptions options;
		options.workers = workers;
		options.attemptsPerBatch = 13; // multiple batches, including a partially filled last batch
		for (std::uint64_t step = 0; step < 5; ++step)
		{
			const auto stats = batch.SimulationStepOrderedBatches(42, 1, step, options);
			Require(stats.attempts == size * size, "ordered step did not commit one attempt per cell");
			ScratchTerrain(serial[step]).Compare(batch);
		}
	}
}

void FifthStepMaintenanceFollowsFinalAttempt()
{
	Fixture initial;
	initial.SetAbrasionMode(true);
	initial.Rock(3, 3, 2.6f);
	initial.Sand(3, 2);

	// Only the final attempt lifts from (3,2). Its abrasion lowers (3,3)
	// below repose; maintenance before that commit would spread the peak.
	constexpr std::uint64_t seed = 51256;
	constexpr std::uint64_t last = size * size - 1;
	for (std::uint64_t attempt = 0; attempt <= last; ++attempt)
	{
		EventLocalRandom random({seed, 1, 4, attempt});
		const int i = random.Index(size);
		const int j = random.Index(size);
		Require((i == 3 && j == 2) == (attempt == last), "only the final attempt should select the sand source");
	}
	Fixture early = initial;
	early.StabilizeBedrockAll();
	Require(early.Bedrock(2, 3) > 0.0f, "the unstable peak should spread rock if maintained before transport");
	Fixture clock;
	Fixture direct = initial;
	for (int i = 0; i < 4; ++i)
		clock.EndSimulationStep();
	direct.SimulationStepEventLocal(seed, 1, 4);
	Require(direct.Bedrock(3, 3) < 2.5f && direct.Bedrock(2, 3) <= 0.0f,
	        "the direct fifth step must abrade the peak before it can spread rock");

	Fixture ordered = initial;
	for (int i = 0; i < 4; ++i)
		clock.EndSimulationStep();
	TerrainBatchOptions options;
	options.workers = 2;
	options.attemptsPerBatch = 64; // 289 attempts, with a partial last batch.
	ordered.SimulationStepOrderedBatches(seed, 1, 4, options);
	Require(ordered.Bedrock(2, 3) <= 0.0f, "ordered maintenance spread the peak before the final commit");
	ScratchTerrain(direct).Compare(ordered);
}
} // namespace

int main()
{
	SharedSourceWrapsWithoutDoubleSpending();
	ReadOnlyDependencyReplaysWithDisjointWrites();
	ReplayWritesInvalidateTheNextAttempt();
	DisjointAttemptsCommitAcrossWorkerCounts();
	AbrasionAffectsTheNextLift();
	BudgetDiscardRestartsWithoutPartialWrites();
	StaleStabilizationCycleRunsOutOfWorkBudget();
	FailedReplayLeavesEarlierEventsCommitted();
	EventLocalResultsMatchAcrossWorkerCounts();
	FullStepsMatchDirectSerialAndMaintenance();
	FifthStepMaintenanceFollowsFinalAttempt();
	std::puts("PASS: ordered terrain fixtures completed (including post-read worker overlap)");
}
