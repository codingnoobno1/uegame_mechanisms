#pragma once

#include "CoreMinimal.h"
#include "TricityResidencyPolicy.h"

/** Per-world demand table. Callbacks carry the generation captured when they were issued. */
class TRICITYWORLDRUNTIME_API FTricityResidencyTracker
{
public:
	uint64 GetLiveGeneration() const { return LiveGeneration; }
	void InvalidateCallbacks() { ++LiveGeneration; }

	bool Request(FName FeatureId, FName BuildId, double NowSeconds, float TimeoutSeconds, int32 MaxAttempts);
	bool Cancel(FName FeatureId);
	void ReleaseAll();

	/** Returns false when the feature is unknown or the callback generation is stale. */
	bool ApplyObservation(FName FeatureId, const FTricityResidencyObservation& Observation, double NowSeconds, uint64 CallbackGeneration);

	bool Contains(FName FeatureId) const;
	void GetFeatureIds(TArray<FName>& OutFeatureIds) const;
	ETricityResidencyPhase GetPhase(FName FeatureId) const;
	FName GetDiagnostic(FName FeatureId) const;
	FName GetBuildId(FName FeatureId) const;
	int32 GetAttempt(FName FeatureId) const;
	bool IsTraversalAdmitted(FName FeatureId) const;
	bool IsGameplayAdmitted(FName FeatureId) const;
	bool IsDemandReleased(FName FeatureId) const;
	const FTricityResidencySnapshot* Find(FName FeatureId) const;

private:
	struct FRecord
	{
		FName FeatureId = NAME_None;
		FName BuildId = NAME_None;
		FTricityResidencySnapshot Snapshot;
	};

	uint64 LiveGeneration = 1;
	TMap<FName, FRecord> Records;
};
