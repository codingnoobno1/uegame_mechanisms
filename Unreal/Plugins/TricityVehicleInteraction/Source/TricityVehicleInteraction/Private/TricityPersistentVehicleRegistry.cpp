// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityPersistentVehicleRegistry.h"
#include "Components/WorldPartitionStreamingSourceComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/UnrealType.h"

FGuid UTricityPersistentVehicleRegistrySubsystem::RegisterVehicleActor(
	AActor* VehicleActor, FName PreferredTagId, const FString& OwnerPlayerId)
{
	if (!VehicleActor)
	{
		return FGuid();
	}

	// Return existing stable ID if already registered (never duplicate!)
	for (const auto& KV : RecordsById)
	{
		if (KV.Value.VehicleActor.Get() == VehicleActor)
		{
			return KV.Key;
		}
	}

	FTricityPersistentVehicleRecord Rec;
	Rec.PersistentVehicleId = FGuid::NewGuid();
	Rec.VehicleTagId = PreferredTagId.IsNone() ? VehicleActor->GetFName() : PreferredTagId;
	Rec.VehicleActor = VehicleActor;
	Rec.ParkedWorldTransform = VehicleActor->GetActorTransform();
	Rec.OwnerPlayerId = OwnerPlayerId;
	Rec.bIsParked = true;
	RecordsById.Add(Rec.PersistentVehicleId, Rec);

	UE_LOG(LogTricityVehicleInteract, Log,
		TEXT("[InteriorContract] Registered persistent vehicle %s (Id=%s) at (%.1f, %.1f, %.1f)"),
		*Rec.VehicleTagId.ToString(), *Rec.PersistentVehicleId.ToString(),
		Rec.ParkedWorldTransform.GetLocation().X, Rec.ParkedWorldTransform.GetLocation().Y, Rec.ParkedWorldTransform.GetLocation().Z);

	return Rec.PersistentVehicleId;
}

void UTricityPersistentVehicleRegistrySubsystem::UnregisterVehicle(FGuid PersistentVehicleId)
{
	if (FTricityPersistentVehicleRecord* Rec = RecordsById.Find(PersistentVehicleId))
	{
		ApplyExteriorRetentionToVehicle(*Rec, false, Rec->AssociatedBuildingId);
		RecordsById.Remove(PersistentVehicleId);
	}
}

void UTricityPersistentVehicleRegistrySubsystem::UpdateVehicleRuntimeState(
	FGuid PersistentVehicleId,
	const FTransform& WorldTransform,
	bool bParked,
	bool bEngineRunning,
	ETricityHeadlightMode Headlights,
	ETricityIndicatorMode Indicators,
	float Fuel01,
	float Health01,
	bool bDestroyed)
{
	if (FTricityPersistentVehicleRecord* Rec = RecordsById.Find(PersistentVehicleId))
	{
		Rec->ParkedWorldTransform = WorldTransform;
		Rec->bIsParked = bParked;
		Rec->bEngineRunning = bEngineRunning;
		Rec->HeadlightMode = Headlights;
		Rec->IndicatorMode = Indicators;
		Rec->FuelNormalized = FMath::Clamp(Fuel01, 0.0f, 1.0f);
		Rec->HealthNormalized = FMath::Clamp(Health01, 0.0f, 1.0f);
		Rec->bIsDestroyed = bDestroyed;
	}
}

bool UTricityPersistentVehicleRegistrySubsystem::NotifyPlayerEnteredBuildingInterior(const FTricityInteriorPlayerHandoff& Handoff)
{
	ActiveInteriorHandoffsByPlayer.Add(Handoff.PlayerId, Handoff);

	FTricityPersistentVehicleRecord* TargetRec = nullptr;
	if (Handoff.ParkedVehicleId.IsValid())
	{
		TargetRec = RecordsById.Find(Handoff.ParkedVehicleId);
	}
	if (!TargetRec && !Handoff.PlayerId.IsEmpty())
	{
		for (auto& KV : RecordsById)
		{
			if (KV.Value.OwnerPlayerId == Handoff.PlayerId && KV.Value.VehicleActor.IsValid())
			{
				TargetRec = &KV.Value;
				break;
			}
		}
	}
	if (!TargetRec)
	{
		// Fallback to any single live player vehicle parked in the world
		for (auto& KV : RecordsById)
		{
			if (KV.Value.VehicleActor.IsValid() && !KV.Value.bIsDestroyed)
			{
				TargetRec = &KV.Value;
				break;
			}
		}
	}

	if (TargetRec)
	{
		TargetRec->AssociatedBuildingId = Handoff.BuildingId;
		TargetRec->ParkingPortalId = Handoff.EntranceId;
		TargetRec->ActiveMissionRetainId = Handoff.ActiveMissionId;
		if (AActor* Veh = TargetRec->VehicleActor.Get())
		{
			TargetRec->ParkedWorldTransform = Veh->GetActorTransform();
		}
		ApplyExteriorRetentionToVehicle(*TargetRec, true, Handoff.BuildingId);
		return true;
	}
	return false;
}

bool UTricityPersistentVehicleRegistrySubsystem::NotifyPlayerExitedBuildingInterior(
	const FString& PlayerId, const FString& BuildingId)
{
	FTricityInteriorPlayerHandoff Handoff;
	if (ActiveInteriorHandoffsByPlayer.RemoveAndCopyValue(PlayerId, Handoff))
	{
		if (FTricityPersistentVehicleRecord* Rec = RecordsById.Find(Handoff.ParkedVehicleId))
		{
			ApplyExteriorRetentionToVehicle(*Rec, false, BuildingId);
			Rec->AssociatedBuildingId.Empty();
			return true;
		}
	}
	for (auto& KV : RecordsById)
	{
		if (KV.Value.AssociatedBuildingId == BuildingId && KV.Value.bExteriorStreamingRetained)
		{
			ApplyExteriorRetentionToVehicle(KV.Value, false, BuildingId);
			KV.Value.AssociatedBuildingId.Empty();
			return true;
		}
	}
	return false;
}

void UTricityPersistentVehicleRegistrySubsystem::ApplyExteriorRetentionToVehicle(
	FTricityPersistentVehicleRecord& Record, bool bRetain, const FString& BuildingId)
{
	Record.bExteriorStreamingRetained = bRetain;

	// 1) Toggle the parked vehicle's own WorldPartitionStreamingSourceComponent so the road & vehicle cell NEVER unload
	//    while the player is inside an expanded MODE B interior looking out through ATricityPortalWindow.
	if (AActor* Veh = Record.VehicleActor.Get())
	{
		if (UWorldPartitionStreamingSourceComponent* Src = Veh->FindComponentByClass<UWorldPartitionStreamingSourceComponent>())
		{
			if (bRetain)
			{
				Src->EnableStreamingSource();
			}
			else
			{
				Src->DisableStreamingSource();
			}
		}
	}

	// 2) Loosely notify Claude's ATricityExteriorStreamingSource for BuildingId via UFunction reflection
	//    (ZERO compile-time dependency and ZERO modifications to Claude's TricityPortal.h!).
	if (UWorld* World = GetWorld(); World && !BuildingId.IsEmpty())
	{
		const FName RetainTag = *FString::Printf(TEXT("ParkedVeh_%s"), *Record.VehicleTagId.ToString());
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Act = *It;
			if (!Act || !Act->GetClass()->GetName().Contains(TEXT("TricityExteriorStreamingSource")))
			{
				continue;
			}
			if (FStrProperty* BProp = FindFProperty<FStrProperty>(Act->GetClass(), TEXT("BuildingId")))
			{
				const FString ActBid = BProp->GetPropertyValue_InContainer(Act);
				if (ActBid == BuildingId)
				{
					if (UFunction* SetRetainFn = Act->FindFunction(TEXT("SetRetain")))
					{
						struct FSetRetainParams { FName RequestId; bool bRetainParam; };
						FSetRetainParams Params{ RetainTag, bRetain };
						Act->ProcessEvent(SetRetainFn, &Params);
					}
				}
			}
		}
	}

	OnVehicleRetentionChanged.Broadcast(Record.PersistentVehicleId, bRetain);
}

bool UTricityPersistentVehicleRegistrySubsystem::FindVehicleRecordById(
	FGuid PersistentVehicleId, FTricityPersistentVehicleRecord& OutRecord) const
{
	if (const FTricityPersistentVehicleRecord* Found = RecordsById.Find(PersistentVehicleId))
	{
		OutRecord = *Found;
		return true;
	}
	return false;
}

bool UTricityPersistentVehicleRegistrySubsystem::FindVehicleRecordForActor(
	const AActor* VehicleActor, FTricityPersistentVehicleRecord& OutRecord) const
{
	for (const auto& KV : RecordsById)
	{
		if (KV.Value.VehicleActor.Get() == VehicleActor)
		{
			OutRecord = KV.Value;
			return true;
		}
	}
	return false;
}

TArray<FTricityPersistentVehicleRecord> UTricityPersistentVehicleRegistrySubsystem::GetAllPersistentVehicles() const
{
	TArray<FTricityPersistentVehicleRecord> Out;
	RecordsById.GenerateValueArray(Out);
	return Out;
}

int32 UTricityPersistentVehicleRegistrySubsystem::GetRetainedExteriorVehicleCount() const
{
	int32 Count = 0;
	for (const auto& KV : RecordsById)
	{
		if (KV.Value.bExteriorStreamingRetained && KV.Value.VehicleActor.IsValid())
		{
			Count++;
		}
	}
	return Count;
}
