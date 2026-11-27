// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityVehicleInteractionTypes.h"
#include "TricityVehicleOccupantComponent.generated.h"

class ACharacter;
class APlayerController;
class UAnimMontage;
class UInputMappingContext;
class UMotionWarpingComponent;
class UTricityVehicleInteractionComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTricityOnVehicleInteractStateChanged, ETricityVehicleInteractState, PreviousState, ETricityVehicleInteractState, NewState);

/**
 * Character-side vehicle interaction state machine, Motion Warping binder,
 * Enhanced Input context swapper, Driver possession / Passenger attachment controller,
 * and live Hand IK + procedural driving telemetry provider.
 * Works identically on Manny (SKM_Manny), Quinn (SKM_Quinn), and multiplayer characters.
 */
UCLASS(ClassGroup = (Tricity), meta = (BlueprintSpawnableComponent))
class TRICITYVEHICLEINTERACTION_API UTricityVehicleOccupantComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTricityVehicleOccupantComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---- Optional Enhanced Input Mapping Contexts (Owning Client Only, Null-Safe) ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Input")
	TObjectPtr<UInputMappingContext> IMC_OnFoot = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Input")
	TObjectPtr<UInputMappingContext> IMC_VehicleTransition = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Input")
	TObjectPtr<UInputMappingContext> IMC_VehicleDriver = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Input")
	TObjectPtr<UInputMappingContext> IMC_VehiclePassenger = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Input")
	int32 VehicleInputMappingPriority = 2;

	// ---- Camera & Procedural Fallback Timing ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Camera")
	float CameraBlendInSec = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Camera")
	float CameraBlendOutSec = 0.35f;

	/** Walk speed used during ApproachingDoor before the door handle / entry montage engages. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Motion")
	float ProceduralApproachSpeedCmPerSec = 220.0f;

	/** Duration of smooth arc entry into seat when EnterMontage is not assigned yet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Motion")
	float ProceduralSeatEnterDurationSec = 0.65f;

	/** Duration of smooth arc exit from seat when ExitMontage is not assigned yet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Motion")
	float ProceduralSeatExitDurationSec = 0.55f;

	/** Duration the gear-shift hand briefly releases the steering wheel upon gear change. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|IK")
	float GearShiftReleaseDurationSec = 0.45f;

	/** Hand IK alpha blend speed (1/sec) for smooth non-snapping contact transitions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|IK")
	float HandIKBlendSpeed = 10.0f;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Vehicle|Events")
	FTricityOnVehicleInteractStateChanged OnStateChanged;

	// ---- Public Gameplay API ----

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	bool TryEnterVehicle(
		UTricityVehicleInteractionComponent* TargetVehicle,
		bool bPreferPassenger,
		ETricityVehicleEntryRejectReason& OutRejectReason);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	bool TryExitVehicle(bool bAllowHighSpeedBailout, ETricityVehicleEntryRejectReason& OutRejectReason);

	/** Cancels an in-progress approach or early cancel window cleanly back to OnFoot. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	bool TryCancelOrAbortEntry();

	/** Immediately unwinds any active transition/seating, restores OnFoot collision/movement/possession, and releases seat. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	void ForceAbortAndRestoreOnFoot();

	// ---- Server RPC Entry Points (Multiplayer / TricityNetworking Ready) ----

	UFUNCTION(Server, Reliable)
	void ServerRequestEnterVehicle(UTricityVehicleInteractionComponent* TargetVehicle, bool bPreferPassenger);

	UFUNCTION(Server, Reliable)
	void ServerRequestExitVehicle(bool bAllowHighSpeedBailout);

	// ---- AnimNotify Routing Hooks ----

	void HandleNotifyDoorCommand(ETricityDoorCommand Command, float DurationOverrideSec);
	void HandleNotifySeatAttach(bool bAttach);
	void HandleNotifyIgnition(bool bStartEngine);
	void HandleNotifyHandIKBegin(ETricityHandSlot HandSlot, ETricityHandIKTarget TargetType, float BlendInSec, float BlendOutSec);
	void HandleNotifyHandIKEnd(ETricityHandSlot HandSlot, ETricityHandIKTarget TargetType, float BlendOutSec);
	void HandleNotifyCancelWindowChanged(bool bActive, bool bAllowMoveCancel);

	// ---- Queries for AnimBP / Control Rig / UI ----

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	ETricityVehicleInteractState GetInteractionState() const { return InteractionState; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	bool IsInVehicleOrTransition() const { return InteractionState != ETricityVehicleInteractState::OnFoot; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	bool IsSeatedInVehicle() const { return InteractionState == ETricityVehicleInteractState::Seated; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	UTricityVehicleInteractionComponent* GetActiveVehicle() const { return ActiveVehicle.Get(); }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	int32 GetActiveSeatIndex() const { return ActiveSeatIndex; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	bool GetActiveMontageMirrored() const { return bActiveMontageMirrored; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|IK")
	const FTricityVehicleHandIKState& GetHandIKState() const { return HandIKState; }

protected:
	UPROPERTY(ReplicatedUsing = OnRep_InteractionState)
	ETricityVehicleInteractState InteractionState = ETricityVehicleInteractState::OnFoot;

	UPROPERTY(Replicated)
	TWeakObjectPtr<UTricityVehicleInteractionComponent> ActiveVehicle;

	UPROPERTY(Replicated)
	int32 ActiveSeatIndex = INDEX_NONE;

	UPROPERTY(Transient)
	int32 ActiveExitSeatIndex = INDEX_NONE;

	UPROPERTY(Transient)
	bool bNeedsShuffleEntry = false;

	UPROPERTY(Transient)
	bool bActiveMontageMirrored = false;

	UPROPERTY(Transient)
	bool bUsingMontageDriver = false;

	UPROPERTY(Transient)
	bool bSeatAttached = false;

	UPROPERTY(Transient)
	bool bCancelWindowActive = false;

	UPROPERTY(Transient)
	bool bCancelWindowAllowsMove = false;

	UPROPERTY(Transient)
	bool bIgnitionPending = false;

	UPROPERTY(Transient)
	float IgnitionCountdownSec = 0.0f;

	UPROPERTY(Transient)
	float StateElapsedSec = 0.0f;

	UPROPERTY(Transient)
	float TransitionWatchdogSec = 0.0f;

	UPROPERTY(Transient)
	FTransform ArcStartTransform = FTransform::Identity;

	UPROPERTY(Transient)
	FTransform CachedExitWorldTransform = FTransform::Identity;

	UPROPERTY(Transient)
	TWeakObjectPtr<APlayerController> CachedDriverController;

	UPROPERTY(Transient)
	FTricityVehicleHandIKState HandIKState;

	// Notify-driven Hand IK override state
	ETricityHandIKTarget NotifyLeftTarget = ETricityHandIKTarget::None;
	ETricityHandIKTarget NotifyRightTarget = ETricityHandIKTarget::None;
	float NotifyLeftBlendRate = 10.0f;
	float NotifyRightBlendRate = 10.0f;

	// Gear-shift release tracking
	int32 LastObservedGear = 0;
	float GearShiftReleaseRemainingSec = 0.0f;

	// Saved character defaults restored on exit
	ECollisionEnabled::Type SavedCapsuleCollision = ECollisionEnabled::QueryAndPhysics;
	bool bSavedReplicateMovement = true;
	bool bHasSavedDefaults = false;

	UFUNCTION()
	void OnRep_InteractionState(ETricityVehicleInteractState PreviousState);

	UFUNCTION()
	void HandleMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);

	ACharacter* GetCharacterOwner() const;
	UMotionWarpingComponent* GetMotionWarpingComponent() const;
	FName GetActiveDoorId() const;
	FName GetExitDoorId() const;

	void SetInteractionState(ETricityVehicleInteractState NewState);
	bool TryStartEntryMontage(const FTricitySeatDefinition& SeatDef);
	bool TryStartExitMontage(const FTricitySeatDefinition& SeatDef);

	void TickApproachingDoor(float DeltaTime);
	void TickOpeningDoor(float DeltaTime);
	void TickEnteringSeat(float DeltaTime);
	void TickClosingDoor(float DeltaTime);
	void TickSeated(float DeltaTime);
	void TickOpeningDoorForExit(float DeltaTime);
	void TickExitingSeat(float DeltaTime);
	void TickClosingDoorAfterExit(float DeltaTime);

	void AttachCharacterToActiveSeat();
	void DetachCharacterFromVehicle();
	void TransferPossessionToVehicle();
	void RestorePossessionToCharacter();
	void ApplyInputMappingForState(ETricityVehicleInteractState State);
	void ClearAllVehicleInputMappings(APlayerController* PC);
	void UpdateHandIKAndDrivingPose(float DeltaTime);
	void ResolveHandTargetTransform(ETricityHandIKTarget TargetType, bool bLeftHand, FTransform& OutTransform, bool& bOutValid) const;
	void FinishExitAndReturnToOnFoot();
	bool IsTransitionalState(ETricityVehicleInteractState State) const;
	void UpdateTickEnabledState();
};
