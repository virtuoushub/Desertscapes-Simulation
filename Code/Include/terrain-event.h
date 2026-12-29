#pragma once

#include "vec.h"

#include <cstddef>
#include <cstdint>

enum class TerrainLayer
{
	Bedrock,
	Sediment
};

// Cells use the model's ToIndex1D convention. An attempt must see its own writes.
class TerrainEventAccess
{
  public:
	virtual ~TerrainEventAccess() = default;
	virtual float Read(TerrainLayer layer, int cell) const = 0;
	virtual void Add(TerrainLayer layer, int cell, float delta) = 0;
	// A speculative adapter may abandon an attempt before the physical queue grows.
	virtual void CheckPendingSediment(std::size_t) const
	{
	}
};

class TerrainEventRandom
{
  public:
	virtual ~TerrainEventRandom() = default;
	virtual int Index(int extent) = 0; // extent > 0, result in [0, extent)
	virtual float Uniform() = 0;       // [0, 1]; legacy may return 1
};

struct TerrainEventId
{
	std::uint64_t seed;
	std::uint64_t scenario;
	std::uint64_t step;
	std::uint64_t attempt;
};

// Non-cryptographic SplitMix64 stream. Construct afresh from the same ID to
// replay, even when changed terrain leads to a different number of draws.
class EventLocalRandom final : public TerrainEventRandom
{
  public:
	explicit EventLocalRandom(const TerrainEventId &id);
	int Index(int extent) override;
	float Uniform() override;

  private:
	std::uint64_t Next();
	std::uint64_t state;
};

enum class TerrainEventOutcome
{
	NoSediment,
	Shadowed,
	Vegetation,
	Deposited
};

struct TerrainEventResult
{
	TerrainEventOutcome outcome;
	Vector2i source;
	Vector2i destination; // Equal to source if no lift occurred.
	int rejectedHops;
};
