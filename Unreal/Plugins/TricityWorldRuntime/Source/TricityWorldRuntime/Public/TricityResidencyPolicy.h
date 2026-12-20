#pragma once

#include "CoreMinimal.h"
#include "TricityResidencyTypes.h"
#include "TricityWorldReadinessSubsystem.h"

/** Start a demand. Attempt 0 is the first try. */
TRICITYWORLDRUNTIME_API FTricityResidencySnapshot BeginTricityResidency(double NowSeconds, float TimeoutSeconds, int32 MaxAttempts);

/** Release the demand. Later observations do not admit until a new request. */
TRICITYWORLDRUNTIME_API FTricityResidencySnapshot CancelTricityResidency(const FTricityResidencySnapshot& Current);

/**
 * Advance one snapshot from a single observation.
 * A mismatched callback generation leaves the snapshot unchanged.
 * A visual proxy cannot prove collision. Missing layer, cells, or asset never admit traversal.
 */
TRICITYWORLDRUNTIME_API FTricityResidencyStep AdvanceTricityResidency(
	const FTricityResidencySnapshot& Current,
	const FTricityResidencyObservation& Observation,
	double NowSeconds,
	uint64 CallbackGeneration,
	uint64 LiveGeneration);

/**
 * Map a readiness failure onto a closed observation.
 * A successful cell query with no collision probe does not prove a floor.
 */
TRICITYWORLDRUNTIME_API FTricityResidencyObservation MakeTricityObservationFromReadiness(
	ETricityReadinessFailure Failure,
	bool bCollisionProbeSubmitted,
	bool bEvidenceIsVisualProxy);
