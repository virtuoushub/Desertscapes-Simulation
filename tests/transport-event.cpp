#include "desert.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
constexpr int size = 6;
constexpr float grain = 0.125f;
constexpr int reject = RAND_MAX;
constexpr int accept = RAND_MAX / 8;
std::vector<int> legacyDraws;
std::size_t legacyCursor = 0;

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
	Fixture()
	{
		nx = ny = size;
		box = Box2D(Vector2(0), Vector2(size - 1));
		cellSize = 1.0f;
		matterToMove = grain;
		wind = Vector2(1, 0);
		bedrock = ScalarField2D(nx, ny, box, 0.0f);
		sediments = ScalarField2D(nx, ny, box, 0.0f);
		vegetation = ScalarField2D(nx, ny, box, 0.0f);
	}

	void Sand(int i, int j, float value)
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
	void ClearLayers()
	{
		bedrock.Fill(0.0f);
		sediments.Fill(0.0f);
	}
	void SetGrain(float amount)
	{
		matterToMove = amount;
	}
};

// Owns both layers independently of the model supplying geometry and configuration.
class FixtureTerrain final : public TerrainEventAccess
{
  public:
	explicit FixtureTerrain(const Fixture &initial)
	{
		for (int i = 0; i < size; ++i)
			for (int j = 0; j < size; ++j)
			{
				values[0][i * size + j] = initial.Bedrock(i, j);
				values[1][i * size + j] = initial.Sediment(i, j);
			}
	}

	float Read(TerrainLayer layer, int cell) const override
	{
		return values[static_cast<int>(layer)][cell];
	}
	void Add(TerrainLayer layer, int cell, float delta) override
	{
		values[static_cast<int>(layer)][cell] += delta;
	}

  private:
	float values[2][size * size];
};

class ScriptedRandom final : public TerrainEventRandom
{
  public:
	explicit ScriptedRandom(const std::vector<int> &draws) : draws(draws)
	{
	}
	int Index(int extent) override
	{
		return Next() % extent;
	}
	float Uniform() override
	{
		return float(Next()) / RAND_MAX;
	}
	std::size_t cursor = 0;

  private:
	int Next()
	{
		return draws.at(cursor++);
	}
	const std::vector<int> &draws;
};

void CompareLayers(const Fixture &live, const FixtureTerrain &independent)
{
	for (int i = 0; i < size; ++i)
		for (int j = 0; j < size; ++j)
		{
			const int cell = live.ToIndex1D(i, j);
			Require(live.Bedrock(i, j) == independent.Read(TerrainLayer::Bedrock, cell), "bedrock differs");
			Require(live.Sediment(i, j) == independent.Read(TerrainLayer::Sediment, cell), "sediment differs");
		}
}

TerrainEventResult CompareScripted(Fixture &legacy, const std::vector<int> &script)
{
	FixtureTerrain independent(legacy);
	Fixture geometry = legacy;
	geometry.ClearLayers(); // A direct read from the model cannot substitute for the seam.
	ScriptedRandom random(script);
	const auto result = geometry.RunTransportEvent(independent, random);
	Require(random.cursor == script.size(), "scripted event changed draw consumption");
	legacyDraws = script;
	legacyCursor = 0;
	legacy.SimulationStepWorldSpace();
	Require(legacyCursor == script.size(), "legacy event changed draw consumption");
	CompareLayers(legacy, independent);
	return result;
}

void WrappedDepositAndAbrasion()
{
	Fixture dune;
	dune.SetAbrasionMode(true);
	dune.Sand(2, 5, grain);
	// Only the abrasion draw is below 0.2; both draws are below the empty-cell deposition threshold.
	const auto result = CompareScripted(dune, {2, 5, reject, 0, RAND_MAX / 3, reject});
	Require(result.outcome == TerrainEventOutcome::Deposited && result.source.x == 2 && result.source.y == 5 && result.destination.x == 2 && result.destination.y == 1 && result.rejectedHops == 0,
	        "expected the first hop to deposit across the wrap");
	Require(dune.Sediment(2, 5) == 0.0f && dune.Sediment(2, 1) == grain, "expected one debit and one deposit");
	Require(dune.Bedrock(2, 1) < 0.0f, "expected the landing cell to abrade");
}

void VegetationExitStillStabilizes()
{
	Fixture dune;
	dune.SetVegetationMode(true);
	dune.Plant(2, 1, 1.0f);
	dune.Sand(2, 1, grain);
	dune.Rock(2, 1, 4.0f);
	dune.Rock(2, 2, 2.0f);
	const auto result = CompareScripted(dune, {2, 1, reject, 0});
	Require(result.outcome == TerrainEventOutcome::Vegetation, "expected vegetation to retain the lift");
	Require(dune.Sediment(2, 3) > 0.0f, "expected stabilization beyond the source's immediate neighbors");
}

void WrappedShadowBlocksLift()
{
	Fixture dune;
	dune.Sand(2, 0, grain);
	dune.Rock(2, 4, 2.0f);
	const auto result = CompareScripted(dune, {2, 0, accept});
	Require(result.outcome == TerrainEventOutcome::Shadowed, "expected the upwind wrapped bedrock to block lift");
	Require(dune.Sediment(2, 0) == grain, "a shadowed source lost its grain");
}

void ReptationBeforeAndAfterDeposit()
{
	Fixture dune;
	dune.Sand(2, 1, grain);
	dune.Rock(2, 2, 1.0f);
	dune.Rock(2, 3, 1.0f);
	// Reptation is possible even though vegetation mode is off. Reject once,
	// then accept from the same airborne grain and reptate at the landing site.
	const auto result = CompareScripted(dune, {2, 1, reject, reject, 0, 0, 0});
	Require(result.outcome == TerrainEventOutcome::Deposited && result.rejectedHops == 1,
	        "expected the second hop to deposit");
	Require(dune.Sediment(2, 2) < 0.0f && dune.Sediment(2, 3) < 0.0f,
	        "expected reptation on the rejected hop and before the landing slope check");
}

void SlopeCreditRoundsBeforeAdding()
{
	Fixture dune;
	constexpr float amount = 0.1f;
	constexpr float before = 0.07f;
	dune.SetGrain(amount);
	for (int i = 0; i < size; ++i)
		for (int j = 0; j < size; ++j)
			dune.Rock(i, j, 1.5f);
	dune.Sand(2, 2, amount);
	dune.Rock(1, 2, 0.5f);
	dune.Sand(1, 2, before);
	dune.Rock(3, 2, 0.5f);
	dune.Sand(3, 2, 0.23f);
	const float first = dune.Height(2, 2) - dune.Height(1, 2);
	const float second = dune.Height(2, 2) - dune.Height(3, 2);
	const volatile float roundedCredit = amount * (first / (first + second));
	dune.StabilizeSedimentRelative(2, 2);
	Require(dune.Sediment(1, 2) == before + roundedCredit, "slope credit must round before adding to the destination");
}

void ReplayStartsAtTheSameDraw()
{
	const TerrainEventId id{42, 1, 9, 11};
	EventLocalRandom original(id);
	const int first = original.Index(size);
	const float second = original.Uniform();
	const int third = original.Index(65521);

	const TerrainEventId otherIds[] = {{43, 1, 9, 11}, {42, 2, 9, 11}, {42, 1, 10, 11}, {42, 1, 9, 12}};
	for (const auto &otherId : otherIds)
	{
		EventLocalRandom other(otherId);
		const int a = other.Index(size);
		const float b = other.Uniform();
		const int c = other.Index(65521);
		Require(a != first || b != second || c != third, "a field of the event identity was ignored");
	}
	EventLocalRandom replay(id);
	Require(replay.Index(size) == first && replay.Uniform() == second && replay.Index(65521) == third,
	        "replay did not restart the original stream");
}

void MatchDirectStepToIndividualEvents()
{
	Fixture initial;
	for (int i = 0; i < size; ++i)
		for (int j = 0; j < size; ++j)
			initial.Sand(i, j, grain);
	Fixture live = initial;
	FixtureTerrain expected(initial);
	for (std::uint64_t attempt = 0; attempt < size * size; ++attempt)
	{
		EventLocalRandom random({42, 2, 0, attempt});
		initial.RunTransportEvent(expected, random);
	}
	legacyCursor = 0;
	live.SimulationStepEventLocal(42, 2, 0);
	Require(legacyCursor == 0, "direct event-local step consumed legacy draws");
	CompareLayers(live, expected);
}

void MatchSerialMaintenance()
{
	Fixture initial;
	initial.SetAbrasionMode(true);
	initial.Rock(1, 1, 3.0f);
	Fixture legacy = initial;
	Fixture local = initial;
	// An empty sediment layer gives both RNG policies identical (empty) attempts.
	// This is the first step sequence in the process, so the shared phase starts at zero.
	legacyDraws.assign(2 * size * size, 0);
	for (int step = 0; step < 4; ++step)
	{
		legacyCursor = 0;
		legacy.SimulationStepMultiThreadAtomic();
		Require(legacyCursor == legacyDraws.size(), "legacy step did not run one attempt per cell");
		CompareLayers(legacy, FixtureTerrain(initial));
	}

	Fixture expected = initial;
	expected.StabilizeBedrockAll();
	Require(expected.Bedrock(1, 1) < initial.Bedrock(1, 1), "fixture must have an unstable bedrock peak");
	legacyCursor = 0;
	local.SimulationStepEventLocal(42, 1, 17); // RNG step key is independent of maintenance phase.
	Require(legacyCursor == 0, "direct event-local step consumed legacy draws");
	Require(local.Bedrock(1, 1) < initial.Bedrock(1, 1), "event-local step did not inherit the legacy maintenance phase");
	CompareLayers(local, FixtureTerrain(expected));
	CompareLayers(legacy, FixtureTerrain(initial));
}
} // namespace

extern "C" int __wrap_rand()
{
	const auto index = legacyCursor++;
	return index < legacyDraws.size() ? legacyDraws[index] : reject;
}

int main()
{
	WrappedDepositAndAbrasion();
	VegetationExitStillStabilizes();
	WrappedShadowBlocksLift();
	ReptationBeforeAndAfterDeposit();
	SlopeCreditRoundsBeforeAdding();
	ReplayStartsAtTheSameDraw();
	MatchSerialMaintenance();
	MatchDirectStepToIndividualEvents();
}
