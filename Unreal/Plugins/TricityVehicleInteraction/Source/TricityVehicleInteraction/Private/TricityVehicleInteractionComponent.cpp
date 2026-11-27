// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityVehicleInteractionComponent.h"
#include "ChaosVehicleMovementComponent.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "TricityVehicleOccupantComponent.h"
#include "TricityVehicleSeatProfile.h"
#include "WheeledVehiclePawn.h"

// ============================================================================
// FastArraySerializer Callbacks (declared in TricityVehicleInteractionTypes.h)
// ============================================================================

void FTricityVehicleSeatRepArray::PostReplicatedAdd(const TArrayView<int32> AddedIndices, int32 FinalSize)
{
	if (UTricityVehicleInteractionComponent* Comp = OwnerComponent.Get())
	{
		for (const int32 Index : AddedIndices)
		{
			Comp->HandleReplicatedSeatChanged(Index);
		}
	}
}

void FTricityVehicleSeatRepArray::PostReplicatedChange(const TArrayView<int32> ChangedIndices, int32 FinalSize)
{
	if (UTricityVehicleInteractionComponent* Comp = OwnerComponent.Get())
	{
		for (const int32 Index : ChangedIndices)
		{
			Comp->HandleReplicatedSeatChanged(Index);
		}
	}
}

void FTricityVehicleSeatRepArray::PreReplicatedRemove(const TArrayView<int32> RemovedIndices, int32 FinalSize)
{
	if (UTricityVehicleInteractionComponent* Comp = OwnerComponent.Get())
	{
		for (const int32 Index : RemovedIndices)
		{
			Comp->HandleReplicatedSeatRemoved(Index);
		}
	}
}

void FTricityDoorRepArray::PostReplicatedAdd(const TArrayView<int32> AddedIndices, int32 FinalSize)
{
	if (UTricityVehicleInteractionComponent* Comp = OwnerComponent.Get())
	{
		for (const int32 Index : AddedIndices)
		{
			Comp->HandleReplicatedDoorChanged(Index);
		}
	}
}

void FTricityDoorRepArray::PostReplicatedChange(const TArrayView<int32> ChangedIndices, int32 FinalSize)
{
	if (UTricityVehicleInteractionComponent* Comp = OwnerComponent.Get())
	{
		for (const int32 Index : ChangedIndices)
		{
			Comp->HandleReplicatedDoorChanged(Index);
		}
	}
}

// ============================================================================
// UTricityVehicleInteractionComponent
// ============================================================================

UTricityVehicleInteractionComponent::UTricityVehicleInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

void UTricityVehicleInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureInitialized();

	if (bParkWhenDriverAbsent && GetOwner() && GetOwner()->HasAuthority() && !HasSeatedDriver())
	{
		SetVehicleParked(true);
	}
}

void UTricityVehicleInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ForceEjectAllOccupants();
	Super::EndPlay(EndPlayReason);
}

void UTricityVehicleInteractionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UTricityVehicleInteractionComponent, ReplicatedSeats);
	DOREPLIFETIME(UTricityVehicleInteractionComponent, ReplicatedDoors);
	DOREPLIFETIME(UTricityVehicleInteractionComponent, ReplicatedSteeringByte);
	DOREPLIFETIME(UTricityVehicleInteractionComponent, bEngineRunning);
}

void UTricityVehicleInteractionComponent::EnsureInitialized()
{
	if (bIsInitialized && SeatProfile)
	{
		return;
	}

	if (!SeatProfile)
	{
		SeatProfile = (DefaultProfileHandedness == ETricityDriveHandedness::LeftHandDrive)
			? UTricityVehicleSeatProfile::CreateDefaultLHDProfile(this)
			: UTricityVehicleSeatProfile::CreateDefaultRHDProfile(this);
	}

	RebuildRuntimeStateFromProfile();
	bIsInitialized = true;
}

void UTricityVehicleInteractionComponent::SetSeatProfile(UTricityVehicleSeatProfile* NewProfile)
{
	if (!NewProfile)
	{
		return;
	}

	if (HasAnyOccupants())
	{
		UE_LOG(LogTricityVehicleInteract, Warning, TEXT("%s: Refusing SetSeatProfile while vehicle is occupied."), *GetNameSafe(GetOwner()));
		return;
	}

	SeatProfile = NewProfile;
	RebuildRuntimeStateFromProfile();
	bIsInitialized = true;
}

void UTricityVehicleInteractionComponent::RebuildRuntimeStateFromProfile()
{
	ReplicatedSeats.OwnerComponent = this;
	ReplicatedDoors.OwnerComponent = this;

	if (!SeatProfile)
	{
		return;
	}

	const bool bIsAuthority = !GetOwner() || GetOwner()->HasAuthority();

	if (bIsAuthority || ReplicatedSeats.Items.Num() != SeatProfile->Seats.Num())
	{
		ReplicatedSeats.Items.SetNum(SeatProfile->Seats.Num());
		for (int32 i = 0; i < SeatProfile->Seats.Num(); ++i)
		{
			FTricityVehicleSeatRepItem& Item = ReplicatedSeats.Items[i];
			Item.SeatIndex = static_cast<uint8>(i);
			Item.Occupant = nullptr;
			Item.OccupantPlayerId.Reset();
			Item.Phase = ETricitySeatPhase::Empty;
			Item.ServerPhaseStartTime = 0.0f;
			Item.MontageVariant = SeatProfile->Seats[i].bMirrorMontages ? 1 : 0;
		}
		if (bIsAuthority)
		{
			ReplicatedSeats.MarkArrayDirty();
		}
	}

	DoorTracks.SetNum(SeatProfile->Doors.Num());
	if (bIsAuthority || ReplicatedDoors.Items.Num() != SeatProfile->Doors.Num())
	{
		ReplicatedDoors.Items.SetNum(SeatProfile->Doors.Num());
		for (int32 i = 0; i < SeatProfile->Doors.Num(); ++i)
		{
			const FTricityDoorConfig& DoorCfg = SeatProfile->Doors[i];
			FTricityDoorRepItem& RepDoor = ReplicatedDoors.Items[i];
			RepDoor.DoorIndex = static_cast<uint8>(i);
			RepDoor.State = ETricityDoorState::Closed;
			RepDoor.ClampedMaxAngleDeg = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(DoorCfg.MaxOpenAngleDeg), 0, 90));
			RepDoor.TransitionDurationSec = DoorCfg.DefaultOpenDurationSec;

			FDoorAnimTrack& Track = DoorTracks[i];
			Track.StartAngleDeg = DoorCfg.ClosedAngleDeg;
			Track.TargetAngleDeg = DoorCfg.ClosedAngleDeg;
			Track.CurrentAngleDeg = DoorCfg.ClosedAngleDeg;
			Track.ClampedMaxAngleDeg = DoorCfg.MaxOpenAngleDeg;
			Track.ElapsedSec = 0.0f;
			Track.DurationSec = DoorCfg.DefaultOpenDurationSec;
			Track.bAnimating = false;
			Track.State = ETricityDoorState::Closed;
		}
		if (bIsAuthority)
		{
			ReplicatedDoors.MarkArrayDirty();
		}
	}
}

void UTricityVehicleInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	EnsureInitialized();
	UpdateDoorTracks(DeltaTime);

	// Replicate quantized steering angle to simulated proxies when occupied on authority.
	if (GetOwner() && GetOwner()->HasAuthority() && HasSeatedDriver())
	{
		const float SteerNorm = FMath::Clamp(GetNormalizedSteeringInput(), -1.0f, 1.0f);
		const int8 Quantized = static_cast<int8>(FMath::Clamp(FMath::RoundToInt(SteerNorm * 127.0f), -127, 127));
		ReplicatedSteeringByte = Quantized;
	}

	UpdateTickEnabledState();
}

void UTricityVehicleInteractionComponent::UpdateDoorTracks(float DeltaTime)
{
	if (!SeatProfile)
	{
		return;
	}

	const int32 NumDoors = FMath::Min(DoorTracks.Num(), SeatProfile->Doors.Num());
	for (int32 i = 0; i < NumDoors; ++i)
	{
		FDoorAnimTrack& Track = DoorTracks[i];
		if (!Track.bAnimating)
		{
			continue;
		}

		const FTricityDoorConfig& DoorCfg = SeatProfile->Doors[i];
		Track.ElapsedSec += DeltaTime;
		const float RawAlpha = (Track.DurationSec > KINDA_SMALL_NUMBER)
			? FMath::Clamp(Track.ElapsedSec / Track.DurationSec, 0.0f, 1.0f)
			: 1.0f;

		const UCurveFloat* Curve = (Track.State == ETricityDoorState::Opening) ? DoorCfg.OpenSwingCurve.Get() : DoorCfg.CloseSwingCurve.Get();
		const float CurvedAlpha = Curve
			? FMath::Clamp(Curve->GetFloatValue(RawAlpha), 0.0f, 1.0f)
			: FMath::InterpEaseInOut(0.0f, 1.0f, RawAlpha, 2.2f);

		Track.CurrentAngleDeg = FMath::Lerp(Track.StartAngleDeg, Track.TargetAngleDeg, CurvedAlpha);
		OnDoorAngleChanged.Broadcast(DoorCfg.DoorId, Track.CurrentAngleDeg);

		if (RawAlpha >= 1.0f)
		{
			Track.CurrentAngleDeg = Track.TargetAngleDeg;
			Track.bAnimating = false;

			const ETricityDoorState SettledState = (Track.State == ETricityDoorState::Opening)
				? ETricityDoorState::Open
				: ETricityDoorState::Closed;

			if (Track.State != SettledState)
			{
				Track.State = SettledState;
				if (GetOwner() && GetOwner()->HasAuthority() && ReplicatedDoors.Items.IsValidIndex(i))
				{
					ReplicatedDoors.Items[i].State = SettledState;
					ReplicatedDoors.MarkItemDirty(ReplicatedDoors.Items[i]);
				}
				OnDoorStateChanged.Broadcast(DoorCfg.DoorId, SettledState);
			}
		}
	}
}

void UTricityVehicleInteractionComponent::UpdateTickEnabledState()
{
	bool bNeedsTick = HasSeatedDriver();
	if (!bNeedsTick)
	{
		for (const FDoorAnimTrack& Track : DoorTracks)
		{
			if (Track.bAnimating)
			{
				bNeedsTick = true;
				break;
			}
		}
	}

	if (IsComponentTickEnabled() != bNeedsTick)
	{
		SetComponentTickEnabled(bNeedsTick);
	}
}

USkeletalMeshComponent* UTricityVehicleInteractionComponent::GetVehicleMeshComponent() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return nullptr;
	}

	if (const AWheeledVehiclePawn* WheeledPawn = Cast<AWheeledVehiclePawn>(Owner))
	{
		if (USkeletalMeshComponent* VehicleMesh = WheeledPawn->GetMesh())
		{
			return VehicleMesh;
		}
	}

	return Owner->FindComponentByClass<USkeletalMeshComponent>();
}

USceneComponent* UTricityVehicleInteractionComponent::GetVehicleSceneComponent() const
{
	if (USkeletalMeshComponent* MeshComp = GetVehicleMeshComponent())
	{
		return MeshComp;
	}
	return GetOwner() ? GetOwner()->GetRootComponent() : nullptr;
}

UChaosVehicleMovementComponent* UTricityVehicleInteractionComponent::GetChaosMovementComponent() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return nullptr;
	}

	if (const AWheeledVehiclePawn* WheeledPawn = Cast<AWheeledVehiclePawn>(Owner))
	{
		if (UChaosVehicleMovementComponent* MoveComp = WheeledPawn->GetVehicleMovementComponent())
		{
			return MoveComp;
		}
	}

	return Owner->FindComponentByClass<UChaosVehicleMovementComponent>();
}

// ============================================================================
// Seat Selection & Authoritative Ownership
// ============================================================================

bool UTricityVehicleInteractionComponent::FindBestSeatForCharacter(
	const ACharacter* Character,
	bool bPreferPassenger,
	int32& OutSeatIndex,
	bool& OutNeedsShuffle,
	ETricityVehicleEntryRejectReason& OutRejectReason) const
{
	OutSeatIndex = INDEX_NONE;
	OutNeedsShuffle = false;
	OutRejectReason = ETricityVehicleEntryRejectReason::None;

	if (!SeatProfile || SeatProfile->Seats.Num() == 0)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::NoSeatProfile;
		return false;
	}

	if (!Character || !GetOwner())
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::InvalidCharacter;
		return false;
	}

	if (FindSeatIndexForCharacter(Character) != INDEX_NONE)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::AlreadyInVehicle;
		return false;
	}

	const float DistToVehicle = FVector::Dist(Character->GetActorLocation(), GetOwner()->GetActorLocation());
	if (DistToVehicle > SeatProfile->MaxInteractDistanceCm * 2.5f)
	{
		// Check nearest seat approach distance precisely before rejecting for out of range.
		float MinApproachDist = TNumericLimits<float>::Max();
		for (int32 i = 0; i < SeatProfile->Seats.Num(); ++i)
		{
			const float D = FVector::Dist(Character->GetActorLocation(), GetSeatApproachWorldTransform(i).GetLocation());
			MinApproachDist = FMath::Min(MinApproachDist, D);
		}
		if (MinApproachDist > SeatProfile->MaxInteractDistanceCm)
		{
			OutRejectReason = ETricityVehicleEntryRejectReason::OutOfRange;
			return false;
		}
	}

	if (GetVehicleSpeedCmPerSec() > SeatProfile->MaxEntrySpeedCmPerSec)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::MovingTooFast;
		return false;
	}

	// Build prioritized candidate order:
	// - When !bPreferPassenger: Driver first if empty, then remaining empty seats sorted by proximity.
	// - When bPreferPassenger: Passenger seats sorted by proximity first, then Driver if empty.
	TArray<int32> EmptyCandidates;
	for (int32 i = 0; i < SeatProfile->Seats.Num(); ++i)
	{
		if (IsSeatAvailable(i))
		{
			EmptyCandidates.Add(i);
		}
	}

	if (EmptyCandidates.Num() == 0)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::AlreadyOccupied;
		return false;
	}

	const FVector CharLoc = Character->GetActorLocation();
	EmptyCandidates.Sort([this, bPreferPassenger, CharLoc](int32 A, int32 B)
	{
		const bool bADriver = SeatProfile->Seats[A].Role == ETricitySeatRole::Driver;
		const bool bBDriver = SeatProfile->Seats[B].Role == ETricitySeatRole::Driver;
		if (bADriver != bBDriver)
		{
			return bPreferPassenger ? !bADriver : bADriver;
		}
		const float DistA = FVector::DistSquared(CharLoc, GetSeatApproachWorldTransform(A).GetLocation());
		const float DistB = FVector::DistSquared(CharLoc, GetSeatApproachWorldTransform(B).GetLocation());
		return DistA < DistB;
	});

	for (const int32 CandidateIdx : EmptyCandidates)
	{
		const FTricitySeatDefinition& SeatDef = SeatProfile->Seats[CandidateIdx];
		const int32 DoorIdx = SeatProfile->FindDoorIndexById(SeatDef.DoorId);

		float ClampedAngle = 65.0f;
		const bool bPrimaryDoorClear = (DoorIdx == INDEX_NONE) || EvaluateDoorClearance(DoorIdx, Character, ClampedAngle);
		if (bPrimaryDoorClear)
		{
			OutSeatIndex = CandidateIdx;
			OutNeedsShuffle = false;
			return true;
		}

		// Primary door is blocked; try entering via paired opposite seat and shuffling across.
		const int32 PairedSeatIdx = SeatProfile->FindSeatIndexById(SeatDef.PairedShuffleSeatId);
		if (PairedSeatIdx != INDEX_NONE && IsSeatAvailable(PairedSeatIdx))
		{
			const int32 PairedDoorIdx = SeatProfile->FindDoorIndexById(SeatProfile->Seats[PairedSeatIdx].DoorId);
			float PairedAngle = 65.0f;
			if (PairedDoorIdx == INDEX_NONE || EvaluateDoorClearance(PairedDoorIdx, Character, PairedAngle))
			{
				OutSeatIndex = CandidateIdx;
				OutNeedsShuffle = true;
				return true;
			}
		}
	}

	OutRejectReason = ETricityVehicleEntryRejectReason::AllDoorsBlocked;
	return false;
}

bool UTricityVehicleInteractionComponent::ServerTryReserveSeat(
	ACharacter* Character,
	int32 RequestedSeatIndex,
	bool bPreferPassenger,
	int32& OutAssignedSeatIndex,
	bool& OutNeedsShuffle,
	ETricityVehicleEntryRejectReason& OutRejectReason)
{
	EnsureInitialized();

	OutAssignedSeatIndex = INDEX_NONE;
	OutNeedsShuffle = false;
	OutRejectReason = ETricityVehicleEntryRejectReason::None;

	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::NotAuthority;
		return false;
	}

	if (!SeatProfile || SeatProfile->Seats.Num() == 0)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::NoSeatProfile;
		return false;
	}

	if (!Character)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::InvalidCharacter;
		return false;
	}

	if (FindSeatIndexForCharacter(Character) != INDEX_NONE)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::AlreadyInVehicle;
		return false;
	}

	if (GetVehicleSpeedCmPerSec() > SeatProfile->MaxEntrySpeedCmPerSec)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::MovingTooFast;
		return false;
	}

	int32 ChosenSeat = INDEX_NONE;
	bool bNeedsShuffle = false;

	if (RequestedSeatIndex != INDEX_NONE && ReplicatedSeats.Items.IsValidIndex(RequestedSeatIndex))
	{
		if (IsSeatAvailable(RequestedSeatIndex))
		{
			const int32 DoorIdx = SeatProfile->FindDoorIndexById(SeatProfile->Seats[RequestedSeatIndex].DoorId);
			float ClampedAngle = 65.0f;
			if (DoorIdx == INDEX_NONE || EvaluateDoorClearance(DoorIdx, Character, ClampedAngle))
			{
				ChosenSeat = RequestedSeatIndex;
			}
		}
	}

	if (ChosenSeat == INDEX_NONE)
	{
		if (!FindBestSeatForCharacter(Character, bPreferPassenger, ChosenSeat, bNeedsShuffle, OutRejectReason))
		{
			return false;
		}
	}

	FTricityVehicleSeatRepItem& Item = ReplicatedSeats.Items[ChosenSeat];
	Item.Occupant = Character;
	Item.Phase = ETricitySeatPhase::ReservedApproaching;
	Item.ServerPhaseStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	Item.MontageVariant = bNeedsShuffle ? 2 : (SeatProfile->Seats[ChosenSeat].bMirrorMontages ? 1 : 0);

	if (const APlayerState* PS = Character->GetPlayerState())
	{
		Item.OccupantPlayerId = PS->GetUniqueId().IsValid() ? PS->GetUniqueId().ToString() : PS->GetPlayerName();
	}
	else
	{
		Item.OccupantPlayerId = Character->GetName();
	}

	ReplicatedSeats.MarkItemDirty(Item);
	OutAssignedSeatIndex = ChosenSeat;
	OutNeedsShuffle = bNeedsShuffle;

	OnSeatOccupancyChanged.Broadcast(ChosenSeat, Character, Item.Phase);
	UpdateTickEnabledState();

	UE_LOG(LogTricityVehicleInteract, Log, TEXT("%s: Reserved seat %d (%s) for %s (Shuffle=%d)"),
		*GetNameSafe(GetOwner()), ChosenSeat, *SeatProfile->Seats[ChosenSeat].SeatId.ToString(),
		*GetNameSafe(Character), bNeedsShuffle ? 1 : 0);

	return true;
}

bool UTricityVehicleInteractionComponent::ServerSetSeatPhase(int32 SeatIndex, ACharacter* ExpectedOccupant, ETricitySeatPhase NewPhase)
{
	EnsureInitialized();

	if (!GetOwner() || !GetOwner()->HasAuthority() || !ReplicatedSeats.Items.IsValidIndex(SeatIndex))
	{
		return false;
	}

	FTricityVehicleSeatRepItem& Item = ReplicatedSeats.Items[SeatIndex];
	if (ExpectedOccupant && Item.Occupant != ExpectedOccupant)
	{
		return false;
	}

	Item.Phase = NewPhase;
	Item.ServerPhaseStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	ReplicatedSeats.MarkItemDirty(Item);

	OnSeatOccupancyChanged.Broadcast(SeatIndex, Item.Occupant, NewPhase);
	UpdateTickEnabledState();
	return true;
}

bool UTricityVehicleInteractionComponent::ServerReleaseSeat(int32 SeatIndex, ACharacter* ExpectedOccupant)
{
	EnsureInitialized();

	if (!GetOwner() || !GetOwner()->HasAuthority() || !ReplicatedSeats.Items.IsValidIndex(SeatIndex))
	{
		return false;
	}

	FTricityVehicleSeatRepItem& Item = ReplicatedSeats.Items[SeatIndex];
	if (ExpectedOccupant && Item.Occupant != ExpectedOccupant)
	{
		return false;
	}

	const bool bWasDriver = SeatProfile && SeatProfile->Seats.IsValidIndex(SeatIndex)
		&& SeatProfile->Seats[SeatIndex].Role == ETricitySeatRole::Driver;

	Item.Occupant = nullptr;
	Item.OccupantPlayerId.Reset();
	Item.Phase = ETricitySeatPhase::Empty;
	Item.ServerPhaseStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	ReplicatedSeats.MarkItemDirty(Item);

	if (bWasDriver)
	{
		ResetVehicleInputs();
		SetEngineRunning(false);
		if (bParkWhenDriverAbsent && GetVehicleSpeedCmPerSec() <= (SeatProfile ? SeatProfile->MaxSafeExitSpeedCmPerSec : 250.0f))
		{
			SetVehicleParked(true);
		}
	}

	OnSeatOccupancyChanged.Broadcast(SeatIndex, nullptr, ETricitySeatPhase::Empty);
	UpdateTickEnabledState();
	return true;
}

int32 UTricityVehicleInteractionComponent::FindSeatIndexForCharacter(const ACharacter* Character) const
{
	if (!Character)
	{
		return INDEX_NONE;
	}
	for (int32 i = 0; i < ReplicatedSeats.Items.Num(); ++i)
	{
		if (ReplicatedSeats.Items[i].Occupant == Character && ReplicatedSeats.Items[i].Phase != ETricitySeatPhase::Empty)
		{
			return i;
		}
	}
	return INDEX_NONE;
}

ACharacter* UTricityVehicleInteractionComponent::GetSeatOccupant(int32 SeatIndex) const
{
	return ReplicatedSeats.Items.IsValidIndex(SeatIndex) ? ReplicatedSeats.Items[SeatIndex].Occupant.Get() : nullptr;
}

ETricitySeatPhase UTricityVehicleInteractionComponent::GetSeatPhase(int32 SeatIndex) const
{
	return ReplicatedSeats.Items.IsValidIndex(SeatIndex) ? ReplicatedSeats.Items[SeatIndex].Phase : ETricitySeatPhase::Empty;
}

bool UTricityVehicleInteractionComponent::IsSeatAvailable(int32 SeatIndex) const
{
	if (!ReplicatedSeats.Items.IsValidIndex(SeatIndex))
	{
		return false;
	}
	const FTricityVehicleSeatRepItem& Item = ReplicatedSeats.Items[SeatIndex];
	return Item.Phase == ETricitySeatPhase::Empty || Item.Occupant == nullptr;
}

bool UTricityVehicleInteractionComponent::HasAnyOccupants() const
{
	for (const FTricityVehicleSeatRepItem& Item : ReplicatedSeats.Items)
	{
		if (Item.Occupant != nullptr && Item.Phase != ETricitySeatPhase::Empty)
		{
			return true;
		}
	}
	return false;
}

bool UTricityVehicleInteractionComponent::HasSeatedDriver() const
{
	if (!SeatProfile)
	{
		return false;
	}
	const int32 DriverIdx = SeatProfile->FindDriverSeatIndex();
	if (!ReplicatedSeats.Items.IsValidIndex(DriverIdx))
	{
		return false;
	}
	const FTricityVehicleSeatRepItem& Item = ReplicatedSeats.Items[DriverIdx];
	return Item.Occupant != nullptr && Item.Phase == ETricitySeatPhase::Seated;
}

int32 UTricityVehicleInteractionComponent::GetNumSeats() const
{
	return SeatProfile ? SeatProfile->Seats.Num() : 0;
}

bool UTricityVehicleInteractionComponent::GetSeatDefinition(int32 SeatIndex, FTricitySeatDefinition& OutSeatDef) const
{
	if (SeatProfile && SeatProfile->Seats.IsValidIndex(SeatIndex))
	{
		OutSeatDef = SeatProfile->Seats[SeatIndex];
		return true;
	}
	return false;
}

// ============================================================================
// Door Commands & Smooth Swing
// ============================================================================

bool UTricityVehicleInteractionComponent::TriggerDoorCommand(
	FName DoorId,
	ETricityDoorCommand Command,
	float DurationOverrideSec,
	const AActor* IgnoreActor)
{
	EnsureInitialized();

	if (!SeatProfile)
	{
		return false;
	}

	const int32 DoorIdx = SeatProfile->FindDoorIndexById(DoorId);
	if (DoorIdx == INDEX_NONE || !DoorTracks.IsValidIndex(DoorIdx))
	{
		return false;
	}

	const FTricityDoorConfig& DoorCfg = SeatProfile->Doors[DoorIdx];
	float ClampedAngle = DoorCfg.MaxOpenAngleDeg;
	ETricityDoorState NewState = ETricityDoorState::Closed;
	float Duration = DoorCfg.DefaultCloseDurationSec;

	switch (Command)
	{
	case ETricityDoorCommand::Open:
		EvaluateDoorClearance(DoorIdx, IgnoreActor, ClampedAngle);
		ClampedAngle = FMath::Max(ClampedAngle, DoorCfg.MinUsableOpenAngleDeg * 0.5f);
		NewState = ETricityDoorState::Opening;
		Duration = (DurationOverrideSec > 0.0f) ? DurationOverrideSec : DoorCfg.DefaultOpenDurationSec;
		break;

	case ETricityDoorCommand::Close:
		ClampedAngle = DoorTracks[DoorIdx].ClampedMaxAngleDeg;
		NewState = ETricityDoorState::Closing;
		Duration = (DurationOverrideSec > 0.0f) ? DurationOverrideSec : DoorCfg.DefaultCloseDurationSec;
		break;

	case ETricityDoorCommand::Latch:
		ClampedAngle = DoorTracks[DoorIdx].ClampedMaxAngleDeg;
		NewState = ETricityDoorState::Closing;
		Duration = (DurationOverrideSec > 0.0f) ? DurationOverrideSec : FMath::Min(0.15f, DoorCfg.DefaultCloseDurationSec);
		break;
	}

	if (GetOwner() && GetOwner()->HasAuthority() && ReplicatedDoors.Items.IsValidIndex(DoorIdx))
	{
		FTricityDoorRepItem& RepDoor = ReplicatedDoors.Items[DoorIdx];
		RepDoor.State = NewState;
		RepDoor.ClampedMaxAngleDeg = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(ClampedAngle), 0, 90));
		RepDoor.TransitionDurationSec = Duration;
		ReplicatedDoors.MarkItemDirty(RepDoor);
	}

	StartDoorInterpolation(DoorIdx, NewState, ClampedAngle, Duration);
	return true;
}

void UTricityVehicleInteractionComponent::StartDoorInterpolation(int32 DoorIndex, ETricityDoorState TargetState, float ClampedMaxAngleDeg, float DurationSec)
{
	if (!SeatProfile || !DoorTracks.IsValidIndex(DoorIndex) || !SeatProfile->Doors.IsValidIndex(DoorIndex))
	{
		return;
	}

	const FTricityDoorConfig& DoorCfg = SeatProfile->Doors[DoorIndex];
	FDoorAnimTrack& Track = DoorTracks[DoorIndex];
	Track.ClampedMaxAngleDeg = ClampedMaxAngleDeg;
	Track.StartAngleDeg = Track.CurrentAngleDeg;
	Track.ElapsedSec = 0.0f;
	Track.DurationSec = FMath::Max(DurationSec, 0.01f);

	if (TargetState == ETricityDoorState::Opening)
	{
		Track.TargetAngleDeg = ClampedMaxAngleDeg;
		Track.State = ETricityDoorState::Opening;
		Track.bAnimating = true;
	}
	else if (TargetState == ETricityDoorState::Open)
	{
		Track.TargetAngleDeg = ClampedMaxAngleDeg;
		Track.CurrentAngleDeg = ClampedMaxAngleDeg;
		Track.State = ETricityDoorState::Open;
		Track.bAnimating = false;
		OnDoorAngleChanged.Broadcast(DoorCfg.DoorId, Track.CurrentAngleDeg);
	}
	else if (TargetState == ETricityDoorState::Closing)
	{
		Track.TargetAngleDeg = DoorCfg.ClosedAngleDeg;
		Track.State = ETricityDoorState::Closing;
		Track.bAnimating = true;
	}
	else
	{
		Track.TargetAngleDeg = DoorCfg.ClosedAngleDeg;
		Track.CurrentAngleDeg = DoorCfg.ClosedAngleDeg;
		Track.State = TargetState;
		Track.bAnimating = false;
		OnDoorAngleChanged.Broadcast(DoorCfg.DoorId, Track.CurrentAngleDeg);
	}

	OnDoorStateChanged.Broadcast(DoorCfg.DoorId, Track.State);
	UpdateTickEnabledState();
}

float UTricityVehicleInteractionComponent::GetDoorOpenAngleDeg(FName DoorId) const
{
	if (!SeatProfile)
	{
		return 0.0f;
	}
	const int32 DoorIdx = SeatProfile->FindDoorIndexById(DoorId);
	return DoorTracks.IsValidIndex(DoorIdx) ? DoorTracks[DoorIdx].CurrentAngleDeg : 0.0f;
}

float UTricityVehicleInteractionComponent::GetSignedDoorYawDeg(FName DoorId) const
{
	if (!SeatProfile)
	{
		return 0.0f;
	}
	const int32 DoorIdx = SeatProfile->FindDoorIndexById(DoorId);
	if (!DoorTracks.IsValidIndex(DoorIdx) || !SeatProfile->Doors.IsValidIndex(DoorIdx))
	{
		return 0.0f;
	}
	const float Sign = (SeatProfile->Doors[DoorIdx].Side == ETricityVehicleSide::Left) ? -1.0f : 1.0f;
	return Sign * DoorTracks[DoorIdx].CurrentAngleDeg;
}

float UTricityVehicleInteractionComponent::GetDoorOpenAlpha(FName DoorId) const
{
	if (!SeatProfile)
	{
		return 0.0f;
	}
	const int32 DoorIdx = SeatProfile->FindDoorIndexById(DoorId);
	if (!DoorTracks.IsValidIndex(DoorIdx))
	{
		return 0.0f;
	}
	const float MaxAngle = FMath::Max(DoorTracks[DoorIdx].ClampedMaxAngleDeg, 1.0f);
	return FMath::Clamp(DoorTracks[DoorIdx].CurrentAngleDeg / MaxAngle, 0.0f, 1.0f);
}

ETricityDoorState UTricityVehicleInteractionComponent::GetDoorState(FName DoorId) const
{
	if (!SeatProfile)
	{
		return ETricityDoorState::Closed;
	}
	const int32 DoorIdx = SeatProfile->FindDoorIndexById(DoorId);
	return DoorTracks.IsValidIndex(DoorIdx) ? DoorTracks[DoorIdx].State : ETricityDoorState::Closed;
}

float UTricityVehicleInteractionComponent::GetDoorClampedMaxAngleDeg(FName DoorId) const
{
	if (!SeatProfile)
	{
		return 0.0f;
	}
	const int32 DoorIdx = SeatProfile->FindDoorIndexById(DoorId);
	return DoorTracks.IsValidIndex(DoorIdx) ? DoorTracks[DoorIdx].ClampedMaxAngleDeg : 0.0f;
}

// ============================================================================
// Event-Driven Sweeps (Blocked Door & Blocked Exit Detection)
// ============================================================================

bool UTricityVehicleInteractionComponent::EvaluateDoorClearance(int32 DoorIndex, const AActor* IgnoreActor, float& OutClampedAngleDeg) const
{
	OutClampedAngleDeg = 0.0f;

	if (!SeatProfile || !SeatProfile->Doors.IsValidIndex(DoorIndex))
	{
		return false;
	}

	const FTricityDoorConfig& DoorCfg = SeatProfile->Doors[DoorIndex];
	OutClampedAngleDeg = DoorCfg.MaxOpenAngleDeg;

	const UWorld* World = GetWorld();
	const USceneComponent* SceneComp = GetVehicleSceneComponent();
	if (!World || !SceneComp)
	{
		return true;
	}

	const FTransform VehicleWorld = SceneComp->GetComponentTransform();
	const float SideSign = (DoorCfg.Side == ETricityVehicleSide::Left) ? -1.0f : 1.0f;

	// Hinge sits forward of the exterior handle by ~DoorLengthCm * 0.72 along +X.
	const FVector HandleLocal = DoorCfg.FallbackExteriorHandleLocal.GetLocation();
	const FVector HingeLocal(HandleLocal.X + DoorCfg.DoorLengthCm * 0.72f, HandleLocal.Y, HandleLocal.Z);
	const FVector HingeWorld = VehicleWorld.TransformPosition(HingeLocal);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TricityDoorClearance), false, GetOwner());
	if (IgnoreActor)
	{
		QueryParams.AddIgnoredActor(IgnoreActor);
	}
	for (const FTricityVehicleSeatRepItem& SeatItem : ReplicatedSeats.Items)
	{
		if (SeatItem.Occupant)
		{
			QueryParams.AddIgnoredActor(SeatItem.Occupant);
		}
	}

	const FCollisionShape ProbeBox = FCollisionShape::MakeBox(FVector(DoorCfg.DoorLengthCm * 0.42f, 6.0f, DoorCfg.DoorHeightCm * 0.35f));

	constexpr int32 NumArcSteps = 4;
	float ClearAngleDeg = 0.0f;
	for (int32 Step = 1; Step <= NumArcSteps; ++Step)
	{
		const float TestAngleDeg = DoorCfg.MaxOpenAngleDeg * (static_cast<float>(Step) / static_cast<float>(NumArcSteps));
		const float SignedYawDeg = SideSign * TestAngleDeg;
		const FQuat DoorRotLocal = FRotator(0.0, SignedYawDeg, 0.0).Quaternion();
		// Door panel extends backward (-X) from hinge when closed; rotates outward as yaw opens.
		const FVector PanelCenterLocal = HingeLocal + DoorRotLocal.RotateVector(FVector(-DoorCfg.DoorLengthCm * 0.5f, SideSign * 8.0f, 0.0f));
		const FVector PanelCenterWorld = VehicleWorld.TransformPosition(PanelCenterLocal);
		const FQuat PanelWorldRot = VehicleWorld.GetRotation() * DoorRotLocal;

		if (World->OverlapAnyTestByChannel(PanelCenterWorld, PanelWorldRot, ECC_WorldStatic, ProbeBox, QueryParams))
		{
			break;
		}
		ClearAngleDeg = TestAngleDeg;
	}

	OutClampedAngleDeg = ClearAngleDeg;
	return OutClampedAngleDeg >= DoorCfg.MinUsableOpenAngleDeg;
}

bool UTricityVehicleInteractionComponent::EvaluateExitClearance(
	int32 SeatIndex,
	const ACharacter* Character,
	FTransform& OutGroundedExitTransform) const
{
	OutGroundedExitTransform = GetSeatExitWorldTransform(SeatIndex);

	const UWorld* World = GetWorld();
	if (!World || !GetOwner())
	{
		return true;
	}

	float CapsuleRadius = 34.0f;
	float CapsuleHalfHeight = 88.0f;
	if (Character && Character->GetCapsuleComponent())
	{
		CapsuleRadius = Character->GetCapsuleComponent()->GetScaledCapsuleRadius();
		CapsuleHalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TricityExitClearance), false, GetOwner());
	if (Character)
	{
		QueryParams.AddIgnoredActor(Character);
	}
	for (const FTricityVehicleSeatRepItem& SeatItem : ReplicatedSeats.Items)
	{
		if (SeatItem.Occupant)
		{
			QueryParams.AddIgnoredActor(SeatItem.Occupant);
		}
	}

	FVector ExitLoc = OutGroundedExitTransform.GetLocation();
	const FVector TraceStart = ExitLoc + FVector(0.0, 0.0, 120.0);
	const FVector TraceEnd = ExitLoc - FVector(0.0, 0.0, 250.0);

	FHitResult GroundHit;
	if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, QueryParams))
	{
		// Reject unwalkable steep slopes (> 45 degrees).
		if (GroundHit.ImpactNormal.Z < 0.707f)
		{
			return false;
		}
		ExitLoc.Z = GroundHit.ImpactPoint.Z + CapsuleHalfHeight + 2.0f;
	}
	else
	{
		// No ground hit (e.g., empty headless test world): preserve seat exit floor baseline + capsule half-height.
		ExitLoc.Z += CapsuleHalfHeight + 2.0f;
	}

	const FCollisionShape StandingCapsule = FCollisionShape::MakeCapsule(CapsuleRadius * 0.92f, CapsuleHalfHeight * 0.92f);
	const bool bBlocked = World->OverlapAnyTestByChannel(ExitLoc, FQuat::Identity, ECC_WorldStatic, StandingCapsule, QueryParams);
	if (bBlocked)
	{
		return false;
	}

	OutGroundedExitTransform.SetLocation(ExitLoc);
	return true;
}

// ============================================================================
// Socket & Fallback World Transform Resolvers
// ============================================================================

FTransform UTricityVehicleInteractionComponent::GetSocketOrFallbackWorldTransform(FName SocketName, const FTransform& FallbackLocal) const
{
	if (const USkeletalMeshComponent* MeshComp = GetVehicleMeshComponent())
	{
		if (!SocketName.IsNone() && MeshComp->DoesSocketExist(SocketName))
		{
			return MeshComp->GetSocketTransform(SocketName, RTS_World);
		}
		return FallbackLocal * MeshComp->GetComponentTransform();
	}

	if (const USceneComponent* SceneComp = GetVehicleSceneComponent())
	{
		return FallbackLocal * SceneComp->GetComponentTransform();
	}

	return FallbackLocal;
}

FTransform UTricityVehicleInteractionComponent::GetSeatApproachWorldTransform(int32 SeatIndex) const
{
	if (!SeatProfile || !SeatProfile->Seats.IsValidIndex(SeatIndex))
	{
		return GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;
	}
	const FTricitySeatDefinition& SeatDef = SeatProfile->Seats[SeatIndex];
	return GetSocketOrFallbackWorldTransform(SeatDef.ApproachSocket, SeatDef.FallbackApproachLocal);
}

FTransform UTricityVehicleInteractionComponent::GetSeatWorldTransform(int32 SeatIndex, const ACharacter* ForCharacter) const
{
	if (!SeatProfile || !SeatProfile->Seats.IsValidIndex(SeatIndex))
	{
		return GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;
	}

	const FTricitySeatDefinition& SeatDef = SeatProfile->Seats[SeatIndex];
	FTransform SeatWorld = GetSocketOrFallbackWorldTransform(SeatDef.SeatSocket, SeatDef.FallbackSeatLocal);

	if (IsQuinnCharacter(ForCharacter) && !SeatDef.QuinnSeatOffsetCm.IsNearlyZero())
	{
		const FVector WorldOffset = SeatWorld.TransformVectorNoScale(SeatDef.QuinnSeatOffsetCm);
		SeatWorld.AddToTranslation(WorldOffset);
	}

	return SeatWorld;
}

FTransform UTricityVehicleInteractionComponent::GetSeatExitWorldTransform(int32 SeatIndex) const
{
	if (!SeatProfile || !SeatProfile->Seats.IsValidIndex(SeatIndex))
	{
		return GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;
	}
	const FTricitySeatDefinition& SeatDef = SeatProfile->Seats[SeatIndex];
	return GetSocketOrFallbackWorldTransform(SeatDef.ExitSocket, SeatDef.FallbackExitLocal);
}

FTransform UTricityVehicleInteractionComponent::GetDoorHandleWorldTransform(FName DoorId, bool bExterior) const
{
	if (!SeatProfile)
	{
		return FTransform::Identity;
	}

	const int32 DoorIdx = SeatProfile->FindDoorIndexById(DoorId);
	if (DoorIdx == INDEX_NONE || !SeatProfile->Doors.IsValidIndex(DoorIdx))
	{
		return FTransform::Identity;
	}

	const FTricityDoorConfig& DoorCfg = SeatProfile->Doors[DoorIdx];
	const FName SocketName = bExterior ? DoorCfg.ExteriorHandleSocket : DoorCfg.InteriorHandleSocket;
	const FTransform& FallbackLocal = bExterior ? DoorCfg.FallbackExteriorHandleLocal : DoorCfg.FallbackInteriorHandleLocal;

	if (const USkeletalMeshComponent* MeshComp = GetVehicleMeshComponent())
	{
		if (!SocketName.IsNone() && MeshComp->DoesSocketExist(SocketName))
		{
			return MeshComp->GetSocketTransform(SocketName, RTS_World);
		}
	}

	// Rotate the fallback handle transform around the procedural hinge by the live door angle.
	const float SignedYaw = GetSignedDoorYawDeg(DoorId);
	if (!FMath::IsNearlyZero(SignedYaw, 0.01f))
	{
		const FVector HandleLoc = FallbackLocal.GetLocation();
		const FVector HingeLoc(HandleLoc.X + DoorCfg.DoorLengthCm * 0.72f, HandleLoc.Y, HandleLoc.Z);
		const FQuat HingeRot = FRotator(0.0, SignedYaw, 0.0).Quaternion();
		const FVector RotatedLoc = HingeLoc + HingeRot.RotateVector(HandleLoc - HingeLoc);
		const FTransform RotatedLocal(HingeRot * FallbackLocal.GetRotation(), RotatedLoc);
		return GetSocketOrFallbackWorldTransform(NAME_None, RotatedLocal);
	}

	return GetSocketOrFallbackWorldTransform(NAME_None, FallbackLocal);
}

FTransform UTricityVehicleInteractionComponent::GetSteeringHandWorldTransform(bool bLeftHand) const
{
	if (!SeatProfile)
	{
		return FTransform::Identity;
	}

	const FName SocketName = bLeftHand ? SeatProfile->SteeringHandLeftSocket : SeatProfile->SteeringHandRightSocket;
	if (const USkeletalMeshComponent* MeshComp = GetVehicleMeshComponent())
	{
		if (!SocketName.IsNone() && MeshComp->DoesSocketExist(SocketName))
		{
			return MeshComp->GetSocketTransform(SocketName, RTS_World);
		}
	}

	// Compute rim hand anchor around FallbackSteeringCenterLocal with +-MaxSteeringHandIKAngleDeg clamp.
	const float SteerNorm = FMath::Clamp(GetNormalizedSteeringInput(), -1.0f, 1.0f);
	const float VisualAngleDeg = SteerNorm * SeatProfile->MaxSteeringWheelVisualAngleDeg;
	const float ClampedHandAngleDeg = FMath::Clamp(VisualAngleDeg, -SeatProfile->MaxSteeringHandIKAngleDeg, SeatProfile->MaxSteeringHandIKAngleDeg);

	// 9-o'clock (-Y) for left hand, 3-o'clock (+Y) for right hand, rotated in the wheel YZ plane (roll around local X).
	const float BaseSign = bLeftHand ? -1.0f : 1.0f;
	const float BaseAngleRad = FMath::DegreesToRadians(BaseSign * 90.0f + ClampedHandAngleDeg);
	const float R = SeatProfile->SteeringWheelRadiusCm;
	const FVector RimOffsetLocal(0.0, FMath::Sin(BaseAngleRad) * R, FMath::Cos(BaseAngleRad) * R);
	const FQuat RimRot = FRotator(0.0, 0.0, ClampedHandAngleDeg).Quaternion();

	const FTransform HandLocal(RimRot, SeatProfile->FallbackSteeringCenterLocal.GetLocation() + RimOffsetLocal);
	return GetSocketOrFallbackWorldTransform(NAME_None, HandLocal);
}

FTransform UTricityVehicleInteractionComponent::GetGearShifterWorldTransform() const
{
	if (!SeatProfile)
	{
		return FTransform::Identity;
	}
	const FTransform FallbackShifterLocal(FRotator::ZeroRotator, FVector(12.0, 0.0, 58.0));
	return GetSocketOrFallbackWorldTransform(SeatProfile->GearShifterSocket, FallbackShifterLocal);
}

// ============================================================================
// Chaos Physics & Telemetry Helpers
// ============================================================================

void UTricityVehicleInteractionComponent::SetVehicleParked(bool bParked)
{
	if (UChaosVehicleMovementComponent* ChaosMove = GetChaosMovementComponent())
	{
		ChaosMove->SetParked(bParked);
		ChaosMove->SetHandbrakeInput(bParked);
	}
}

void UTricityVehicleInteractionComponent::ResetVehicleInputs()
{
	if (UChaosVehicleMovementComponent* ChaosMove = GetChaosMovementComponent())
	{
		ChaosMove->SetThrottleInput(0.0f);
		ChaosMove->SetBrakeInput(0.0f);
		ChaosMove->SetSteeringInput(0.0f);
		ChaosMove->SetHandbrakeInput(false);
	}
}

void UTricityVehicleInteractionComponent::SetEngineRunning(bool bRunning)
{
	if (bEngineRunning == bRunning)
	{
		return;
	}
	bEngineRunning = bRunning;
	if (bEngineRunning)
	{
		SetVehicleParked(false);
	}
	OnIgnitionChanged.Broadcast(bEngineRunning);
}

void UTricityVehicleInteractionComponent::OnRep_EngineRunning()
{
	OnIgnitionChanged.Broadcast(bEngineRunning);
}

float UTricityVehicleInteractionComponent::GetVehicleSpeedCmPerSec() const
{
	if (DebugSpeedOverrideCmPerSec >= 0.0f)
	{
		return DebugSpeedOverrideCmPerSec;
	}

	float Speed = GetOwner() ? static_cast<float>(GetOwner()->GetVelocity().Size()) : 0.0f;
	if (const UChaosVehicleMovementComponent* ChaosMove = GetChaosMovementComponent())
	{
		Speed = FMath::Max(Speed, FMath::Abs(ChaosMove->GetForwardSpeed()));
	}
	return Speed;
}

float UTricityVehicleInteractionComponent::GetNormalizedSteeringInput() const
{
	if (bUseDebugSteeringOverride)
	{
		return FMath::Clamp(DebugSteeringOverride, -1.0f, 1.0f);
	}

	if (UChaosVehicleMovementComponent* ChaosMove = GetChaosMovementComponent())
	{
		return FMath::Clamp(ChaosMove->GetSteeringInput(), -1.0f, 1.0f);
	}

	return FMath::Clamp(static_cast<float>(ReplicatedSteeringByte) / 127.0f, -1.0f, 1.0f);
}

int32 UTricityVehicleInteractionComponent::GetCurrentGear() const
{
	if (const UChaosVehicleMovementComponent* ChaosMove = GetChaosMovementComponent())
	{
		return ChaosMove->GetCurrentGear();
	}
	return 0;
}

bool UTricityVehicleInteractionComponent::IsVehicleFlipped() const
{
	return GetOwner() ? (GetOwner()->GetActorUpVector().Z < 0.25f) : false;
}

void UTricityVehicleInteractionComponent::ForceEjectAllOccupants()
{
	TArray<ACharacter*> OccupantsToEject;
	for (const FTricityVehicleSeatRepItem& Item : ReplicatedSeats.Items)
	{
		if (Item.Occupant)
		{
			OccupantsToEject.Add(Item.Occupant);
		}
	}

	for (ACharacter* Occupant : OccupantsToEject)
	{
		if (UTricityVehicleOccupantComponent* OccComp = Occupant->FindComponentByClass<UTricityVehicleOccupantComponent>())
		{
			OccComp->ForceAbortAndRestoreOnFoot();
		}
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		for (int32 i = 0; i < ReplicatedSeats.Items.Num(); ++i)
		{
			if (ReplicatedSeats.Items[i].Occupant != nullptr || ReplicatedSeats.Items[i].Phase != ETricitySeatPhase::Empty)
			{
				ServerReleaseSeat(i, nullptr);
			}
		}
	}
}

// ============================================================================
// Interaction Prompt & FastArray Notification Bridges
// ============================================================================

bool UTricityVehicleInteractionComponent::CanCharacterInteract(const ACharacter* Character) const
{
	int32 SeatIdx = INDEX_NONE;
	bool bShuffle = false;
	ETricityVehicleEntryRejectReason Reject = ETricityVehicleEntryRejectReason::None;
	return FindBestSeatForCharacter(Character, false, SeatIdx, bShuffle, Reject);
}

FText UTricityVehicleInteractionComponent::GetInteractPromptForCharacter(const ACharacter* Character, bool bPreferPassenger) const
{
	int32 SeatIdx = INDEX_NONE;
	bool bShuffle = false;
	ETricityVehicleEntryRejectReason Reject = ETricityVehicleEntryRejectReason::None;
	if (FindBestSeatForCharacter(Character, bPreferPassenger, SeatIdx, bShuffle, Reject)
		&& SeatProfile && SeatProfile->Seats.IsValidIndex(SeatIdx))
	{
		const FTricitySeatDefinition& SeatDef = SeatProfile->Seats[SeatIdx];
		const TCHAR* RoleLabel = (SeatDef.Role == ETricitySeatRole::Driver) ? TEXT("Drive") : TEXT("Ride");
		return FText::FromString(FString::Printf(TEXT("%s (%s)"), RoleLabel, *SeatDef.SeatId.ToString()));
	}

	switch (Reject)
	{
	case ETricityVehicleEntryRejectReason::AlreadyOccupied: return NSLOCTEXT("TricityVehicle", "VehicleFull", "Vehicle Full");
	case ETricityVehicleEntryRejectReason::MovingTooFast:   return NSLOCTEXT("TricityVehicle", "VehicleMoving", "Vehicle Moving Too Fast");
	case ETricityVehicleEntryRejectReason::AllDoorsBlocked: return NSLOCTEXT("TricityVehicle", "DoorsBlocked", "Doors Blocked");
	default:                                                return FText::GetEmpty();
	}
}

void UTricityVehicleInteractionComponent::HandleReplicatedSeatChanged(int32 ArrayIndex)
{
	if (!ReplicatedSeats.Items.IsValidIndex(ArrayIndex))
	{
		return;
	}
	const FTricityVehicleSeatRepItem& Item = ReplicatedSeats.Items[ArrayIndex];
	OnSeatOccupancyChanged.Broadcast(Item.SeatIndex, Item.Occupant, Item.Phase);
	UpdateTickEnabledState();
}

void UTricityVehicleInteractionComponent::HandleReplicatedSeatRemoved(int32 ArrayIndex)
{
	if (!ReplicatedSeats.Items.IsValidIndex(ArrayIndex))
	{
		return;
	}
	OnSeatOccupancyChanged.Broadcast(ReplicatedSeats.Items[ArrayIndex].SeatIndex, nullptr, ETricitySeatPhase::Empty);
	UpdateTickEnabledState();
}

void UTricityVehicleInteractionComponent::HandleReplicatedDoorChanged(int32 ArrayIndex)
{
	EnsureInitialized();
	if (!ReplicatedDoors.Items.IsValidIndex(ArrayIndex))
	{
		return;
	}
	const FTricityDoorRepItem& RepDoor = ReplicatedDoors.Items[ArrayIndex];
	StartDoorInterpolation(RepDoor.DoorIndex, RepDoor.State, static_cast<float>(RepDoor.ClampedMaxAngleDeg), RepDoor.TransitionDurationSec);
}

bool UTricityVehicleInteractionComponent::IsQuinnCharacter(const ACharacter* Character) const
{
	if (!Character)
	{
		return false;
	}
	if (const USkeletalMeshComponent* MeshComp = Character->GetMesh())
	{
		if (const USkeletalMesh* SkelMesh = MeshComp->GetSkeletalMeshAsset())
		{
			return SkelMesh->GetName().Contains(TEXT("Quinn"), ESearchCase::IgnoreCase);
		}
	}
	return Character->GetName().Contains(TEXT("Quinn"), ESearchCase::IgnoreCase);
}
