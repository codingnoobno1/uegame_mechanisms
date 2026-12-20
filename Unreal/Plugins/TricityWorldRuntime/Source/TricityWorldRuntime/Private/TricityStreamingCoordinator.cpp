#include "TricityStreamingCoordinator.h"

#include "Engine/World.h"
#include "TricityWorldRegistrySubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityWorldRuntime, Log, All);

bool UTricityStreamingCoordinator::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UTricityStreamingCoordinator::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityStreamingCoordinator, STATGROUP_Tickables);
}

bool UTricityStreamingCoordinator::RequestResidency(const FTricityStreamingRequest& Request)
{
	UWorld* World = GetWorld();
	if (!World || Request.FeatureId.IsNone())
	{
		return false;
	}

	const UTricityWorldRegistrySubsystem* Registry = World->GetSubsystem<UTricityWorldRegistrySubsystem>();
	FTricityFeatureRecord Record;
	if (!Registry || !Registry->ResolveFeature(Request.FeatureId, Record))
	{
		UE_LOG(LogTricityWorldRuntime, Warning, TEXT("[TricityWorld] rejected unregistered feature=%s"), *Request.FeatureId.ToString());
		return false;
	}

	const double NowSeconds = World->GetTimeSeconds();
	if (!Tracker.Request(Request.FeatureId, Request.BuildId, NowSeconds, Request.TimeoutSeconds, Request.MaxAttempts))
	{
		return false;
	}

	if (Request.bHasReadinessQuery)
	{
		FTricityWorldReadinessQuery Query = Request.Query;
		Query.FeatureId = Request.FeatureId;
		Queries.Add(Request.FeatureId, Query);
	}
	else
	{
		Queries.Remove(Request.FeatureId);
	}
	VisualProxyEvidence.Add(Request.FeatureId, Request.bEvidenceIsVisualProxy);
	LogPhase(Request.FeatureId);
	return true;
}

bool UTricityStreamingCoordinator::SetReadinessQuery(FName FeatureId, const FTricityWorldReadinessQuery& Query)
{
	if (!Tracker.Contains(FeatureId) || Tracker.IsDemandReleased(FeatureId) || Tracker.GetPhase(FeatureId) == ETricityResidencyPhase::Cancelled)
	{
		return false;
	}

	FTricityWorldReadinessQuery Updated = Query;
	Updated.FeatureId = FeatureId;
	Queries.Add(FeatureId, Updated);
	return true;
}

bool UTricityStreamingCoordinator::HasDemand(FName FeatureId) const
{
	if (!Tracker.Contains(FeatureId))
	{
		return false;
	}
	const ETricityResidencyPhase Phase = Tracker.GetPhase(FeatureId);
	return Phase != ETricityResidencyPhase::Idle && Phase != ETricityResidencyPhase::Cancelled;
}

bool UTricityStreamingCoordinator::CancelResidency(FName FeatureId)
{
	Queries.Remove(FeatureId);
	VisualProxyEvidence.Remove(FeatureId);
	if (!Tracker.Cancel(FeatureId))
	{
		return false;
	}
	LogPhase(FeatureId);
	return true;
}

void UTricityStreamingCoordinator::ReleaseAllDemands()
{
	Queries.Reset();
	VisualProxyEvidence.Reset();
	Tracker.ReleaseAll();
}

void UTricityStreamingCoordinator::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double NowSeconds = World->GetTimeSeconds();
	UTricityWorldReadinessSubsystem* Readiness = World->GetSubsystem<UTricityWorldReadinessSubsystem>();
	TArray<FName> FeatureIds;
	Tracker.GetFeatureIds(FeatureIds);

	for (const FName FeatureId : FeatureIds)
	{
		const FTricityWorldReadinessQuery* Query = Queries.Find(FeatureId);
		FTricityResidencyObservation Observation;
		Observation.bAssetPresent = true;
		if (Readiness && Query)
		{
			FTricityWorldReadinessResult Result;
			Readiness->Evaluate(*Query, Result);
			const bool bVisualProxy = VisualProxyEvidence.FindRef(FeatureId);
			Observation = MakeTricityObservationFromReadiness(Result.Failure, Query->CollisionProbes.Num() > 0, bVisualProxy);
		}
		EvaluateFeature(FeatureId, Observation, NowSeconds);
	}
}

void UTricityStreamingCoordinator::EvaluateFeature(FName FeatureId, const FTricityResidencyObservation& Observation, double NowSeconds)
{
	const bool bChanged = Tracker.ApplyObservation(FeatureId, Observation, NowSeconds, Tracker.GetLiveGeneration());
	if (bChanged)
	{
		LogPhase(FeatureId);
	}
}

void UTricityStreamingCoordinator::LogPhase(FName FeatureId) const
{
	UE_LOG(LogTricityWorldRuntime, Display, TEXT("[TricityWorld] build=%s feature=%s phase=%s diag=%s attempt=%d traversal=%d gameplay=%d released=%d"),
		*Tracker.GetBuildId(FeatureId).ToString(),
		*FeatureId.ToString(),
		TricityResidencyPhaseName(Tracker.GetPhase(FeatureId)),
		*Tracker.GetDiagnostic(FeatureId).ToString(),
		Tracker.GetAttempt(FeatureId),
		Tracker.IsTraversalAdmitted(FeatureId) ? 1 : 0,
		Tracker.IsGameplayAdmitted(FeatureId) ? 1 : 0,
		Tracker.IsDemandReleased(FeatureId) ? 1 : 0);
}

void UTricityStreamingCoordinator::Deinitialize()
{
	Tracker.InvalidateCallbacks();
	ReleaseAllDemands();
	Super::Deinitialize();
}
