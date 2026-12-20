#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityResidencyTracker.h"
#include "TricityWorldReadinessSubsystem.h"
#include "TricityStreamingCoordinator.generated.h"

/** A residency demand. The coordinator evaluates it; it does not mutate Data Layers or canonical maps. */
struct TRICITYWORLDRUNTIME_API FTricityStreamingRequest
{
	FName FeatureId = NAME_None;
	FName BuildId = NAME_None;
	float TimeoutSeconds = 8.0f;
	int32 MaxAttempts = 3;
	bool bEvidenceIsVisualProxy = false;
	bool bHasReadinessQuery = false;
	FTricityWorldReadinessQuery Query;
};

/**
 * Fail-closed residency coordinator for one world.
 * Gameplay admission requires a registered stable id, spatial cells, and a collision probe.
 * A visual proxy is never a floor. Timeout and cancellation release speculative demand.
 */
UCLASS()
class TRICITYWORLDRUNTIME_API UTricityStreamingCoordinator : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;
	virtual bool IsTickableInEditor() const override { return false; }

	bool RequestResidency(const FTricityStreamingRequest& Request);
	/** Move the spatial query with the player without restarting the timeout clock. */
	bool SetReadinessQuery(FName FeatureId, const FTricityWorldReadinessQuery& Query);
	bool CancelResidency(FName FeatureId);
	void ReleaseAllDemands();
	bool HasDemand(FName FeatureId) const;
	bool IsDemandReleased(FName FeatureId) const { return Tracker.IsDemandReleased(FeatureId); }

	bool IsTraversalAdmitted(FName FeatureId) const { return Tracker.IsTraversalAdmitted(FeatureId); }
	bool IsGameplayAdmitted(FName FeatureId) const { return Tracker.IsGameplayAdmitted(FeatureId); }
	ETricityResidencyPhase GetPhase(FName FeatureId) const { return Tracker.GetPhase(FeatureId); }
	FName GetDiagnostic(FName FeatureId) const { return Tracker.GetDiagnostic(FeatureId); }

private:
	void EvaluateFeature(FName FeatureId, const FTricityResidencyObservation& Observation, double NowSeconds);
	void LogPhase(FName FeatureId) const;

	FTricityResidencyTracker Tracker;
	TMap<FName, FTricityWorldReadinessQuery> Queries;
	TMap<FName, bool> VisualProxyEvidence;
};
