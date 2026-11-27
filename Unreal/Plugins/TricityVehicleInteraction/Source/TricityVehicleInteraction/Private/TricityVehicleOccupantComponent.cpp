// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityVehicleOccupantComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputMappingContext.h"
#include "MotionWarpingComponent.h"
#include "Net/UnrealNetwork.h"
#include "RootMotionModifier_TricityVehicleWarp.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityVehicleSeatProfile.h"

namespace
{
	const FName WarpTarget_DoorApproach(TEXT("DoorApproach"));
	const FName WarpTarget_SeatTarget(TEXT("SeatTarget"));
	const FName WarpTarget_DoorExit(TEXT("DoorExit"));
}

UTricityVehicleOccupantComponent::UTricityVehicleOccupantComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

void UTricityVehicleOccupantComponent::BeginPlay()
{
	Super::BeginPlay();
	UpdateTickEnabledState();
}

void UTricityVehicleOccupantComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (InteractionState != ETricityVehicleInteractState::OnFoot || ActiveVehicle.IsValid())
	{
		ForceAbortAndRestoreOnFoot();
	}
	Super::EndPlay(EndPlayReason);
}

void UTricityVehicleOccupantComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UTricityVehicleOccupantComponent, InteractionState);
	DOREPLIFETIME(UTricityVehicleOccupantComponent, ActiveVehicle);
	DOREPLIFETIME(UTricityVehicleOccupantComponent, ActiveSeatIndex);
}

ACharacter* UTricityVehicleOccupantComponent::GetCharacterOwner() const
{
	return Cast<ACharacter>(GetOwner());
}

UMotionWarpingComponent* UTricityVehicleOccupantComponent::GetMotionWarpingComponent() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UMotionWarpingComponent>() : nullptr;
}

FName UTricityVehicleOccupantComponent::GetActiveDoorId() const
{
	const UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!Vehicle || !Vehicle->GetSeatProfile())
	{
		return NAME_None;
	}

	const UTricityVehicleSeatProfile* Profile = Vehicle->GetSeatProfile();
	if (!Profile->Seats.IsValidIndex(ActiveSeatIndex))
	{
		return NAME_None;
	}

	if (bNeedsShuffleEntry)
	{
		const int32 PairedIdx = Profile->FindSeatIndexById(Profile->Seats[ActiveSeatIndex].PairedShuffleSeatId);
		if (Profile->Seats.IsValidIndex(PairedIdx))
		{
			return Profile->Seats[PairedIdx].DoorId;
		}
	}

	return Profile->Seats[ActiveSeatIndex].DoorId;
}

FName UTricityVehicleOccupantComponent::GetExitDoorId() const
{
	const UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!Vehicle || !Vehicle->GetSeatProfile())
	{
		return NAME_None;
	}

	const int32 SeatIdx = (ActiveExitSeatIndex != INDEX_NONE) ? ActiveExitSeatIndex : ActiveSeatIndex;
	const UTricityVehicleSeatProfile* Profile = Vehicle->GetSeatProfile();
	return Profile->Seats.IsValidIndex(SeatIdx) ? Profile->Seats[SeatIdx].DoorId : NAME_None;
}

// ============================================================================
// Public Entry / Exit / Cancel API
// ============================================================================

bool UTricityVehicleOccupantComponent::TryEnterVehicle(
	UTricityVehicleInteractionComponent* TargetVehicle,
	bool bPreferPassenger,
	ETricityVehicleEntryRejectReason& OutRejectReason)
{
	OutRejectReason = ETricityVehicleEntryRejectReason::None;

	ACharacter* OwnerChar = GetCharacterOwner();
	if (!OwnerChar)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::InvalidCharacter;
		return false;
	}

	if (!TargetVehicle)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::NoSeatProfile;
		return false;
	}

	if (InteractionState != ETricityVehicleInteractState::OnFoot)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::AlreadyInVehicle;
		return false;
	}

	// Clients route the request authoritatively to the server.
	if (!OwnerChar->HasAuthority())
	{
		ServerRequestEnterVehicle(TargetVehicle, bPreferPassenger);
		return true;
	}

	TargetVehicle->EnsureInitialized();

	SetInteractionState(ETricityVehicleInteractState::ValidatingEntry);

	int32 AssignedSeat = INDEX_NONE;
	bool bShuffle = false;
	if (!TargetVehicle->ServerTryReserveSeat(OwnerChar, INDEX_NONE, bPreferPassenger, AssignedSeat, bShuffle, OutRejectReason))
	{
		SetInteractionState(ETricityVehicleInteractState::OnFoot);
		return false;
	}

	ActiveVehicle = TargetVehicle;
	ActiveSeatIndex = AssignedSeat;
	ActiveExitSeatIndex = AssignedSeat;
	bNeedsShuffleEntry = bShuffle;
	bSeatAttached = false;
	bUsingMontageDriver = false;
	bCancelWindowActive = true;
	bCancelWindowAllowsMove = true;
	bIgnitionPending = false;
	IgnitionCountdownSec = 0.0f;
	TransitionWatchdogSec = 0.0f;
	LastObservedGear = TargetVehicle->GetCurrentGear();
	GearShiftReleaseRemainingSec = 0.0f;

	if (const UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent())
	{
		SavedCapsuleCollision = Capsule->GetCollisionEnabled();
		bSavedReplicateMovement = OwnerChar->IsReplicatingMovement();
		bHasSavedDefaults = true;
	}

	CachedDriverController = Cast<APlayerController>(OwnerChar->GetController());

	FTricitySeatDefinition SeatDef;
	if (TargetVehicle->GetSeatDefinition(ActiveSeatIndex, SeatDef))
	{
		bActiveMontageMirrored = SeatDef.bMirrorMontages;
	}

	// If already within DirectWarpThreshold and an EnterMontage is assigned, start montage immediately;
	// otherwise smoothly walk to the approach socket first (never instant-teleporting).
	const UTricityVehicleSeatProfile* Profile = TargetVehicle->GetSeatProfile();
	const int32 ApproachSeatIdx = (bNeedsShuffleEntry && Profile)
		? Profile->FindSeatIndexById(SeatDef.PairedShuffleSeatId)
		: ActiveSeatIndex;
	const FTransform ApproachTransform = TargetVehicle->GetSeatApproachWorldTransform(
		ApproachSeatIdx != INDEX_NONE ? ApproachSeatIdx : ActiveSeatIndex);
	const float DistToApproach = FVector::Dist2D(OwnerChar->GetActorLocation(), ApproachTransform.GetLocation());

	SetInteractionState(ETricityVehicleInteractState::ApproachingDoor);

	if (Profile && DistToApproach <= Profile->DirectWarpThresholdCm && TryStartEntryMontage(SeatDef))
	{
		SetInteractionState(ETricityVehicleInteractState::OpeningDoor);
	}

	return true;
}

bool UTricityVehicleOccupantComponent::TryExitVehicle(bool bAllowHighSpeedBailout, ETricityVehicleEntryRejectReason& OutRejectReason)
{
	OutRejectReason = ETricityVehicleEntryRejectReason::None;

	ACharacter* OwnerChar = GetCharacterOwner();
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!OwnerChar || !Vehicle || InteractionState != ETricityVehicleInteractState::Seated)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::InvalidCharacter;
		return false;
	}

	if (!OwnerChar->HasAuthority())
	{
		ServerRequestExitVehicle(bAllowHighSpeedBailout);
		return true;
	}

	const UTricityVehicleSeatProfile* Profile = Vehicle->GetSeatProfile();
	const float SpeedCmPerSec = Vehicle->GetVehicleSpeedCmPerSec();
	const float MaxSafeExit = Profile ? Profile->MaxSafeExitSpeedCmPerSec : 250.0f;

	if (SpeedCmPerSec > MaxSafeExit)
	{
		if (!bAllowHighSpeedBailout)
		{
			OutRejectReason = ETricityVehicleEntryRejectReason::MovingTooFast;
			return false;
		}
		// High-speed bailout: verify any exit side and eject cleanly.
		FTransform BailoutTransform;
		Vehicle->EvaluateExitClearance(ActiveSeatIndex, OwnerChar, BailoutTransform);
		CachedExitWorldTransform = BailoutTransform;
		ActiveExitSeatIndex = ActiveSeatIndex;
		bUsingMontageDriver = false;
		SetInteractionState(ETricityVehicleInteractState::EmergencyBailout);
		HandleNotifySeatAttach(false);
		ArcStartTransform = OwnerChar->GetActorTransform();
		FinishExitAndReturnToOnFoot();
		return true;
	}

	// Evaluate primary exit clearance; fall back to opposite paired seat if blocked.
	int32 ChosenExitSeat = INDEX_NONE;
	FTransform GroundedExit = FTransform::Identity;
	if (Vehicle->EvaluateExitClearance(ActiveSeatIndex, OwnerChar, GroundedExit))
	{
		ChosenExitSeat = ActiveSeatIndex;
	}
	else if (Profile && Profile->Seats.IsValidIndex(ActiveSeatIndex))
	{
		const int32 PairedIdx = Profile->FindSeatIndexById(Profile->Seats[ActiveSeatIndex].PairedShuffleSeatId);
		if (PairedIdx != INDEX_NONE && Vehicle->IsSeatAvailable(PairedIdx) && Vehicle->EvaluateExitClearance(PairedIdx, OwnerChar, GroundedExit))
		{
			ChosenExitSeat = PairedIdx;
		}
	}

	if (ChosenExitSeat == INDEX_NONE)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::AllExitsBlocked;
		return false;
	}

	ActiveExitSeatIndex = ChosenExitSeat;
	CachedExitWorldTransform = GroundedExit;
	TransitionWatchdogSec = 0.0f;
	bIgnitionPending = false;
	bUsingMontageDriver = false;

	Vehicle->ServerSetSeatPhase(ActiveSeatIndex, OwnerChar, ETricitySeatPhase::Exiting);
	SetInteractionState(ETricityVehicleInteractState::OpeningDoorForExit);

	FTricitySeatDefinition ExitSeatDef;
	if (Vehicle->GetSeatDefinition(ActiveExitSeatIndex, ExitSeatDef) && TryStartExitMontage(ExitSeatDef))
	{
		return true;
	}

	// Procedural timed exit: open the exit door first, then smoothly arc out to CachedExitWorldTransform.
	Vehicle->TriggerDoorCommand(GetExitDoorId(), ETricityDoorCommand::Open, -1.0f, OwnerChar);
	return true;
}

bool UTricityVehicleOccupantComponent::TryCancelOrAbortEntry()
{
	if (InteractionState == ETricityVehicleInteractState::OnFoot)
	{
		return false;
	}

	// Early movement during ClosingDoorAfterExit can smoothly yield control while door finishes shutting.
	if (InteractionState == ETricityVehicleInteractState::ClosingDoorAfterExit)
	{
		FinishExitAndReturnToOnFoot();
		return true;
	}

	const bool bCanCancel = (InteractionState == ETricityVehicleInteractState::ApproachingDoor)
		|| (InteractionState == ETricityVehicleInteractState::OpeningDoor && bCancelWindowActive);

	if (!bCanCancel)
	{
		return false;
	}

	SetInteractionState(ETricityVehicleInteractState::AbortingEntry);
	ForceAbortAndRestoreOnFoot();
	return true;
}

void UTricityVehicleOccupantComponent::ForceAbortAndRestoreOnFoot()
{
	ACharacter* OwnerChar = GetCharacterOwner();
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();

	if (OwnerChar)
	{
		if (UMotionWarpingComponent* Warping = GetMotionWarpingComponent())
		{
			Warping->DisableAllRootMotionModifiers();
			Warping->RemoveWarpTarget(WarpTarget_DoorApproach);
			Warping->RemoveWarpTarget(WarpTarget_SeatTarget);
			Warping->RemoveWarpTarget(WarpTarget_DoorExit);
		}

		if (USkeletalMeshComponent* CharMesh = OwnerChar->GetMesh())
		{
			if (UAnimInstance* AnimInst = CharMesh->GetAnimInstance())
			{
				AnimInst->StopAllMontages(0.2f);
			}
		}
	}

	if (bSeatAttached)
	{
		DetachCharacterFromVehicle();
	}

	RestorePossessionToCharacter();

	if (OwnerChar)
	{
		if (UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent())
		{
			Capsule->SetCollisionEnabled(bHasSavedDefaults ? SavedCapsuleCollision : ECollisionEnabled::QueryAndPhysics);
		}
		if (UCharacterMovementComponent* MoveComp = OwnerChar->GetCharacterMovement())
		{
			MoveComp->SetMovementMode(MOVE_Walking);
		}
		if (OwnerChar->HasAuthority())
		{
			OwnerChar->SetReplicateMovement(bHasSavedDefaults ? bSavedReplicateMovement : true);
		}
	}

	if (Vehicle)
	{
		const FName DoorToClose = GetActiveDoorId();
		if (!DoorToClose.IsNone() && Vehicle->GetDoorState(DoorToClose) != ETricityDoorState::Closed)
		{
			Vehicle->TriggerDoorCommand(DoorToClose, ETricityDoorCommand::Close, -1.0f, OwnerChar);
		}
		if (OwnerChar && OwnerChar->HasAuthority() && ActiveSeatIndex != INDEX_NONE)
		{
			Vehicle->ServerReleaseSeat(ActiveSeatIndex, OwnerChar);
		}
	}

	ActiveVehicle = nullptr;
	ActiveSeatIndex = INDEX_NONE;
	ActiveExitSeatIndex = INDEX_NONE;
	bNeedsShuffleEntry = false;
	bActiveMontageMirrored = false;
	bUsingMontageDriver = false;
	bSeatAttached = false;
	bCancelWindowActive = false;
	bIgnitionPending = false;
	NotifyLeftTarget = ETricityHandIKTarget::None;
	NotifyRightTarget = ETricityHandIKTarget::None;
	HandIKState = FTricityVehicleHandIKState();

	SetInteractionState(ETricityVehicleInteractState::OnFoot);
}

void UTricityVehicleOccupantComponent::ServerRequestEnterVehicle_Implementation(UTricityVehicleInteractionComponent* TargetVehicle, bool bPreferPassenger)
{
	ETricityVehicleEntryRejectReason Reject = ETricityVehicleEntryRejectReason::None;
	TryEnterVehicle(TargetVehicle, bPreferPassenger, Reject);
}

void UTricityVehicleOccupantComponent::ServerRequestExitVehicle_Implementation(bool bAllowHighSpeedBailout)
{
	ETricityVehicleEntryRejectReason Reject = ETricityVehicleEntryRejectReason::None;
	TryExitVehicle(bAllowHighSpeedBailout, Reject);
}

// ============================================================================
// Montage & Motion Warping Integration
// ============================================================================

bool UTricityVehicleOccupantComponent::TryStartEntryMontage(const FTricitySeatDefinition& SeatDef)
{
	ACharacter* OwnerChar = GetCharacterOwner();
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!OwnerChar || !Vehicle || SeatDef.EnterMontage.IsNull())
	{
		return false;
	}

	UAnimMontage* Montage = SeatDef.EnterMontage.LoadSynchronous();
	USkeletalMeshComponent* CharMesh = OwnerChar->GetMesh();
	UAnimInstance* AnimInst = CharMesh ? CharMesh->GetAnimInstance() : nullptr;
	if (!Montage || !AnimInst)
	{
		return false;
	}

	if (UMotionWarpingComponent* Warping = GetMotionWarpingComponent())
	{
		const USceneComponent* VehicleScene = Vehicle->GetVehicleSceneComponent();
		URootMotionModifier_TricityVehicleWarp::UpdateVehicleWarpTarget(
			Warping, WarpTarget_DoorApproach, VehicleScene, SeatDef.ApproachSocket, SeatDef.FallbackApproachLocal, true);
		URootMotionModifier_TricityVehicleWarp::UpdateVehicleWarpTarget(
			Warping, WarpTarget_SeatTarget, VehicleScene, SeatDef.SeatSocket, SeatDef.FallbackSeatLocal, true);
	}

	const float PlayedLen = AnimInst->Montage_Play(Montage, 1.0f);
	if (PlayedLen <= 0.0f)
	{
		return false;
	}

	FOnMontageBlendingOutStarted BlendOutDelegate;
	BlendOutDelegate.BindUObject(this, &UTricityVehicleOccupantComponent::HandleMontageBlendingOut);
	AnimInst->Montage_SetBlendingOutDelegate(BlendOutDelegate, Montage);

	bUsingMontageDriver = true;
	Vehicle->ServerSetSeatPhase(ActiveSeatIndex, OwnerChar, ETricitySeatPhase::Entering);
	return true;
}

bool UTricityVehicleOccupantComponent::TryStartExitMontage(const FTricitySeatDefinition& SeatDef)
{
	ACharacter* OwnerChar = GetCharacterOwner();
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!OwnerChar || !Vehicle || SeatDef.ExitMontage.IsNull())
	{
		return false;
	}

	UAnimMontage* Montage = SeatDef.ExitMontage.LoadSynchronous();
	USkeletalMeshComponent* CharMesh = OwnerChar->GetMesh();
	UAnimInstance* AnimInst = CharMesh ? CharMesh->GetAnimInstance() : nullptr;
	if (!Montage || !AnimInst)
	{
		return false;
	}

	if (UMotionWarpingComponent* Warping = GetMotionWarpingComponent())
	{
		Warping->AddOrUpdateWarpTargetFromTransform(WarpTarget_DoorExit, CachedExitWorldTransform);
	}

	const float PlayedLen = AnimInst->Montage_Play(Montage, 1.0f);
	if (PlayedLen <= 0.0f)
	{
		return false;
	}

	FOnMontageBlendingOutStarted BlendOutDelegate;
	BlendOutDelegate.BindUObject(this, &UTricityVehicleOccupantComponent::HandleMontageBlendingOut);
	AnimInst->Montage_SetBlendingOutDelegate(BlendOutDelegate, Montage);

	bUsingMontageDriver = true;
	return true;
}

void UTricityVehicleOccupantComponent::HandleMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (!bUsingMontageDriver)
	{
		return;
	}

	bUsingMontageDriver = false;

	if (InteractionState == ETricityVehicleInteractState::OpeningDoor
		|| InteractionState == ETricityVehicleInteractState::EnteringSeat
		|| InteractionState == ETricityVehicleInteractState::ClosingDoor)
	{
		if (bInterrupted && !bSeatAttached)
		{
			ForceAbortAndRestoreOnFoot();
			return;
		}

		if (!bSeatAttached)
		{
			HandleNotifySeatAttach(true);
		}
		if (UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get())
		{
			Vehicle->TriggerDoorCommand(GetActiveDoorId(), ETricityDoorCommand::Latch, -1.0f, GetCharacterOwner());
			Vehicle->ServerSetSeatPhase(ActiveSeatIndex, GetCharacterOwner(), ETricitySeatPhase::Seated);
		}
		SetInteractionState(ETricityVehicleInteractState::Seated);
		if (!bIgnitionPending)
		{
			HandleNotifyIgnition(true);
		}
	}
	else if (InteractionState == ETricityVehicleInteractState::OpeningDoorForExit
		|| InteractionState == ETricityVehicleInteractState::ExitingSeat
		|| InteractionState == ETricityVehicleInteractState::ClosingDoorAfterExit)
	{
		if (bSeatAttached)
		{
			HandleNotifySeatAttach(false);
		}
		if (UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get())
		{
			Vehicle->TriggerDoorCommand(GetExitDoorId(), ETricityDoorCommand::Close, -1.0f, GetCharacterOwner());
		}
		FinishExitAndReturnToOnFoot();
	}
}

// ============================================================================
// AnimNotify Handlers
// ============================================================================

void UTricityVehicleOccupantComponent::HandleNotifyDoorCommand(ETricityDoorCommand Command, float DurationOverrideSec)
{
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!Vehicle)
	{
		return;
	}

	const bool bIsExiting = (InteractionState == ETricityVehicleInteractState::OpeningDoorForExit
		|| InteractionState == ETricityVehicleInteractState::ExitingSeat
		|| InteractionState == ETricityVehicleInteractState::ClosingDoorAfterExit);

	const FName DoorId = bIsExiting ? GetExitDoorId() : GetActiveDoorId();
	Vehicle->TriggerDoorCommand(DoorId, Command, DurationOverrideSec, GetCharacterOwner());

	if (Command == ETricityDoorCommand::Open && InteractionState == ETricityVehicleInteractState::ApproachingDoor)
	{
		SetInteractionState(ETricityVehicleInteractState::OpeningDoor);
	}
	else if (Command == ETricityDoorCommand::Close && InteractionState == ETricityVehicleInteractState::EnteringSeat)
	{
		SetInteractionState(ETricityVehicleInteractState::ClosingDoor);
	}
}

void UTricityVehicleOccupantComponent::HandleNotifySeatAttach(bool bAttach)
{
	if (bAttach)
	{
		AttachCharacterToActiveSeat();
		TransferPossessionToVehicle();
		if (UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get())
		{
			Vehicle->ServerSetSeatPhase(ActiveSeatIndex, GetCharacterOwner(), ETricitySeatPhase::Entering);
		}
	}
	else
	{
		DetachCharacterFromVehicle();
		RestorePossessionToCharacter();
		if (InteractionState == ETricityVehicleInteractState::OpeningDoorForExit)
		{
			SetInteractionState(ETricityVehicleInteractState::ExitingSeat);
		}
	}
}

void UTricityVehicleOccupantComponent::HandleNotifyIgnition(bool bStartEngine)
{
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!Vehicle)
	{
		return;
	}

	FTricitySeatDefinition SeatDef;
	if (Vehicle->GetSeatDefinition(ActiveSeatIndex, SeatDef) && SeatDef.Role == ETricitySeatRole::Driver)
	{
		bIgnitionPending = false;
		Vehicle->SetEngineRunning(bStartEngine);
	}
}

void UTricityVehicleOccupantComponent::HandleNotifyHandIKBegin(ETricityHandSlot HandSlot, ETricityHandIKTarget TargetType, float BlendInSec, float BlendOutSec)
{
	const float Rate = (BlendInSec > KINDA_SMALL_NUMBER) ? (1.0f / BlendInSec) : 25.0f;
	if (HandSlot == ETricityHandSlot::Left || HandSlot == ETricityHandSlot::Both)
	{
		NotifyLeftTarget = TargetType;
		NotifyLeftBlendRate = Rate;
	}
	if (HandSlot == ETricityHandSlot::Right || HandSlot == ETricityHandSlot::Both)
	{
		NotifyRightTarget = TargetType;
		NotifyRightBlendRate = Rate;
	}
}

void UTricityVehicleOccupantComponent::HandleNotifyHandIKEnd(ETricityHandSlot HandSlot, ETricityHandIKTarget TargetType, float BlendOutSec)
{
	const float Rate = (BlendOutSec > KINDA_SMALL_NUMBER) ? (1.0f / BlendOutSec) : 25.0f;
	if ((HandSlot == ETricityHandSlot::Left || HandSlot == ETricityHandSlot::Both) && NotifyLeftTarget == TargetType)
	{
		NotifyLeftTarget = ETricityHandIKTarget::None;
		NotifyLeftBlendRate = Rate;
	}
	if ((HandSlot == ETricityHandSlot::Right || HandSlot == ETricityHandSlot::Both) && NotifyRightTarget == TargetType)
	{
		NotifyRightTarget = ETricityHandIKTarget::None;
		NotifyRightBlendRate = Rate;
	}
}

void UTricityVehicleOccupantComponent::HandleNotifyCancelWindowChanged(bool bActive, bool bAllowMoveCancel)
{
	bCancelWindowActive = bActive;
	bCancelWindowAllowsMove = bActive && bAllowMoveCancel;
}

// ============================================================================
// State Machine Tick
// ============================================================================

void UTricityVehicleOccupantComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (InteractionState == ETricityVehicleInteractState::OnFoot)
	{
		UpdateTickEnabledState();
		return;
	}

	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!Vehicle || !GetCharacterOwner())
	{
		ForceAbortAndRestoreOnFoot();
		return;
	}

	StateElapsedSec += DeltaTime;

	// Watchdog protection against stalled montages or blocked procedural phases.
	if (IsTransitionalState(InteractionState))
	{
		TransitionWatchdogSec += DeltaTime;
		const float WatchdogLimit = Vehicle->GetSeatProfile()
			? Vehicle->GetSeatProfile()->TransitionWatchdogTimeoutSec
			: 4.5f;

		if (TransitionWatchdogSec > WatchdogLimit)
		{
			UE_LOG(LogTricityVehicleInteract, Warning, TEXT("%s: Transition watchdog expired in state %d â€” recovering safely."),
				*GetNameSafe(GetOwner()), static_cast<int32>(InteractionState));

			if (bSeatAttached && (InteractionState == ETricityVehicleInteractState::EnteringSeat || InteractionState == ETricityVehicleInteractState::ClosingDoor))
			{
				Vehicle->TriggerDoorCommand(GetActiveDoorId(), ETricityDoorCommand::Latch, -1.0f, GetCharacterOwner());
				Vehicle->ServerSetSeatPhase(ActiveSeatIndex, GetCharacterOwner(), ETricitySeatPhase::Seated);
				SetInteractionState(ETricityVehicleInteractState::Seated);
				HandleNotifyIgnition(true);
			}
			else
			{
				ForceAbortAndRestoreOnFoot();
				return;
			}
		}
	}

	// Speed safety abort while still outside the cabin.
	if (InteractionState == ETricityVehicleInteractState::ApproachingDoor
		|| InteractionState == ETricityVehicleInteractState::OpeningDoor)
	{
		const float MaxEntrySpeed = Vehicle->GetSeatProfile()
			? Vehicle->GetSeatProfile()->MaxEntrySpeedCmPerSec
			: 180.0f;

		if (Vehicle->GetVehicleSpeedCmPerSec() > MaxEntrySpeed)
		{
			UE_LOG(LogTricityVehicleInteract, Log, TEXT("%s: Aborting vehicle entry because vehicle accelerated above %.0f cm/s."),
				*GetNameSafe(GetOwner()), MaxEntrySpeed);
			SetInteractionState(ETricityVehicleInteractState::AbortingEntry);
			ForceAbortAndRestoreOnFoot();
			return;
		}
	}

	if (!bUsingMontageDriver)
	{
		switch (InteractionState)
		{
		case ETricityVehicleInteractState::ApproachingDoor:
			TickApproachingDoor(DeltaTime);
			break;
		case ETricityVehicleInteractState::OpeningDoor:
			TickOpeningDoor(DeltaTime);
			break;
		case ETricityVehicleInteractState::EnteringSeat:
			TickEnteringSeat(DeltaTime);
			break;
		case ETricityVehicleInteractState::ClosingDoor:
			TickClosingDoor(DeltaTime);
			break;
		case ETricityVehicleInteractState::Seated:
			TickSeated(DeltaTime);
			break;
		case ETricityVehicleInteractState::OpeningDoorForExit:
			TickOpeningDoorForExit(DeltaTime);
			break;
		case ETricityVehicleInteractState::ExitingSeat:
			TickExitingSeat(DeltaTime);
			break;
		case ETricityVehicleInteractState::ClosingDoorAfterExit:
			TickClosingDoorAfterExit(DeltaTime);
			break;
		default:
			break;
		}
	}
	else if (InteractionState == ETricityVehicleInteractState::Seated)
	{
		TickSeated(DeltaTime);
	}

	if (InteractionState != ETricityVehicleInteractState::OnFoot)
	{
		UpdateHandIKAndDrivingPose(DeltaTime);
	}
}

void UTricityVehicleOccupantComponent::TickApproachingDoor(float DeltaTime)
{
	ACharacter* OwnerChar = GetCharacterOwner();
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	const UTricityVehicleSeatProfile* Profile = Vehicle->GetSeatProfile();
	if (!OwnerChar || !Profile)
	{
		return;
	}

	FTricitySeatDefinition SeatDef;
	if (!Vehicle->GetSeatDefinition(ActiveSeatIndex, SeatDef))
	{
		ForceAbortAndRestoreOnFoot();
		return;
	}

	const int32 ApproachSeatIdx = bNeedsShuffleEntry
		? Profile->FindSeatIndexById(SeatDef.PairedShuffleSeatId)
		: ActiveSeatIndex;
	const FTransform ApproachTransform = Vehicle->GetSeatApproachWorldTransform(
		ApproachSeatIdx != INDEX_NONE ? ApproachSeatIdx : ActiveSeatIndex);

	const float CapsuleHalfHeight = OwnerChar->GetCapsuleComponent()
		? OwnerChar->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: 88.0f;

	FVector TargetLoc = ApproachTransform.GetLocation();
	TargetLoc.Z += CapsuleHalfHeight;

	const FVector CurrentLoc = OwnerChar->GetActorLocation();
	const FVector DeltaXY(TargetLoc.X - CurrentLoc.X, TargetLoc.Y - CurrentLoc.Y, 0.0);
	const float Dist2D = static_cast<float>(DeltaXY.Size());
	const float MaxStep = ProceduralApproachSpeedCmPerSec * DeltaTime;

	FVector NextLoc = CurrentLoc;
	if (Dist2D > KINDA_SMALL_NUMBER)
	{
		const FVector StepDir = DeltaXY / Dist2D;
		const float MoveDist = FMath::Min(Dist2D, MaxStep);
		NextLoc.X += StepDir.X * MoveDist;
		NextLoc.Y += StepDir.Y * MoveDist;
	}
	NextLoc.Z = FMath::FInterpTo(CurrentLoc.Z, TargetLoc.Z, static_cast<double>(DeltaTime), 8.0);

	const FRotator CurrentRot = OwnerChar->GetActorRotation();
	const FRotator TargetRot(0.0, ApproachTransform.Rotator().Yaw, 0.0);
	const FRotator NextRot = FMath::RInterpConstantTo(CurrentRot, TargetRot, DeltaTime, 360.0f);

	OwnerChar->SetActorLocationAndRotation(NextLoc, NextRot, false);

	const float YawDelta = FMath::Abs(FRotator::NormalizeAxis(TargetRot.Yaw - NextRot.Yaw));
	if (Dist2D <= 10.0f && YawDelta <= 8.0f)
	{
		// Reached DoorApproach: launch montage if assigned, otherwise run timed door-open + seat-entry arc.
		if (TryStartEntryMontage(SeatDef))
		{
			SetInteractionState(ETricityVehicleInteractState::OpeningDoor);
			return;
		}

		SetInteractionState(ETricityVehicleInteractState::OpeningDoor);
		HandleNotifyDoorCommand(ETricityDoorCommand::Open, -1.0f);
	}
}

void UTricityVehicleOccupantComponent::TickOpeningDoor(float DeltaTime)
{
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	ACharacter* OwnerChar = GetCharacterOwner();
	if (!Vehicle || !OwnerChar)
	{
		return;
	}

	const FName DoorId = GetActiveDoorId();
	const ETricityDoorState DoorState = Vehicle->GetDoorState(DoorId);
	const float OpenAlpha = Vehicle->GetDoorOpenAlpha(DoorId);

	if (DoorState == ETricityDoorState::Open || OpenAlpha >= 0.90f || StateElapsedSec >= 0.75f)
	{
		bCancelWindowActive = false;
		ArcStartTransform = OwnerChar->GetActorTransform();

		if (UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent())
		{
			Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		if (UCharacterMovementComponent* MoveComp = OwnerChar->GetCharacterMovement())
		{
			MoveComp->StopMovementImmediately();
			MoveComp->SetMovementMode(MOVE_None);
		}
		if (OwnerChar->HasAuthority())
		{
			OwnerChar->SetReplicateMovement(false);
		}

		Vehicle->ServerSetSeatPhase(ActiveSeatIndex, OwnerChar, ETricitySeatPhase::Entering);
		SetInteractionState(ETricityVehicleInteractState::EnteringSeat);
	}
}

void UTricityVehicleOccupantComponent::TickEnteringSeat(float DeltaTime)
{
	ACharacter* OwnerChar = GetCharacterOwner();
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!OwnerChar || !Vehicle)
	{
		return;
	}

	const float Duration = FMath::Max(ProceduralSeatEnterDurationSec, 0.1f);
	const float RawAlpha = FMath::Clamp(StateElapsedSec / Duration, 0.0f, 1.0f);
	const float SmoothAlpha = FMath::InterpEaseInOut(0.0f, 1.0f, RawAlpha, 2.0f);

	const FTransform SeatWorld = Vehicle->GetSeatWorldTransform(ActiveSeatIndex, OwnerChar);
	FVector InterpLoc = FMath::Lerp(ArcStartTransform.GetLocation(), SeatWorld.GetLocation(), SmoothAlpha);
	// Slight upward sill-clearance arc so legs/pelvis don't clip the rocker panel.
	InterpLoc.Z += FMath::Sin(SmoothAlpha * PI) * 12.0f;

	const FQuat InterpRot = FQuat::Slerp(ArcStartTransform.GetRotation(), SeatWorld.GetRotation(), SmoothAlpha);
	OwnerChar->SetActorLocationAndRotation(InterpLoc, InterpRot.Rotator(), false);

	if (RawAlpha >= 1.0f)
	{
		HandleNotifySeatAttach(true);
		SetInteractionState(ETricityVehicleInteractState::ClosingDoor);
		HandleNotifyDoorCommand(ETricityDoorCommand::Close, -1.0f);
	}
}

void UTricityVehicleOccupantComponent::TickClosingDoor(float DeltaTime)
{
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	ACharacter* OwnerChar = GetCharacterOwner();
	if (!Vehicle || !OwnerChar)
	{
		return;
	}

	const FName DoorId = GetActiveDoorId();
	const ETricityDoorState DoorState = Vehicle->GetDoorState(DoorId);
	const float OpenAngle = Vehicle->GetDoorOpenAngleDeg(DoorId);

	if (DoorState == ETricityDoorState::Closed || OpenAngle <= 3.0f || StateElapsedSec >= 0.65f)
	{
		Vehicle->ServerSetSeatPhase(ActiveSeatIndex, OwnerChar, ETricitySeatPhase::Seated);
		SetInteractionState(ETricityVehicleInteractState::Seated);

		FTricitySeatDefinition SeatDef;
		if (Vehicle->GetSeatDefinition(ActiveSeatIndex, SeatDef) && SeatDef.Role == ETricitySeatRole::Driver)
		{
			bIgnitionPending = true;
			IgnitionCountdownSec = Vehicle->GetSeatProfile()
				? Vehicle->GetSeatProfile()->IgnitionDrivingDelaySec
				: 1.2f;
		}
	}
}

void UTricityVehicleOccupantComponent::TickSeated(float DeltaTime)
{
	if (bIgnitionPending)
	{
		IgnitionCountdownSec -= DeltaTime;
		if (IgnitionCountdownSec <= 0.0f)
		{
			HandleNotifyIgnition(true);
		}
	}
}

void UTricityVehicleOccupantComponent::TickOpeningDoorForExit(float DeltaTime)
{
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	ACharacter* OwnerChar = GetCharacterOwner();
	if (!Vehicle || !OwnerChar)
	{
		return;
	}

	const FName ExitDoorId = GetExitDoorId();
	const ETricityDoorState DoorState = Vehicle->GetDoorState(ExitDoorId);
	const float OpenAlpha = Vehicle->GetDoorOpenAlpha(ExitDoorId);

	if (DoorState == ETricityDoorState::Open || OpenAlpha >= 0.90f || StateElapsedSec >= 0.75f)
	{
		HandleNotifySeatAttach(false);
		ArcStartTransform = OwnerChar->GetActorTransform();
		SetInteractionState(ETricityVehicleInteractState::ExitingSeat);
	}
}

void UTricityVehicleOccupantComponent::TickExitingSeat(float DeltaTime)
{
	ACharacter* OwnerChar = GetCharacterOwner();
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!OwnerChar || !Vehicle)
	{
		return;
	}

	const float Duration = FMath::Max(ProceduralSeatExitDurationSec, 0.1f);
	const float RawAlpha = FMath::Clamp(StateElapsedSec / Duration, 0.0f, 1.0f);
	const float SmoothAlpha = FMath::InterpEaseInOut(0.0f, 1.0f, RawAlpha, 2.0f);

	FVector InterpLoc = FMath::Lerp(ArcStartTransform.GetLocation(), CachedExitWorldTransform.GetLocation(), SmoothAlpha);
	InterpLoc.Z += FMath::Sin(SmoothAlpha * PI) * 10.0f;

	const FQuat InterpRot = FQuat::Slerp(ArcStartTransform.GetRotation(), CachedExitWorldTransform.GetRotation(), SmoothAlpha);
	OwnerChar->SetActorLocationAndRotation(InterpLoc, InterpRot.Rotator(), false);

	if (RawAlpha >= 1.0f)
	{
		SetInteractionState(ETricityVehicleInteractState::ClosingDoorAfterExit);
		HandleNotifyDoorCommand(ETricityDoorCommand::Close, -1.0f);
	}
}

void UTricityVehicleOccupantComponent::TickClosingDoorAfterExit(float DeltaTime)
{
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!Vehicle)
	{
		FinishExitAndReturnToOnFoot();
		return;
	}

	const FName ExitDoorId = GetExitDoorId();
	const ETricityDoorState DoorState = Vehicle->GetDoorState(ExitDoorId);
	const float OpenAngle = Vehicle->GetDoorOpenAngleDeg(ExitDoorId);

	if (DoorState == ETricityDoorState::Closed || OpenAngle <= 3.0f || StateElapsedSec >= 0.65f)
	{
		FinishExitAndReturnToOnFoot();
	}
}

// ============================================================================
// Seat Attachment, Possession & Enhanced Input Switching
// ============================================================================

void UTricityVehicleOccupantComponent::AttachCharacterToActiveSeat()
{
	ACharacter* OwnerChar = GetCharacterOwner();
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!OwnerChar || !Vehicle || bSeatAttached)
	{
		return;
	}

	FTricitySeatDefinition SeatDef;
	if (!Vehicle->GetSeatDefinition(ActiveSeatIndex, SeatDef))
	{
		return;
	}

	if (UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (UCharacterMovementComponent* MoveComp = OwnerChar->GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->SetMovementMode(MOVE_None);
	}
	if (OwnerChar->HasAuthority())
	{
		OwnerChar->SetReplicateMovement(false);
	}

	USceneComponent* VehicleScene = Vehicle->GetVehicleSceneComponent();
	const USkeletalMeshComponent* VehicleMesh = Vehicle->GetVehicleMeshComponent();
	const bool bHasSocket = VehicleMesh && !SeatDef.SeatSocket.IsNone() && VehicleMesh->DoesSocketExist(SeatDef.SeatSocket);

	const FTransform SeatWorld = Vehicle->GetSeatWorldTransform(ActiveSeatIndex, OwnerChar);
	OwnerChar->SetActorTransform(SeatWorld, false, nullptr, ETeleportType::TeleportPhysics);

	if (VehicleScene)
	{
		const FAttachmentTransformRules AttachRules(EAttachmentRule::KeepWorld, true);
		OwnerChar->AttachToComponent(VehicleScene, AttachRules, bHasSocket ? SeatDef.SeatSocket : NAME_None);
	}

	bSeatAttached = true;
}

void UTricityVehicleOccupantComponent::DetachCharacterFromVehicle()
{
	ACharacter* OwnerChar = GetCharacterOwner();
	if (!OwnerChar || !bSeatAttached)
	{
		return;
	}

	OwnerChar->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	bSeatAttached = false;
}

void UTricityVehicleOccupantComponent::TransferPossessionToVehicle()
{
	ACharacter* OwnerChar = GetCharacterOwner();
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!OwnerChar || !Vehicle)
	{
		return;
	}

	FTricitySeatDefinition SeatDef;
	if (!Vehicle->GetSeatDefinition(ActiveSeatIndex, SeatDef))
	{
		return;
	}

	APlayerController* PC = CachedDriverController.Get();
	if (!PC)
	{
		PC = Cast<APlayerController>(OwnerChar->GetController());
		CachedDriverController = PC;
	}

	APawn* VehiclePawn = Cast<APawn>(Vehicle->GetOwner());
	if (!PC || !VehiclePawn)
	{
		return;
	}

	if (SeatDef.Role == ETricitySeatRole::Driver)
	{
		// Driver-only possession swap on authority; preserves Chaos vehicle driving controls.
		if (OwnerChar->HasAuthority() && PC->GetPawn() != VehiclePawn)
		{
			PC->Possess(VehiclePawn);
		}
		PC->SetViewTargetWithBlend(VehiclePawn, CameraBlendInSec, VTBlend_Cubic);
	}
	else
	{
		// Passengers NEVER possess the vehicle pawn; keep PlayerController on character and blend camera smoothly.
		PC->SetViewTargetWithBlend(VehiclePawn, CameraBlendInSec, VTBlend_Cubic);
	}
}

void UTricityVehicleOccupantComponent::RestorePossessionToCharacter()
{
	ACharacter* OwnerChar = GetCharacterOwner();
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	APlayerController* PC = CachedDriverController.Get();

	if (!OwnerChar || !PC)
	{
		return;
	}

	if (OwnerChar->HasAuthority() && PC->GetPawn() != OwnerChar)
	{
		if (Vehicle)
		{
			Vehicle->ResetVehicleInputs();
		}
		PC->Possess(OwnerChar);
	}

	PC->SetViewTargetWithBlend(OwnerChar, CameraBlendOutSec, VTBlend_Cubic);
}

void UTricityVehicleOccupantComponent::FinishExitAndReturnToOnFoot()
{
	ACharacter* OwnerChar = GetCharacterOwner();
	UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();

	if (bSeatAttached)
	{
		DetachCharacterFromVehicle();
	}

	RestorePossessionToCharacter();

	if (OwnerChar)
	{
		if (UCapsuleComponent* Capsule = OwnerChar->GetCapsuleComponent())
		{
			Capsule->SetCollisionEnabled(bHasSavedDefaults ? SavedCapsuleCollision : ECollisionEnabled::QueryAndPhysics);
		}
		if (UCharacterMovementComponent* MoveComp = OwnerChar->GetCharacterMovement())
		{
			MoveComp->SetMovementMode(MOVE_Walking);
		}
		if (OwnerChar->HasAuthority())
		{
			OwnerChar->SetReplicateMovement(bHasSavedDefaults ? bSavedReplicateMovement : true);
		}
	}

	if (Vehicle && OwnerChar && OwnerChar->HasAuthority() && ActiveSeatIndex != INDEX_NONE)
	{
		Vehicle->ServerReleaseSeat(ActiveSeatIndex, OwnerChar);
	}

	ActiveVehicle = nullptr;
	ActiveSeatIndex = INDEX_NONE;
	ActiveExitSeatIndex = INDEX_NONE;
	bNeedsShuffleEntry = false;
	bActiveMontageMirrored = false;
	bUsingMontageDriver = false;
	bCancelWindowActive = false;
	bIgnitionPending = false;
	NotifyLeftTarget = ETricityHandIKTarget::None;
	NotifyRightTarget = ETricityHandIKTarget::None;
	HandIKState = FTricityVehicleHandIKState();

	SetInteractionState(ETricityVehicleInteractState::OnFoot);
}

void UTricityVehicleOccupantComponent::ClearAllVehicleInputMappings(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController())
	{
		return;
	}
	ULocalPlayer* LP = PC->GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!InputSubsystem)
	{
		return;
	}

	if (IMC_VehicleTransition) { InputSubsystem->RemoveMappingContext(IMC_VehicleTransition); }
	if (IMC_VehicleDriver)     { InputSubsystem->RemoveMappingContext(IMC_VehicleDriver); }
	if (IMC_VehiclePassenger)  { InputSubsystem->RemoveMappingContext(IMC_VehiclePassenger); }
}

void UTricityVehicleOccupantComponent::ApplyInputMappingForState(ETricityVehicleInteractState State)
{
	APlayerController* PC = CachedDriverController.Get();
	if (!PC && GetCharacterOwner())
	{
		PC = Cast<APlayerController>(GetCharacterOwner()->GetController());
	}
	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	ULocalPlayer* LP = PC->GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!InputSubsystem)
	{
		return;
	}

	ClearAllVehicleInputMappings(PC);

	if (State == ETricityVehicleInteractState::OnFoot)
	{
		if (IMC_OnFoot)
		{
			InputSubsystem->AddMappingContext(IMC_OnFoot, 0);
		}
		return;
	}

	if (IMC_OnFoot)
	{
		InputSubsystem->RemoveMappingContext(IMC_OnFoot);
	}

	if (State == ETricityVehicleInteractState::Seated)
	{
		bool bIsDriver = false;
		if (const UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get())
		{
			FTricitySeatDefinition SeatDef;
			if (Vehicle->GetSeatDefinition(ActiveSeatIndex, SeatDef))
			{
				bIsDriver = (SeatDef.Role == ETricitySeatRole::Driver);
			}
		}

		UInputMappingContext* TargetCtx = bIsDriver ? IMC_VehicleDriver.Get() : IMC_VehiclePassenger.Get();
		if (TargetCtx)
		{
			InputSubsystem->AddMappingContext(TargetCtx, VehicleInputMappingPriority);
		}
	}
	else if (IMC_VehicleTransition)
	{
		InputSubsystem->AddMappingContext(IMC_VehicleTransition, VehicleInputMappingPriority);
	}
}

// ============================================================================
// Hand IK & Procedural Driving Pose Telemetry
// ============================================================================

void UTricityVehicleOccupantComponent::ResolveHandTargetTransform(
	ETricityHandIKTarget TargetType,
	bool bLeftHand,
	FTransform& OutTransform,
	bool& bOutValid) const
{
	bOutValid = false;
	const UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!Vehicle)
	{
		return;
	}

	const bool bIsExiting = (InteractionState == ETricityVehicleInteractState::OpeningDoorForExit
		|| InteractionState == ETricityVehicleInteractState::ExitingSeat
		|| InteractionState == ETricityVehicleInteractState::ClosingDoorAfterExit);
	const FName DoorId = bIsExiting ? GetExitDoorId() : GetActiveDoorId();

	switch (TargetType)
	{
	case ETricityHandIKTarget::ExteriorHandle:
		OutTransform = Vehicle->GetDoorHandleWorldTransform(DoorId, true);
		bOutValid = true;
		break;

	case ETricityHandIKTarget::InteriorHandle:
		OutTransform = Vehicle->GetDoorHandleWorldTransform(DoorId, false);
		bOutValid = true;
		break;

	case ETricityHandIKTarget::SteeringWheel:
		OutTransform = Vehicle->GetSteeringHandWorldTransform(bLeftHand);
		bOutValid = true;
		break;

	case ETricityHandIKTarget::GearShifter:
		OutTransform = Vehicle->GetGearShifterWorldTransform();
		bOutValid = true;
		break;

	default:
		break;
	}
}

void UTricityVehicleOccupantComponent::UpdateHandIKAndDrivingPose(float DeltaTime)
{
	const UTricityVehicleInteractionComponent* Vehicle = ActiveVehicle.Get();
	if (!Vehicle)
	{
		HandIKState = FTricityVehicleHandIKState();
		return;
	}

	FTricitySeatDefinition SeatDef;
	const bool bHasSeatDef = Vehicle->GetSeatDefinition(ActiveSeatIndex, SeatDef);
	const UTricityVehicleSeatProfile* Profile = Vehicle->GetSeatProfile();

	HandIKState.bIsInVehicleOrTransition = (InteractionState != ETricityVehicleInteractState::OnFoot);
	HandIKState.bDisableGroundFootIK = (InteractionState == ETricityVehicleInteractState::EnteringSeat
		|| InteractionState == ETricityVehicleInteractState::ClosingDoor
		|| InteractionState == ETricityVehicleInteractState::Seated
		|| InteractionState == ETricityVehicleInteractState::ShiftingSeat
		|| InteractionState == ETricityVehicleInteractState::OpeningDoorForExit);

	const bool bCanSteer = (InteractionState == ETricityVehicleInteractState::Seated)
		&& bHasSeatDef && SeatDef.bUsesSteeringWheelIK;
	HandIKState.bUseSteeringWheelIK = bCanSteer;

	// Detect gear shifts so the interior hand briefly moves to the gear shifter (Left in RHD, Right in LHD).
	if (bCanSteer)
	{
		const int32 CurrentGear = Vehicle->GetCurrentGear();
		if (CurrentGear != LastObservedGear)
		{
			LastObservedGear = CurrentGear;
			GearShiftReleaseRemainingSec = GearShiftReleaseDurationSec;
		}
		if (GearShiftReleaseRemainingSec > 0.0f)
		{
			GearShiftReleaseRemainingSec = FMath::Max(0.0f, GearShiftReleaseRemainingSec - DeltaTime);
		}
	}
	else
	{
		GearShiftReleaseRemainingSec = 0.0f;
	}

	ETricityHandIKTarget DesiredLeftTarget = NotifyLeftTarget;
	ETricityHandIKTarget DesiredRightTarget = NotifyRightTarget;

	// When not overridden by montage AnimNotifyStates, compute contextual door-handle or steering IK.
	if (!bUsingMontageDriver)
	{
		const bool bRightDoor = (bHasSeatDef && SeatDef.Side == ETricityVehicleSide::Right);
		if (InteractionState == ETricityVehicleInteractState::OpeningDoor)
		{
			// Outer approach hand grabs exterior handle (Left hand for Right door, Right hand for Left door).
			if (bRightDoor) { DesiredLeftTarget = ETricityHandIKTarget::ExteriorHandle; }
			else            { DesiredRightTarget = ETricityHandIKTarget::ExteriorHandle; }
		}
		else if (InteractionState == ETricityVehicleInteractState::ClosingDoor
			|| InteractionState == ETricityVehicleInteractState::OpeningDoorForExit)
		{
			// Door-side hand grabs interior handle (Right hand for Right door, Left hand for Left door).
			if (bRightDoor) { DesiredRightTarget = ETricityHandIKTarget::InteriorHandle; }
			else            { DesiredLeftTarget = ETricityHandIKTarget::InteriorHandle; }
		}
		else if (bCanSteer)
		{
			DesiredLeftTarget = ETricityHandIKTarget::SteeringWheel;
			DesiredRightTarget = ETricityHandIKTarget::SteeringWheel;

			if (GearShiftReleaseRemainingSec > 0.0f && Profile)
			{
				const bool bIsRHD = (Profile->Handedness == ETricityDriveHandedness::RightHandDrive);
				if (bIsRHD) { DesiredLeftTarget = ETricityHandIKTarget::GearShifter; }
				else        { DesiredRightTarget = ETricityHandIKTarget::GearShifter; }
			}
		}
	}
	else if (bCanSteer)
	{
		if (DesiredLeftTarget == ETricityHandIKTarget::None)  { DesiredLeftTarget = ETricityHandIKTarget::SteeringWheel; }
		if (DesiredRightTarget == ETricityHandIKTarget::None) { DesiredRightTarget = ETricityHandIKTarget::SteeringWheel; }
	}

	FTransform LeftTransform = FTransform::Identity;
	bool bLeftValid = false;
	ResolveHandTargetTransform(DesiredLeftTarget, true, LeftTransform, bLeftValid);

	FTransform RightTransform = FTransform::Identity;
	bool bRightValid = false;
	ResolveHandTargetTransform(DesiredRightTarget, false, RightTransform, bRightValid);

	const float LeftBlendRate = bUsingMontageDriver ? NotifyLeftBlendRate : HandIKBlendSpeed;
	const float RightBlendRate = bUsingMontageDriver ? NotifyRightBlendRate : HandIKBlendSpeed;

	HandIKState.LeftHandIKAlpha = FMath::FInterpConstantTo(HandIKState.LeftHandIKAlpha, bLeftValid ? 1.0f : 0.0f, DeltaTime, LeftBlendRate);
	HandIKState.RightHandIKAlpha = FMath::FInterpConstantTo(HandIKState.RightHandIKAlpha, bRightValid ? 1.0f : 0.0f, DeltaTime, RightBlendRate);

	if (bLeftValid)  { HandIKState.LeftHandTargetWorld = LeftTransform; }
	if (bRightValid) { HandIKState.RightHandTargetWorld = RightTransform; }

	HandIKState.ActiveLeftTargetType = DesiredLeftTarget;
	HandIKState.ActiveRightTargetType = DesiredRightTarget;

	const float SteerNorm = Vehicle->GetNormalizedSteeringInput();
	const float SpeedFactor = FMath::Clamp(Vehicle->GetVehicleSpeedCmPerSec() / 1500.0f, 0.0f, 1.0f);
	HandIKState.SteeringNormalized = FMath::FInterpTo(HandIKState.SteeringNormalized, SteerNorm, DeltaTime, 10.0f);

	const float TargetSpineRoll = bCanSteer ? FMath::Clamp(-SteerNorm * SpeedFactor * 6.0f, -6.0f, 6.0f) : 0.0f;
	const float TargetHeadYaw = bCanSteer ? FMath::Clamp(SteerNorm * 12.0f, -12.0f, 12.0f) : 0.0f;

	HandIKState.LateralGSpineRollDeg = FMath::FInterpTo(HandIKState.LateralGSpineRollDeg, TargetSpineRoll, DeltaTime, 6.0f);
	HandIKState.HeadLookIntoTurnYawDeg = FMath::FInterpTo(HandIKState.HeadLookIntoTurnYawDeg, TargetHeadYaw, DeltaTime, 6.0f);
}

// ============================================================================
// State Transitions & Replication
// ============================================================================

void UTricityVehicleOccupantComponent::SetInteractionState(ETricityVehicleInteractState NewState)
{
	if (InteractionState == NewState)
	{
		return;
	}

	const ETricityVehicleInteractState PrevState = InteractionState;
	InteractionState = NewState;
	StateElapsedSec = 0.0f;

	if (!IsTransitionalState(NewState))
	{
		TransitionWatchdogSec = 0.0f;
	}

	ApplyInputMappingForState(NewState);
	UpdateTickEnabledState();
	OnStateChanged.Broadcast(PrevState, NewState);
}

void UTricityVehicleOccupantComponent::OnRep_InteractionState(ETricityVehicleInteractState PreviousState)
{
	ApplyInputMappingForState(InteractionState);
	UpdateTickEnabledState();
	OnStateChanged.Broadcast(PreviousState, InteractionState);
}

bool UTricityVehicleOccupantComponent::IsTransitionalState(ETricityVehicleInteractState State) const
{
	return State != ETricityVehicleInteractState::OnFoot
		&& State != ETricityVehicleInteractState::Seated;
}

void UTricityVehicleOccupantComponent::UpdateTickEnabledState()
{
	const bool bNeedsTick = (InteractionState != ETricityVehicleInteractState::OnFoot);
	if (IsComponentTickEnabled() != bNeedsTick)
	{
		SetComponentTickEnabled(bNeedsTick);
	}
}
