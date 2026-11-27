#pragma once
#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricitySaveGame.h"
#include "TricityGameInstance.generated.h"

class UTricityInventoryComponent;

USTRUCT(BlueprintType)
struct TRICITYNETWORK_API FTricityPlayerPersistenceRecord
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FString PlayerId;
	UPROPERTY(BlueprintReadWrite) FString Handle;
	UPROPERTY(BlueprintReadWrite) FString DisplayName;
	UPROPERTY(BlueprintReadWrite) int32 Level = 1;
	UPROPERTY(BlueprintReadWrite) int32 CurrencyINR = 25000;
	UPROPERTY(BlueprintReadWrite) int32 Reputation = 100;
	UPROPERTY(BlueprintReadWrite) FName ActiveRegionId = TEXT("mohali_82a_amity");
	UPROPERTY(BlueprintReadWrite) FVector LastWorldLocationCm = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite) float LastYawDeg = 0.0f;
	UPROPERTY(BlueprintReadWrite) FString OwnedVehicleId = TEXT("veh_sports_01");
	UPROPERTY(BlueprintReadWrite) FString AccommodationId = TEXT("pg_sec82a_room101");
	UPROPERTY(BlueprintReadWrite) TArray<FTricitySavedInventorySlot> InventorySlots;
	UPROPERTY(BlueprintReadWrite) FString SavedUtc;
};

/**
 * Authoritative server persistence subsystem:
 * - Saves/restores local USaveGame + JSON snapshots under Saved/TricityPersistence/<PlayerId>.json
 * - Supports optional async HTTP sync to TricityGateway (/v1/players/{id}/snapshot)
 * - Unreal Server remains SOLE active gameplay authority (no competing inventory authority).
 */
UCLASS()
class TRICITYNETWORK_API UTricityPersistenceSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Persistence")
	bool SavePlayerRecord(const FTricityPlayerPersistenceRecord& Record);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Persistence")
	bool LoadPlayerRecord(const FString& PlayerId, FTricityPlayerPersistenceRecord& OutRecord);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Persistence")
	bool SavePlayerInventoryNow(const FString& PlayerId, const FString& DisplayName, const UTricityInventoryComponent* Inventory, const FVector& WorldLocCm, float YawDeg);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Persistence")
	bool RestorePlayerInventory(const FString& PlayerId, UTricityInventoryComponent* Inventory, FTricityPlayerPersistenceRecord& OutRecord);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Persistence")
	void PushSnapshotToGatewayAsync(const FTricityPlayerPersistenceRecord& Record);

	UFUNCTION(BlueprintPure, Category = "Tricity|Persistence")
	FString GetPersistenceDirectory() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Persistence")
	FString GetGatewayBaseUrl() const { return GatewayBaseUrl; }

	UFUNCTION(BlueprintCallable, Category = "Tricity|Persistence")
	void SetGatewayBaseUrl(const FString& NewUrl) { GatewayBaseUrl = NewUrl; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Persistence")
	bool HasSavedPlayerRecord(const FString& PlayerId) const;

private:
	FString MakeJsonPathForPlayer(const FString& PlayerId) const;
	FString GatewayBaseUrl = TEXT("http://127.0.0.1:8080");
	bool bGatewayPushEnabled = false;
};

/** Optional dedicated Tricity GameInstance (subsystems also work automatically with legacy GameInstances). */
UCLASS()
class TRICITYNETWORK_API UTricityGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void Shutdown() override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Build")
	FString BuildVersionString = TEXT("TRICITY ALPHA 0.3E");
};
