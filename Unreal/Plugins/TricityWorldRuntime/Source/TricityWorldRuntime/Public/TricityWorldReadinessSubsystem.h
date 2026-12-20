#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WorldPartition/DataLayer/DataLayerInstance.h"
#include "WorldPartition/WorldPartitionRuntimeCell.h"
#include "TricityWorldReadinessSubsystem.generated.h"

class UDataLayerAsset;

UENUM()
enum class ETricityReadinessFailure : uint8
{
	None,
	MissingWorld,
	MissingFeatureId,
	MissingDataLayer,
	MissingWorldPartition,
	MissingDataLayerManager,
	MissingDataLayerInstance,
	LayerStateNotReady,
	NoIntersectingCells,
	CellsNotReady,
	RequiredActorMissing,
	CollisionProbeFailed,
	VisualProxyHit
};

/** Optional runtime checks which must pass before gameplay is admitted to a streamed feature. */
struct TRICITYWORLDRUNTIME_API FTricityCollisionProbe
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector(0.0, 0.0, -500.0);
	TEnumAsByte<ECollisionChannel> Channel = ECC_WorldStatic;
	/** Exact floor actor. Empty is allowed when a tag, landscape rejection, or proxy rejection identifies the floor. */
	TWeakObjectPtr<AActor> ExpectedActor;
	/** Hit actor must carry this tag. Empty skips the tag test. */
	FName RequiredActorTag = NAME_None;
	/** A landscape hit is terrain, not the road or deck the player is supposed to be on. */
	bool bRejectLandscape = false;
	/** An HLOD actor is a visual proxy and is never a playable floor. */
	bool bRejectVisualProxy = false;
	/** 0 disables the drop test. Distance is measured from the probe start to the impact. */
	float MaxDropCm = 0.0f;
	/** 0 disables the grade test. Slope is measured from the impact normal. */
	float MaxSlopeDegrees = 0.0f;
	/** Vehicle or pawn that owns this sample. Its body must not count as the floor. */
	TWeakObjectPtr<AActor> IgnoredActor;
};

struct TRICITYWORLDRUNTIME_API FTricityFloorClassification
{
	bool bAccept = false;
	ETricityReadinessFailure Failure = ETricityReadinessFailure::CollisionProbeFailed;
	const TCHAR* Reason = TEXT("Collision probe failed");
};

/**
 * Decide whether one trace result is a playable floor.
 * Landscape under a bridge and an HLOD proxy both fail closed. Cell indices are not an identity.
 */
TRICITYWORLDRUNTIME_API FTricityFloorClassification ClassifyTricityFloorHit(
	const FTricityCollisionProbe& Probe,
	bool bHit,
	bool bHitIsLandscape,
	bool bHitIsVisualProxy,
	bool bHitHasRequiredTag,
	bool bHitIsExpectedActor,
	float DropCm,
	float SlopeDegrees);

/** Spatially-scoped readiness request. Cell indices are deliberately not part of its identity. */
struct TRICITYWORLDRUNTIME_API FTricityWorldReadinessQuery
{
	FName FeatureId = NAME_None;
	const UDataLayerAsset* DataLayer = nullptr;
	EDataLayerRuntimeState RequiredLayerState = EDataLayerRuntimeState::Activated;
	EWorldPartitionRuntimeCellState RequiredCellState = EWorldPartitionRuntimeCellState::Activated;
	FVector Location = FVector::ZeroVector;
	float RadiusCm = 100.0f;
	TSet<FName> TargetGrids;
	TArray<TWeakObjectPtr<AActor>> RequiredActors;
	TArray<FTricityCollisionProbe> CollisionProbes;
};

struct TRICITYWORLDRUNTIME_API FTricityWorldReadinessResult
{
	bool bReady = false;
	ETricityReadinessFailure Failure = ETricityReadinessFailure::MissingWorld;
	int32 IntersectingCellCount = 0;
	FString Detail;
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FTricityWorldReadinessChanged, FName /*FeatureId*/, const FTricityWorldReadinessResult& /*Result*/);

/**
 * Shared, fail-closed readiness check for World Partition features.
 * This validates spatial residency and caller-supplied actor/floor probes; it does not request streaming.
 */
UCLASS()
class TRICITYWORLDRUNTIME_API UTricityWorldReadinessSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	bool Evaluate(const FTricityWorldReadinessQuery& Query, FTricityWorldReadinessResult& OutResult);

	/** Extension plugins can observe decisions without a dependency from this runtime module to those plugins. */
	FTricityWorldReadinessChanged OnReadinessChanged;

private:
	void PublishIfChanged(const FName FeatureId, const FTricityWorldReadinessResult& Result);
	TMap<FName, ETricityReadinessFailure> LastPublishedFailures;
};
