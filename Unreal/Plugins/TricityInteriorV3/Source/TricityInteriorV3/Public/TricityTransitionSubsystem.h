#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityInteriorV3Types.h"
#include "UObject/ObjectKey.h"
#include "TricityTransitionSubsystem.generated.h"

class APawn;
class USpringArmComponent;
class UTricityInteriorSubsystem;
class UTricityBuildingRegistrySubsystem;
struct FTricityUnitHit;

/**
 * Game-module adapter for the existing Mode B code (ATricityBuildingInterior / UTricityPortalSubsystem). The plugin
 * cannot include game headers; the game registers an implementation when it is ready to hand pawns over (rollout R5).
 */
class TRICITYINTERIORV3_API ITricityLegacyInteriorBridge
{
public:
	virtual ~ITricityLegacyInteriorBridge() = default;
	/** True when the pawn is an occupant of a legacy remote (Mode B) interior. */
	virtual bool QueryLegacyRemote(const APawn* Pawn, FString& OutLegacyBuildingId) const = 0;
	/** V3 took the pawn out of the legacy interior: release its legacy occupancy and exterior retention. */
	virtual void ReleaseLegacyOccupant(APawn* Pawn, const FString& LegacyBuildingId, const TCHAR* Reason) = 0;
};

/** Physical position -> geographic one (minimap, GPS, missions): a remote copy maps to its real unit. */
USTRUCT(BlueprintType)
struct TRICITYINTERIORV3_API FTricityV3LogicalLocation
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bInUnit = false;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bRemoteCopy = false;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|InteriorV3") FName BuildingId;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|InteriorV3") FName UnitId;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|InteriorV3") FVector PhysicalLocation = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|InteriorV3") FVector LogicalLocation = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|InteriorV3") float LogicalYawOffset = 0.f;
};

/** Per-pawn record (not reflected). */
struct TRICITYINTERIORV3_API FTricityPawnTransition
{
	TWeakObjectPtr<APawn> Pawn;
	FName PawnName;
	ETricityTransitionState State = ETricityTransitionState::Exterior;
	ETricityTransitionState ReturnState = ETricityTransitionState::Exterior;
	double EnteredAt = 0.0;

	// Where the pawn is
	FName BuildingId;
	FName UnitId;
	ETricityUnitPlacement Placement = ETricityUnitPlacement::Physical;
	bool bInOpening = false;
	ETricityOpeningType OpeningType = ETricityOpeningType::ClosedWindow;
	FString LegacyBuildingId;

	// Request in flight
	FName RequestId;
	FName ReqBuilding;
	FName ReqUnit;
	ETricityUnitPlacement ReqFrom = ETricityUnitPlacement::Remote;
	ETricityUnitPlacement ReqTo = ETricityUnitPlacement::Physical;
	double RequestedAt = 0.0;
	double NextValidationAt = 0.0;
	int32 ValidationFailures = 0;
	FString LastFailure;
	FName GMADADemandId;

	// Holds this record owns
	bool bOccupancyHold = false;
	FName OccBuilding;
	FName OccUnit;
	ETricityUnitPlacement OccPlacement = ETricityUnitPlacement::Physical;
	FName TowerReservation;
	FName LandingReservation;
	double LandingUpdateAt = 0.0;
	float LandingGroundZ = 0.f;
	double GroundedSince = -1.0;

	// Safety
	bool bHasSafePose = false;
	FTransform LastSafePose;
	double LastSafeAt = -1.0;

	// Camera lag restore after a transfer
	TWeakObjectPtr<USpringArmComponent> LagArm;
	bool bRestoreLocationLag = false;
	bool bRestoreRotationLag = false;
	int32 LagRestoreFrames = 0;

	int32 Transfers = 0;
	int32 Cancels = 0;
	int32 Recoveries = 0;
};

DECLARE_MULTICAST_DELEGATE_ThreeParams(FTricityTransitionChanged, APawn* /*Pawn*/, ETricityTransitionState /*From*/, ETricityTransitionState /*To*/);
DECLARE_MULTICAST_DELEGATE_FourParams(FTricityPawnTransferred, APawn* /*Pawn*/, FName /*BuildingId*/, FName /*UnitId*/, ETricityUnitPlacement /*To*/);

/**
 * One state machine per player pawn (doc 01 §9). Runs on the authority. Transfers happen only at enclosed seams between
 * two copies of the same unit template, after the destination unit is Ready, the tower reservation is usable, the
 * mapping is valid, the capsule is clear and a floor is proven. Once physical, balconies and falls are plain Unreal
 * movement: this subsystem only keeps the tower and landing area reserved until the pawn is grounded.
 */
UCLASS()
class TRICITYINTERIORV3_API UTricityTransitionSubsystem : public UTickableWorldSubsystem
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

	/** Transfer between the copies of the unit whose seam (LiftDoor/Entrance opening) the pawn stands in. Status: TIV3-*. */
	FName RequestSeamTransfer(APawn* Pawn);
	/** Explicit transfer (e.g. a lift during its fade). Same id while in flight = TIV3-IN-PROGRESS; another id = TIV3-BUSY. */
	FName RequestUnitTransfer(APawn* Pawn, FName RequestId, FName BuildingId, FName UnitId, ETricityUnitPlacement From, ETricityUnitPlacement To);
	bool CancelTransfer(APawn* Pawn, const FString& Reason);

	ETricityTransitionState GetState(const APawn* Pawn) const;
	const FTricityPawnTransition* FindRecord(const APawn* Pawn) const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|InteriorV3", meta = (WorldContext = "WorldContextObject"))
	static FTricityV3LogicalLocation ResolveLogicalLocation(const UObject* WorldContextObject, FVector PhysicalLocation);

	void SetLegacyBridge(TSharedPtr<ITricityLegacyInteriorBridge> InBridge) { LegacyBridge = InBridge; }

	void Dump(FOutputDevice& Ar) const;

	FTricityTransitionChanged OnTransitionChanged;
	FTricityPawnTransferred OnPawnTransferred;

private:
	struct FTimedRelease
	{
		FName BuildingId;
		FName UnitId;
		ETricityUnitPlacement Placement = ETricityUnitPlacement::Physical;
		FName Reason;
		/** Reservation instead of a unit hold when set. */
		FName ReservationId;
		double At = 0.0;
	};

	UTricityInteriorSubsystem* GetInteriors() const;
	UTricityBuildingRegistrySubsystem* GetRegistry() const;
	FTricityPawnTransition& FindOrAddRecord(APawn* Pawn);

	void TickPawn(FTricityPawnTransition& Rec, double Now, float DeltaTime);
	void TickRequest(FTricityPawnTransition& Rec, double Now);
	void ClassifyStable(FTricityPawnTransition& Rec, double Now, bool bFalling, bool bWalking);
	void TickAirborne(FTricityPawnTransition& Rec, double Now, bool bFalling, bool bWalking);
	bool ValidateDestination(FTricityPawnTransition& Rec, FTransform& OutPose, FString& OutReason) const;
	bool ExecuteTransfer(FTricityPawnTransition& Rec, const FTransform& Pose, double Now);
	void Cancel(FTricityPawnTransition& Rec, const FString& Reason, double Now);
	void Recover(FTricityPawnTransition& Rec, const FString& Reason, double Now);
	void SetState(FTricityPawnTransition& Rec, ETricityTransitionState NewState, double Now);

	void SetOccupancy(FTricityPawnTransition& Rec, FName BuildingId, FName UnitId, ETricityUnitPlacement Placement, double Now);
	void ClearOccupancy(FTricityPawnTransition& Rec, double Now, bool bWithGrace);
	void SetTowerReservation(FTricityPawnTransition& Rec, FName BuildingId, double Now);
	void ClearTowerReservation(FTricityPawnTransition& Rec, double Now);
	void UpdateLandingReservation(FTricityPawnTransition& Rec, double Now);
	void ClearLandingReservation(FTricityPawnTransition& Rec);
	void AcquireGMADADemand(FTricityPawnTransition& Rec, const FTricityResolvedBuilding& Building);
	void ReleaseGMADADemand(FTricityPawnTransition& Rec);
	void ReleaseAll(FTricityPawnTransition& Rec, const TCHAR* Reason);
	void ScheduleUnitRelease(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement, FName Reason, double At);
	void ScheduleReservationRelease(FName ReservationId, FName Reason, double At);
	void TickTimedReleases(double Now);
	void CutCamera(FTricityPawnTransition& Rec);
	void TickCameraRestore(FTricityPawnTransition& Rec);

	FName ReasonFor(const FTricityPawnTransition& Rec, const TCHAR* Purpose) const;

	TMap<FObjectKey, FTricityPawnTransition> Records;
	TArray<FTimedRelease> TimedReleases;
	TSharedPtr<ITricityLegacyInteriorBridge> LegacyBridge;
	bool bWorldStarted = false;
	bool bWasActive = false;
};
