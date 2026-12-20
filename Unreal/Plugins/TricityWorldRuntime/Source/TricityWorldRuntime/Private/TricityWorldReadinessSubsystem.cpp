#include "TricityWorldReadinessSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"
#include "WorldPartition/DataLayer/DataLayerInstance.h"
#include "WorldPartition/DataLayer/DataLayerManager.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

namespace
{
	bool ActorClassContains(const AActor* Actor, const TCHAR* Token)
	{
		return IsValid(Actor) && Actor->GetClass() && Actor->GetClass()->GetName().Contains(Token);
	}
}

FTricityFloorClassification ClassifyTricityFloorHit(
	const FTricityCollisionProbe& Probe,
	bool bHit,
	bool bHitIsLandscape,
	bool bHitIsVisualProxy,
	bool bHitHasRequiredTag,
	bool bHitIsExpectedActor,
	float DropCm,
	float SlopeDegrees)
{
	FTricityFloorClassification Out;
	const bool bNeedsExpected = Probe.ExpectedActor.IsValid();
	const bool bNeedsTag = !Probe.RequiredActorTag.IsNone();
	const bool bHasRule = bNeedsExpected || bNeedsTag || Probe.bRejectLandscape || Probe.bRejectVisualProxy;
	if (!bHasRule)
	{
		Out.Reason = TEXT("Collision probe has no floor identity");
		return Out;
	}
	if (!bHit)
	{
		Out.Reason = TEXT("Collision probe missed");
		return Out;
	}
	if (Probe.bRejectVisualProxy && bHitIsVisualProxy)
	{
		Out.Failure = ETricityReadinessFailure::VisualProxyHit;
		Out.Reason = TEXT("HLOD visual proxy is not a playable floor");
		return Out;
	}
	if (Probe.bRejectLandscape && bHitIsLandscape)
	{
		Out.Reason = TEXT("Landscape hit is not the road or deck");
		return Out;
	}
	if (bNeedsExpected && !bHitIsExpectedActor)
	{
		Out.Reason = TEXT("Collision probe hit a different actor than the expected floor");
		return Out;
	}
	if (bNeedsTag && !bHitHasRequiredTag)
	{
		Out.Reason = TEXT("Collision probe hit an actor without the required floor tag");
		return Out;
	}
	if (Probe.MaxDropCm > 0.0f && DropCm > Probe.MaxDropCm)
	{
		Out.Reason = TEXT("Collision probe hit too far below the sample");
		return Out;
	}
	if (Probe.MaxSlopeDegrees > 0.0f && SlopeDegrees > Probe.MaxSlopeDegrees)
	{
		Out.Reason = TEXT("Collision probe hit a surface steeper than the road grade");
		return Out;
	}

	Out.bAccept = true;
	Out.Failure = ETricityReadinessFailure::None;
	Out.Reason = TEXT("Playable floor");
	return Out;
}

bool UTricityWorldReadinessSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTricityWorldReadinessSubsystem::PublishIfChanged(const FName FeatureId, const FTricityWorldReadinessResult& Result)
{
	if (FeatureId.IsNone())
	{
		return;
	}
	const ETricityReadinessFailure* Previous = LastPublishedFailures.Find(FeatureId);
	if (!Previous || *Previous != Result.Failure)
	{
		LastPublishedFailures.Add(FeatureId, Result.Failure);
		OnReadinessChanged.Broadcast(FeatureId, Result);
	}
}

bool UTricityWorldReadinessSubsystem::Evaluate(const FTricityWorldReadinessQuery& Query, FTricityWorldReadinessResult& OutResult)
{
	OutResult = FTricityWorldReadinessResult();
	const UWorld* World = GetWorld();
	auto Fail = [this, &Query, &OutResult](ETricityReadinessFailure Failure, const TCHAR* Detail)
	{
		OutResult.bReady = false;
		OutResult.Failure = Failure;
		OutResult.Detail = Detail;
		PublishIfChanged(Query.FeatureId, OutResult);
		return false;
	};

	if (!World)
	{
		return Fail(ETricityReadinessFailure::MissingWorld, TEXT("No world"));
	}
	if (Query.FeatureId.IsNone())
	{
		return Fail(ETricityReadinessFailure::MissingFeatureId, TEXT("Stable feature ID is required"));
	}
	if (!IsValid(Query.DataLayer))
	{
		return Fail(ETricityReadinessFailure::MissingDataLayer, TEXT("Required runtime Data Layer is missing"));
	}
	if (Query.RadiusCm <= 0.0f || Query.Location.ContainsNaN())
	{
		return Fail(ETricityReadinessFailure::NoIntersectingCells, TEXT("Invalid spatial query bounds"));
	}

	UWorldPartition* WorldPartition = World->GetWorldPartition();
	if (!WorldPartition)
	{
		return Fail(ETricityReadinessFailure::MissingWorldPartition, TEXT("World has no World Partition"));
	}
	UDataLayerManager* DataLayerManager = UDataLayerManager::GetDataLayerManager(World);
	if (!DataLayerManager)
	{
		return Fail(ETricityReadinessFailure::MissingDataLayerManager, TEXT("World Partition has no Data Layer manager"));
	}
	const UDataLayerInstance* LayerInstance = DataLayerManager->GetDataLayerInstanceFromAsset(Query.DataLayer);
	if (!LayerInstance)
	{
		return Fail(ETricityReadinessFailure::MissingDataLayerInstance, TEXT("Required Data Layer has no world instance"));
	}

	const EDataLayerRuntimeState EffectiveLayerState = DataLayerManager->GetDataLayerInstanceEffectiveRuntimeState(LayerInstance);
	if (static_cast<uint8>(EffectiveLayerState) < static_cast<uint8>(Query.RequiredLayerState))
	{
		return Fail(ETricityReadinessFailure::LayerStateNotReady, TEXT("Effective Data Layer state is below the requested state"));
	}

	FWorldPartitionStreamingQuerySource Source(Query.Location);
	Source.Radius = Query.RadiusCm;
	Source.bUseGridLoadingRange = false;
	Source.bDataLayersOnly = true;
	Source.bSpatialQuery = true;
	Source.DataLayers.Add(LayerInstance->GetDataLayerFName());
	Source.TargetGrids = Query.TargetGrids;
	TArray<FWorldPartitionStreamingQuerySource> Sources;
	Sources.Add(MoveTemp(Source));

	TArray<const IWorldPartitionCell*> IntersectingCells;
	if (!WorldPartition->GetIntersectingCells(Sources, IntersectingCells))
	{
		return Fail(ETricityReadinessFailure::NoIntersectingCells, TEXT("World Partition could not resolve intersecting cells"));
	}
	OutResult.IntersectingCellCount = IntersectingCells.Num();
	if (IntersectingCells.IsEmpty())
	{
		if (Query.RequiredCellState == EWorldPartitionRuntimeCellState::Unloaded &&
			EffectiveLayerState == EDataLayerRuntimeState::Unloaded)
		{
			OutResult.bReady = true;
			OutResult.Failure = ETricityReadinessFailure::None;
			OutResult.Detail = TEXT("Data Layer is unloaded and no matching spatial cells intersect this query");
			PublishIfChanged(Query.FeatureId, OutResult);
			return true;
		}
		return Fail(ETricityReadinessFailure::NoIntersectingCells, TEXT("No cell for this Data Layer intersects the required location"));
	}
	if (!WorldPartition->IsStreamingCompleted(Query.RequiredCellState, Sources, false))
	{
		return Fail(ETricityReadinessFailure::CellsNotReady, TEXT("Intersecting World Partition cells have not reached the required state"));
	}

	for (const TWeakObjectPtr<AActor>& WeakActor : Query.RequiredActors)
	{
		const AActor* Actor = WeakActor.Get();
		if (!IsValid(Actor) || Actor->GetWorld() != World || !Actor->IsActorInitialized())
		{
			return Fail(ETricityReadinessFailure::RequiredActorMissing, TEXT("A required actor is absent or not initialized in this world"));
		}
	}

	for (const FTricityCollisionProbe& Probe : Query.CollisionProbes)
	{
		const AActor* ExpectedActor = Probe.ExpectedActor.Get();
		const bool bHasRule = IsValid(ExpectedActor)
			|| !Probe.RequiredActorTag.IsNone()
			|| Probe.bRejectLandscape
			|| Probe.bRejectVisualProxy;
		if (!bHasRule)
		{
			return Fail(ETricityReadinessFailure::CollisionProbeFailed, TEXT("Collision probe has no floor identity"));
		}
		if (IsValid(ExpectedActor) && ExpectedActor->GetWorld() != World)
		{
			return Fail(ETricityReadinessFailure::CollisionProbeFailed, TEXT("Collision probe expected actor is not in this world"));
		}

		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(TricityReadinessProbe), false);
		if (AActor* IgnoredActor = Probe.IgnoredActor.Get())
		{
			Params.AddIgnoredActor(IgnoredActor);
		}
		const bool bHit = World->LineTraceSingleByChannel(Hit, Probe.Start, Probe.End, Probe.Channel, Params);
		const AActor* HitActor = bHit ? Hit.GetActor() : nullptr;
		const bool bHasTag = Probe.RequiredActorTag.IsNone() || (IsValid(HitActor) && HitActor->ActorHasTag(Probe.RequiredActorTag));
		const float SlopeDegrees = bHit
			? FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Hit.ImpactNormal.Z, -1.0f, 1.0f)))
			: 0.0f;
		const FTricityFloorClassification Classified = ClassifyTricityFloorHit(
			Probe,
			bHit,
			ActorClassContains(HitActor, TEXT("Landscape")),
			ActorClassContains(HitActor, TEXT("HLOD")) || (IsValid(HitActor) && HitActor->ActorHasTag(TEXT("TricityVisualProxy"))),
			bHasTag,
			!IsValid(ExpectedActor) || HitActor == ExpectedActor,
			bHit ? Hit.Distance : 0.0f,
			SlopeDegrees);
		if (!Classified.bAccept)
		{
			return Fail(Classified.Failure, Classified.Reason);
		}
	}

	OutResult.bReady = true;
	OutResult.Failure = ETricityReadinessFailure::None;
	OutResult.Detail = TEXT("Data Layer, spatial cells, required actors, and requested collision probes are ready");
	PublishIfChanged(Query.FeatureId, OutResult);
	return true;
}
