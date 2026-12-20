#include "TricityBasementConnector.h"

#include "ChaosVehicleMovementComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "TricityBuildingInterior.h"
#include "TricityPortal.h"
#include "WheeledVehiclePawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityBasement, Log, All);

namespace
{
	const TCHAR* ConnectorKindToString(ETricityConnectorKind Kind)
	{
		switch (Kind)
		{
		case ETricityConnectorKind::VehicleRamp:      return TEXT("VehicleRamp");
		case ETricityConnectorKind::Stair:            return TEXT("Stair");
		case ETricityConnectorKind::PedestrianPortal: return TEXT("PedestrianPortal");
		default:                                      return TEXT("Unknown");
		}
	}

	const TCHAR* DoorKindToString(ETricityDoorKind Kind)
	{
		switch (Kind)
		{
		case ETricityDoorKind::SlideBiPart: return TEXT("SlideBiPart");
		case ETricityDoorKind::HingeSingle: return TEXT("HingeSingle");
		case ETricityDoorKind::BoomBarrier: return TEXT("BoomBarrier");
		default:                            return TEXT("Unknown");
		}
	}

	bool IsVehiclePawn(const AActor* Actor)
	{
		if (!IsValid(Actor))
		{
			return false;
		}
		return Actor->IsA<AWheeledVehiclePawn>() || Actor->FindComponentByClass<UChaosVehicleMovementComponent>() != nullptr;
	}

	TSharedPtr<FJsonValue> MakeJsonVec(const FVector& V)
	{
		TArray<TSharedPtr<FJsonValue>> Arr;
		Arr.Add(MakeShared<FJsonValueNumber>(V.X));
		Arr.Add(MakeShared<FJsonValueNumber>(V.Y));
		Arr.Add(MakeShared<FJsonValueNumber>(V.Z));
		return MakeShared<FJsonValueArray>(Arr);
	}
}

// =================================================================================================
// UTricityBasementSubsystem
// =================================================================================================

const TCHAR* UTricityBasementSubsystem::GetElevatorStateName(ETricityElevatorState InState)
{
	switch (InState)
	{
	case ETricityElevatorState::Idle:                 return TEXT("Idle");
	case ETricityElevatorState::Called:               return TEXT("Called");
	case ETricityElevatorState::DoorsOpening:         return TEXT("DoorsOpening");
	case ETricityElevatorState::DoorsOpen:            return TEXT("DoorsOpen");
	case ETricityElevatorState::ClosingCheckClear:    return TEXT("ClosingCheckClear");
	case ETricityElevatorState::ReservingDestination: return TEXT("ReservingDestination");
	case ETricityElevatorState::WaitingReady:         return TEXT("WaitingReady");
	case ETricityElevatorState::Transitioning:        return TEXT("Transitioning");
	case ETricityElevatorState::DoorsOpeningAtDest:   return TEXT("DoorsOpeningAtDest");
	case ETricityElevatorState::FaultAbort:           return TEXT("FaultAbort");
	default:                                          return TEXT("Unknown");
	}
}

void UTricityBasementSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UWorld* World = GetWorld(); World && World->IsGameWorld())
	{
		RegisterConsoleCommands();
	}
}

void UTricityBasementSubsystem::Deinitialize()
{
	UnregisterConsoleCommands();

	for (int32 i = FloorOccupants.Num() - 1; i >= 0; --i)
	{
		ReleaseOccupancyRecordAt(i, TEXT("subsystem_deinit"));
	}
	FloorOccupants.Reset();

	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* PSub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			for (const FTricityParkedVehicleRecord& Rec : ParkedVehicles)
			{
				if (ATricityBuildingInterior* Int = PSub->FindInterior(Rec.FloorBuildingId))
				{
					Int->RemoveRetainRequest(Rec.RetainRequestId);
				}
			}
		}
	}
	ParkedVehicles.Reset();
	Doors.Reset();
	Portals.Reset();
	Elevators.Reset();
	Super::Deinitialize();
}

void UTricityBasementSubsystem::Tick(float DeltaTime)
{
	VehicleCheckAccum += DeltaTime;
	if (VehicleCheckAccum >= 1.0f)
	{
		VehicleCheckAccum = 0.f;
		UpdateParkedVehicles();
	}
}

void UTricityBasementSubsystem::RegisterDoor(ATricityAnimatedDoor* Door)
{
	if (Door && !Door->DoorId.IsEmpty())
	{
		Doors.Add(Door->DoorId, Door);
	}
}

void UTricityBasementSubsystem::UnregisterDoor(ATricityAnimatedDoor* Door)
{
	if (Door && !Door->DoorId.IsEmpty())
	{
		if (TWeakObjectPtr<ATricityAnimatedDoor>* Found = Doors.Find(Door->DoorId); Found && Found->Get() == Door)
		{
			Doors.Remove(Door->DoorId);
		}
	}
}

ATricityAnimatedDoor* UTricityBasementSubsystem::FindDoor(const FString& DoorId) const
{
	if (DoorId.IsEmpty())
	{
		return nullptr;
	}
	if (const TWeakObjectPtr<ATricityAnimatedDoor>* Found = Doors.Find(DoorId))
	{
		if (ATricityAnimatedDoor* D = Found->Get())
		{
			return D;
		}
	}
	// Fallback scan for dynamically streamed sublevels whose BeginPlay ran after query
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ATricityAnimatedDoor> It(World); It; ++It)
		{
			if (It->DoorId == DoorId)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

void UTricityBasementSubsystem::RegisterPortal(ATricityFloorConnectorPortal* Portal)
{
	if (Portal && !Portal->PortalId.IsEmpty())
	{
		Portals.Add(Portal->PortalId, Portal);
	}
}

void UTricityBasementSubsystem::UnregisterPortal(ATricityFloorConnectorPortal* Portal)
{
	if (Portal && !Portal->PortalId.IsEmpty())
	{
		if (TWeakObjectPtr<ATricityFloorConnectorPortal>* Found = Portals.Find(Portal->PortalId); Found && Found->Get() == Portal)
		{
			Portals.Remove(Portal->PortalId);
		}
	}
}

ATricityFloorConnectorPortal* UTricityBasementSubsystem::FindPortal(const FString& PortalId) const
{
	if (PortalId.IsEmpty())
	{
		return nullptr;
	}
	if (const TWeakObjectPtr<ATricityFloorConnectorPortal>* Found = Portals.Find(PortalId))
	{
		if (ATricityFloorConnectorPortal* P = Found->Get())
		{
			return P;
		}
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ATricityFloorConnectorPortal> It(World); It; ++It)
		{
			if (It->PortalId == PortalId)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

void UTricityBasementSubsystem::RegisterElevator(ATricityElevatorController* Elevator)
{
	if (Elevator && !Elevator->ElevatorId.IsEmpty())
	{
		Elevators.Add(Elevator->ElevatorId, Elevator);
	}
}

void UTricityBasementSubsystem::UnregisterElevator(ATricityElevatorController* Elevator)
{
	if (Elevator && !Elevator->ElevatorId.IsEmpty())
	{
		if (TWeakObjectPtr<ATricityElevatorController>* Found = Elevators.Find(Elevator->ElevatorId); Found && Found->Get() == Elevator)
		{
			Elevators.Remove(Elevator->ElevatorId);
		}
	}
}

ATricityElevatorController* UTricityBasementSubsystem::FindElevator(const FString& ElevatorId) const
{
	if (ElevatorId.IsEmpty())
	{
		return nullptr;
	}
	if (const TWeakObjectPtr<ATricityElevatorController>* Found = Elevators.Find(ElevatorId))
	{
		if (ATricityElevatorController* E = Found->Get())
		{
			return E;
		}
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ATricityElevatorController> It(World); It; ++It)
		{
			if (It->ElevatorId == ElevatorId)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

void UTricityBasementSubsystem::ReleaseOccupancyRecordAt(int32 Index, const TCHAR* Reason)
{
	if (!FloorOccupants.IsValidIndex(Index))
	{
		return;
	}
	const FTricityFloorOccupancyRecord Rec = FloorOccupants[Index];
	FloorOccupants.RemoveAt(Index);

	UWorld* World = GetWorld();
	UTricityPortalSubsystem* PSub = World ? World->GetSubsystem<UTricityPortalSubsystem>() : nullptr;
	if (!PSub)
	{
		return;
	}
	if (!Rec.FloorBuildingId.IsEmpty())
	{
		if (ATricityBuildingInterior* Int = PSub->FindInterior(Rec.FloorBuildingId))
		{
			if (APawn* P = Rec.Pawn.Get())
			{
				Int->UnregisterAuthoritativeOccupant(P);
			}
			if (Rec.InteriorRetainId != NAME_None)
			{
				Int->RemoveRetainRequest(Rec.InteriorRetainId);
			}
		}
	}
	if (Rec.ExteriorRetainId != NAME_None && !Rec.BuildingGroupId.IsEmpty())
	{
		if (ATricityExteriorStreamingSource* Ext = PSub->FindExteriorSource(Rec.BuildingGroupId))
		{
			Ext->SetRetain(Rec.ExteriorRetainId, false);
		}
	}
	if (Rec.SafeReturnRetainId != NAME_None && !Rec.BuildingGroupId.IsEmpty())
	{
		const FString GroundId = Rec.BuildingGroupId + TEXT(":G");
		if (ATricityBuildingInterior* GroundInt = PSub->FindInterior(GroundId))
		{
			GroundInt->RemoveRetainRequest(Rec.SafeReturnRetainId);
		}
	}
	UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] Released floor occupancy %s (%s) reason=%s"),
		*Rec.FloorBuildingId, *Rec.FloorId.ToString(), Reason);
}

void UTricityBasementSubsystem::NotifyPawnOnFloor(
	const FString& BuildingGroupId,
	FName FloorId,
	const FString& FloorBuildingId,
	APawn* Pawn,
	bool bIsExteriorFloor)
{
	if (!IsValid(Pawn))
	{
		return;
	}
	UWorld* World = GetWorld();
	UTricityPortalSubsystem* PSub = World ? World->GetSubsystem<UTricityPortalSubsystem>() : nullptr;
	if (!PSub)
	{
		return;
	}

	// Build new retention requests FIRST before releasing previous ones so there is zero unload gap.
	FTricityFloorOccupancyRecord NewRec;
	NewRec.BuildingGroupId = BuildingGroupId;
	NewRec.FloorId = FloorId;
	NewRec.FloorBuildingId = FloorBuildingId;
	NewRec.bIsExteriorFloor = bIsExteriorFloor;
	NewRec.Pawn = Pawn;

	const FString PawnTag = Pawn->GetName();
	if (!FloorBuildingId.IsEmpty())
	{
		NewRec.InteriorRetainId = FName(*FString::Printf(TEXT("bsmt_occ_%s_%s"), *FloorId.ToString(), *PawnTag));
		if (ATricityBuildingInterior* TargetInt = PSub->FindInterior(FloorBuildingId))
		{
			TargetInt->AddRetainRequest(NewRec.InteriorRetainId);
			TargetInt->RegisterAuthoritativeOccupant(Pawn);
		}
	}
	if (!bIsExteriorFloor && !BuildingGroupId.IsEmpty())
	{
		NewRec.ExteriorRetainId = FName(*FString::Printf(TEXT("bsmt_ext_%s"), *PawnTag));
		if (ATricityExteriorStreamingSource* Ext = PSub->FindExteriorSource(BuildingGroupId))
		{
			Ext->SetRetain(NewRec.ExteriorRetainId, true);
		}
		// Keep Ground Lobby resident as safe return zone while player is in B1..B5 or F1..Fn
		const FString GroundId = BuildingGroupId + TEXT(":G");
		if (GroundId != FloorBuildingId)
		{
			if (ATricityBuildingInterior* GroundInt = PSub->FindInterior(GroundId))
			{
				NewRec.SafeReturnRetainId = FName(*FString::Printf(TEXT("bsmt_return_g_%s"), *PawnTag));
				GroundInt->AddRetainRequest(NewRec.SafeReturnRetainId);
				GroundInt->RequestInteriorNow();
			}
		}
	}

	// Now release any previous occupancy record for this pawn
	for (int32 i = FloorOccupants.Num() - 1; i >= 0; --i)
	{
		if (!FloorOccupants[i].Pawn.IsValid() || FloorOccupants[i].Pawn.Get() == Pawn)
		{
			// If we stay on a remote floor and the exterior retain ID is the exact same FName, keep it retained!
			const bool bSameExtReq = (FloorOccupants[i].ExteriorRetainId != NAME_None && FloorOccupants[i].ExteriorRetainId == NewRec.ExteriorRetainId && FloorOccupants[i].BuildingGroupId == NewRec.BuildingGroupId);
			const bool bSameSafeReq = (FloorOccupants[i].SafeReturnRetainId != NAME_None && FloorOccupants[i].SafeReturnRetainId == NewRec.SafeReturnRetainId && FloorOccupants[i].BuildingGroupId == NewRec.BuildingGroupId);
			if (bSameExtReq) { FloorOccupants[i].ExteriorRetainId = NAME_None; }
			if (bSameSafeReq) { FloorOccupants[i].SafeReturnRetainId = NAME_None; }
			const bool bSameIntReq = (FloorOccupants[i].InteriorRetainId != NAME_None && FloorOccupants[i].InteriorRetainId == NewRec.InteriorRetainId && FloorOccupants[i].FloorBuildingId == NewRec.FloorBuildingId);
			if (bSameIntReq) { FloorOccupants[i].InteriorRetainId = NAME_None; }
			ReleaseOccupancyRecordAt(i, TEXT("floor_change"));
		}
	}

	if (!FloorBuildingId.IsEmpty() || !bIsExteriorFloor)
	{
		FloorOccupants.Add(NewRec);
	}
	UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] Pawn %s now on floor=%s (%s) ext=%d"),
		*PawnTag, *FloorId.ToString(), *FloorBuildingId, bIsExteriorFloor ? 1 : 0);
}

void UTricityBasementSubsystem::ReleasePawnFloorOccupancy(APawn* Pawn, const TCHAR* Reason)
{
	for (int32 i = FloorOccupants.Num() - 1; i >= 0; --i)
	{
		if (!FloorOccupants[i].Pawn.IsValid() || FloorOccupants[i].Pawn.Get() == Pawn)
		{
			ReleaseOccupancyRecordAt(i, Reason);
		}
	}
}

void UTricityBasementSubsystem::RegisterParkedVehicle(
	const FString& BuildingGroupId,
	FName FloorId,
	const FString& FloorBuildingId,
	AWheeledVehiclePawn* Vehicle)
{
	if (!IsValid(Vehicle) || FloorBuildingId.IsEmpty())
	{
		return;
	}
	UnregisterParkedVehicle(Vehicle, TEXT("re_register"));

	UWorld* World = GetWorld();
	UTricityPortalSubsystem* PSub = World ? World->GetSubsystem<UTricityPortalSubsystem>() : nullptr;
	if (!PSub)
	{
		return;
	}

	FTricityParkedVehicleRecord Rec;
	Rec.BuildingGroupId = BuildingGroupId;
	Rec.FloorId = FloorId;
	Rec.FloorBuildingId = FloorBuildingId;
	Rec.Vehicle = Vehicle;
	Rec.RetainRequestId = FName(*FString::Printf(TEXT("parked_veh_%s"), *Vehicle->GetName()));
	Rec.LastKnownWorldLoc = Vehicle->GetActorLocation();

	if (ATricityBuildingInterior* Int = PSub->FindInterior(FloorBuildingId))
	{
		Int->AddRetainRequest(Rec.RetainRequestId);
		Int->RequestInteriorNow();
	}
	ParkedVehicles.Add(Rec);
	RecordEvent(TEXT("ParkedVehicle"), Vehicle->GetName(), BuildingGroupId, TEXT(""), FloorId.ToString(),
		Vehicle->GetName(), TEXT("RETAINED"), FloorBuildingId);
	UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] Registered parked vehicle %s on %s (retain=%s)"),
		*Vehicle->GetName(), *FloorBuildingId, *Rec.RetainRequestId.ToString());
}

void UTricityBasementSubsystem::UnregisterParkedVehicle(AWheeledVehiclePawn* Vehicle, const TCHAR* Reason)
{
	UWorld* World = GetWorld();
	UTricityPortalSubsystem* PSub = World ? World->GetSubsystem<UTricityPortalSubsystem>() : nullptr;

	for (int32 i = ParkedVehicles.Num() - 1; i >= 0; --i)
	{
		if (!ParkedVehicles[i].Vehicle.IsValid() || ParkedVehicles[i].Vehicle.Get() == Vehicle)
		{
			const FTricityParkedVehicleRecord Rec = ParkedVehicles[i];
			ParkedVehicles.RemoveAt(i);
			if (PSub && !Rec.FloorBuildingId.IsEmpty())
			{
				if (ATricityBuildingInterior* Int = PSub->FindInterior(Rec.FloorBuildingId))
				{
					Int->RemoveRetainRequest(Rec.RetainRequestId);
				}
			}
			UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] Released parked vehicle retain %s on %s (%s)"),
				*Rec.RetainRequestId.ToString(), *Rec.FloorBuildingId, Reason);
		}
	}
}

bool UTricityBasementSubsystem::IsVehicleTrackedInBasement(const AWheeledVehiclePawn* Vehicle, FString& OutFloorBuildingId) const
{
	for (const FTricityParkedVehicleRecord& Rec : ParkedVehicles)
	{
		if (Rec.Vehicle.Get() == Vehicle)
		{
			OutFloorBuildingId = Rec.FloorBuildingId;
			return true;
		}
	}
	return false;
}

void UTricityBasementSubsystem::UpdateParkedVehicles()
{
	UWorld* World = GetWorld();
	UTricityPortalSubsystem* PSub = World ? World->GetSubsystem<UTricityPortalSubsystem>() : nullptr;
	if (!PSub)
	{
		return;
	}
	for (int32 i = ParkedVehicles.Num() - 1; i >= 0; --i)
	{
		AWheeledVehiclePawn* Car = ParkedVehicles[i].Vehicle.Get();
		if (!IsValid(Car))
		{
			const FTricityParkedVehicleRecord Rec = ParkedVehicles[i];
			ParkedVehicles.RemoveAt(i);
			if (ATricityBuildingInterior* Int = PSub->FindInterior(Rec.FloorBuildingId))
			{
				Int->RemoveRetainRequest(Rec.RetainRequestId);
			}
			continue;
		}
		ParkedVehicles[i].LastKnownWorldLoc = Car->GetActorLocation();
		if (ATricityBuildingInterior* Int = PSub->FindInterior(ParkedVehicles[i].FloorBuildingId))
		{
			const float DistCm = FVector::Dist(Car->GetActorLocation(), Int->GetActorLocation());
			if (DistCm > 12000.f)
			{
				const FTricityParkedVehicleRecord Rec = ParkedVehicles[i];
				ParkedVehicles.RemoveAt(i);
				Int->RemoveRetainRequest(Rec.RetainRequestId);
				UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] Vehicle %s left basement %s (dist=%.0f cm); released retain"),
					*Car->GetName(), *Rec.FloorBuildingId, DistCm);
			}
		}
	}
}

void UTricityBasementSubsystem::RecordEvent(
	const FString& Kind,
	const FString& ActorId,
	const FString& BuildingGroupId,
	const FString& FromFloor,
	const FString& ToFloor,
	const FString& PawnName,
	const FString& Outcome,
	const FString& Detail)
{
	FTricityTransitionEventRecord Ev;
	Ev.TimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : FPlatformTime::Seconds();
	Ev.Kind = Kind;
	Ev.ActorId = ActorId;
	Ev.BuildingGroupId = BuildingGroupId;
	Ev.FromFloor = FromFloor;
	Ev.ToFloor = ToFloor;
	Ev.PawnName = PawnName;
	Ev.Outcome = Outcome;
	Ev.Detail = Detail;
	EventLog.Add(Ev);
}

bool UTricityBasementSubsystem::DumpStatusJson(const FString& FilePath) const
{
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("world_time_s"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);

	// Doors
	TArray<TSharedPtr<FJsonValue>> DoorArr;
	for (const auto& KV : Doors)
	{
		if (const ATricityAnimatedDoor* D = KV.Value.Get())
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("door_id"), D->DoorId);
			O->SetStringField(TEXT("kind"), DoorKindToString(D->DoorKind));
			O->SetStringField(TEXT("floor"), D->FloorId.ToString());
			O->SetNumberField(TEXT("open_alpha"), D->GetOpenAlpha());
			O->SetBoolField(TEXT("locked"), D->bLocked);
			O->SetBoolField(TEXT("doorway_clear"), D->IsDoorwayClear());
			O->SetNumberField(TEXT("open_count"), D->GetOpenCount());
			O->SetNumberField(TEXT("close_blocked_count"), D->GetCloseBlockedCount());
			DoorArr.Add(MakeShared<FJsonValueObject>(O));
		}
	}
	Root->SetArrayField(TEXT("doors"), DoorArr);

	// Portals
	TArray<TSharedPtr<FJsonValue>> PortalArr;
	for (const auto& KV : Portals)
	{
		if (const ATricityFloorConnectorPortal* P = KV.Value.Get())
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("portal_id"), P->PortalId);
			O->SetStringField(TEXT("pair_id"), P->PairPortalId);
			O->SetStringField(TEXT("kind"), ConnectorKindToString(P->ConnectorKind));
			O->SetStringField(TEXT("from_floor"), P->SourceFloorId.ToString());
			O->SetStringField(TEXT("to_floor"), P->TargetFloorId.ToString());
			O->SetBoolField(TEXT("fault_injected"), P->bFaultInjected);
			O->SetNumberField(TEXT("transfers"), P->GetTransferCount());
			O->SetNumberField(TEXT("rejected_not_ready"), P->GetRejectedNotReadyCount());
			O->SetNumberField(TEXT("rejected_blocked"), P->GetRejectedBlockedCount());
			O->SetNumberField(TEXT("rejected_fault"), P->GetRejectedFaultCount());
			PortalArr.Add(MakeShared<FJsonValueObject>(O));
		}
	}
	Root->SetArrayField(TEXT("portals"), PortalArr);

	// Elevators
	TArray<TSharedPtr<FJsonValue>> ElevArr;
	for (const auto& KV : Elevators)
	{
		if (const ATricityElevatorController* E = KV.Value.Get())
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("elevator_id"), E->ElevatorId);
			O->SetStringField(TEXT("building_group"), E->BuildingGroupId);
			O->SetStringField(TEXT("state"), GetElevatorStateName(E->GetState()));
			O->SetStringField(TEXT("current_floor"), E->GetCurrentFloorId().ToString());
			O->SetStringField(TEXT("target_floor"), E->GetTargetFloorId().ToString());
			O->SetNumberField(TEXT("floor_count"), E->Floors.Num());
			O->SetNumberField(TEXT("completed_trips"), E->GetCompletedTripCount());
			O->SetNumberField(TEXT("fault_aborts"), E->GetFaultAbortCount());
			O->SetBoolField(TEXT("fault_injected"), E->bFaultInjectTimeout);
			ElevArr.Add(MakeShared<FJsonValueObject>(O));
		}
	}
	Root->SetArrayField(TEXT("elevators"), ElevArr);

	// Interiors & exterior sources from UTricityPortalSubsystem
	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* PSub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			TArray<ATricityBuildingInterior*> AllInts;
			PSub->GetAllInteriors(AllInts);
			TArray<TSharedPtr<FJsonValue>> IntArr;
			for (const ATricityBuildingInterior* Int : AllInts)
			{
				if (!IsValid(Int)) { continue; }
				const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
				O->SetStringField(TEXT("building_id"), Int->BuildingId);
				O->SetStringField(TEXT("state"), ATricityBuildingInterior::GetStateName(Int->GetState()));
				O->SetBoolField(TEXT("entry_safe"), Int->IsEntrySafe());
				O->SetNumberField(TEXT("load_count"), Int->GetLoadCount());
				O->SetNumberField(TEXT("unload_count"), Int->GetUnloadCount());
				O->SetNumberField(TEXT("auth_occupants"), Int->GetAuthoritativeOccupantCount());
				O->SetNumberField(TEXT("last_ready_s"), Int->GetLastReadySeconds());
				IntArr.Add(MakeShared<FJsonValueObject>(O));
			}
			Root->SetArrayField(TEXT("interiors"), IntArr);

			TArray<ATricityExteriorStreamingSource*> AllExts;
			PSub->GetAllExteriorSources(AllExts);
			TArray<TSharedPtr<FJsonValue>> ExtArr;
			for (const ATricityExteriorStreamingSource* Ext : AllExts)
			{
				if (!IsValid(Ext)) { continue; }
				const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
				O->SetStringField(TEXT("building_id"), Ext->BuildingId);
				O->SetBoolField(TEXT("retaining"), Ext->IsRetaining());
				O->SetBoolField(TEXT("streaming_completed"), Ext->IsExteriorStreamingCompleted());
				O->SetNumberField(TEXT("active_request_count"), Ext->GetActiveRequestCount());
				ExtArr.Add(MakeShared<FJsonValueObject>(O));
			}
			Root->SetArrayField(TEXT("exterior_sources"), ExtArr);
		}
	}

	// Parked vehicles
	TArray<TSharedPtr<FJsonValue>> VehArr;
	for (const FTricityParkedVehicleRecord& Rec : ParkedVehicles)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("floor_building_id"), Rec.FloorBuildingId);
		O->SetStringField(TEXT("floor"), Rec.FloorId.ToString());
		O->SetBoolField(TEXT("valid"), Rec.Vehicle.IsValid());
		O->SetStringField(TEXT("vehicle_name"), Rec.Vehicle.IsValid() ? Rec.Vehicle->GetName() : TEXT("invalid"));
		O->SetField(TEXT("world_loc"), MakeJsonVec(Rec.Vehicle.IsValid() ? Rec.Vehicle->GetActorLocation() : Rec.LastKnownWorldLoc));
		VehArr.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("parked_vehicles"), VehArr);

	// Events
	TArray<TSharedPtr<FJsonValue>> EvArr;
	for (const FTricityTransitionEventRecord& Ev : EventLog)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("t"), Ev.TimeSeconds);
		O->SetStringField(TEXT("kind"), Ev.Kind);
		O->SetStringField(TEXT("actor_id"), Ev.ActorId);
		O->SetStringField(TEXT("building_group"), Ev.BuildingGroupId);
		O->SetStringField(TEXT("from_floor"), Ev.FromFloor);
		O->SetStringField(TEXT("to_floor"), Ev.ToFloor);
		O->SetStringField(TEXT("pawn"), Ev.PawnName);
		O->SetStringField(TEXT("outcome"), Ev.Outcome);
		O->SetStringField(TEXT("detail"), Ev.Detail);
		EvArr.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("events"), EvArr);

	FString Out;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Root, Writer);
	const bool bSaved = FFileHelper::SaveStringToFile(Out, *FilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] DumpStatusJson -> %s (ok=%d, events=%d)"),
		*FilePath, bSaved ? 1 : 0, EventLog.Num());
	return bSaved;
}

void UTricityBasementSubsystem::RegisterConsoleCommands()
{
	auto AddCmd = [this](const TCHAR* Name, const TCHAR* Help, FConsoleCommandWithArgsDelegate Delegate)
	{
		if (IConsoleManager::Get().FindConsoleObject(Name) == nullptr)
		{
			if (IConsoleObject* Obj = IConsoleManager::Get().RegisterConsoleCommand(Name, Help, Delegate, ECVF_Default))
			{
				ConsoleCommands.Add(Obj);
			}
		}
	};

	TWeakObjectPtr<UTricityBasementSubsystem> WeakThis(this);

	AddCmd(TEXT("tricity.bsmt.lift_call"), TEXT("Call elevator to floor: tricity.bsmt.lift_call <ElevatorId> <FloorId>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || Args.Num() < 2) { return; }
			if (ATricityElevatorController* E = WeakThis->FindElevator(Args[0]))
			{
				E->CallToFloor(FName(*Args[1]));
			}
		}));

	AddCmd(TEXT("tricity.bsmt.lift_go"), TEXT("Send elevator with rider to destination floor: tricity.bsmt.lift_go <ElevatorId> <FloorId>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || Args.Num() < 2) { return; }
			if (ATricityElevatorController* E = WeakThis->FindElevator(Args[0]))
			{
				E->GoToFloor(FName(*Args[1]));
			}
		}));

	AddCmd(TEXT("tricity.bsmt.lift_fault"), TEXT("Inject/clear elevator fault timeout: tricity.bsmt.lift_fault <ElevatorId> <0|1>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || Args.Num() < 2) { return; }
			if (ATricityElevatorController* E = WeakThis->FindElevator(Args[0]))
			{
				E->bFaultInjectTimeout = FCString::Atoi(*Args[1]) != 0;
				UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] Elevator %s fault_inject=%d"), *Args[0], E->bFaultInjectTimeout ? 1 : 0);
			}
		}));

	AddCmd(TEXT("tricity.bsmt.portal_fault"), TEXT("Inject/clear floor connector portal fault: tricity.bsmt.portal_fault <PortalId> <0|1>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || Args.Num() < 2) { return; }
			if (ATricityFloorConnectorPortal* P = WeakThis->FindPortal(Args[0]))
			{
				P->bFaultInjected = FCString::Atoi(*Args[1]) != 0;
				UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] Portal %s fault_inject=%d"), *Args[0], P->bFaultInjected ? 1 : 0);
			}
		}));

	AddCmd(TEXT("tricity.bsmt.door_force"), TEXT("Force door open/release: tricity.bsmt.door_force <DoorId> <0|1>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || Args.Num() < 2) { return; }
			if (ATricityAnimatedDoor* D = WeakThis->FindDoor(Args[0]))
			{
				D->SetForceOpen(FCString::Atoi(*Args[1]) != 0);
			}
		}));

#if !UE_BUILD_SHIPPING
	AddCmd(TEXT("tricity.bsmt.test_camera_endpoint"), TEXT("Test camera at spring-arm endpoint"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || !WeakThis->GetWorld()) { return; }
			APlayerController* PC = WeakThis->GetWorld()->GetFirstPlayerController();
			APawn* Pawn = PC ? PC->GetPawn() : nullptr;
			USpringArmComponent* Arm = Pawn ? Pawn->FindComponentByClass<USpringArmComponent>() : nullptr;
			if (!Arm) { return; }
			TArray<USceneComponent*> Children;
			Arm->GetChildrenComponents(false, Children);
			for (USceneComponent* Child : Children)
			{
				if (Child && Child->GetAttachSocketName() == USpringArmComponent::SocketName)
				{
					UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] camera endpoint test: %s old_relative=%s"), *Child->GetName(), *Child->GetRelativeLocation().ToCompactString());
					Child->SetRelativeLocation(FVector::ZeroVector);
				}
			}
		}));
	AddCmd(TEXT("tricity.bsmt.test_camera_sweep"), TEXT("Report the current player spring-arm camera obstruction"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || !WeakThis->GetWorld()) { return; }
			const APlayerController* PC = WeakThis->GetWorld()->GetFirstPlayerController();
			const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
			const USpringArmComponent* Arm = Pawn ? Pawn->FindComponentByClass<USpringArmComponent>() : nullptr;
			if (!Arm) { UE_LOG(LogTricityBasement, Warning, TEXT("[TricityBasement] camera sweep: player spring arm missing")); return; }
			const FRotator Rot = Arm->GetTargetRotation();
			const FVector Start = Arm->GetComponentLocation() + Arm->TargetOffset;
			const FVector End = Start - Rot.Vector() * Arm->TargetArmLength + FRotationMatrix(Rot).TransformVector(Arm->SocketOffset);
			FCollisionQueryParams Params(SCENE_QUERY_STAT(DebutCameraProbe), false, Pawn);
			FHitResult Hit;
			const bool bHit = WeakThis->GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, Arm->ProbeChannel, FCollisionShape::MakeSphere(Arm->ProbeSize), Params);
			UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] camera sweep hit=%d actor=%s component=%s distance=%.2f start_penetrating=%d pawn=%s"),
				bHit ? 1 : 0, Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("none"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("none"), Hit.Distance, Hit.bStartPenetrating ? 1 : 0, *Pawn->GetActorLocation().ToCompactString());
		}));

	// Test-only: prevent the proximity sensor from immediately re-opening the door,
	// then exercise the same RequestClose and doorway-clearance logic used by gameplay.
	// Unlock explicitly after the test with tricity.bsmt.door_lock <DoorId> 0.
	AddCmd(TEXT("tricity.bsmt.test_request_close"), TEXT("Test a blocked close: tricity.bsmt.test_request_close <DoorId>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || Args.Num() < 1) { return; }
			if (ATricityAnimatedDoor* D = WeakThis->FindDoor(Args[0]))
			{
				D->SetLocked(true);
				D->RequestClose();
				UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] Door %s test close requested (locked, doorway_clear=%d)"), *Args[0], D->IsDoorwayClear() ? 1 : 0);
			}
		}));
#endif

	AddCmd(TEXT("tricity.bsmt.door_lock"), TEXT("Lock/unlock door: tricity.bsmt.door_lock <DoorId> <0|1>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || Args.Num() < 2) { return; }
			if (ATricityAnimatedDoor* D = WeakThis->FindDoor(Args[0]))
			{
				D->SetLocked(FCString::Atoi(*Args[1]) != 0);
			}
		}));

	AddCmd(TEXT("tricity.bsmt.dump_status"), TEXT("Write basement runtime status JSON: tricity.bsmt.dump_status <FilePath>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			if (!WeakThis.IsValid() || Args.Num() < 1) { return; }
			WeakThis->DumpStatusJson(Args[0]);
		}));
}

void UTricityBasementSubsystem::UnregisterConsoleCommands()
{
	for (IConsoleObject* Obj : ConsoleCommands)
	{
		if (Obj)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Obj);
		}
	}
	ConsoleCommands.Reset();
}

// =================================================================================================
// ATricityAnimatedDoor
// =================================================================================================

ATricityAnimatedDoor::ATricityAnimatedDoor()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);

	LeafA = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeafA"));
	LeafA->SetupAttachment(Root);
	LeafA->SetMobility(EComponentMobility::Movable);
	LeafA->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	LeafA->SetGenerateOverlapEvents(false);

	LeafB = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeafB"));
	LeafB->SetupAttachment(Root);
	LeafB->SetMobility(EComponentMobility::Movable);
	LeafB->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	LeafB->SetGenerateOverlapEvents(false);

	ProximitySensor = CreateDefaultSubobject<UBoxComponent>(TEXT("ProximitySensor"));
	ProximitySensor->SetupAttachment(Root);
	ProximitySensor->SetMobility(EComponentMobility::Movable);
	ProximitySensor->SetBoxExtent(SensorExtent);
	ProximitySensor->SetRelativeLocation(SensorOffsetLocal);
	ProximitySensor->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	ProximitySensor->SetGenerateOverlapEvents(true);
}

void ATricityAnimatedDoor::ApplyMeshesAndSensor()
{
	if (LeafA)
	{
		if (LeafAMesh && LeafA->GetStaticMesh() != LeafAMesh)
		{
			LeafA->SetStaticMesh(LeafAMesh);
		}
		LeafA->SetVisibility(LeafA->GetStaticMesh() != nullptr);
		LeafA->SetCollisionEnabled(LeafA->GetStaticMesh() != nullptr ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
	if (LeafB)
	{
		if (LeafBMesh && LeafB->GetStaticMesh() != LeafBMesh)
		{
			LeafB->SetStaticMesh(LeafBMesh);
		}
		const bool bHasB = (DoorKind == ETricityDoorKind::SlideBiPart) && (LeafB->GetStaticMesh() != nullptr);
		LeafB->SetVisibility(bHasB);
		LeafB->SetCollisionEnabled(bHasB ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
	if (ProximitySensor)
	{
		ProximitySensor->SetBoxExtent(SensorExtent);
		ProximitySensor->SetRelativeLocation(SensorOffsetLocal);
	}
	ApplyLeafTransforms();
}

void ATricityAnimatedDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyMeshesAndSensor();
}

void ATricityAnimatedDoor::BeginPlay()
{
	Super::BeginPlay();
	ApplyMeshesAndSensor();
	if (UWorld* World = GetWorld())
	{
		if (UTricityBasementSubsystem* Sub = World->GetSubsystem<UTricityBasementSubsystem>())
		{
			Sub->RegisterDoor(this);
		}
	}
}

void ATricityAnimatedDoor::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		if (UTricityBasementSubsystem* Sub = World->GetSubsystem<UTricityBasementSubsystem>())
		{
			Sub->UnregisterDoor(this);
		}
	}
	Super::EndPlay(Reason);
}

void ATricityAnimatedDoor::RequestOpen()
{
	if (bLocked)
	{
		return;
	}
	TargetAlpha = 1.f;
	HoldTimer = AutoCloseDelayS;
}

void ATricityAnimatedDoor::RequestClose()
{
	bForceOpen = false;
	HoldTimer = 0.f;
	TargetAlpha = 0.f;
}

void ATricityAnimatedDoor::SetForceOpen(bool bInForceOpen)
{
	bForceOpen = bInForceOpen;
	if (bForceOpen)
	{
		TargetAlpha = 1.f;
	}
}

bool ATricityAnimatedDoor::HasQualifyingOverlap() const
{
	if (!ProximitySensor)
	{
		return false;
	}
	TArray<AActor*> Over;
	ProximitySensor->GetOverlappingActors(Over, APawn::StaticClass());
	for (AActor* A : Over)
	{
		if (!IsValid(A)) { continue; }
		if (IsVehiclePawn(A))
		{
			if (bAllowVehicles)
			{
				return true;
			}
			continue;
		}
		if (A->IsA<ACharacter>())
		{
			return true;
		}
	}
	return false;
}

bool ATricityAnimatedDoor::IsDoorwayClear() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return true;
	}
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_Pawn);
	if (bAllowVehicles)
	{
		ObjParams.AddObjectTypesToQuery(ECC_Vehicle);
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TricityDoorClear), false, this);
	const FVector BoxCenter = GetActorTransform().TransformPosition(FVector(0.f, 0.f, ClearCheckExtentLocal.Z + 8.f));
	TArray<FOverlapResult> Hits;
	if (World->OverlapMultiByObjectType(Hits, BoxCenter, GetActorQuat(), ObjParams, FCollisionShape::MakeBox(ClearCheckExtentLocal), Params))
	{
		for (const FOverlapResult& H : Hits)
		{
			if (const AActor* HitActor = H.GetActor())
			{
				if (HitActor != this && HitActor->IsA<APawn>())
				{
					return false;
				}
			}
		}
	}
	return true;
}

void ATricityAnimatedDoor::ApplyLeafTransforms()
{
	const float SmoothAlpha = FMath::SmoothStep(0.f, 1.f, OpenAlpha);
	if (DoorKind == ETricityDoorKind::SlideBiPart)
	{
		if (LeafA)
		{
			LeafA->SetRelativeLocationAndRotation(
				LeafABaseLoc + LeafAOpenOffsetLocal * SmoothAlpha,
				LeafABaseRot,
				false, nullptr, ETeleportType::None);
		}
		if (LeafB)
		{
			LeafB->SetRelativeLocationAndRotation(
				LeafBBaseLoc + LeafBOpenOffsetLocal * SmoothAlpha,
				LeafBBaseRot,
				false, nullptr, ETeleportType::None);
		}
	}
	else
	{
		if (LeafA)
		{
			const FRotator Rot = LeafABaseRot + FRotator(
				HingeOpenDeltaRot.Pitch * SmoothAlpha,
				HingeOpenDeltaRot.Yaw * SmoothAlpha,
				HingeOpenDeltaRot.Roll * SmoothAlpha);
			LeafA->SetRelativeLocationAndRotation(LeafABaseLoc, Rot, false, nullptr, ETeleportType::None);
		}
	}
}

void ATricityAnimatedDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bForceOpen)
	{
		TargetAlpha = 1.f;
	}
	else if (!bManagedByElevator && bAutoOpenOnProximity && !bLocked)
	{
		if (HasQualifyingOverlap())
		{
			TargetAlpha = 1.f;
			HoldTimer = AutoCloseDelayS;
		}
		else if (TargetAlpha > 0.5f)
		{
			HoldTimer -= DeltaSeconds;
			if (HoldTimer <= 0.f)
			{
				TargetAlpha = 0.f;
			}
		}
	}

	// Never close while a character/vehicle is occupying the doorway clearance box!
	if (TargetAlpha < OpenAlpha && !IsDoorwayClear())
	{
		++CloseBlockedCount;
		TargetAlpha = 1.f;
		HoldTimer = FMath::Max(HoldTimer, 0.8f);
	}

	const float PrevAlpha = OpenAlpha;
	if (!FMath::IsNearlyEqual(OpenAlpha, TargetAlpha, 0.0005f))
	{
		OpenAlpha = FMath::FInterpConstantTo(OpenAlpha, TargetAlpha, DeltaSeconds, FMath::Max(0.2f, OpenSpeed));
		ApplyLeafTransforms();
	}

	if (!bWasOpenLogged && OpenAlpha >= 0.95f)
	{
		bWasOpenLogged = true;
		++OpenCount;
		if (UTricityBasementSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UTricityBasementSubsystem>() : nullptr)
		{
			Sub->RecordEvent(TEXT("Door"), DoorId, BuildingGroupId, FloorId.ToString(), FloorId.ToString(),
				TEXT(""), TEXT("OPENED"), FString::Printf(TEXT("kind=%s open_count=%d"), DoorKindToString(DoorKind), OpenCount));
		}
	}
	else if (bWasOpenLogged && OpenAlpha <= 0.05f && PrevAlpha > 0.05f)
	{
		bWasOpenLogged = false;
	}
}

// =================================================================================================
// ATricityFloorConnectorPortal
// =================================================================================================

ATricityFloorConnectorPortal::ATricityFloorConnectorPortal()
{
	PrimaryActorTick.bCanEverTick = true;

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	SetRootComponent(Trigger);
	Trigger->SetBoxExtent(TriggerExtent);
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Trigger->SetGenerateOverlapEvents(true);

	PreloadTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("PreloadTrigger"));
	PreloadTrigger->SetupAttachment(Trigger);
	PreloadTrigger->SetBoxExtent(PreloadTriggerExtent);
	PreloadTrigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	PreloadTrigger->SetGenerateOverlapEvents(true);
}

void ATricityFloorConnectorPortal::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (Trigger) { Trigger->SetBoxExtent(TriggerExtent); }
	if (PreloadTrigger) { PreloadTrigger->SetBoxExtent(PreloadTriggerExtent); }
}

void ATricityFloorConnectorPortal::BeginPlay()
{
	Super::BeginPlay();
	if (Trigger)
	{
		Trigger->SetBoxExtent(TriggerExtent);
		Trigger->OnComponentEndOverlap.AddDynamic(this, &ATricityFloorConnectorPortal::OnTriggerEndOverlap);
	}
	if (PreloadTrigger)
	{
		PreloadTrigger->SetBoxExtent(PreloadTriggerExtent);
	}
	if (UTricityBasementSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UTricityBasementSubsystem>() : nullptr)
	{
		Sub->RegisterPortal(this);
	}
}

void ATricityFloorConnectorPortal::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UTricityBasementSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UTricityBasementSubsystem>() : nullptr)
	{
		Sub->UnregisterPortal(this);
	}
	Super::EndPlay(Reason);
}

void ATricityFloorConnectorPortal::SuppressPawn(APawn* Pawn, double CooldownSeconds)
{
	if (Pawn)
	{
		SuppressedUntil.Add(Pawn, FPlatformTime::Seconds() + CooldownSeconds);
	}
}

void ATricityFloorConnectorPortal::ClearSuppression(APawn* Pawn)
{
	if (Pawn)
	{
		SuppressedUntil.Remove(Pawn);
	}
}

void ATricityFloorConnectorPortal::OnTriggerEndOverlap(
	UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (APawn* P = Cast<APawn>(Other))
	{
		// Keep brief minimum cooldown so physics settle never double-fires, then allow immediate re-entry.
		if (double* Until = SuppressedUntil.Find(P))
		{
			const double Now = FPlatformTime::Seconds();
			if (Now >= *Until)
			{
				SuppressedUntil.Remove(P);
			}
		}
	}
}

bool ATricityFloorConnectorPortal::ShouldLogReject(const APawn* Pawn)
{
	const double Now = FPlatformTime::Seconds();
	double* Last = LastRejectLogTime.Find(Pawn);
	if (Last && (Now - *Last) < 0.75)
	{
		return false;
	}
	LastRejectLogTime.Add(Pawn, Now);
	return true;
}

void ATricityFloorConnectorPortal::HandlePreloadOverlaps()
{
	if (!PreloadTrigger || bTargetIsExterior || TargetFloorBuildingId.IsEmpty())
	{
		return;
	}
	UWorld* World = GetWorld();
	UTricityPortalSubsystem* PSub = World ? World->GetSubsystem<UTricityPortalSubsystem>() : nullptr;
	if (!PSub)
	{
		return;
	}
	TArray<AActor*> Over;
	PreloadTrigger->GetOverlappingActors(Over, APawn::StaticClass());
	for (AActor* A : Over)
	{
		APawn* P = Cast<APawn>(A);
		if (P && P->IsPlayerControlled())
		{
			if (ATricityBuildingInterior* TargetInt = PSub->FindInterior(TargetFloorBuildingId))
			{
				if (!TargetInt->IsInteriorRequested() && !TargetInt->IsEntrySafe())
				{
					TargetInt->RequestInteriorNow();
					UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] %s preloading destination %s on approach"),
						*PortalId, *TargetFloorBuildingId);
				}
			}
			break;
		}
	}
}

bool ATricityFloorConnectorPortal::ValidateVehicleDestination(
	const ATricityFloorConnectorPortal* Dest,
	const AWheeledVehiclePawn* Car,
	const FVector& DesiredLoc,
	float ArriveYaw,
	FVector& OutSafeLoc,
	FRotator& OutSafeRot,
	FString& OutReason) const
{
	const UWorld* World = GetWorld();
	if (!World || !Dest || !Car)
	{
		OutReason = TEXT("invalid_args");
		return false;
	}

	FCollisionQueryParams Q(SCENE_QUERY_STAT(TricityVehiclePortalDest), false, Car);
	Q.AddIgnoredActor(this);
	Q.AddIgnoredActor(Dest);

	const FRotator FlatRot(0.f, ArriveYaw, 0.f);
	const FVector Fwd = FlatRot.Vector();
	const FVector Right = FRotationMatrix(FlatRot).GetUnitAxis(EAxis::Y);

	// Sample 4 wheel points + center to prove solid floor collision & measure ramp slope
	const FVector Offsets[5] = {
		FVector::ZeroVector,
		Fwd * 135.f + Right * 75.f,
		Fwd * 135.f - Right * 75.f,
		-Fwd * 135.f + Right * 75.f,
		-Fwd * 135.f - Right * 75.f
	};

	int32 ValidHits = 0;
	double MaxFloorZ = -1e9;
	double FrontZSum = 0.0;
	int32 FrontHits = 0;
	double RearZSum = 0.0;
	int32 RearHits = 0;

	for (int32 i = 0; i < 5; ++i)
	{
		const FVector P = DesiredLoc + Offsets[i];
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, P + FVector(0.f, 0.f, 160.f), P - FVector(0.f, 0.f, 260.f), ECC_Visibility, Q))
		{
			const UPrimitiveComponent* Comp = Hit.GetComponent();
			if (Hit.ImpactNormal.Z >= 0.70f && Comp && Comp->IsCollisionEnabled() && Comp->IsPhysicsStateCreated())
			{
				++ValidHits;
				MaxFloorZ = FMath::Max(MaxFloorZ, (double)Hit.ImpactPoint.Z);
				if (i == 1 || i == 2) { FrontZSum += Hit.ImpactPoint.Z; ++FrontHits; }
				if (i == 3 || i == 4) { RearZSum += Hit.ImpactPoint.Z; ++RearHits; }
			}
		}
	}

	if (ValidHits < 3)
	{
		OutReason = FString::Printf(TEXT("vehicle_floor_not_ready(hits=%d/5)"), ValidHits);
		return false;
	}

	float SlopePitch = 0.f;
	if (FrontHits > 0 && RearHits > 0)
	{
		const double Dz = (FrontZSum / FrontHits) - (RearZSum / RearHits);
		SlopePitch = FMath::Clamp((float)FMath::RadiansToDegrees(FMath::Atan2(Dz, 270.0)), -12.f, 12.f);
	}

	OutSafeLoc = FVector(DesiredLoc.X, DesiredLoc.Y, (float)MaxFloorZ + VehicleFloorZOffset);
	OutSafeRot = FRotator(SlopePitch, ArriveYaw, 0.f);

	// Check vehicle OBB clearance above floor plane
	const FVector BoxCenter = OutSafeLoc + FVector(0.f, 0.f, VehicleHalfExtent.Z + 28.f);
	TArray<FOverlapResult> Overlaps;
	if (World->OverlapMultiByChannel(Overlaps, BoxCenter, OutSafeRot.Quaternion(), ECC_Vehicle, FCollisionShape::MakeBox(VehicleHalfExtent), Q))
	{
		for (const FOverlapResult& Ov : Overlaps)
		{
			if (!Ov.bBlockingHit) { continue; }
			const UPrimitiveComponent* C = Ov.GetComponent();
			if (!C) { continue; }
			// Ignore floor slab strictly below vehicle belly
			const FBoxSphereBounds B = C->Bounds;
			if ((B.Origin.Z + B.BoxExtent.Z) <= (MaxFloorZ + 12.0))
			{
				continue;
			}
			OutReason = FString::Printf(TEXT("vehicle_obb_blocked_by_%s"),
				Ov.GetActor() ? *Ov.GetActor()->GetActorNameOrLabel() : TEXT("unknown"));
			return false;
		}
	}
	return true;
}

bool ATricityFloorConnectorPortal::ValidateCharacterDestination(
	const ATricityFloorConnectorPortal* Dest,
	const ACharacter* Ch,
	const FVector& DesiredLoc,
	FVector& OutSafeLoc,
	FString& OutReason) const
{
	const UWorld* World = GetWorld();
	if (!World || !Dest || !Ch)
	{
		OutReason = TEXT("invalid_args");
		return false;
	}

	float Radius = 42.f;
	float HalfHeight = 88.f;
	if (const UCapsuleComponent* Cap = Ch->GetCapsuleComponent())
	{
		Radius = Cap->GetScaledCapsuleRadius();
		HalfHeight = Cap->GetScaledCapsuleHalfHeight();
	}

	FCollisionQueryParams Q(SCENE_QUERY_STAT(TricityCharPortalDest), false, Ch);
	Q.AddIgnoredActor(this);
	Q.AddIgnoredActor(Dest);

	FHitResult FloorHit;
	if (!World->LineTraceSingleByChannel(FloorHit,
		DesiredLoc + FVector(0.f, 0.f, FMath::Max(80.f, HalfHeight)),
		DesiredLoc - FVector(0.f, 0.f, HalfHeight + 260.f),
		ECC_Visibility, Q))
	{
		OutReason = TEXT("no_floor_collision");
		return false;
	}
	const UPrimitiveComponent* FloorComp = FloorHit.GetComponent();
	if (FloorHit.ImpactNormal.Z < 0.7f || !FloorComp || !FloorComp->IsCollisionEnabled() || !FloorComp->IsPhysicsStateCreated())
	{
		OutReason = TEXT("floor_not_walkable_or_physics_unready");
		return false;
	}

	OutSafeLoc = FVector(DesiredLoc.X, DesiredLoc.Y, FloorHit.ImpactPoint.Z + HalfHeight + 2.5f);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(FMath::Max(10.f, Radius - 1.f), FMath::Max(10.f, HalfHeight - 3.f));
	if (World->OverlapBlockingTestByChannel(OutSafeLoc + FVector(0.f, 0.f, 3.f), FQuat::Identity, ECC_Pawn, Capsule, Q))
	{
		OutReason = TEXT("capsule_blocked");
		return false;
	}
	return true;
}

bool ATricityFloorConnectorPortal::TryTransferPawn(APawn* Pawn)
{
	UWorld* World = GetWorld();
	UTricityBasementSubsystem* BSub = World ? World->GetSubsystem<UTricityBasementSubsystem>() : nullptr;
	UTricityPortalSubsystem* PSub = World ? World->GetSubsystem<UTricityPortalSubsystem>() : nullptr;
	if (!World || !BSub || !PSub || !IsValid(Pawn))
	{
		return false;
	}

	const bool bIsCar = IsVehiclePawn(Pawn);
	if (bIsCar && !bAllowVehicles) { return false; }
	if (!bIsCar && !bAllowPedestrians) { return false; }

	// Fault injection gate
	if (bFaultInjected)
	{
		++RejectedFaultCount;
		if (ShouldLogReject(Pawn))
		{
			BSub->RecordEvent(ConnectorKindToString(ConnectorKind), PortalId, BuildingGroupId,
				SourceFloorId.ToString(), TargetFloorId.ToString(), Pawn->GetName(), TEXT("REJECTED_FAULT"), TEXT("fault_injected"));
			UE_LOG(LogTricityBasement, Warning, TEXT("[TricityBasement] %s REJECTED (fault_injected)"), *PortalId);
		}
		return false;
	}

	// Destination readiness gate
	if (!bTargetIsExterior)
	{
		ATricityBuildingInterior* TargetInt = PSub->FindInterior(TargetFloorBuildingId);
		if (!TargetInt)
		{
			++RejectedNotReadyCount;
			if (ShouldLogReject(Pawn))
			{
				UE_LOG(LogTricityBasement, Warning, TEXT("[TricityBasement] %s REJECTED: missing interior %s"), *PortalId, *TargetFloorBuildingId);
			}
			return false;
		}
		if (!TargetInt->IsEntrySafe())
		{
			TargetInt->RequestInteriorNow();
			++RejectedNotReadyCount;
			if (ShouldLogReject(Pawn))
			{
				UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] %s WAITING: %s state=%s"),
					*PortalId, *TargetFloorBuildingId, ATricityBuildingInterior::GetStateName(TargetInt->GetState()));
			}
			return false;
		}
	}
	else if (!BuildingGroupId.IsEmpty())
	{
		if (ATricityExteriorStreamingSource* Ext = PSub->FindExteriorSource(BuildingGroupId))
		{
			if (!Ext->IsExteriorStreamingCompleted())
			{
				Ext->SetRetain(FName(*FString::Printf(TEXT("ramp_exit_probe_%s"), *Pawn->GetName())), true);
				++RejectedNotReadyCount;
				if (ShouldLogReject(Pawn))
				{
					UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] %s WAITING: exterior %s streaming incomplete"),
						*PortalId, *BuildingGroupId);
				}
				return false;
			}
		}
	}

	ATricityFloorConnectorPortal* Dest = BSub->FindPortal(PairPortalId);
	if (!Dest)
	{
		++RejectedNotReadyCount;
		if (ShouldLogReject(Pawn))
		{
			UE_LOG(LogTricityBasement, Warning, TEXT("[TricityBasement] %s REJECTED: missing pair %s"), *PortalId, *PairPortalId);
		}
		return false;
	}

	const FTransform DestT = Dest->GetActorTransform();
	const FVector DesiredLoc = DestT.TransformPosition(Dest->ArrivalOffsetLocal);
	const float ArriveYaw = Dest->GetActorRotation().Yaw + Dest->ArrivalYawLocal;

	FVector SafeLoc = DesiredLoc;
	FRotator SafeRot(0.f, ArriveYaw, 0.f);
	FString FailReason;

	if (bIsCar)
	{
		AWheeledVehiclePawn* Car = Cast<AWheeledVehiclePawn>(Pawn);
		if (!Car || !ValidateVehicleDestination(Dest, Car, DesiredLoc, ArriveYaw, SafeLoc, SafeRot, FailReason))
		{
			++RejectedBlockedCount;
			if (ShouldLogReject(Pawn))
			{
				BSub->RecordEvent(ConnectorKindToString(ConnectorKind), PortalId, BuildingGroupId,
					SourceFloorId.ToString(), TargetFloorId.ToString(), Pawn->GetName(), TEXT("REJECTED_DEST"), FailReason);
				UE_LOG(LogTricityBasement, Warning, TEXT("[TricityBasement] %s -> %s vehicle REJECTED: %s"),
					*PortalId, *Dest->PortalId, *FailReason);
			}
			return false;
		}
	}
	else
	{
		ACharacter* Ch = Cast<ACharacter>(Pawn);
		if (!Ch || !ValidateCharacterDestination(Dest, Ch, DesiredLoc, SafeLoc, FailReason))
		{
			++RejectedBlockedCount;
			if (ShouldLogReject(Pawn))
			{
				BSub->RecordEvent(ConnectorKindToString(ConnectorKind), PortalId, BuildingGroupId,
					SourceFloorId.ToString(), TargetFloorId.ToString(), Pawn->GetName(), TEXT("REJECTED_DEST"), FailReason);
				UE_LOG(LogTricityBasement, Warning, TEXT("[TricityBasement] %s -> %s character REJECTED: %s"),
					*PortalId, *Dest->PortalId, *FailReason);
			}
			return false;
		}
	}

	// Capture velocity & rotation delta BEFORE relocation
	const FVector PreLoc = Pawn->GetActorLocation();
	const FRotator PreRot = Pawn->GetActorRotation();
	const FQuat DeltaYawQuat = FRotator(0.f, ArriveYaw - PreRot.Yaw, 0.f).Quaternion();
	FVector PreVel = Pawn->GetVelocity();
	if (AWheeledVehiclePawn* Car = Cast<AWheeledVehiclePawn>(Pawn))
	{
		if (USkeletalMeshComponent* Mesh = Car->GetMesh())
		{
			PreVel = Mesh->GetPhysicsLinearVelocity();
		}
	}

	// Retain destination floor & safe return BEFORE relocation
	BSub->NotifyPawnOnFloor(BuildingGroupId, TargetFloorId, TargetFloorBuildingId, Pawn, bTargetIsExterior);
	if (AWheeledVehiclePawn* Car = Cast<AWheeledVehiclePawn>(Pawn))
	{
		if (!bTargetIsExterior && !TargetFloorBuildingId.IsEmpty())
		{
			BSub->RegisterParkedVehicle(BuildingGroupId, TargetFloorId, TargetFloorBuildingId, Car);
		}
		else
		{
			BSub->UnregisterParkedVehicle(Car, TEXT("drove_to_exterior"));
		}
	}

	Dest->SuppressPawn(Pawn, 1.5);
	SuppressPawn(Pawn, 1.0);

	const bool bMoved = Pawn->SetActorLocationAndRotation(SafeLoc, SafeRot, false, nullptr, ETeleportType::TeleportPhysics);
	const float ErrCm = FVector::Dist(Pawn->GetActorLocation(), SafeLoc);
	if (!bMoved || ErrCm > 85.f)
	{
		Dest->ClearSuppression(Pawn);
		Pawn->SetActorLocationAndRotation(PreLoc, PreRot, false, nullptr, ETeleportType::TeleportPhysics);
		++RejectedBlockedCount;
		UE_LOG(LogTricityBasement, Error, TEXT("[TricityBasement] %s -> %s relocation rollback (err=%.1f cm)"),
			*PortalId, *Dest->PortalId, ErrCm);
		return false;
	}

	// Velocity & camera continuity
	if (AController* C = Pawn->GetController())
	{
		const FRotator NewCtrl = (DeltaYawQuat * C->GetControlRotation().Quaternion()).Rotator();
		C->SetControlRotation(FRotator(NewCtrl.Pitch, ArriveYaw, 0.f));
	}

	if (AWheeledVehiclePawn* Car = Cast<AWheeledVehiclePawn>(Pawn))
	{
		if (USkeletalMeshComponent* Mesh = Car->GetMesh())
		{
			const float Speed2D = PreVel.Size2D();
			const float SafeFwdSpeed = FMath::Clamp(Speed2D, 260.f, 750.f);
			const FVector SmoothVel = SafeRot.Vector() * SafeFwdSpeed;
			Mesh->SetPhysicsLinearVelocity(SmoothVel);
			Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		}
	}
	else if (UPawnMovementComponent* Move = Pawn->GetMovementComponent())
	{
		Move->Velocity = DeltaYawQuat.RotateVector(Move->Velocity);
	}

	++TransferCount;
	const FString Detail = FString::Printf(TEXT("from=(%.0f,%.0f,%.0f) to=(%.0f,%.0f,%.0f) veh=%d"),
		PreLoc.X, PreLoc.Y, PreLoc.Z, SafeLoc.X, SafeLoc.Y, SafeLoc.Z, bIsCar ? 1 : 0);
	BSub->RecordEvent(ConnectorKindToString(ConnectorKind), PortalId, BuildingGroupId,
		SourceFloorId.ToString(), TargetFloorId.ToString(), Pawn->GetName(), TEXT("TRANSFERRED"), Detail);
	UE_LOG(LogTricityBasement, Display, TEXT("[TricityBasement] %s -> %s TRANSFERRED %s (%s)"),
		*PortalId, *Dest->PortalId, *Pawn->GetName(), *Detail);
	return true;
}

void ATricityFloorConnectorPortal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority())
	{
		return;
	}

	HandlePreloadOverlaps();

	if (!Trigger)
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();
	for (auto It = SuppressedUntil.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || Now >= It.Value())
		{
			// Only clear expired cooldown once pawn is no longer overlapping Trigger
			APawn* P = It.Key().Get();
			if (!P || !Trigger->IsOverlappingActor(P))
			{
				It.RemoveCurrent();
			}
		}
	}

	TArray<AActor*> Over;
	Trigger->GetOverlappingActors(Over, APawn::StaticClass());
	for (AActor* A : Over)
	{
		APawn* P = Cast<APawn>(A);
		if (!P || !P->IsPlayerControlled())
		{
			continue;
		}
		if (SuppressedUntil.Contains(P))
		{
			continue;
		}
		TryTransferPawn(P);
	}
}

// =================================================================================================
// ATricityElevatorController
// =================================================================================================

ATricityElevatorController::ATricityElevatorController()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ATricityElevatorController::BeginPlay()
{
	Super::BeginPlay();
	if (UTricityBasementSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UTricityBasementSubsystem>() : nullptr)
	{
		Sub->RegisterElevator(this);
	}
}

void ATricityElevatorController::EndPlay(const EEndPlayReason::Type Reason)
{
	ReleaseDestinationReservation();
	if (UTricityBasementSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UTricityBasementSubsystem>() : nullptr)
	{
		Sub->UnregisterElevator(this);
	}
	Super::EndPlay(Reason);
}

const FTricityElevatorFloorStop* ATricityElevatorController::FindStop(FName FloorId) const
{
	for (const FTricityElevatorFloorStop& S : Floors)
	{
		if (S.FloorId == FloorId)
		{
			return &S;
		}
	}
	return nullptr;
}

ATricityAnimatedDoor* ATricityElevatorController::FindShaftDoor(const FTricityElevatorFloorStop* Stop) const
{
	if (!Stop || Stop->ShaftDoorId.IsEmpty())
	{
		return nullptr;
	}
	if (UTricityBasementSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UTricityBasementSubsystem>() : nullptr)
	{
		return Sub->FindDoor(Stop->ShaftDoorId);
	}
	return nullptr;
}

ACharacter* ATricityElevatorController::FindRiderInCab(const FTricityElevatorFloorStop* Stop, bool bAllowLandingProximity) const
{
	if (!Stop || !GetWorld())
	{
		return nullptr;
	}
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ACharacter* Ch = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	if (!IsValid(Ch))
	{
		return nullptr;
	}
	const FVector Local = Stop->CabAnchorWorld.InverseTransformPositionNoScale(Ch->GetActorLocation());
	const FVector Margin = bAllowLandingProximity ? FVector(220.f, 120.f, 60.f) : FVector(25.f, 25.f, 40.f);
	if (FMath::Abs(Local.X) <= (CabInteriorExtent.X + Margin.X) &&
		FMath::Abs(Local.Y) <= (CabInteriorExtent.Y + Margin.Y) &&
		FMath::Abs(Local.Z) <= (CabInteriorExtent.Z + Margin.Z))
	{
		return Ch;
	}
	return nullptr;
}

void ATricityElevatorController::SetState(ETricityElevatorState NewState, const FString& Detail)
{
	if (State == NewState)
	{
		return;
	}
	const ETricityElevatorState OldState = State;
	State = NewState;
	StateEnteredTime = GetWorld() ? GetWorld()->GetTimeSeconds() : FPlatformTime::Seconds();

	const FString Transition = FString::Printf(TEXT("%s->%s %s"),
		UTricityBasementSubsystem::GetElevatorStateName(OldState),
		UTricityBasementSubsystem::GetElevatorStateName(NewState),
		*Detail);
	if (UTricityBasementSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<UTricityBasementSubsystem>() : nullptr)
	{
		Sub->RecordEvent(TEXT("Elevator"), ElevatorId, BuildingGroupId,
			CurrentFloorId.ToString(), TargetFloorId.ToString(),
			ActiveRider.IsValid() ? ActiveRider->GetName() : TEXT("none"),
			UTricityBasementSubsystem::GetElevatorStateName(NewState), Transition);
	}
	UE_LOG(LogTricityBasement, Display, TEXT("[TricityElevator] %s: %s (cur=%s target=%s)"),
		*ElevatorId, *Transition, *CurrentFloorId.ToString(), *TargetFloorId.ToString());
}

void ATricityElevatorController::ReleaseDestinationReservation()
{
	UTricityPortalSubsystem* PSub = GetWorld() ? GetWorld()->GetSubsystem<UTricityPortalSubsystem>() : nullptr;
	if (PSub)
	{
		if (ReservedRequestId != NAME_None && !ReservedFloorBuildingId.IsEmpty())
		{
			if (ATricityBuildingInterior* Int = PSub->FindInterior(ReservedFloorBuildingId))
			{
				Int->RemoveRetainRequest(ReservedRequestId);
			}
		}
		if (!BuildingGroupId.IsEmpty())
		{
			if (ATricityExteriorStreamingSource* Ext = PSub->FindExteriorSource(BuildingGroupId))
			{
				Ext->SetRetain(FName(*FString::Printf(TEXT("elev_ext_%s"), *ElevatorId)), false);
			}
		}
	}
	ReservedRequestId = NAME_None;
	ReservedFloorBuildingId.Empty();
}

void ATricityElevatorController::AbortToSafeOrigin(const FString& Reason)
{
	++FaultAborts;
	ReleaseDestinationReservation();
	SetState(ETricityElevatorState::FaultAbort, Reason);

	if (const FTricityElevatorFloorStop* OrigStop = FindStop(CurrentFloorId))
	{
		if (ATricityAnimatedDoor* Door = FindShaftDoor(OrigStop))
		{
			Door->RequestOpen();
		}
	}
	UE_LOG(LogTricityBasement, Warning, TEXT("[TricityElevator] %s FAULT_ABORT on floor %s: %s (re-opening origin doors)"),
		*ElevatorId, *CurrentFloorId.ToString(), *Reason);
}

bool ATricityElevatorController::CallToFloor(FName RequestedFloorId)
{
	if (!FindStop(RequestedFloorId))
	{
		UE_LOG(LogTricityBasement, Warning, TEXT("[TricityElevator] %s CallToFloor(%s) failed: unknown floor"),
			*ElevatorId, *RequestedFloorId.ToString());
		return false;
	}
	if (State != ETricityElevatorState::Idle && State != ETricityElevatorState::DoorsOpen)
	{
		return false;
	}
	TargetFloorId = RequestedFloorId;
	bCarryingRider = false;
	ActiveRider.Reset();
	SetState(ETricityElevatorState::Called, TEXT("call_button"));
	return true;
}

bool ATricityElevatorController::GoToFloor(FName RequestedFloorId)
{
	const FTricityElevatorFloorStop* DestStop = FindStop(RequestedFloorId);
	const FTricityElevatorFloorStop* OrigStop = FindStop(CurrentFloorId);
	if (!DestStop || !OrigStop)
	{
		UE_LOG(LogTricityBasement, Warning, TEXT("[TricityElevator] %s GoToFloor(%s) failed: unknown floor"),
			*ElevatorId, *RequestedFloorId.ToString());
		return false;
	}
	if (State != ETricityElevatorState::Idle && State != ETricityElevatorState::DoorsOpen)
	{
		return false;
	}
	ACharacter* Rider = FindRiderInCab(OrigStop, true);
	if (!Rider)
	{
		UE_LOG(LogTricityBasement, Warning, TEXT("[TricityElevator] %s GoToFloor(%s) ignored: no player character in/near cab on floor %s"),
			*ElevatorId, *RequestedFloorId.ToString(), *CurrentFloorId.ToString());
		return false;
	}
	TargetFloorId = RequestedFloorId;
	bCarryingRider = true;
	ActiveRider = Rider;
	if (CurrentFloorId == TargetFloorId)
	{
		SetState(ETricityElevatorState::DoorsOpening, TEXT("already_on_floor"));
		return true;
	}
	SetState(ETricityElevatorState::Called, TEXT("cab_destination_select"));
	return true;
}

void ATricityElevatorController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || State == ETricityElevatorState::Idle)
	{
		return;
	}

	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : FPlatformTime::Seconds();
	const double Elapsed = Now - StateEnteredTime;
	const FTricityElevatorFloorStop* OrigStop = FindStop(CurrentFloorId);
	const FTricityElevatorFloorStop* DestStop = FindStop(TargetFloorId);

	switch (State)
	{
	case ETricityElevatorState::Called:
	{
		if (CurrentFloorId == TargetFloorId)
		{
			if (ATricityAnimatedDoor* D = FindShaftDoor(OrigStop))
			{
				D->RequestOpen();
			}
			SetState(ETricityElevatorState::DoorsOpening, TEXT("same_floor_open"));
		}
		else if (bCarryingRider)
		{
			// Ensure origin doors close cleanly before moving
			SetState(ETricityElevatorState::ClosingCheckClear, TEXT("depart_with_rider"));
		}
		else
		{
			// Empty cab dispatch to called floor
			if (ATricityAnimatedDoor* D = FindShaftDoor(OrigStop))
			{
				D->RequestClose();
			}
			SetState(ETricityElevatorState::ClosingCheckClear, TEXT("empty_cab_dispatch"));
		}
		break;
	}

	case ETricityElevatorState::DoorsOpening:
	{
		ATricityAnimatedDoor* D = FindShaftDoor(OrigStop);
		if (!D || D->IsFullyOpen() || Elapsed > 2.0)
		{
			SetState(ETricityElevatorState::DoorsOpen, TEXT("ready_for_boarding"));
		}
		break;
	}

	case ETricityElevatorState::DoorsOpen:
	{
		// Hold doors open when called to current floor for boarding
		if (!bCarryingRider && Elapsed >= FMath::Max(DoorHoldSeconds, 3.0f))
		{
			SetState(ETricityElevatorState::Idle, TEXT("boarding_hold_complete"));
		}
		else if (bCarryingRider && Elapsed >= DoorHoldSeconds)
		{
			SetState(ETricityElevatorState::ClosingCheckClear, TEXT("hold_done"));
		}
		break;
	}

	case ETricityElevatorState::ClosingCheckClear:
	{
		ATricityAnimatedDoor* D = FindShaftDoor(OrigStop);
		if (D)
		{
			if (!D->IsDoorwayClear())
			{
				// Never crush a rider in the doorway! Hold open until clear (or abort after 6s)
				D->RequestOpen();
				if (Elapsed > 6.0)
				{
					AbortToSafeOrigin(TEXT("doorway_obstructed_timeout"));
				}
				break;
			}
			D->RequestClose();
			if (!D->IsFullyClosed() && Elapsed < 3.0)
			{
				break;
			}
		}
		// Re-verify rider if carrying
		if (bCarryingRider && !ActiveRider.IsValid())
		{
			ActiveRider = FindRiderInCab(OrigStop, true);
		}
		SetState(ETricityElevatorState::ReservingDestination, TEXT("doors_closed_clear"));
		break;
	}

	case ETricityElevatorState::ReservingDestination:
	{
		if (!DestStop)
		{
			AbortToSafeOrigin(TEXT("missing_dest_stop"));
			break;
		}
		UTricityPortalSubsystem* PSub = GetWorld()->GetSubsystem<UTricityPortalSubsystem>();
		if (!PSub)
		{
			AbortToSafeOrigin(TEXT("missing_portal_subsystem"));
			break;
		}
		if (!DestStop->FloorBuildingId.IsEmpty())
		{
			ATricityBuildingInterior* DestInt = PSub->FindInterior(DestStop->FloorBuildingId);
			if (!DestInt)
			{
				AbortToSafeOrigin(FString::Printf(TEXT("missing_interior_%s"), *DestStop->FloorBuildingId));
				break;
			}
			ReservedFloorBuildingId = DestStop->FloorBuildingId;
			ReservedRequestId = FName(*FString::Printf(TEXT("elev_res_%s_%s"), *ElevatorId, *DestStop->FloorId.ToString()));
			DestInt->AddRetainRequest(ReservedRequestId);
			DestInt->RequestInteriorNow();
		}
		if (DestStop->bIsExteriorFloor && !BuildingGroupId.IsEmpty())
		{
			if (ATricityExteriorStreamingSource* Ext = PSub->FindExteriorSource(BuildingGroupId))
			{
				Ext->SetRetain(FName(*FString::Printf(TEXT("elev_ext_%s"), *ElevatorId)), true);
			}
		}
		SetState(ETricityElevatorState::WaitingReady, FString::Printf(TEXT("reserved=%s"), *DestStop->FloorBuildingId));
		break;
	}

	case ETricityElevatorState::WaitingReady:
	{
		if (bFaultInjectTimeout)
		{
			if (Elapsed >= FMath::Min(1.2f, LoadTimeoutSeconds))
			{
				AbortToSafeOrigin(TEXT("injected_load_timeout"));
			}
			break;
		}
		if (Elapsed > LoadTimeoutSeconds)
		{
			AbortToSafeOrigin(TEXT("destination_load_timeout"));
			break;
		}
		if (Elapsed < TravelTimeSeconds)
		{
			break;
		}

		UTricityPortalSubsystem* PSub = GetWorld()->GetSubsystem<UTricityPortalSubsystem>();
		bool bReady = true;
		if (DestStop && !DestStop->FloorBuildingId.IsEmpty() && PSub)
		{
			ATricityBuildingInterior* DestInt = PSub->FindInterior(DestStop->FloorBuildingId);
			bReady = (DestInt && DestInt->IsEntrySafe());
		}
		if (bReady && DestStop && DestStop->bIsExteriorFloor && PSub && !BuildingGroupId.IsEmpty())
		{
			if (ATricityExteriorStreamingSource* Ext = PSub->FindExteriorSource(BuildingGroupId))
			{
				bReady = Ext->IsExteriorStreamingCompleted();
			}
		}
		if (bReady)
		{
			SetState(ETricityElevatorState::Transitioning, TEXT("dest_collision_ready"));
		}
		break;
	}

	case ETricityElevatorState::Transitioning:
	{
		if (!DestStop || !OrigStop)
		{
			AbortToSafeOrigin(TEXT("invalid_stops_at_transition"));
			break;
		}

		if (bCarryingRider && ActiveRider.IsValid())
		{
			ACharacter* Rider = ActiveRider.Get();
			float Radius = 42.f;
			float HalfHeight = 88.f;
			if (const UCapsuleComponent* Cap = Rider->GetCapsuleComponent())
			{
				Radius = Cap->GetScaledCapsuleRadius();
				HalfHeight = Cap->GetScaledCapsuleHalfHeight();
			}

			// Compute rider local offset inside origin cab (clamped safely inside cab interior)
			FVector RelPos = OrigStop->CabAnchorWorld.InverseTransformPositionNoScale(Rider->GetActorLocation());
			RelPos.X = FMath::Clamp(RelPos.X, -55.f, 55.f);
			RelPos.Y = FMath::Clamp(RelPos.Y, -55.f, 55.f);
			RelPos.Z = 0.f;

			const FVector DesiredLoc = DestStop->CabAnchorWorld.TransformPositionNoScale(RelPos);
			const float DestOutYaw = DestStop->CabAnchorWorld.Rotator().Yaw;

			// Validate destination cab floor & capsule clearance BEFORE moving!
			FCollisionQueryParams Q(SCENE_QUERY_STAT(TricityElevDest), false, Rider);
			FHitResult FloorHit;
			const bool bHasFloor = GetWorld()->LineTraceSingleByChannel(
				FloorHit,
				DesiredLoc + FVector(0.f, 0.f, 150.f),
				DesiredLoc - FVector(0.f, 0.f, 220.f),
				ECC_Visibility, Q);
			if (!bHasFloor || FloorHit.ImpactNormal.Z < 0.7f || !FloorHit.GetComponent() || !FloorHit.GetComponent()->IsPhysicsStateCreated())
			{
				AbortToSafeOrigin(TEXT("dest_cab_no_floor_collision"));
				break;
			}

			const FVector SafeLoc(DesiredLoc.X, DesiredLoc.Y, FloorHit.ImpactPoint.Z + HalfHeight + 2.5f);
			const FCollisionShape CapShape = FCollisionShape::MakeCapsule(FMath::Max(10.f, Radius - 1.f), FMath::Max(10.f, HalfHeight - 3.f));
			if (GetWorld()->OverlapBlockingTestByChannel(SafeLoc + FVector(0.f, 0.f, 3.f), FQuat::Identity, ECC_Pawn, CapShape, Q))
			{
				AbortToSafeOrigin(TEXT("dest_cab_capsule_blocked"));
				break;
			}

			// Retain new floor & safe-return before relocation
			if (UTricityBasementSubsystem* BSub = GetWorld()->GetSubsystem<UTricityBasementSubsystem>())
			{
				BSub->NotifyPawnOnFloor(BuildingGroupId, DestStop->FloorId, DestStop->FloorBuildingId, Rider, DestStop->bIsExteriorFloor);
			}

			const FVector PreLoc = Rider->GetActorLocation();
			const FRotator PreRot = Rider->GetActorRotation();
			const FRotator DestRot(0.f, DestOutYaw, 0.f);
			const bool bMoved = Rider->SetActorLocationAndRotation(SafeLoc, DestRot, false, nullptr, ETeleportType::TeleportPhysics);
			if (!bMoved || FVector::Dist(Rider->GetActorLocation(), SafeLoc) > 50.f)
			{
				Rider->SetActorLocationAndRotation(PreLoc, PreRot, false, nullptr, ETeleportType::TeleportPhysics);
				AbortToSafeOrigin(TEXT("rider_relocation_failed"));
				break;
			}
			if (AController* C = Rider->GetController())
			{
				C->SetControlRotation(DestRot);
			}
			if (UPawnMovementComponent* Move = Rider->GetMovementComponent())
			{
				Move->StopMovementImmediately();
			}
		}

		CurrentFloorId = TargetFloorId;
		++CompletedTrips;
		ReleaseDestinationReservation();

		if (ATricityAnimatedDoor* DestDoor = FindShaftDoor(DestStop))
		{
			DestDoor->RequestOpen();
		}
		SetState(ETricityElevatorState::DoorsOpeningAtDest, FString::Printf(TEXT("arrived_%s"), *CurrentFloorId.ToString()));
		break;
	}

	case ETricityElevatorState::DoorsOpeningAtDest:
	{
		ATricityAnimatedDoor* DestDoor = FindShaftDoor(FindStop(CurrentFloorId));
		if (!DestDoor || DestDoor->IsFullyOpen() || Elapsed > 2.2)
		{
			bCarryingRider = false;
			ActiveRider.Reset();
			TargetFloorId = NAME_None;
			SetState(ETricityElevatorState::Idle, TEXT("trip_complete"));
		}
		break;
	}

	case ETricityElevatorState::FaultAbort:
	{
		ATricityAnimatedDoor* OrigDoor = FindShaftDoor(FindStop(CurrentFloorId));
		if (!OrigDoor || OrigDoor->IsFullyOpen() || Elapsed > 2.0)
		{
			bCarryingRider = false;
			ActiveRider.Reset();
			TargetFloorId = NAME_None;
			SetState(ETricityElevatorState::Idle, TEXT("fault_recovered_origin_doors_open"));
		}
		break;
	}

	default:
		break;
	}
}
