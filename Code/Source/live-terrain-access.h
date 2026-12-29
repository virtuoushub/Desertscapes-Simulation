#pragma once

#include "basics.h"
#include "terrain-event.h"

// The serial adapters go straight to the fields; they never record accesses.
class LiveTerrainRead
{
  public:
	LiveTerrainRead(const ScalarField2D &bedrock, const ScalarField2D &sediments) : bedrock(bedrock), sediments(sediments)
	{
	}

	float Read(TerrainLayer layer, int cell) const
	{
		return (layer == TerrainLayer::Bedrock ? bedrock : sediments).Get(cell);
	}

  private:
	const ScalarField2D &bedrock;
	const ScalarField2D &sediments;
};

class LiveTerrainAccess : public LiveTerrainRead
{
  public:
	LiveTerrainAccess(ScalarField2D &bedrock, ScalarField2D &sediments) : LiveTerrainRead(bedrock, sediments), bedrock(bedrock), sediments(sediments)
	{
	}

	void Add(TerrainLayer layer, int cell, float delta)
	{
		(layer == TerrainLayer::Bedrock ? bedrock : sediments)[cell] += delta;
	}

	void CheckPendingSediment(std::size_t) const
	{
	}

  private:
	ScalarField2D &bedrock;
	ScalarField2D &sediments;
};
