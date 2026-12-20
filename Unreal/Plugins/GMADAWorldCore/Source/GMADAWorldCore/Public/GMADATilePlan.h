#pragma once

#include "CoreMinimal.h"
#include "GMADATileLibrary.h"

enum class EGMADATileRole : uint8
{
	/** The tile the player is in. */
	Current,
	/** The nearest tiles after it; these matter most for floors, traffic and look. */
	Near,
	/** Touched by the loading circle, but farther than the near tiles. */
	Edge,
	/** Outside the circle on the current heading. */
	Ahead
};

GMADAWORLDCORE_API const TCHAR* LexToString(EGMADATileRole Value);

struct GMADAWORLDCORE_API FGMADAPlannedTile
{
	FGMADATileId Id;
	EGMADATileRole Role = EGMADATileRole::Edge;
	/** From the player to the closest point of the tile; 0 inside it. */
	double DistanceMetres = 0.0;
};

/**
 * Which tiles matter around a moving player. Pure maths: World Partition does the loading by cell,
 * and this list says which tiles those cells belong to.
 */
struct GMADAWORLDCORE_API FGMADATilePlan
{
	static constexpr int32 NearTiles = 3;
	static constexpr double MaxRangeMetres = 2.0 * FGMADATileId::SizeMetres;

	/** Current first, then by distance, then the tiles ahead in travel order. Empty for an unusable position. */
	static TArray<FGMADAPlannedTile> Build(const FVector& PositionCm, const FVector& VelocityCmPerSecond, double RangeMetres, double LookAheadSeconds);
};

/**
 * Share of each grid's authored loading range to use, from the View Distance quality (0 low to 3 epic).
 * Never above 1, so a setting cannot load more than the map was built for, and never below MinScale,
 * so roads and their collision stay well ahead of a fast car.
 */
struct GMADAWORLDCORE_API FGMADATileRangePolicy
{
	static constexpr double MinScale = 0.5;
	static constexpr double PressureFactor = 0.75;
	static constexpr int32 Levels = 4;

	double ScaleByQuality[Levels] = { 0.6, 0.75, 1.0, 1.0 };

	double GetScale(int32 ViewDistanceQuality, bool bMemoryPressure) const;
};
