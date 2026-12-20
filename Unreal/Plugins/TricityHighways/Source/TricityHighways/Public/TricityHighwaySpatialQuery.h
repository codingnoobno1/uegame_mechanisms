#pragma once

#include "CoreMinimal.h"
#include "TricityHighwayTypes.h"
#include "TricityHighwaysSettings.h"

class UTricityCorridorPackage;

/** Result of projecting one streaming source onto a corridor's carriageways. */
struct TRICITYHIGHWAYS_API FTricitySourceCorridorProjection
{
	bool bOnCorridor = false;
	FName NearestCarriagewayId = NAME_None;
	float ChainageM = 0.0f;
	float LateralDistanceM = TNumericLimits<float>::Max();
	/** +1.0 when travelling with carriageway tangent, -1.0 opposite, 0.0 perpendicular/stationary. */
	float HeadingAlignment = 0.0f;
	float SpeedMps = 0.0f;
	/** Effective forward collision lookahead distance computed for this source's speed. */
	float CollisionAheadM = 0.0f;
};

/**
 * Pure, deterministic, stateless spatial residency solver for highway corridors.
 * Handles speed-aware & direction-aware chainage lookahead, multi-source (multiplayer) demand union,
 * RLOD0-RLOD4 distance band evaluation with hysteresis, and collision-first priority ordering.
 */
class TRICITYHIGHWAYS_API FTricityHighwaySpatialQuery
{
public:
	/** Project a single streaming source onto the nearest carriageway in a corridor package. */
	static FTricitySourceCorridorProjection ProjectSourceToPackage(
		const UTricityCorridorPackage& Package,
		const FTricityHighwayStreamingSource& Source,
		const FTricityHighwayStreamingPolicy& Policy);

	/**
	 * Evaluate per-chunk demand for all chunks in a package given N streaming sources.
	 * PreviousRLODs (optional, same length as Package.Chunks) drives hysteresis so chunks do not thrash at band boundaries.
	 * ForcedRLOD >= 0 overrides visual LOD for debugging (TricityHwy.ForceLod).
	 */
	static void EvaluatePackageDemand(
		const UTricityCorridorPackage& Package,
		const TArray<FTricityHighwayStreamingSource>& Sources,
		const FTricityHighwayStreamingPolicy& Policy,
		const TArray<ETricityRoadLOD>& PreviousVisualRLODs,
		int32 ForcedRLOD,
		TArray<FTricityChunkDemand>& OutDemands,
		TArray<FTricitySourceCorridorProjection>* OutProjections = nullptr);

	/** Compute speed-scaled collision lookahead distance in metres. */
	static float ComputeCollisionAheadM(float SpeedMps, const FTricityHighwayStreamingPolicy& Policy);

	/** Choose visual RLOD (0..4 or None) for a distance with optional hysteresis from PreviousRLOD. */
	static ETricityRoadLOD SelectRLODForDistance(
		float EffectiveDistanceM,
		ETricityRoadLOD PreviousRLOD,
		const FTricityHighwayStreamingPolicy& Policy);
};
