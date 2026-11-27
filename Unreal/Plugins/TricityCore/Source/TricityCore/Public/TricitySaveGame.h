#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "TricityCoreTypes.h"
#include "TricitySaveGame.generated.h"

USTRUCT(BlueprintType)
struct TRICITYCORE_API FTricitySavedInventorySlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) int64 InstanceUid = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ItemId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Quantity = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Durability = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SlotIndex = -1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName EquippedSlot;
};

UCLASS()
class TRICITYCORE_API UTricitySaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadWrite, Category = "Save") int32 SchemaVersion = 1;
	UPROPERTY(BlueprintReadWrite, Category = "Save") FTricityPlayerIdentity PlayerIdentity;
	UPROPERTY(BlueprintReadWrite, Category = "Save") FName ActiveRegionId = TEXT("mohali_82a_amity");
	UPROPERTY(BlueprintReadWrite, Category = "Save") FVector PlayerLocationEnuM = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "Save") float PlayerYawDeg = 0.0f;
	UPROPERTY(BlueprintReadWrite, Category = "Save") TArray<FTricitySavedInventorySlot> InventorySlots;
	UPROPERTY(BlueprintReadWrite, Category = "Save") TArray<FName> DiscoveredLandmarks;
	UPROPERTY(BlueprintReadWrite, Category = "Save") TMap<FName, FString> WorldFlags;
};
