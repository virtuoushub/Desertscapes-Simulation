#pragma once

#include "basics.h"
#include "terrain-batch.h"

#include <omp.h>

#include <exception>
#include <stdexcept>
#include <unordered_map>

namespace ordered_terrain
{
// Workers only see this copy. Between batches, the owner mirrors committed
// writes into it instead of recopying the entire grid for every batch.
class Snapshot
{
  public:
	Snapshot(int cells, const ScalarField2D &bedrock, const ScalarField2D &sediments)
	    : values(2 * std::size_t(cells)), cells(cells)
	{
		for (int i = 0; i < cells; ++i)
		{
			values[Key(TerrainLayer::Bedrock, i)] = bedrock.Get(i);
			values[Key(TerrainLayer::Sediment, i)] = sediments.Get(i);
		}
	}

	std::size_t Key(TerrainLayer layer, int cell) const
	{
		if (cell < 0 || cell >= cells)
			throw std::out_of_range("ordered terrain cell index");
		return std::size_t(cell) + (layer == TerrainLayer::Bedrock ? 0 : std::size_t(cells));
	}

	std::vector<float> values;
	int cells;
};

struct OverlayCell
{
	float value;
	bool written = false;
};

struct Evaluation
{
	// Every first touch is either an external read or a write target. After
	// a write, reads return the new value from that same overlay entry.
	std::unordered_map<std::size_t, OverlayCell> overlay;
	TerrainEventResult result{TerrainEventOutcome::NoSediment, Vector2i(), Vector2i(), 0};
	bool overBudget = false;
	std::exception_ptr error;
};

struct BudgetExceeded
{
};

class SpeculativeTerrain final : public TerrainEventAccess
{
  public:
	SpeculativeTerrain(const Snapshot &snapshot, Evaluation &evaluation, const TerrainBatchOptions &options,
	                   const TerrainEventId &id, const TerrainBatchObserver *observer)
	    : snapshot(snapshot), evaluation(evaluation), options(options), id(id), observer(observer)
	{
	}

	float Read(TerrainLayer layer, int cell) const override
	{
		const float value = Touch(layer, cell).value;
		if (observer && !observedRead)
		{
			observedRead = true;
			observer->AfterFirstRead(id, omp_get_thread_num(), omp_get_num_threads());
		}
		return value;
	}

	void Add(TerrainLayer layer, int cell, float delta) override
	{
		auto &entry = Touch(layer, cell);
		entry.value += delta;
		entry.written = true;
	}

	void CheckPendingSediment(std::size_t pending) const override
	{
		// A queue can cycle between the same cells without ever growing.
		constexpr std::size_t maxStabilizationEnqueues = 4096;
		if (pending > options.maxPendingPerAttempt || ++stabilizationEnqueues > maxStabilizationEnqueues)
			throw BudgetExceeded{};
	}

  private:
	OverlayCell &Touch(TerrainLayer layer, int cell) const
	{
		const auto key = snapshot.Key(layer, cell);
		const auto found = evaluation.overlay.find(key);
		if (found != evaluation.overlay.end())
			return found->second;
		if (evaluation.overlay.size() == options.maxCellsPerAttempt)
			throw BudgetExceeded{};
		return evaluation.overlay.emplace(key, OverlayCell{snapshot.values[key], false}).first->second;
	}

	const Snapshot &snapshot;
	Evaluation &evaluation;
	const TerrainBatchOptions &options;
	const TerrainEventId &id;
	const TerrainBatchObserver *observer;
	mutable bool observedRead = false;
	mutable std::size_t stabilizationEnqueues = 0;
};

// The owner writes both the live fields and the next snapshot. Replay uses
// the same path so every new replay write participates in later validation.
class OwnerTerrain
{
  public:
	OwnerTerrain(Snapshot &snapshot, ScalarField2D &bedrock, ScalarField2D &sediments)
	    : changed(snapshot.values.size()), snapshot(snapshot), bedrock(bedrock), sediments(sediments)
	{
	}

	void BeginCommit()
	{
		++batch;
	}
	bool WrittenThisBatch(std::size_t key) const
	{
		return changed[key] == batch;
	}

	std::size_t Key(TerrainLayer layer, int cell) const
	{
		return snapshot.Key(layer, cell);
	}

	float Read(std::size_t key) const
	{
		return LiveCell(key);
	}

	void Write(std::size_t key, float value)
	{
		LiveCell(key) = value;
		snapshot.values[key] = value;
		changed[key] = batch;
	}

  private:
	float &LiveCell(std::size_t key) const
	{
		const auto cells = std::size_t(snapshot.cells);
		return key < cells ? bedrock[int(key)] : sediments[int(key - cells)];
	}

	std::size_t batch = 0;
	std::vector<std::size_t> changed;
	Snapshot &snapshot;
	ScalarField2D &bedrock;
	ScalarField2D &sediments;
};

// Read current live terrain and keep only this replay's writes private. No
// speculative limits apply. A throw drops the whole event without undo work.
class ReplayTerrain final : public TerrainEventAccess
{
  public:
	explicit ReplayTerrain(OwnerTerrain &owner) : owner(owner)
	{
	}

	float Read(TerrainLayer layer, int cell) const override
	{
		const auto key = owner.Key(layer, cell);
		const auto found = writes.find(key);
		return found == writes.end() ? owner.Read(key) : found->second;
	}

	void Add(TerrainLayer layer, int cell, float delta) override
	{
		const auto key = owner.Key(layer, cell);
		const auto found = writes.find(key);
		if (found == writes.end())
			writes.emplace(key, owner.Read(key) + delta);
		else
			found->second += delta;
	}

	void Commit()
	{
		for (const auto &entry : writes)
			owner.Write(entry.first, entry.second);
	}

  private:
	OwnerTerrain &owner;
	std::unordered_map<std::size_t, float> writes;
};
} // namespace ordered_terrain
