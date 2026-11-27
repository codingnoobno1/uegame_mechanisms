#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TricityItemDefinition.generated.h"

UENUM(BlueprintType)
enum class ETricityItemCategory : uint8
{
	Consumable, Food, Drink, Medical, Key, Document, Tool, Quest,
	FictionalWeapon, GameAmmo, VehicleRepair, Clothing, Collectible
};

UCLASS(DefaultToInstanced, EditInlineNew, Abstract, BlueprintType)
class TRICITYINVENTORY_API UTricityItemFragment : public UObject
{
	GENERATED_BODY()
};

UCLASS(BlueprintType)
class TRICITYINVENTORY_API UTricityItemDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") FName StableItemId;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") FText DisplayName;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") FText Description;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") ETricityItemCategory Category = ETricityItemCategory::Consumable;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") TSoftObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") TSoftObjectPtr<UStaticMesh> WorldMesh;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") int32 StackLimit = 1;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") float UnitWeightKg = 0.25f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") bool bHasDurability = false;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") FName EquipmentSlot;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item") FGameplayTagContainer GameplayTags;
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category = "Item") TArray<TObjectPtr<UTricityItemFragment>> Fragments;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId(TEXT("TricityItem"), StableItemId); }
};
