// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityVehicleInteractionTypes.h"
#include "TricityVehicleInteractionComponent.generated.h"

class ACharacter;
class UChaosVehicleMovementComponent;
class USceneComponent;
class USkeletalMeshComponent;
class UTricityVehicleSeatProfile;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTricityOnDoorAngleChanged, FName, DoorId, float, OpenAngleDeg);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTricityOnDoorStateChanged, FName, DoorId, ETricityDoorState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FTricityOnSeatOccupancyChanged, int32, SeatIndex, ACharacter*, Occupant, ETricitySeatPhase, Phase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTricityOnVehicleIgnitionChanged, bool, bEngineRunning);

/**
 * Reusable authoritative vehicle-side interaction component.
 * Attach to any Chaos AWheeledVehiclePawn, SportsCar_Pawn subclass, City Sample vehicle,
 * or TricityNetworking vehicle to manage RHD/LHD seat profiles, atomic seat ownership,
 * blocked-door / blocked-exit sweeps, synchronized door swing interpolation, socket/fallback
 * transforms, and FastArray multiplayer replication without modifying Chaos vehicle physics.
 */
UCLASS(ClassGroup = (Tricity), meta = (BlueprintSpawnableComponent))
class TRICITYVEHICLEINTERACTION_API UTricityVehicleInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTricityVehicleInteractionComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Seat & door layout profile. If null at BeginPlay, a transient default RHD/LHD profile is created. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle")
	TObjectPtr<UTricityVehicleSeatProfile> SeatProfile = nullptr;

	/** Handedness used when auto-generating a fallback profile if SeatProfile is unassigned. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle")
	ETricityDriveHandedness DefaultProfileHandedness = ETricityDriveHandedness::RightHandDrive;

	/** Whether to engage Chaos park/handbrake automatically while no driver is running the engine. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle")
	bool bParkWhenDriverAbsent = true;

	/** Optional debug/test speed override (cm/s). Negative value disables override and uses real velocity/Chaos speed. */
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Tricity|Vehicle|Debug")
	float DebugSpeedOverrideCmPerSec = -1.0f;

	/** Optional debug/test steering override (-1..1). NaN disables override and uses real Chaos steering input. */
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Tricity|Vehicle|Debug")
	bool bUseDebugSteeringOverride = false;

	UPROPERTY(Transient, BlueprintReadWrite, Category = "Tricity|Vehicle|Debug")
	float DebugSteeringOverride = 0.0f;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Vehicle|Events")
	FTricityOnDoorAngleChanged OnDoorAngleChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Vehicle|Events")
	FTricityOnDoorStateChanged OnDoorStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Vehicle|Events")
	FTricityOnSeatOccupancyChanged OnSeatOccupancyChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Vehicle|Events")
	FTricityOnVehicleIgnitionChanged OnIgnitionChanged;

	/** Ensures SeatProfile and replicated arrays are initialized (safe to call before BeginPlay). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	void EnsureInitialized();

	/** Applies a new seat profile at runtime (resets empty seat/door arrays if unoccupied). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	void SetSeatProfile(UTricityVehicleSeatProfile* NewProfile);

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	UTricityVehicleSeatProfile* GetSeatProfile() const { return SeatProfile; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	USkeletalMeshComponent* GetVehicleMeshComponent() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	USceneComponent* GetVehicleSceneComponent() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	UChaosVehicleMovementComponent* GetChaosMovementComponent() const;

	// ---- Authoritative Seat & Occupancy API (TricityNetworking-ready) ----

	/** Evaluates distance, speed, seat availability, and door clearance to choose the best seat. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Seats")
	bool FindBestSeatForCharacter(
		const ACharacter* Character,
		bool bPreferPassenger,
		int32& OutSeatIndex,
		bool& OutNeedsShuffle,
		ETricityVehicleEntryRejectReason& OutRejectReason) const;

	/** Atomically reserves a seat on the authority. RequestedSeatIndex == INDEX_NONE auto-selects best seat. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Seats")
	bool ServerTryReserveSeat(
		ACharacter* Character,
		int32 RequestedSeatIndex,
		bool bPreferPassenger,
		int32& OutAssignedSeatIndex,
		bool& OutNeedsShuffle,
		ETricityVehicleEntryRejectReason& OutRejectReason);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Seats")
	bool ServerSetSeatPhase(int32 SeatIndex, ACharacter* ExpectedOccupant, ETricitySeatPhase NewPhase);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Seats")
	bool ServerReleaseSeat(int32 SeatIndex, ACharacter* ExpectedOccupant);

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Seats")
	int32 FindSeatIndexForCharacter(const ACharacter* Character) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Seats")
	ACharacter* GetSeatOccupant(int32 SeatIndex) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Seats")
	ETricitySeatPhase GetSeatPhase(int32 SeatIndex) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Seats")
	bool IsSeatAvailable(int32 SeatIndex) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Seats")
	bool HasAnyOccupants() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Seats")
	bool HasSeatedDriver() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Seats")
	int32 GetNumSeats() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Seats")
	bool GetSeatDefinition(int32 SeatIndex, FTricitySeatDefinition& OutSeatDef) const;

	// ---- Door Control & Queries ----

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Doors")
	bool TriggerDoorCommand(FName DoorId, ETricityDoorCommand Command, float DurationOverrideSec = -1.0f, const AActor* IgnoreActor = nullptr);

	/** Unsigned open swing magnitude in degrees (0 = closed, up to MaxOpenAngleDeg). */
	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Doors")
	float GetDoorOpenAngleDeg(FName DoorId) const;

	/** Signed door hinge yaw in degrees (+Yaw for Right/Rear doors, -Yaw for Left doors). */
	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Doors")
	float GetSignedDoorYawDeg(FName DoorId) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Doors")
	float GetDoorOpenAlpha(FName DoorId) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Doors")
	ETricityDoorState GetDoorState(FName DoorId) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Doors")
	float GetDoorClampedMaxAngleDeg(FName DoorId) const;

	// ---- Event-Driven Obstacle & Exit Clearance Sweeps ----

	/** Sweeps the door arc against WorldStatic to determine maximum clear opening angle. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Clearance")
	bool EvaluateDoorClearance(int32 DoorIndex, const AActor* IgnoreActor, float& OutClampedAngleDeg) const;

	/** Traces ground and checks standing capsule overlap at the seat exit point. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Clearance")
	bool EvaluateExitClearance(int32 SeatIndex, const ACharacter* Character, FTransform& OutGroundedExitTransform) const;

	// ---- Socket & Fallback Transform Resolvers ----

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Transforms")
	FTransform GetSocketOrFallbackWorldTransform(FName SocketName, const FTransform& FallbackLocal) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Transforms")
	FTransform GetSeatApproachWorldTransform(int32 SeatIndex) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Transforms")
	FTransform GetSeatWorldTransform(int32 SeatIndex, const ACharacter* ForCharacter = nullptr) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Transforms")
	FTransform GetSeatExitWorldTransform(int32 SeatIndex) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Transforms")
	FTransform GetDoorHandleWorldTransform(FName DoorId, bool bExterior) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Transforms")
	FTransform GetSteeringHandWorldTransform(bool bLeftHand) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Transforms")
	FTransform GetGearShifterWorldTransform() const;

	// ---- Chaos Physics & Telemetry Helpers ----

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Physics")
	void SetVehicleParked(bool bParked);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Physics")
	void ResetVehicleInputs();

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Physics")
	void SetEngineRunning(bool bRunning);

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Physics")
	bool IsEngineRunning() const { return bEngineRunning; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Physics")
	float GetVehicleSpeedCmPerSec() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Physics")
	float GetNormalizedSteeringInput() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Physics")
	int32 GetCurrentGear() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Physics")
	bool IsVehicleFlipped() const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|Seats")
	void ForceEjectAllOccupants();

	// ---- Interaction Prompt / TricityNetworking Bridge Helpers ----

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Interact")
	bool CanCharacterInteract(const ACharacter* Character) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|Interact")
	FText GetInteractPromptForCharacter(const ACharacter* Character, bool bPreferPassenger = false) const;

	// ---- Internal FastArray Callbacks ----

	void HandleReplicatedSeatChanged(int32 ArrayIndex);
	void HandleReplicatedSeatRemoved(int32 ArrayIndex);
	void HandleReplicatedDoorChanged(int32 ArrayIndex);

protected:
	struct FDoorAnimTrack
	{
		float StartAngleDeg = 0.0f;
		float TargetAngleDeg = 0.0f;
		float CurrentAngleDeg = 0.0f;
		float ClampedMaxAngleDeg = 65.0f;
		float ElapsedSec = 0.0f;
		float DurationSec = 0.45f;
		bool bAnimating = false;
		ETricityDoorState State = ETricityDoorState::Closed;
	};

	UPROPERTY(Replicated)
	FTricityVehicleSeatRepArray ReplicatedSeats;

	UPROPERTY(Replicated)
	FTricityDoorRepArray ReplicatedDoors;

	UPROPERTY(Replicated)
	int8 ReplicatedSteeringByte = 0;

	UPROPERTY(ReplicatedUsing = OnRep_EngineRunning)
	bool bEngineRunning = false;

	UFUNCTION()
	void OnRep_EngineRunning();

	TArray<FDoorAnimTrack> DoorTracks;
	bool bIsInitialized = false;

	void RebuildRuntimeStateFromProfile();
	void StartDoorInterpolation(int32 DoorIndex, ETricityDoorState TargetState, float ClampedMaxAngleDeg, float DurationSec);
	void UpdateDoorTracks(float DeltaTime);
	void UpdateTickEnabledState();
	bool IsQuinnCharacter(const ACharacter* Character) const;
};
