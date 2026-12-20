#include "TricityTransitionSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "GMADASectorStreamingSubsystem.h"
#include "TricityBuildingRegistrySubsystem.h"
#include "TricityExteriorReservations.h"
#include "TricityInteriorSubsystem.h"
#include "TricityInteriorV3Settings.h"

namespace
{
	FName TowerReservationId(FName BuildingId) { return FName(*FString::Printf(TEXT("tower:%s"), *BuildingId.ToString())); }

	void GetCapsule(const APawn* Pawn, float& OutRadius, float& OutHalfHeight)
	{
		OutRadius = 42.f;
		OutHalfHeight = 96.f;
		if (const ACharacter* Ch = Cast<ACharacter>(Pawn))
		{
			if (const UCapsuleComponent* Cap = Ch->GetCapsuleComponent())
			{
				OutRadius = Cap->GetScaledCapsuleRadius();
				OutHalfHeight = Cap->GetScaledCapsuleHalfHeight();
			}
		}
	}
}

bool UTricityTransitionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UTricityTransitionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UTricityBuildingRegistrySubsystem>();
	Collection.InitializeDependency<UTricityInteriorSubsystem>();
	Super::Initialize(Collection);
}

void UTricityTransitionSubsystem::Deinitialize()
{
	for (TPair<FObjectKey, FTricityPawnTransition>& Pair : Records)
	{
		ReleaseAll(Pair.Value, TEXT("deinitialize"));
	}
	Records.Reset();
	TimedReleases.Reset();
	Super::Deinitialize();
}

void UTricityTransitionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bWorldStarted = true;
}

TStatId UTricityTransitionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityTransitionSubsystem, STATGROUP_Tickables);
}

UTricityInteriorSubsystem* UTricityTransitionSubsystem::GetInteriors() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UTricityInteriorSubsystem>() : nullptr;
}

UTricityBuildingRegistrySubsystem* UTricityTransitionSubsystem::GetRegistry() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UTricityBuildingRegistrySubsystem>() : nullptr;
}

FName UTricityTransitionSubsystem::ReasonFor(const FTricityPawnTransition& Rec, const TCHAR* Purpose) const
{
	return FName(*FString::Printf(TEXT("%s:%s"), Purpose, *Rec.PawnName.ToString()));
}

FTricityPawnTransition& UTricityTransitionSubsystem::FindOrAddRecord(APawn* Pawn)
{
	FTricityPawnTransition& Rec = Records.FindOrAdd(FObjectKey(Pawn));
	if (!Rec.Pawn.IsValid())
	{
		Rec.Pawn = Pawn;
		Rec.PawnName = Pawn->GetFName();
		Rec.EnteredAt = GetWorld()->GetTimeSeconds();
	}
	return Rec;
}

// ---------------------------------------------------------------------------------------------------------------------
// Tick

void UTricityTransitionSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	UTricityInteriorSubsystem* Interiors = GetInteriors();
	if (!World || !Interiors)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const bool bActive = Interiors->IsFeatureActive() && World->GetNetMode() != NM_Client;
	if (!bActive)
	{
		if (bWasActive)
		{
			for (TPair<FObjectKey, FTricityPawnTransition>& Pair : Records)
			{
				ReleaseAll(Pair.Value, TEXT("feature_disabled"));
			}
			Records.Reset();
		}
		bWasActive = false;
		TickTimedReleases(TNumericLimits<double>::Max());
		return;
	}
	bWasActive = true;

	TSet<FObjectKey> Seen;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}
		Seen.Add(FObjectKey(Pawn));
		TickPawn(FindOrAddRecord(Pawn), Now, DeltaTime);
	}
	for (auto It = Records.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			ReleaseAll(It.Value(), TEXT("pawn_gone"));
			It.RemoveCurrent();
		}
	}
	TickTimedReleases(Now);
}

void UTricityTransitionSubsystem::TickPawn(FTricityPawnTransition& Rec, double Now, float DeltaTime)
{
	APawn* Pawn = Rec.Pawn.Get();
	if (!Pawn)
	{
		return;
	}
	TickCameraRestore(Rec);

	const UPawnMovementComponent* Move = Pawn->GetMovementComponent();
	const UCharacterMovementComponent* CharMove = Cast<UCharacterMovementComponent>(Move);
	const bool bFalling = Move && Move->IsFalling();
	const bool bWalking = CharMove ? CharMove->IsMovingOnGround() : (Move && !bFalling);

	if (LegacyBridge.IsValid())
	{
		FString Legacy;
		Rec.LegacyBuildingId = LegacyBridge->QueryLegacyRemote(Pawn, Legacy) ? Legacy : FString();
	}

	if (TricityInteriorV3::IsTransferInFlight(Rec.State))
	{
		TickRequest(Rec, Now);
		return;
	}
	if (Rec.State == ETricityTransitionState::Airborne)
	{
		TickAirborne(Rec, Now, bFalling, bWalking);
		if (Rec.State == ETricityTransitionState::Airborne || Rec.State == ETricityTransitionState::Recovering)
		{
			return;
		}
	}
	if (Rec.State == ETricityTransitionState::Recovering)
	{
		// Recover() already placed the pawn; leave once it stands again.
		if (bWalking || Now - Rec.EnteredAt > 2.0)
		{
			ClassifyStable(Rec, Now, bFalling, bWalking);
		}
		return;
	}
	ClassifyStable(Rec, Now, bFalling, bWalking);

	// Last safe pose: standing, not mid-transfer, inside known space or on the street.
	const UTricityInteriorV3Settings* Settings = UTricityInteriorV3Settings::Get();
	if (bWalking && Now - Rec.LastSafeAt >= Settings->SafePoseIntervalSeconds)
	{
		Rec.LastSafePose = Pawn->GetActorTransform();
		Rec.bHasSafePose = true;
		Rec.LastSafeAt = Now;
	}
}

void UTricityTransitionSubsystem::ClassifyStable(FTricityPawnTransition& Rec, double Now, bool bFalling, bool bWalking)
{
	APawn* Pawn = Rec.Pawn.Get();
	UTricityInteriorSubsystem* Interiors = GetInteriors();
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	if (!Pawn || !Interiors || !Registry)
	{
		return;
	}
	const FVector Location = Pawn->GetActorLocation();
	FTricityUnitHit Hit;
	bool bHit = Interiors->FindLoadedUnitAt(Location, Hit, true);
	if (!bHit)
	{
		bHit = Interiors->FindPhysicalUnitAt(Location, Hit);
	}

	const ETricityTransitionState Previous = Rec.State;
	if (bHit)
	{
		const FTricityResolvedBuilding* Building = Registry->FindBuilding(Hit.BuildingId);
		Rec.BuildingId = Hit.BuildingId;
		Rec.UnitId = Hit.UnitId;
		Rec.Placement = Hit.Placement;
		Rec.bInOpening = Hit.bInOpening;
		Rec.OpeningType = Hit.Opening.Type;
		SetOccupancy(Rec, Hit.BuildingId, Hit.UnitId, Hit.Placement, Now);

		if (Hit.Placement == ETricityUnitPlacement::Remote)
		{
			SetState(Rec, ETricityTransitionState::RemoteInterior, Now);
			ClearTowerReservation(Rec, Now);
			return;
		}
		if (Building && Building->Spec.Streaming.bRetainGroundCollision)
		{
			SetTowerReservation(Rec, Hit.BuildingId, Now);
		}
		const bool bExteriorOpening = Hit.bInOpening && TricityInteriorV3::IsTraversableExterior(Hit.Opening);
		SetState(Rec, bExteriorOpening ? ETricityTransitionState::Balcony : ETricityTransitionState::PhysicalInterior, Now);
		return;
	}

	// Outside every unit.
	const bool bLeftBuildingSpace = Previous == ETricityTransitionState::Balcony || Previous == ETricityTransitionState::PhysicalInterior;
	const FTricityResolvedBuilding* Building = Registry->FindBuilding(Rec.BuildingId);
	if (bLeftBuildingSpace && bFalling && Building && Building->Spec.Features.bNativeFall)
	{
		SetState(Rec, ETricityTransitionState::Airborne, Now);
		Rec.GroundedSince = -1.0;
		UpdateLandingReservation(Rec, Now);
		return;
	}
	ClearOccupancy(Rec, Now, true);
	ClearTowerReservation(Rec, Now);
	Rec.bInOpening = false;
	SetState(Rec, ETricityTransitionState::Exterior, Now);
}

void UTricityTransitionSubsystem::TickAirborne(FTricityPawnTransition& Rec, double Now, bool bFalling, bool bWalking)
{
	APawn* Pawn = Rec.Pawn.Get();
	const UTricityInteriorV3Settings* Settings = UTricityInteriorV3Settings::Get();
	if (!Pawn)
	{
		return;
	}
	if (bFalling && Now >= Rec.LandingUpdateAt)
	{
		UpdateLandingReservation(Rec, Now);
	}
	if (Pawn->GetActorLocation().Z < Rec.LandingGroundZ - Settings->KillZMarginCm)
	{
		Recover(Rec, TEXT("fell_below_ground"), Now);
		return;
	}
	if (Now - Rec.EnteredAt > Settings->AirborneTimeoutSeconds && bFalling)
	{
		Recover(Rec, TEXT("airborne_timeout"), Now);
		return;
	}
	if (bWalking)
	{
		if (Rec.GroundedSince < 0.0)
		{
			Rec.GroundedSince = Now;
		}
		if (Now - Rec.GroundedSince >= Settings->GroundedConfirmSeconds)
		{
			ClearLandingReservation(Rec);
			Rec.GroundedSince = -1.0;
			// Landed on a balcony below, in a unit, or on the street: reclassify.
			SetState(Rec, ETricityTransitionState::Exterior, Now);
			ClassifyStable(Rec, Now, false, true);
		}
	}
	else
	{
		Rec.GroundedSince = -1.0;
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Requests

FName UTricityTransitionSubsystem::RequestSeamTransfer(APawn* Pawn)
{
	UTricityInteriorSubsystem* Interiors = GetInteriors();
	if (!Pawn || !Interiors || !Interiors->IsFeatureActive())
	{
		return TEXT("TIV3-DISABLED");
	}
	FTricityUnitHit Hit;
	if (!Interiors->FindLoadedUnitAt(Pawn->GetActorLocation(), Hit, true) || !Hit.bInOpening || !TricityInteriorV3::IsSeam(Hit.Opening.Type))
	{
		return TEXT("TIV3-NOT-IN-SEAM");
	}
	const ETricityUnitPlacement To = Hit.Placement == ETricityUnitPlacement::Remote ? ETricityUnitPlacement::Physical : ETricityUnitPlacement::Remote;
	const FName RequestId(*FString::Printf(TEXT("seam:%s:%s:%s"), *Hit.BuildingId.ToString(), *Hit.UnitId.ToString(), TricityInteriorV3::ToString(To)));
	return RequestUnitTransfer(Pawn, RequestId, Hit.BuildingId, Hit.UnitId, Hit.Placement, To);
}

FName UTricityTransitionSubsystem::RequestUnitTransfer(APawn* Pawn, FName RequestId, FName BuildingId, FName UnitId, ETricityUnitPlacement From, ETricityUnitPlacement To)
{
	UWorld* World = GetWorld();
	UTricityInteriorSubsystem* Interiors = GetInteriors();
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	if (!Pawn || !World || !Interiors || !Registry || !Interiors->IsFeatureActive())
	{
		return TEXT("TIV3-DISABLED");
	}
	if (World->GetNetMode() == NM_Client)
	{
		return TEXT("TIV3-NO-AUTHORITY");
	}
	if (From == To || RequestId.IsNone())
	{
		return TEXT("TIV3-BAD-REQUEST");
	}
	const FTricityResolvedBuilding* Building = Registry->FindBuilding(BuildingId);
	if (!Building || !Building->bActive || !Building->FindUnit(UnitId))
	{
		return TEXT("TIV3-UNKNOWN-UNIT");
	}
	if (Building->Spec.Mode != ETricityInteriorMode::Hybrid)
	{
		return TEXT("TIV3-NOT-HYBRID");
	}
	if (To == ETricityUnitPlacement::Remote && !UTricityInteriorV3Settings::Get()->bVaultConfigured)
	{
		return TEXT("TIV3-NO-VAULT");
	}
	FTricityPawnTransition& Rec = FindOrAddRecord(Pawn);
	if (TricityInteriorV3::IsTransferInFlight(Rec.State))
	{
		return Rec.RequestId == RequestId ? FName(TEXT("TIV3-IN-PROGRESS")) : FName(TEXT("TIV3-BUSY"));
	}
	if (Rec.State == ETricityTransitionState::Airborne || Rec.State == ETricityTransitionState::Recovering)
	{
		return TEXT("TIV3-BUSY");
	}
	const double Now = World->GetTimeSeconds();
	Rec.ReturnState = Rec.State;
	Rec.RequestId = RequestId;
	Rec.ReqBuilding = BuildingId;
	Rec.ReqUnit = UnitId;
	Rec.ReqFrom = From;
	Rec.ReqTo = To;
	Rec.RequestedAt = Now;
	Rec.ValidationFailures = 0;
	Rec.NextValidationAt = 0.0;
	Rec.LastFailure.Reset();
	SetState(Rec, ETricityTransitionState::Preparing, Now);
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] %s request %s: %s/%s %s -> %s"), *Rec.PawnName.ToString(), *RequestId.ToString(), *BuildingId.ToString(),
		*UnitId.ToString(), TricityInteriorV3::ToString(From), TricityInteriorV3::ToString(To));
	TickRequest(Rec, Now);
	return TEXT("TIV3-ACCEPTED");
}

bool UTricityTransitionSubsystem::CancelTransfer(APawn* Pawn, const FString& Reason)
{
	FTricityPawnTransition* Rec = Pawn ? Records.Find(FObjectKey(Pawn)) : nullptr;
	if (!Rec || !TricityInteriorV3::IsTransferInFlight(Rec->State))
	{
		return false;
	}
	Cancel(*Rec, Reason, GetWorld()->GetTimeSeconds());
	return true;
}

void UTricityTransitionSubsystem::TickRequest(FTricityPawnTransition& Rec, double Now)
{
	UTricityInteriorSubsystem* Interiors = GetInteriors();
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	APawn* Pawn = Rec.Pawn.Get();
	const FTricityResolvedBuilding* Building = Registry ? Registry->FindBuilding(Rec.ReqBuilding) : nullptr;
	const UTricityInteriorV3Settings* Settings = UTricityInteriorV3Settings::Get();
	if (!Interiors || !Pawn || !Building || !Building->bActive)
	{
		Cancel(Rec, TEXT("building_inactive"), Now);
		return;
	}

	switch (Rec.State)
	{
	case ETricityTransitionState::Preparing:
	{
		if (!Interiors->AddHold(Rec.ReqBuilding, Rec.ReqUnit, Rec.ReqTo, ReasonFor(Rec, TEXT("xfer")), ETricityHoldKind::Active))
		{
			Cancel(Rec, TEXT("destination_hold_refused"), Now);
			return;
		}
		if (Rec.ReqTo == ETricityUnitPlacement::Physical)
		{
			SetTowerReservation(Rec, Rec.ReqBuilding, Now);
			AcquireGMADADemand(Rec, *Building);
		}
		SetState(Rec, ETricityTransitionState::AwaitingDestination, Now);
		break;
	}
	case ETricityTransitionState::AwaitingDestination:
	{
		// The pawn must stay in the enclosed seam of the source copy; walking out cancels (no transfer in view).
		FTricityUnitHit Hit;
		const bool bInSeam = Interiors->FindLoadedUnitAt(Pawn->GetActorLocation(), Hit, true) && Hit.BuildingId == Rec.ReqBuilding
			&& Hit.UnitId == Rec.ReqUnit && Hit.Placement == Rec.ReqFrom && Hit.bInOpening && TricityInteriorV3::IsSeam(Hit.Opening.Type);
		const bool bExplicit = !Rec.RequestId.ToString().StartsWith(TEXT("seam:"));
		if (!bInSeam && !bExplicit)
		{
			Cancel(Rec, TEXT("left_seam"), Now);
			return;
		}
		if (Now - Rec.RequestedAt > Settings->DestinationTimeoutSeconds)
		{
			Cancel(Rec, FString::Printf(TEXT("destination_timeout unit=%s tower=%d"),
				TricityInteriorV3::ToString(Interiors->GetUnitState(Rec.ReqBuilding, Rec.ReqUnit, Rec.ReqTo)),
				Rec.TowerReservation.IsNone() ? -1 : (Interiors->GetReservations() && Interiors->GetReservations()->IsUsable(Rec.TowerReservation) ? 1 : 0)), Now);
			return;
		}
		const bool bUnitReady = Interiors->GetUnitState(Rec.ReqBuilding, Rec.ReqUnit, Rec.ReqTo) == ETricityUnitState::Ready;
		const bool bTowerReady = Rec.ReqTo == ETricityUnitPlacement::Remote
			|| (Interiors->GetReservations() && !Rec.TowerReservation.IsNone() && Interiors->GetReservations()->IsUsable(Rec.TowerReservation));
		if (bUnitReady && bTowerReady)
		{
			SetState(Rec, ETricityTransitionState::Validating, Now);
			Rec.NextValidationAt = Now;
		}
		break;
	}
	case ETricityTransitionState::Validating:
	{
		if (Now < Rec.NextValidationAt)
		{
			break;
		}
		FTransform Pose;
		FString Reason;
		if (!ValidateDestination(Rec, Pose, Reason))
		{
			Rec.LastFailure = Reason;
			if (++Rec.ValidationFailures >= Settings->ValidationRetries)
			{
				Cancel(Rec, FString::Printf(TEXT("validation_failed:%s"), *Reason), Now);
				return;
			}
			Rec.NextValidationAt = Now + Settings->ValidationRetrySeconds;
			UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] %s validation %d/%d failed: %s"), *Rec.PawnName.ToString(), Rec.ValidationFailures, Settings->ValidationRetries, *Reason);
			break;
		}
		SetState(Rec, ETricityTransitionState::Transferring, Now);
		ExecuteTransfer(Rec, Pose, Now);
		break;
	}
	default:
		break;
	}
}

bool UTricityTransitionSubsystem::ValidateDestination(FTricityPawnTransition& Rec, FTransform& OutPose, FString& OutReason) const
{
	UTricityInteriorSubsystem* Interiors = GetInteriors();
	APawn* Pawn = Rec.Pawn.Get();
	const FTricityUnitInstance* Src = Interiors ? Interiors->FindInstance(Rec.ReqBuilding, Rec.ReqUnit, Rec.ReqFrom) : nullptr;
	const FTricityUnitInstance* Dst = Interiors ? Interiors->FindInstance(Rec.ReqBuilding, Rec.ReqUnit, Rec.ReqTo) : nullptr;
	if (!Pawn || !Src || !Dst)
	{
		OutReason = TEXT("missing_instance");
		return false;
	}
	if (Src->State != ETricityUnitState::Ready || Dst->State != ETricityUnitState::Ready)
	{
		OutReason = TEXT("instance_not_ready");
		return false;
	}
	const FTricityMappingCheck Check = FTricitySpatialMapping::Validate(Src->Transform, Dst->Transform, Src->TemplateId, Dst->TemplateId, Src->TemplateRevision, Dst->TemplateRevision);
	if (!Check.bValid)
	{
		OutReason = Check.Reason;
		return false;
	}
	OutPose = FTricitySpatialMapping::MapPose(Pawn->GetActorTransform(), Src->Transform, Dst->Transform);

	float Radius = 42.f, HalfHeight = 96.f;
	GetCapsule(Pawn, Radius, HalfHeight);
	UWorld* World = GetWorld();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TIV3TransferClearance), false, Pawn);
	if (World->OverlapBlockingTestByChannel(OutPose.GetLocation(), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius - 2.f, HalfHeight - 2.f), Params))
	{
		OutReason = TEXT("capsule_blocked");
		return false;
	}
	FHitResult Floor;
	FString FloorReason;
	if (!FTricityExteriorReservations::ProbeFloor(World, OutPose.GetLocation(), HalfHeight + 150.f, Pawn, Floor, FloorReason))
	{
		OutReason = FString::Printf(TEXT("no_floor:%s"), *FloorReason);
		return false;
	}
	OutReason = TEXT("ok");
	return true;
}

bool UTricityTransitionSubsystem::ExecuteTransfer(FTricityPawnTransition& Rec, const FTransform& Pose, double Now)
{
	APawn* Pawn = Rec.Pawn.Get();
	UTricityInteriorSubsystem* Interiors = GetInteriors();
	const FTricityUnitInstance* Src = Interiors ? Interiors->FindInstance(Rec.ReqBuilding, Rec.ReqUnit, Rec.ReqFrom) : nullptr;
	const FTricityUnitInstance* Dst = Interiors ? Interiors->FindInstance(Rec.ReqBuilding, Rec.ReqUnit, Rec.ReqTo) : nullptr;
	if (!Pawn || !Src || !Dst)
	{
		Cancel(Rec, TEXT("instance_lost"), Now);
		return false;
	}
	const FTransform SrcT = Src->Transform;
	const FTransform DstT = Dst->Transform;
	const FTransform Pre = Pawn->GetActorTransform();

	// Occupancy of the destination before the move (rolled back on failure).
	const FName OccReason = ReasonFor(Rec, TEXT("occ"));
	Interiors->AddHold(Rec.ReqBuilding, Rec.ReqUnit, Rec.ReqTo, OccReason, ETricityHoldKind::Active);

	const bool bMoved = Pawn->SetActorLocationAndRotation(Pose.GetLocation(), Pose.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	const float Error = FVector::Dist(Pawn->GetActorLocation(), Pose.GetLocation());
	if (!bMoved || Error > UTricityInteriorV3Settings::Get()->RelocationToleranceCm)
	{
		Pawn->SetActorLocationAndRotation(Pre.GetLocation(), Pre.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		Interiors->RemoveHold(Rec.ReqBuilding, Rec.ReqUnit, Rec.ReqTo, OccReason, ETricityHoldKind::Active);
		UE_LOG(LogTricityInteriorV3, Error, TEXT("[TIV3] %s transfer rolled back (moved=%d error=%.1f cm)"), *Rec.PawnName.ToString(), bMoved ? 1 : 0, Error);
		Cancel(Rec, TEXT("relocation_failed"), Now);
		return false;
	}

	// Keep velocity, view direction, movement mode and crouch; only the frame changes.
	if (AController* Controller = Pawn->GetController())
	{
		Controller->SetControlRotation(FTricitySpatialMapping::MapRotation(Controller->GetControlRotation(), SrcT, DstT));
	}
	if (UPawnMovementComponent* Move = Pawn->GetMovementComponent())
	{
		Move->Velocity = FTricitySpatialMapping::MapDirection(Move->Velocity, SrcT, DstT);
	}
	CutCamera(Rec);

	// Source copy: the occupancy moves with the pawn; keep the source for the grace period, then let it go.
	const double Grace = Now + UTricityInteriorV3Settings::Get()->ReleaseGraceSeconds;
	if (Rec.bOccupancyHold)
	{
		ScheduleUnitRelease(Rec.OccBuilding, Rec.OccUnit, Rec.OccPlacement, OccReason, Grace);
	}
	Rec.bOccupancyHold = true;
	Rec.OccBuilding = Rec.ReqBuilding;
	Rec.OccUnit = Rec.ReqUnit;
	Rec.OccPlacement = Rec.ReqTo;
	Interiors->RemoveHold(Rec.ReqBuilding, Rec.ReqUnit, Rec.ReqTo, ReasonFor(Rec, TEXT("xfer")), ETricityHoldKind::Active);
	ReleaseGMADADemand(Rec);
	if (Rec.ReqTo == ETricityUnitPlacement::Remote)
	{
		ClearTowerReservation(Rec, Now);
	}
	if (LegacyBridge.IsValid() && !Rec.LegacyBuildingId.IsEmpty())
	{
		LegacyBridge->ReleaseLegacyOccupant(Pawn, Rec.LegacyBuildingId, TEXT("tiv3_transfer"));
	}

	++Rec.Transfers;
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] %s transferred %s/%s %s -> %s: %s -> %s (%.2f s after request)"), *Rec.PawnName.ToString(),
		*Rec.ReqBuilding.ToString(), *Rec.ReqUnit.ToString(), TricityInteriorV3::ToString(Rec.ReqFrom), TricityInteriorV3::ToString(Rec.ReqTo),
		*Pre.GetLocation().ToCompactString(), *Pawn->GetActorLocation().ToCompactString(), Now - Rec.RequestedAt);
	const FName DoneBuilding = Rec.ReqBuilding;
	const FName DoneUnit = Rec.ReqUnit;
	const ETricityUnitPlacement DonePlacement = Rec.ReqTo;
	Rec.RequestId = NAME_None;
	Rec.BuildingId = DoneBuilding;
	Rec.UnitId = DoneUnit;
	Rec.Placement = DonePlacement;
	SetState(Rec, DonePlacement == ETricityUnitPlacement::Physical ? ETricityTransitionState::PhysicalInterior : ETricityTransitionState::RemoteInterior, Now);
	OnPawnTransferred.Broadcast(Pawn, DoneBuilding, DoneUnit, DonePlacement);
	return true;
}

void UTricityTransitionSubsystem::Cancel(FTricityPawnTransition& Rec, const FString& Reason, double Now)
{
	if (UTricityInteriorSubsystem* Interiors = GetInteriors())
	{
		if (!Rec.ReqBuilding.IsNone())
		{
			Interiors->RemoveHold(Rec.ReqBuilding, Rec.ReqUnit, Rec.ReqTo, ReasonFor(Rec, TEXT("xfer")), ETricityHoldKind::Active);
		}
	}
	ReleaseGMADADemand(Rec);
	if (Rec.ReturnState == ETricityTransitionState::RemoteInterior || Rec.ReturnState == ETricityTransitionState::Exterior)
	{
		ClearTowerReservation(Rec, Now);
	}
	++Rec.Cancels;
	UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3] %s request %s cancelled: %s (pawn stays where it is)"), *Rec.PawnName.ToString(), *Rec.RequestId.ToString(), *Reason);
	Rec.LastFailure = Reason;
	Rec.RequestId = NAME_None;
	// Back to the stable state the request started from; the next tick reclassifies from the pawn's real position.
	ETricityTransitionState Back = Rec.ReturnState;
	if (Back != ETricityTransitionState::RemoteInterior && Back != ETricityTransitionState::PhysicalInterior
		&& Back != ETricityTransitionState::Exterior && Back != ETricityTransitionState::Balcony)
	{
		Back = ETricityTransitionState::Exterior;
	}
	SetState(Rec, Back, Now);
}

void UTricityTransitionSubsystem::Recover(FTricityPawnTransition& Rec, const FString& Reason, double Now)
{
	APawn* Pawn = Rec.Pawn.Get();
	if (!Pawn)
	{
		return;
	}
	++Rec.Recoveries;
	ClearLandingReservation(Rec);
	SetState(Rec, ETricityTransitionState::Recovering, Now);
	if (!Rec.bHasSafePose)
	{
		UE_LOG(LogTricityInteriorV3, Error, TEXT("[TIV3] %s recovery (%s): no safe pose recorded; leaving the pawn to the game's own respawn"), *Rec.PawnName.ToString(), *Reason);
		return;
	}
	Pawn->SetActorLocationAndRotation(Rec.LastSafePose.GetLocation(), Rec.LastSafePose.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	if (UPawnMovementComponent* Move = Pawn->GetMovementComponent())
	{
		Move->Velocity = FVector::ZeroVector;
	}
	CutCamera(Rec);
	UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3] %s recovered to last safe pose %s (%s)"), *Rec.PawnName.ToString(), *Rec.LastSafePose.GetLocation().ToCompactString(), *Reason);
}

void UTricityTransitionSubsystem::SetState(FTricityPawnTransition& Rec, ETricityTransitionState NewState, double Now)
{
	if (Rec.State == NewState)
	{
		return;
	}
	const ETricityTransitionState Old = Rec.State;
	if (!TricityInteriorV3::IsTransitionAllowed(Old, NewState))
	{
		// Defensive: the table documents the design; an unexpected edge is logged, not blocked, so the player is never stuck.
		UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3] %s unexpected transition %s -> %s"), *Rec.PawnName.ToString(), TricityInteriorV3::ToString(Old), TricityInteriorV3::ToString(NewState));
	}
	Rec.State = NewState;
	Rec.EnteredAt = Now;
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] %s %s -> %s (%s/%s)"), *Rec.PawnName.ToString(), TricityInteriorV3::ToString(Old), TricityInteriorV3::ToString(NewState),
		*Rec.BuildingId.ToString(), *Rec.UnitId.ToString());
	OnTransitionChanged.Broadcast(Rec.Pawn.Get(), Old, NewState);
}

// ---------------------------------------------------------------------------------------------------------------------
// Holds and reservations

void UTricityTransitionSubsystem::SetOccupancy(FTricityPawnTransition& Rec, FName BuildingId, FName UnitId, ETricityUnitPlacement Placement, double Now)
{
	if (Rec.bOccupancyHold && Rec.OccBuilding == BuildingId && Rec.OccUnit == UnitId && Rec.OccPlacement == Placement)
	{
		return;
	}
	ClearOccupancy(Rec, Now, true);
	if (UTricityInteriorSubsystem* Interiors = GetInteriors())
	{
		if (Interiors->AddHold(BuildingId, UnitId, Placement, ReasonFor(Rec, TEXT("occ")), ETricityHoldKind::Active))
		{
			Rec.bOccupancyHold = true;
			Rec.OccBuilding = BuildingId;
			Rec.OccUnit = UnitId;
			Rec.OccPlacement = Placement;
		}
	}
}

void UTricityTransitionSubsystem::ClearOccupancy(FTricityPawnTransition& Rec, double Now, bool bWithGrace)
{
	if (!Rec.bOccupancyHold)
	{
		return;
	}
	const FName Reason = ReasonFor(Rec, TEXT("occ"));
	if (bWithGrace)
	{
		ScheduleUnitRelease(Rec.OccBuilding, Rec.OccUnit, Rec.OccPlacement, Reason, Now + UTricityInteriorV3Settings::Get()->ReleaseGraceSeconds);
	}
	else if (UTricityInteriorSubsystem* Interiors = GetInteriors())
	{
		Interiors->RemoveHold(Rec.OccBuilding, Rec.OccUnit, Rec.OccPlacement, Reason, ETricityHoldKind::Active);
	}
	Rec.bOccupancyHold = false;
}

void UTricityTransitionSubsystem::SetTowerReservation(FTricityPawnTransition& Rec, FName BuildingId, double Now)
{
	UTricityInteriorSubsystem* Interiors = GetInteriors();
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	const FTricityResolvedBuilding* Building = Registry ? Registry->FindBuilding(BuildingId) : nullptr;
	FTricityExteriorReservations* Reservations = Interiors ? Interiors->GetReservations() : nullptr;
	if (!Building || !Reservations)
	{
		return;
	}
	const FName Id = TowerReservationId(BuildingId);
	if (Rec.TowerReservation == Id)
	{
		return;
	}
	ClearTowerReservation(Rec, Now);
	const UTricityInteriorV3Settings* Settings = UTricityInteriorV3Settings::Get();
	FTricityReservationSpec Spec;
	Spec.Id = Id;
	Spec.CentreCm = Building->GetCentreWorld();
	// Required collision: graphics quality never shrinks it below the building's own radius.
	Spec.RadiusCm = Building->Spec.Streaming.TowerRadiusCm;
	Spec.Grids = Settings->ResolveTowerGrids(Building->Spec.Streaming.TowerGrids);
	Spec.bActivated = true;
	if (Reservations->Acquire(Spec, ReasonFor(Rec, TEXT("tower"))))
	{
		Rec.TowerReservation = Id;
	}
}

void UTricityTransitionSubsystem::ClearTowerReservation(FTricityPawnTransition& Rec, double Now)
{
	if (Rec.TowerReservation.IsNone())
	{
		return;
	}
	ScheduleReservationRelease(Rec.TowerReservation, ReasonFor(Rec, TEXT("tower")), Now + UTricityInteriorV3Settings::Get()->ReleaseGraceSeconds);
	Rec.TowerReservation = NAME_None;
}

void UTricityTransitionSubsystem::UpdateLandingReservation(FTricityPawnTransition& Rec, double Now)
{
	APawn* Pawn = Rec.Pawn.Get();
	UTricityInteriorSubsystem* Interiors = GetInteriors();
	UTricityBuildingRegistrySubsystem* Registry = GetRegistry();
	FTricityExteriorReservations* Reservations = Interiors ? Interiors->GetReservations() : nullptr;
	const FTricityResolvedBuilding* Building = Registry ? Registry->FindBuilding(Rec.BuildingId) : nullptr;
	if (!Pawn || !Reservations)
	{
		return;
	}
	const UTricityInteriorV3Settings* Settings = UTricityInteriorV3Settings::Get();
	// Ground estimate: the building's ground floor; the probe-free estimate only sizes the reservation.
	Rec.LandingGroundZ = Building ? Building->World.TransformPosition(FVector(0.f, 0.f, Building->Spec.GroundFloorZCm)).Z : Pawn->GetActorLocation().Z - 5000.f;
	const UPawnMovementComponent* Move = Pawn->GetMovementComponent();
	FVector Centre;
	float Radius = Settings->LandingBaseRadiusCm;
	FTricityFallMath::LandingReservation(Pawn->GetActorLocation(), Move ? Move->Velocity : FVector::ZeroVector, Rec.LandingGroundZ,
		GetWorld()->GetGravityZ(), Settings->LandingBaseRadiusCm, Centre, Radius);
	FTricityReservationSpec Spec;
	Spec.Id = FName(*FString::Printf(TEXT("landing:%s"), *Rec.PawnName.ToString()));
	Spec.CentreCm = Centre;
	Spec.RadiusCm = Radius;
	Spec.Grids = Settings->ResolveTowerGrids(Building ? Building->Spec.Streaming.TowerGrids : TArray<FName>());
	Spec.bActivated = true;
	if (Reservations->Acquire(Spec, ReasonFor(Rec, TEXT("landing"))))
	{
		Rec.LandingReservation = Spec.Id;
	}
	Rec.LandingUpdateAt = Now + 0.25;
}

void UTricityTransitionSubsystem::ClearLandingReservation(FTricityPawnTransition& Rec)
{
	if (Rec.LandingReservation.IsNone())
	{
		return;
	}
	ScheduleReservationRelease(Rec.LandingReservation, ReasonFor(Rec, TEXT("landing")), GetWorld()->GetTimeSeconds() + UTricityInteriorV3Settings::Get()->ReleaseGraceSeconds);
	Rec.LandingReservation = NAME_None;
}

void UTricityTransitionSubsystem::AcquireGMADADemand(FTricityPawnTransition& Rec, const FTricityResolvedBuilding& Building)
{
	UGMADASectorStreamingSubsystem* Sectors = GetWorld()->GetSubsystem<UGMADASectorStreamingSubsystem>();
	if (!Sectors || !Sectors->IsActive() || Building.SectorId.IsNone() || !Sectors->HasProviderFor(Building.SectorId))
	{
		return;
	}
	FGMADADemandRequest Request;
	Request.DemandId = FName(*FString::Printf(TEXT("tiv3:%s"), *Rec.PawnName.ToString()));
	Request.ConsumerId = TEXT("tiv3");
	Request.Class = EGMADADemandClass::Hard;
	Request.SectorIds.Add(Building.SectorId);
	Request.FocusCm.Add(Building.SectorId, Building.GetCentreWorld());
	Request.DeadlineSeconds = GetWorld()->GetTimeSeconds() + UTricityInteriorV3Settings::Get()->DestinationTimeoutSeconds;
	FName Status;
	if (Sectors->AcquireDemand(Request, Status))
	{
		Rec.GMADADemandId = Request.DemandId;
	}
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] GMADA hard demand %s on %s: %s"), *Request.DemandId.ToString(), *Building.SectorId.ToString(), *Status.ToString());
}

void UTricityTransitionSubsystem::ReleaseGMADADemand(FTricityPawnTransition& Rec)
{
	if (Rec.GMADADemandId.IsNone())
	{
		return;
	}
	if (UGMADASectorStreamingSubsystem* Sectors = GetWorld()->GetSubsystem<UGMADASectorStreamingSubsystem>())
	{
		UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] GMADA demand %s admitted=%d, released"), *Rec.GMADADemandId.ToString(), Sectors->IsDemandAdmitted(Rec.GMADADemandId) ? 1 : 0);
		Sectors->ReleaseDemand(Rec.GMADADemandId);
	}
	Rec.GMADADemandId = NAME_None;
}

void UTricityTransitionSubsystem::ReleaseAll(FTricityPawnTransition& Rec, const TCHAR* Reason)
{
	UTricityInteriorSubsystem* Interiors = GetInteriors();
	if (Interiors)
	{
		Interiors->RemoveActiveReason(ReasonFor(Rec, TEXT("occ")));
		Interiors->RemoveActiveReason(ReasonFor(Rec, TEXT("xfer")));
		if (FTricityExteriorReservations* Reservations = Interiors->GetReservations())
		{
			Reservations->ReleaseReason(ReasonFor(Rec, TEXT("tower")));
			Reservations->ReleaseReason(ReasonFor(Rec, TEXT("landing")));
		}
	}
	ReleaseGMADADemand(Rec);
	Rec.bOccupancyHold = false;
	Rec.TowerReservation = NAME_None;
	Rec.LandingReservation = NAME_None;
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] %s released all holds (%s)"), *Rec.PawnName.ToString(), Reason);
}

void UTricityTransitionSubsystem::ScheduleUnitRelease(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement, FName Reason, double At)
{
	FTimedRelease R;
	R.BuildingId = BuildingId;
	R.UnitId = UnitId;
	R.Placement = Placement;
	R.Reason = Reason;
	R.At = At;
	TimedReleases.Add(R);
}

void UTricityTransitionSubsystem::ScheduleReservationRelease(FName ReservationId, FName Reason, double At)
{
	FTimedRelease R;
	R.ReservationId = ReservationId;
	R.Reason = Reason;
	R.At = At;
	TimedReleases.Add(R);
}

void UTricityTransitionSubsystem::TickTimedReleases(double Now)
{
	UTricityInteriorSubsystem* Interiors = GetInteriors();
	for (int32 i = TimedReleases.Num() - 1; i >= 0; --i)
	{
		const FTimedRelease& R = TimedReleases[i];
		if (Now < R.At)
		{
			continue;
		}
		// Re-acquired in the meantime by the same pawn for the same thing? Then the release no longer applies.
		bool bStillWanted = false;
		for (const TPair<FObjectKey, FTricityPawnTransition>& Pair : Records)
		{
			const FTricityPawnTransition& Rec = Pair.Value;
			if (R.ReservationId.IsNone())
			{
				bStillWanted |= Rec.bOccupancyHold && Rec.OccBuilding == R.BuildingId && Rec.OccUnit == R.UnitId && Rec.OccPlacement == R.Placement && ReasonFor(Rec, TEXT("occ")) == R.Reason;
			}
			else
			{
				bStillWanted |= (Rec.TowerReservation == R.ReservationId && ReasonFor(Rec, TEXT("tower")) == R.Reason)
					|| (Rec.LandingReservation == R.ReservationId && ReasonFor(Rec, TEXT("landing")) == R.Reason);
			}
		}
		if (!bStillWanted && Interiors)
		{
			if (R.ReservationId.IsNone())
			{
				Interiors->RemoveHold(R.BuildingId, R.UnitId, R.Placement, R.Reason, ETricityHoldKind::Active);
			}
			else if (FTricityExteriorReservations* Reservations = Interiors->GetReservations())
			{
				Reservations->Release(R.ReservationId, R.Reason);
			}
		}
		TimedReleases.RemoveAtSwap(i);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Camera

void UTricityTransitionSubsystem::CutCamera(FTricityPawnTransition& Rec)
{
	APawn* Pawn = Rec.Pawn.Get();
	if (!Pawn)
	{
		return;
	}
	if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
	{
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->SetGameCameraCutThisFrame(); // no TAA / motion-blur history across the jump
		}
	}
	// Spring-arm lag would sweep the camera across the jump: off for two frames, then restored.
	if (USpringArmComponent* Arm = Pawn->FindComponentByClass<USpringArmComponent>())
	{
		if (Arm->bEnableCameraLag || Arm->bEnableCameraRotationLag)
		{
			Rec.LagArm = Arm;
			Rec.bRestoreLocationLag = Arm->bEnableCameraLag;
			Rec.bRestoreRotationLag = Arm->bEnableCameraRotationLag;
			Arm->bEnableCameraLag = false;
			Arm->bEnableCameraRotationLag = false;
			Rec.LagRestoreFrames = 2;
		}
	}
}

void UTricityTransitionSubsystem::TickCameraRestore(FTricityPawnTransition& Rec)
{
	if (Rec.LagRestoreFrames <= 0)
	{
		return;
	}
	if (--Rec.LagRestoreFrames == 0)
	{
		if (USpringArmComponent* Arm = Rec.LagArm.Get())
		{
			Arm->bEnableCameraLag = Rec.bRestoreLocationLag;
			Arm->bEnableCameraRotationLag = Rec.bRestoreRotationLag;
		}
		Rec.LagArm.Reset();
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Queries

ETricityTransitionState UTricityTransitionSubsystem::GetState(const APawn* Pawn) const
{
	const FTricityPawnTransition* Rec = FindRecord(Pawn);
	return Rec ? Rec->State : ETricityTransitionState::Exterior;
}

const FTricityPawnTransition* UTricityTransitionSubsystem::FindRecord(const APawn* Pawn) const
{
	return Pawn ? Records.Find(FObjectKey(Pawn)) : nullptr;
}

FTricityV3LogicalLocation UTricityTransitionSubsystem::ResolveLogicalLocation(const UObject* WorldContextObject, FVector PhysicalLocation)
{
	FTricityV3LogicalLocation Out;
	Out.PhysicalLocation = PhysicalLocation;
	Out.LogicalLocation = PhysicalLocation;
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UTricityInteriorSubsystem* Interiors = World ? World->GetSubsystem<UTricityInteriorSubsystem>() : nullptr;
	FTricityUnitHit Hit;
	if (!Interiors || !Interiors->FindLoadedUnitAt(PhysicalLocation, Hit, false))
	{
		return Out;
	}
	Out.bInUnit = true;
	Out.BuildingId = Hit.BuildingId;
	Out.UnitId = Hit.UnitId;
	Out.bRemoteCopy = Hit.Placement == ETricityUnitPlacement::Remote;
	FTransform Physical;
	if (Out.bRemoteCopy && Interiors->GetUnitTransform(Hit.BuildingId, Hit.UnitId, ETricityUnitPlacement::Physical, Physical))
	{
		Out.LogicalLocation = FTricitySpatialMapping::MapPosition(PhysicalLocation, Hit.UnitTransform, Physical);
		Out.LogicalYawOffset = FRotator::NormalizeAxis(Physical.Rotator().Yaw - Hit.UnitTransform.Rotator().Yaw);
	}
	return Out;
}

void UTricityTransitionSubsystem::Dump(FOutputDevice& Ar) const
{
	Ar.Logf(TEXT("[TIV3] transitions: %d pawns, %d timed releases, legacy bridge %s"), Records.Num(), TimedReleases.Num(), LegacyBridge.IsValid() ? TEXT("set") : TEXT("none"));
	for (const TPair<FObjectKey, FTricityPawnTransition>& Pair : Records)
	{
		const FTricityPawnTransition& R = Pair.Value;
		Ar.Logf(TEXT("  %s %s %s/%s/%s opening=%s req=%s tower=%s landing=%s transfers=%d cancels=%d recoveries=%d last=%s legacy=%s"),
			*R.PawnName.ToString(), TricityInteriorV3::ToString(R.State), *R.BuildingId.ToString(), *R.UnitId.ToString(), TricityInteriorV3::ToString(R.Placement),
			R.bInOpening ? TricityInteriorV3::ToString(R.OpeningType) : TEXT("-"), *R.RequestId.ToString(), *R.TowerReservation.ToString(),
			*R.LandingReservation.ToString(), R.Transfers, R.Cancels, R.Recoveries, *R.LastFailure, *R.LegacyBuildingId);
	}
}
