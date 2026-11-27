#include "TricityGameInstance.h"
#include "TricityNetworkModule.h"
#include "TricityInventoryComponent.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

void UTricityPersistenceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	IFileManager::Get().MakeDirectory(*GetPersistenceDirectory(), true);
	FString CustomUrl;
	if (FParse::Value(FCommandLine::Get(), TEXT("-TricityGatewayUrl="), CustomUrl) && !CustomUrl.IsEmpty())
	{
		GatewayBaseUrl = CustomUrl;
		bGatewayPushEnabled = true;
	}
}

FString UTricityPersistenceSubsystem::GetPersistenceDirectory() const
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TricityPersistence"));
}

FString UTricityPersistenceSubsystem::MakeJsonPathForPlayer(const FString& PlayerId) const
{
	FString SafeId = PlayerId;
	SafeId.ReplaceInline(TEXT("/"), TEXT("_"));
	SafeId.ReplaceInline(TEXT("\\"), TEXT("_"));
	SafeId.ReplaceInline(TEXT(":"), TEXT("_"));
	if (SafeId.IsEmpty()) SafeId = TEXT("plr_default");
	return FPaths::Combine(GetPersistenceDirectory(), SafeId + TEXT(".json"));
}

bool UTricityPersistenceSubsystem::HasSavedPlayerRecord(const FString& PlayerId) const
{
	return FPaths::FileExists(MakeJsonPathForPlayer(PlayerId));
}

bool UTricityPersistenceSubsystem::SavePlayerRecord(const FTricityPlayerPersistenceRecord& Record)
{
	if (Record.PlayerId.IsEmpty()) return false;

	// 1. Write native Unreal USaveGame slot
	if (UTricitySaveGame* SaveObj = Cast<UTricitySaveGame>(UGameplayStatics::CreateSaveGameObject(UTricitySaveGame::StaticClass())))
	{
		SaveObj->SchemaVersion = 2;
		SaveObj->PlayerIdentity.PlayerId = Record.PlayerId;
		SaveObj->PlayerIdentity.Handle = Record.Handle;
		SaveObj->PlayerIdentity.DisplayName = Record.DisplayName;
		SaveObj->ActiveRegionId = Record.ActiveRegionId;
		SaveObj->PlayerLocationEnuM = FVector(Record.LastWorldLocationCm.X * 0.01, -Record.LastWorldLocationCm.Y * 0.01, Record.LastWorldLocationCm.Z * 0.01);
		SaveObj->PlayerYawDeg = Record.LastYawDeg;
		SaveObj->InventorySlots = Record.InventorySlots;
		UGameplayStatics::SaveGameToSlot(SaveObj, TEXT("Tricity_") + Record.PlayerId, 0);
	}

	// 2. Write portable JSON snapshot (readable by Go TricityGateway & automated tests)
	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schema_version"), 2);
	Root->SetStringField(TEXT("player_id"), Record.PlayerId);
	Root->SetStringField(TEXT("handle"), Record.Handle);
	Root->SetStringField(TEXT("display_name"), Record.DisplayName);
	Root->SetNumberField(TEXT("level"), Record.Level);
	Root->SetNumberField(TEXT("currency_inr"), Record.CurrencyINR);
	Root->SetNumberField(TEXT("reputation"), Record.Reputation);
	Root->SetStringField(TEXT("active_region_id"), Record.ActiveRegionId.ToString());
	Root->SetNumberField(TEXT("loc_x_cm"), Record.LastWorldLocationCm.X);
	Root->SetNumberField(TEXT("loc_y_cm"), Record.LastWorldLocationCm.Y);
	Root->SetNumberField(TEXT("loc_z_cm"), Record.LastWorldLocationCm.Z);
	Root->SetNumberField(TEXT("yaw_deg"), Record.LastYawDeg);
	Root->SetStringField(TEXT("owned_vehicle_id"), Record.OwnedVehicleId);
	Root->SetStringField(TEXT("accommodation_id"), Record.AccommodationId);
	Root->SetStringField(TEXT("saved_utc"), FDateTime::UtcNow().ToIso8601());

	TArray<TSharedPtr<FJsonValue>> SlotsArr;
	for (const auto& S : Record.InventorySlots)
	{
		TSharedPtr<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetNumberField(TEXT("uid"), static_cast<double>(S.InstanceUid));
		Obj->SetStringField(TEXT("item_id"), S.ItemId.ToString());
		Obj->SetNumberField(TEXT("qty"), S.Quantity);
		Obj->SetNumberField(TEXT("durability"), S.Durability);
		Obj->SetNumberField(TEXT("slot"), S.SlotIndex);
		Obj->SetStringField(TEXT("equip_slot"), S.EquippedSlot.IsNone() ? TEXT("") : S.EquippedSlot.ToString());
		SlotsArr.Add(MakeShared<FJsonValueObject>(Obj));
	}
	Root->SetArrayField(TEXT("inventory_slots"), SlotsArr);

	FString JsonStr;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&JsonStr);
	FJsonSerializer::Serialize(Root.ToSharedRef(), Writer);

	const FString FilePath = MakeJsonPathForPlayer(Record.PlayerId);
	const bool bSaved = FFileHelper::SaveStringToFile(JsonStr, *FilePath);
	UE_LOG(LogTricityNet, Log, TEXT("Persistence SavePlayerRecord(%s): slots=%d ok=%d path=%s"),
		*Record.PlayerId, Record.InventorySlots.Num(), bSaved ? 1 : 0, *FilePath);

	if (bGatewayPushEnabled)
	{
		PushSnapshotToGatewayAsync(Record);
	}
	return bSaved;
}

bool UTricityPersistenceSubsystem::LoadPlayerRecord(const FString& PlayerId, FTricityPlayerPersistenceRecord& OutRecord)
{
	FString JsonStr;
	const FString FilePath = MakeJsonPathForPlayer(PlayerId);
	if (!FFileHelper::LoadFileToString(JsonStr, *FilePath))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonStr), Root) || !Root.IsValid())
	{
		return false;
	}
	OutRecord = FTricityPlayerPersistenceRecord{};
	OutRecord.PlayerId = Root->GetStringField(TEXT("player_id"));
	OutRecord.Handle = Root->GetStringField(TEXT("handle"));
	OutRecord.DisplayName = Root->GetStringField(TEXT("display_name"));
	OutRecord.Level = Root->GetIntegerField(TEXT("level"));
	OutRecord.CurrencyINR = Root->GetIntegerField(TEXT("currency_inr"));
	OutRecord.Reputation = Root->GetIntegerField(TEXT("reputation"));
	OutRecord.ActiveRegionId = FName(*Root->GetStringField(TEXT("active_region_id")));
	OutRecord.LastWorldLocationCm = FVector(
		Root->GetNumberField(TEXT("loc_x_cm")),
		Root->GetNumberField(TEXT("loc_y_cm")),
		Root->GetNumberField(TEXT("loc_z_cm")));
	OutRecord.LastYawDeg = static_cast<float>(Root->GetNumberField(TEXT("yaw_deg")));
	OutRecord.OwnedVehicleId = Root->GetStringField(TEXT("owned_vehicle_id"));
	OutRecord.AccommodationId = Root->GetStringField(TEXT("accommodation_id"));
	OutRecord.SavedUtc = Root->GetStringField(TEXT("saved_utc"));

	const TArray<TSharedPtr<FJsonValue>>* SlotsArr = nullptr;
	if (Root->TryGetArrayField(TEXT("inventory_slots"), SlotsArr) && SlotsArr)
	{
		for (const auto& V : *SlotsArr)
		{
			const auto Obj = V->AsObject();
			if (!Obj.IsValid()) continue;
			FTricitySavedInventorySlot S;
			S.InstanceUid = static_cast<int64>(Obj->GetNumberField(TEXT("uid")));
			S.ItemId = FName(*Obj->GetStringField(TEXT("item_id")));
			S.Quantity = Obj->GetIntegerField(TEXT("qty"));
			S.Durability = static_cast<float>(Obj->GetNumberField(TEXT("durability")));
			S.SlotIndex = Obj->GetIntegerField(TEXT("slot"));
			const FString Eq = Obj->GetStringField(TEXT("equip_slot"));
			S.EquippedSlot = Eq.IsEmpty() ? NAME_None : FName(*Eq);
			OutRecord.InventorySlots.Add(S);
		}
	}
	return true;
}

bool UTricityPersistenceSubsystem::SavePlayerInventoryNow(const FString& PlayerId, const FString& DisplayName, const UTricityInventoryComponent* Inventory, const FVector& WorldLocCm, float YawDeg)
{
	FTricityPlayerPersistenceRecord Rec;
	LoadPlayerRecord(PlayerId, Rec);
	Rec.PlayerId = PlayerId;
	if (Rec.Handle.IsEmpty()) Rec.Handle = TEXT("@") + PlayerId;
	Rec.DisplayName = DisplayName.IsEmpty() ? PlayerId : DisplayName;
	Rec.LastWorldLocationCm = WorldLocCm;
	Rec.LastYawDeg = YawDeg;
	if (Inventory)
	{
		Inventory->ExportSaveData(Rec.InventorySlots);
	}
	return SavePlayerRecord(Rec);
}

bool UTricityPersistenceSubsystem::RestorePlayerInventory(const FString& PlayerId, UTricityInventoryComponent* Inventory, FTricityPlayerPersistenceRecord& OutRecord)
{
	if (!LoadPlayerRecord(PlayerId, OutRecord)) return false;
	if (Inventory && OutRecord.InventorySlots.Num() > 0)
	{
		return Inventory->ImportSaveData(OutRecord.InventorySlots);
	}
	return true;
}

void UTricityPersistenceSubsystem::PushSnapshotToGatewayAsync(const FTricityPlayerPersistenceRecord& Record)
{
	if (GatewayBaseUrl.IsEmpty() || Record.PlayerId.IsEmpty()) return;
	FString JsonStr;
	if (!FFileHelper::LoadFileToString(JsonStr, *MakeJsonPathForPlayer(Record.PlayerId))) return;

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(FString::Printf(TEXT("%s/v1/players/%s/snapshot"), *GatewayBaseUrl, *Record.PlayerId));
	Req->SetVerb(TEXT("PUT"));
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Req->SetHeader(TEXT("X-Tricity-Authority"), TEXT("unreal-sim-server"));
	Req->SetContentAsString(JsonStr);
	Req->OnProcessRequestComplete().BindLambda([PlayerId = Record.PlayerId](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
	{
		UE_LOG(LogTricityNet, Log, TEXT("Gateway snapshot sync (%s): ok=%d code=%d"),
			*PlayerId, bOk ? 1 : 0, Resp.IsValid() ? Resp->GetResponseCode() : 0);
	});
	Req->ProcessRequest();
}

void UTricityGameInstance::Init()
{
	Super::Init();
	UE_LOG(LogTricityNet, Log, TEXT("UTricityGameInstance::Init [%s]"), *BuildVersionString);
}

void UTricityGameInstance::Shutdown()
{
	UE_LOG(LogTricityNet, Log, TEXT("UTricityGameInstance::Shutdown graceful cleanup."));
	Super::Shutdown();
}
