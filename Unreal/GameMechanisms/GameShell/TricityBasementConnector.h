// Tricity Reusable Multi-Floor Basement, Lobby & Office Connector Runtime
//
// Standalone module built strictly on top of UTricityPortalSubsystem, ATricityBuildingInterior,
// and ATricityExteriorStreamingSource public APIs (zero edits to TricityPortal.* or TricityBuildingInterior.*).
//
// Provides:
//   UTricityBasementSubsystem    Single unified transition owner per building: logical floor occupancy
//                                (G, B1..B5, F1..Fn), safe-return & exterior streaming retention,
//                                parked-vehicle basement retention, structured telemetry log, and
//                                console commands (tricity.bsmt.*) for automated verification.
//   ATricityAnimatedDoor         Animated bi-parting sliding glass/lift doors, hinged fire doors, and
//                                vehicle boom barriers whose simple UCX collision moves in lockstep
//                                with visual leaves, with doorway clear-check before closing.
//   ATricityFloorConnectorPortal Unified logical-floor Mode B connector for vehicle ramps (Chaos
//                                AWheeledVehiclePawn + pedestrians) and fire-rated stairs: proximity
//                                preload, destination interior/exterior readiness gate, 4-wheel floor
//                                + OBB clearance validation, velocity/camera continuity, and fault-safe abort.
//   ATricityElevatorController   Configurable 1..N floor elevator with explicit 10-state machine
//                                (Idle -> Called -> DoorsOpening -> DoorsOpen -> ClosingCheckClear ->
//                                ReservingDestination -> WaitingReady -> Transitioning ->
//                                DoorsOpeningAtDest -> Idle / FaultAbort) driving cross-level shaft doors.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityBasementConnector.generated.h"

class ACharacter;
class APawn;
class AWheeledVehiclePawn;
class ATricityAnimatedDoor;
class ATricityBuildingInterior;
class ATricityElevatorController;
class ATricityExteriorStreamingSource;
class ATricityFloorConnectorPortal;
class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;
class IConsoleObject;

UENUM(BlueprintType)
enum class ETricityDoorKind : uint8
{
	SlideBiPart,
	HingeSingle,
	BoomBarrier
};

UENUM(BlueprintType)
enum class ETricityConnectorKind : uint8
{
	VehicleRamp,
	Stair,
	PedestrianPortal
};

UENUM(BlueprintType)
enum class ETricityElevatorState : uint8
{
	Idle,
	Called,
	DoorsOpening,
	DoorsOpen,
	ClosingCheckClear,
	ReservingDestination,
	WaitingReady,
	Transitioning,
	DoorsOpeningAtDest,
	FaultAbort
};

USTRUCT(BlueprintType)
struct AMITYHORROR_API FTricityElevatorFloorStop
{
	GENERATED_BODY()

	/** Logical floor ID (e.g. "B5".."B1", "G", "F1".."F10"). Never assumes fixed height or floor count. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FName FloorId = NAME_None;

	/** Matching ATricityBuildingInterior::BuildingId for this floor (e.g. "DEBUT_I42:B1"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FString FloorBuildingId;

	/** True if this floor is physically located in the exterior world (e.g. in-place Ground Lobby G). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	bool bIsExteriorFloor = false;

	/** Floor-to-floor height metadata in cm (per building / per floor; never hard-coded globally). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	float FloorHeightCm = 340.f;

	/** World transform of the elevator cab floor center on this stop (+X faces OUT of the cab door into the landing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FTransform CabAnchorWorld = FTransform::Identity;

	/** Local offset (cm) from CabAnchorWorld to safe landing outside shaft doors for fault recovery. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FVector SafeLandingOffsetLocal = FVector(180.f, 0.f, 0.f);

	/** Stable DoorId of the ATricityAnimatedDoor serving this stop (resolved across streamed levels via subsystem). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FString ShaftDoorId;
};

struct FTricityTransitionEventRecord
{
	double TimeSeconds = 0.0;
	FString Kind;
	FString ActorId;
	FString BuildingGroupId;
	FString FromFloor;
	FString ToFloor;
	FString PawnName;
	FString Outcome;
	FString Detail;
};

struct FTricityFloorOccupancyRecord
{
	FString BuildingGroupId;
	FName FloorId = NAME_None;
	FString FloorBuildingId;
	bool bIsExteriorFloor = true;
	TWeakObjectPtr<APawn> Pawn;
	FName InteriorRetainId = NAME_None;
	FName ExteriorRetainId = NAME_None;
	FName SafeReturnRetainId = NAME_None;
};

struct FTricityParkedVehicleRecord
{
	FString BuildingGroupId;
	FString FloorBuildingId;
	FName FloorId = NAME_None;
	TWeakObjectPtr<AWheeledVehiclePawn> Vehicle;
	FName RetainRequestId = NAME_None;
	FVector LastKnownWorldLoc = FVector::ZeroVector;
};

/** Single unified transition owner per world for multi-floor basements, lobbies, ramps, stairs, and elevators. */
UCLASS()
class AMITYHORROR_API UTricityBasementSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityBasementSubsystem, STATGROUP_Tickables); }

	// ---- Actor Registry
	void RegisterDoor(ATricityAnimatedDoor* Door);
	void UnregisterDoor(ATricityAnimatedDoor* Door);
	ATricityAnimatedDoor* FindDoor(const FString& DoorId) const;

	void RegisterPortal(ATricityFloorConnectorPortal* Portal);
	void UnregisterPortal(ATricityFloorConnectorPortal* Portal);
	ATricityFloorConnectorPortal* FindPortal(const FString& PortalId) const;

	void RegisterElevator(ATricityElevatorController* Elevator);
	void UnregisterElevator(ATricityElevatorController* Elevator);
	ATricityElevatorController* FindElevator(const FString& ElevatorId) const;

	// ---- Logical Floor Occupancy & Retention (calls UTricityPortalSubsystem / ATricityBuildingInterior / ATricityExteriorStreamingSource)
	void NotifyPawnOnFloor(const FString& BuildingGroupId, FName FloorId, const FString& FloorBuildingId, APawn* Pawn, bool bIsExteriorFloor);
	void ReleasePawnFloorOccupancy(APawn* Pawn, const TCHAR* Reason);

	// ---- Parked Vehicle Persistence in Basements
	void RegisterParkedVehicle(const FString& BuildingGroupId, FName FloorId, const FString& FloorBuildingId, AWheeledVehiclePawn* Vehicle);
	void UnregisterParkedVehicle(AWheeledVehiclePawn* Vehicle, const TCHAR* Reason);
	bool IsVehicleTrackedInBasement(const AWheeledVehiclePawn* Vehicle, FString& OutFloorBuildingId) const;

	// ---- Telemetry & Diagnostics
	void RecordEvent(const FString& Kind, const FString& ActorId, const FString& BuildingGroupId,
		const FString& FromFloor, const FString& ToFloor, const FString& PawnName,
		const FString& Outcome, const FString& Detail);
	bool DumpStatusJson(const FString& FilePath) const;

	static const TCHAR* GetElevatorStateName(ETricityElevatorState InState);

private:
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();
	void UpdateParkedVehicles();
	void ReleaseOccupancyRecordAt(int32 Index, const TCHAR* Reason);

	TMap<FString, TWeakObjectPtr<ATricityAnimatedDoor>> Doors;
	TMap<FString, TWeakObjectPtr<ATricityFloorConnectorPortal>> Portals;
	TMap<FString, TWeakObjectPtr<ATricityElevatorController>> Elevators;

	TArray<FTricityFloorOccupancyRecord> FloorOccupants;
	TArray<FTricityParkedVehicleRecord> ParkedVehicles;
	TArray<FTricityTransitionEventRecord> EventLog;

	TArray<IConsoleObject*> ConsoleCommands;
	float VehicleCheckAccum = 0.f;
};

/** Animated physical door or boom barrier whose dynamic simple UCX collision matches visual animation every tick. */
UCLASS()
class AMITYHORROR_API ATricityAnimatedDoor : public AActor
{
	GENERATED_BODY()

public:
	ATricityAnimatedDoor();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FString DoorId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FString BuildingGroupId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FName FloorId = TEXT("G");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	ETricityDoorKind DoorKind = ETricityDoorKind::SlideBiPart;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	TObjectPtr<UStaticMesh> LeafAMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	TObjectPtr<UStaticMesh> LeafBMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FVector LeafABaseLoc = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FRotator LeafABaseRot = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FVector LeafBBaseLoc = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FRotator LeafBBaseRot = FRotator::ZeroRotator;

	/** SlideBiPart: displacement (cm) from closed to open in actor local space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FVector LeafAOpenOffsetLocal = FVector(-118.f, 0.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FVector LeafBOpenOffsetLocal = FVector(118.f, 0.f, 0.f);

	/** HingeSingle / BoomBarrier: rotation delta (degrees) applied to LeafA when open. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FRotator HingeOpenDeltaRot = FRotator(0.f, 95.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FVector SensorExtent = FVector(160.f, 220.f, 150.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FVector SensorOffsetLocal = FVector(0.f, 0.f, 120.f);

	/** Doorway clear-check box (cm half-extents) checked before closing so leaves never crush a player or car. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	FVector ClearCheckExtentLocal = FVector(130.f, 70.f, 110.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	float OpenSpeed = 1.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	float AutoCloseDelayS = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	bool bAutoOpenOnProximity = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	bool bAllowVehicles = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	bool bLocked = false;

	/** True for elevator shaft doors driven exclusively by ATricityElevatorController. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Door")
	bool bManagedByElevator = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Door")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Door")
	TObjectPtr<UStaticMeshComponent> LeafA;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Door")
	TObjectPtr<UStaticMeshComponent> LeafB;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Door")
	TObjectPtr<UBoxComponent> ProximitySensor;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Door")
	void RequestOpen();

	UFUNCTION(BlueprintCallable, Category = "Tricity|Door")
	void RequestClose();

	UFUNCTION(BlueprintCallable, Category = "Tricity|Door")
	void SetForceOpen(bool bInForceOpen);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Door")
	void SetLocked(bool bInLocked) { bLocked = bInLocked; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Door")
	float GetOpenAlpha() const { return OpenAlpha; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Door")
	bool IsFullyOpen() const { return OpenAlpha >= 0.96f; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Door")
	bool IsFullyClosed() const { return OpenAlpha <= 0.04f; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Door")
	bool IsDoorwayClear() const;

	int32 GetOpenCount() const { return OpenCount; }
	int32 GetCloseBlockedCount() const { return CloseBlockedCount; }

private:
	void ApplyMeshesAndSensor();
	void ApplyLeafTransforms();
	bool HasQualifyingOverlap() const;

	float OpenAlpha = 0.f;
	float TargetAlpha = 0.f;
	float HoldTimer = 0.f;
	bool bForceOpen = false;
	bool bWasOpenLogged = false;
	int32 OpenCount = 0;
	int32 CloseBlockedCount = 0;
};

/** Unified logical-floor Mode B connector for vehicle ramps (Chaos cars + pedestrians) and fire stairs. */
UCLASS()
class AMITYHORROR_API ATricityFloorConnectorPortal : public AActor
{
	GENERATED_BODY()

public:
	ATricityFloorConnectorPortal();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	ETricityConnectorKind ConnectorKind = ETricityConnectorKind::VehicleRamp;

	/** Shared building group ID matching ATricityExteriorStreamingSource::BuildingId (e.g. "DEBUT_I42"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FString BuildingGroupId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FString PortalId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FString PairPortalId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FName SourceFloorId = TEXT("G");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FName TargetFloorId = TEXT("B1");

	/** Empty string when source is exterior; otherwise ATricityBuildingInterior::BuildingId (e.g. "DEBUT_I42:B1"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FString SourceFloorBuildingId;

	/** Empty string when target is exterior; otherwise ATricityBuildingInterior::BuildingId (e.g. "DEBUT_I42:B1"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FString TargetFloorBuildingId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	bool bTargetIsExterior = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	bool bAllowVehicles = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	bool bAllowPedestrians = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FVector TriggerExtent = FVector(220.f, 220.f, 150.f);

	/** Outer preload box: triggers async interior streaming on approach BEFORE pawn reaches TriggerExtent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FVector PreloadTriggerExtent = FVector(650.f, 650.f, 260.f);

	/** Authored arrival offset in destination portal's local frame (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FVector ArrivalOffsetLocal = FVector(280.f, 0.f, 0.f);

	/** Arrival yaw relative to destination portal's actor yaw (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	float ArrivalYawLocal = 0.f;

	/** Vehicle half-extents (cm) for destination OBB clearance validation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	FVector VehicleHalfExtent = FVector(230.f, 95.f, 70.f);

	/** Vertical lift (cm) above destination floor hit Z for Chaos vehicle wheel settlement. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	float VehicleFloorZOffset = 18.f;

	/** Fault-injection toggle (blocks transfer cleanly without teleporting to test recovery). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Basement")
	bool bFaultInjected = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Basement")
	TObjectPtr<UBoxComponent> Trigger;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Basement")
	TObjectPtr<UBoxComponent> PreloadTrigger;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	void SuppressPawn(APawn* Pawn, double CooldownSeconds = 1.25);
	void ClearSuppression(APawn* Pawn);

	int32 GetTransferCount() const { return TransferCount; }
	int32 GetRejectedNotReadyCount() const { return RejectedNotReadyCount; }
	int32 GetRejectedBlockedCount() const { return RejectedBlockedCount; }
	int32 GetRejectedFaultCount() const { return RejectedFaultCount; }

private:
	UFUNCTION()
	void OnTriggerEndOverlap(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	void HandlePreloadOverlaps();
	bool TryTransferPawn(APawn* Pawn);
	bool ValidateVehicleDestination(const ATricityFloorConnectorPortal* Dest, const AWheeledVehiclePawn* Car,
		const FVector& DesiredLoc, float ArriveYaw, FVector& OutSafeLoc, FRotator& OutSafeRot, FString& OutReason) const;
	bool ValidateCharacterDestination(const ATricityFloorConnectorPortal* Dest, const ACharacter* Ch,
		const FVector& DesiredLoc, FVector& OutSafeLoc, FString& OutReason) const;
	bool ShouldLogReject(const APawn* Pawn);

	TMap<TWeakObjectPtr<APawn>, double> SuppressedUntil;
	TMap<TWeakObjectPtr<const APawn>, double> LastRejectLogTime;

	int32 TransferCount = 0;
	int32 RejectedNotReadyCount = 0;
	int32 RejectedBlockedCount = 0;
	int32 RejectedFaultCount = 0;
};

/** Explicit 10-state elevator controller supporting configurable 1..N logical floors (B5..B1, G, F1..Fn). */
UCLASS()
class AMITYHORROR_API ATricityElevatorController : public AActor
{
	GENERATED_BODY()

public:
	ATricityElevatorController();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Elevator")
	FString ElevatorId = TEXT("DEBUT_LIFT_01");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Elevator")
	FString BuildingGroupId = TEXT("DEBUT_I42");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Elevator")
	TArray<FTricityElevatorFloorStop> Floors;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Elevator")
	FName CurrentFloorId = TEXT("G");

	/** Half-extents (cm) around CabAnchorWorld within which a pawn is considered inside the elevator cab. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Elevator")
	FVector CabInteriorExtent = FVector(125.f, 125.f, 145.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Elevator")
	float DoorHoldSeconds = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Elevator")
	float TravelTimeSeconds = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Elevator")
	float LoadTimeoutSeconds = 8.0f;

	/** Fault-injection toggle: forces destination reservation timeout -> FaultAbort -> re-open origin doors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Elevator")
	bool bFaultInjectTimeout = false;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Elevator")
	bool CallToFloor(FName RequestedFloorId);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Elevator")
	bool GoToFloor(FName RequestedFloorId);

	UFUNCTION(BlueprintPure, Category = "Tricity|Elevator")
	ETricityElevatorState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Elevator")
	FName GetCurrentFloorId() const { return CurrentFloorId; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Elevator")
	FName GetTargetFloorId() const { return TargetFloorId; }

	int32 GetCompletedTripCount() const { return CompletedTrips; }
	int32 GetFaultAbortCount() const { return FaultAborts; }

private:
	const FTricityElevatorFloorStop* FindStop(FName FloorId) const;
	ATricityAnimatedDoor* FindShaftDoor(const FTricityElevatorFloorStop* Stop) const;
	ACharacter* FindRiderInCab(const FTricityElevatorFloorStop* Stop, bool bAllowLandingProximity) const;
	void SetState(ETricityElevatorState NewState, const FString& Detail = FString());
	void ReleaseDestinationReservation();
	void AbortToSafeOrigin(const FString& Reason);

	ETricityElevatorState State = ETricityElevatorState::Idle;
	FName TargetFloorId = NAME_None;
	bool bCarryingRider = false;
	TWeakObjectPtr<ACharacter> ActiveRider;
	FString ReservedFloorBuildingId;
	FName ReservedRequestId = NAME_None;
	double StateEnteredTime = 0.0;
	int32 CompletedTrips = 0;
	int32 FaultAborts = 0;
};
