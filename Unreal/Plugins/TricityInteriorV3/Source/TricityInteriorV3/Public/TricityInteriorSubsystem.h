#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityExteriorReservations.h"
#include "TricityFloorPolicy.h"
#include "TricityInteriorV3Types.h"
#include "TricityInteriorSubsystem.generated.h"

class ULevelStreamingDynamic;
class UPrimitiveComponent;
class USceneComponent;
class UTricityBuildingRegistrySubsystem;

/** A facade proxy component hidden while the real unit behind it is Ready; restored on release. */
struct TRICITYINTERIORV3_API FTricityHiddenProxy
{
	TWeakObjectPtr<USceneComponent> Component;
	bool bWasVisible = true;
	uint8 PreviousCollision = 0;
	bool bHadCollision = false;
};

/** One loaded copy of a unit template: physical (real floor) or remote (vault slot). */
USTRUCT()
struct TRICITYINTERIORV3_API FTricityUnitInstance
{
	GENERATED_BODY()

	UPROPERTY(Transient) TObjectPtr<ULevelStreamingDynamic> Streaming;

	FName Key;
	FName BuildingId;
	FName UnitId;
	FName TemplateId;
	int32 TemplateRevision = 0;
	ETricityUnitPlacement Placement = ETricityUnitPlacement::Physical;
	ETricityUnitState State = ETricityUnitState::Unloaded;
	FTransform Transform;
	int32 VaultSlot = -1;
	double RequestedAt = 0.0;
	double ReadySeconds = -1.0;
	double NoHoldSince = -1.0;
	double FailedAt = 0.0;
	int32 Attempts = 0;
	int32 Sanitized = 0;
	TArray<FName> MissingOpeningFloors;

	TArray<FTricityHiddenProxy> HiddenProxies;
};

/** Where a world point falls: which unit copy, its local position and the opening it is in (if any). */
struct TRICITYINTERIORV3_API FTricityUnitHit
{
	FName BuildingId;
	FName UnitId;
	ETricityUnitPlacement Placement = ETricityUnitPlacement::Physical;
	ETricityUnitState State = ETricityUnitState::Unloaded;
	FVector UnitLocal = FVector::ZeroVector;
	FTransform UnitTransform;
	/** Copy of the opening the point is in; Type valid only when bInOpening. */
	bool bInOpening = false;
	FTricityOpeningSpec Opening;
};

DECLARE_MULTICAST_DELEGATE_FourParams(FTricityUnitStateChanged, FName /*BuildingId*/, FName /*UnitId*/, ETricityUnitPlacement, ETricityUnitState);

/**
 * Unit instance manager + floor activation + budget (doc 01 §7). Holds are named reasons; Active holds are never
 * evicted, Prepared ones are chosen by FTricityFloorPolicy and dropped under memory pressure. Units load with
 * ULevelStreamingDynamic at their real floor transform (physical) or a vault slot (remote), become Ready only when
 * every colliding primitive has physics state, and leave after the building's unload delay without holds.
 * Also owns the exterior reservations provider shared with the transition subsystem.
 */
UCLASS()
class TRICITYINTERIORV3_API UTricityInteriorSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bWorldStarted; }
	virtual bool IsTickableInEditor() const override { return false; }

	bool IsFeatureActive() const { return bFeatureActive; }

	/** False when the building/unit is unknown or inactive, or a remote copy is asked for without a configured vault. */
	bool AddHold(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement, FName Reason, ETricityHoldKind Kind = ETricityHoldKind::Active);
	void RemoveHold(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement, FName Reason, ETricityHoldKind Kind = ETricityHoldKind::Active);
	/** Removes the reason from every Active hold. */
	int32 RemoveActiveReason(FName Reason);

	ETricityUnitState GetUnitState(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement) const;
	const FTricityUnitInstance* FindInstance(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement) const;
	/** Physical: from the registry, always known. Remote: only while an instance holds a vault slot. */
	bool GetUnitTransform(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement, FTransform& OutTransform) const;

	/** Among loaded instances (Loaded or Ready unless bReadyOnly). Openings win over plain room bounds. */
	bool FindLoadedUnitAt(const FVector& WorldPosition, FTricityUnitHit& OutHit, bool bReadyOnly = true) const;
	/** Among the registry's physical units of active buildings, loaded or not (entry from the street, shell balconies). */
	bool FindPhysicalUnitAt(const FVector& WorldPosition, FTricityUnitHit& OutHit) const;

	FTricityExteriorReservations* GetReservations() const { return Reservations.Get(); }
	bool IsUnderPressure() const { return Budget.IsUnderPressure(); }
	FTransform GetVaultSlotTransform(int32 Slot) const;

	void Dump(FOutputDevice& Ar) const;
	void SetDebugDraw(bool bEnable) { bDebugDraw = bEnable; }

	FTricityUnitStateChanged OnUnitStateChanged;

private:
	UTricityBuildingRegistrySubsystem* GetRegistry() const;
	void SyncFeatureFlag();
	void TickPolicy();
	void TickBudget();
	void TickInstances(double Now);
	void EnsureInstance(FName Key, const FTricityResolvedBuilding& Building, const FTricityResolvedUnit& Unit, ETricityUnitPlacement Placement);
	void StartLoad(FTricityUnitInstance& Instance, double Now);
	void StartRelease(FTricityUnitInstance& Instance);
	void SetState(FTricityUnitInstance& Instance, ETricityUnitState NewState);
	bool IsCollisionReady(const FTricityUnitInstance& Instance) const;
	void ApplyProxies(FTricityUnitInstance& Instance, bool bHide);
	void ProbeOpenings(FTricityUnitInstance& Instance);
	int32 AllocVaultSlot();
	void FreeVaultSlot(int32 Slot);
	bool IsHeld(FName Key) const { return ActiveHolds.IsHeld(Key) || PreparedHolds.IsHeld(Key); }
	int32 CountPreparedLoading() const;
	void ReleaseEverything(const TCHAR* Reason);
	void DrawDebug() const;

	UPROPERTY(Transient)
	TMap<FName, FTricityUnitInstance> Instances;

	FTricityHoldLedger ActiveHolds;
	FTricityHoldLedger PreparedHolds;
	TUniquePtr<FTricityExteriorReservations> Reservations;
	FTricityInteriorBudget Budget;
	TMap<FName, int32> ViewerFloors;
	TArray<bool> VaultUsed;
	float PolicyAccumulator = 0.f;
	float BudgetAccumulator = 0.f;
	float DebugAccumulator = 0.f;
	int32 LoadSerial = 0;
	bool bWorldStarted = false;
	bool bFeatureActive = false;
	bool bDebugDraw = false;
};
