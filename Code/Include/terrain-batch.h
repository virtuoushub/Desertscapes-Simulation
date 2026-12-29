#pragma once

#include "terrain-event.h"

#include <cstddef>
#include <memory>

struct TerrainBatchOptions
{
	int workers = 2;
	int attemptsPerBatch = 64;
	std::size_t maxCellsPerAttempt = 512;
	std::size_t maxPendingPerAttempt = 512;
};

enum class TerrainBatchDisposition
{
	Validated,
	Stale,
	OverBudget
};

struct TerrainBatchStats
{
	std::uint64_t attempts = 0;
	std::uint64_t stale = 0;
	std::uint64_t overBudget = 0;
};

// Optional fixture hooks. The const callbacks may run concurrently and must not
// access live terrain. Committed is owner-only; callbacks must not mutate the model.
class TerrainBatchObserver
{
  public:
	virtual ~TerrainBatchObserver() = default;
	virtual std::unique_ptr<TerrainEventRandom> ScriptedRandom(const TerrainEventId &) const
	{
		return {};
	}
	virtual void AfterFirstRead(const TerrainEventId &, int /* worker */, int /* team */) const
	{
	}
	virtual void Committed(const TerrainEventId &, const TerrainEventResult &, TerrainBatchDisposition)
	{
	}
};
