#pragma once

#include "CoreMinimal.h"

struct TRICITYWORLDRUNTIME_API FTricityPredictiveDemandInput
{
	FVector Velocity = FVector::ZeroVector;
	FVector PreviousForward = FVector::ZeroVector;
	bool bHadActiveDemand = false;
	bool bHasTargetGrids = false;
	float MinSpeedMps = 1.5f;
	float LookAheadSeconds = 4.0f;
	float MaxLeadDistanceM = 300.0f;
};

struct TRICITYWORLDRUNTIME_API FTricityPredictiveDemandResult
{
	bool bActive = false;
	bool bReleasedObsolete = false;
	FVector Forward = FVector::ZeroVector;
	float LeadCm = 0.0f;
};

/** A reversal or a drop below the speed floor releases the previous forward demand in this evaluation. */
TRICITYWORLDRUNTIME_API FTricityPredictiveDemandResult EvaluateTricityPredictiveDemand(const FTricityPredictiveDemandInput& Input);
