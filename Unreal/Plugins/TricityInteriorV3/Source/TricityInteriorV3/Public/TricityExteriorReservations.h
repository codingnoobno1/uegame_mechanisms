#pragma once

#include "CoreMinimal.h"
#include "TricityInteriorV3Types.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"

class UWorld;
class AActor;

struct TRICITYINTERIORV3_API FTricityReservationSpec
{
	FName Id;
	FVector CentreCm = FVector::ZeroVector;
	float RadiusCm = 12000.f;
	TArray<FName> Grids;
	/** Activated = collision present; Loaded = resident only. Required reservations use Activated. */
	bool bActivated = true;
};

enum class ETricityReservationReadiness : uint8
{
	/** Not held. */
	None,
	Pending,
	/** Cells activated (or the world has no World Partition). */
	Ready,
	/** No cell of the named grids intersects: the content is not spatially streamed here; rely on the floor probe. */
	NoCells
};

/**
 * Refcounted World Partition streaming reservations (doc 01 §8). Same engine calls as FGMADAWorldPartitionProvider:
 * one High-priority source per reservation, explicit radius, named grids, readiness by GetIntersectingCells +
 * IsStreamingCompleted on the same shape. Reservations are not touched by graphics settings or memory pressure.
 */
class TRICITYINTERIORV3_API FTricityExteriorReservations final : public IWorldPartitionStreamingSourceProvider
{
public:
	explicit FTricityExteriorReservations(UWorld& InWorld);
	virtual ~FTricityExteriorReservations();

	/** Adds Reason to reservation Spec.Id (creating it) and updates its shape. Returns false for an empty id or radius. */
	bool Acquire(const FTricityReservationSpec& Spec, FName Reason);
	/** True when the reservation no longer has any reason (it stops streaming at once). */
	bool Release(FName Id, FName Reason);
	int32 ReleaseReason(FName Reason);
	bool IsHeld(FName Id) const { return Ledger.IsHeld(Id); }
	ETricityReservationReadiness GetReadiness(FName Id) const;
	/** Ready or NoCells. */
	bool IsUsable(FName Id) const;
	int32 Num() const { return Specs.Num(); }
	void Shutdown();
	void Dump(FOutputDevice& Ar) const;
	void DrawDebug(UWorld* World) const;

	//~ IWorldPartitionStreamingSourceProvider
	virtual bool GetStreamingSources(TArray<FWorldPartitionStreamingSource>& OutSources) const override;

	/**
	 * Floor proof at a point: line trace on ECC_Pawn down from Start, rejecting HLOD proxies and steep floors
	 * (ClassifyTricityFloorHit from TricityWorldRuntime). OutHit is the floor when true.
	 */
	static bool ProbeFloor(UWorld* World, const FVector& Start, float MaxDropCm, const AActor* IgnoredActor, FHitResult& OutHit, FString& OutReason);

private:
	void RebuildSources();
	void Unregister();

	TWeakObjectPtr<UWorld> World;
	FTricityHoldLedger Ledger;
	TMap<FName, FTricityReservationSpec> Specs;
	TArray<FWorldPartitionStreamingSource> Sources;
	bool bRegistered = false;
};
