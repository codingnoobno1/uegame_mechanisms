#include "TricityPredictiveDemand.h"

FTricityPredictiveDemandResult EvaluateTricityPredictiveDemand(const FTricityPredictiveDemandInput& Input)
{
	FTricityPredictiveDemandResult Result;
	const FVector FlatVelocity(Input.Velocity.X, Input.Velocity.Y, 0.0f);
	const float SpeedMps = FlatVelocity.Size() / 100.0f;
	if (!Input.bHasTargetGrids || SpeedMps < Input.MinSpeedMps)
	{
		Result.bReleasedObsolete = Input.bHadActiveDemand;
		return Result;
	}

	const FVector Forward = FlatVelocity.GetSafeNormal();
	if (Input.bHadActiveDemand && FVector::DotProduct(Input.PreviousForward, Forward) < 0.0f)
	{
		Result.bReleasedObsolete = true;
		return Result;
	}

	Result.bActive = true;
	Result.Forward = Forward;
	Result.LeadCm = FMath::Clamp(SpeedMps * Input.LookAheadSeconds * 100.0f, 0.0f, Input.MaxLeadDistanceM * 100.0f);
	return Result;
}
