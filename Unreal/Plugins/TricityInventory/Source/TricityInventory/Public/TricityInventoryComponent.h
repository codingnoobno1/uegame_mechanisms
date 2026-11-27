#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "TricityDomainKernel.h"
#include "TricitySaveGame.h"
#include "TricityItemDefinition.h"
#include "TricityInventoryComponent.generated.h"

class ATricityWorldPickup;

USTRUCT(BlueprintType)
struct TRICITYINVENTORY_API FTricityInventoryEntry : public FFastArraySerializerItem
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int64 InstanceUid = 0;
	UPROPERTY(BlueprintReadOnly) FName ItemId;
	UPROPERTY(BlueprintReadOnly) int32 Quantity = 0;
	UPROPERTY(BlueprintReadOnly) float Durability = 1.0f;
	UPROPERTY(BlueprintReadOnly) int32 SlotIndex = -1;
	UPROPERTY(BlueprintReadOnly) FName EquippedSlot;
};

USTRUCT(BlueprintType)
struct TRICITYINVENTORY_API FTricityInventoryFastArray : public FFastArraySerializer
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) TArray<FTricityInventoryEntry> Items;

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FTricityInventoryEntry, FTricityInventoryFastArray>(Items, DeltaParms, *this);
	}
};

template<> struct TStructOpsTypeTraits<FTricityInventoryFastArray> : public TStructOpsTypeTraitsBase2<FTricityInventoryFastArray>
{
	enum { WithNetDeltaSerializer = true };
};

/** Publicly replicated summary of visibly equipped items (replicated to all relevant observers via COND_None). */
USTRUCT(BlueprintType)
struct TRICITYINVENTORY_API FTricityVisibleEquipmentSummary
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName PrimaryWeaponItemId;
	UPROPERTY(BlueprintReadOnly) FName MeleeWeaponItemId;
	UPROPERTY(BlueprintReadOnly) FName ActiveToolItemId;
};

USTRUCT(BlueprintType)
struct TRICITYINVENTORY_API FTricityItemDisplayMeta
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName ItemId;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) FString CategoryLabel;
	UPROPERTY(BlueprintReadOnly) FString RarityLabel;
	UPROPERTY(BlueprintReadOnly) FString Description;
	UPROPERTY(BlueprintReadOnly) int32 StackLimit = 1;
	UPROPERTY(BlueprintReadOnly) float UnitWeightKg = 0.25f;
	UPROPERTY(BlueprintReadOnly) FName EquipSlot;
	UPROPERTY(BlueprintReadOnly) bool bConsumable = false;
	UPROPERTY(BlueprintReadOnly) float HealAmount = 0.0f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTricityInventoryChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTricityVisibleEquipmentChanged, const FTricityVisibleEquipmentSummary&, Summary);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnTricityItemConsumed, FName, ItemId, float, HealAmount, int32, RemainingQty);

UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYINVENTORY_API UTricityInventoryComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UTricityInventoryComponent();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") void RegisterDefaultTricityCatalog();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") void RegisterItemDefinition(const UTricityItemDefinition* Def);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") void RegisterCatalogEntry(const FTricityItemDisplayMeta& Meta);

	// ---- Server-Authoritative Mutation API ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool AddItem(FName ItemId, int32 Quantity, const FString& TxNonce = TEXT(""));
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool RemoveItem(int64 InstanceUid, int32 Quantity);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool RemoveItemById(FName ItemId, int32 Quantity);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool SplitStack(int64 InstanceUid, int32 SplitQuantity);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool EquipItem(int64 InstanceUid);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool UnequipItem(int64 InstanceUid);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool ConsumeItem(int64 InstanceUid);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") ATricityWorldPickup* DropItem(int64 InstanceUid, int32 Quantity);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool TransferItemTo(int64 InstanceUid, int32 Quantity, UTricityInventoryComponent* Target, const FString& TxNonce = TEXT(""));

	// ---- Read-Only Queries (Safe on Owner Client & Server) ----
	UFUNCTION(BlueprintPure, Category = "Tricity|Inventory") int32 GetItemCount(FName ItemId) const;
	UFUNCTION(BlueprintPure, Category = "Tricity|Inventory") const TArray<FTricityInventoryEntry>& GetReplicatedItems() const { return ReplicatedItems.Items; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Inventory") const FTricityVisibleEquipmentSummary& GetVisibleEquipment() const { return VisibleEquipment; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Inventory") int32 GetUsedSlots() const { return ReplicatedItems.Items.Num(); }
	UFUNCTION(BlueprintPure, Category = "Tricity|Inventory") int32 GetMaxSlots() const { return MaxSlots; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Inventory") float GetCurrentWeightKg() const;
	UFUNCTION(BlueprintPure, Category = "Tricity|Inventory") float GetMaxWeightKg() const { return MaxWeightKg; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Inventory") bool GetItemDisplayMeta(FName ItemId, FTricityItemDisplayMeta& OutMeta) const;
	UFUNCTION(BlueprintPure, Category = "Tricity|Inventory") FString GetLastErrorCode() const { return LastErrorCode; }

	// ---- Persistence ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") void ExportSaveData(TArray<FTricitySavedInventorySlot>& OutSlots) const;
	UFUNCTION(BlueprintCallable, Category = "Tricity|Inventory") bool ImportSaveData(const TArray<FTricitySavedInventorySlot>& InSlots);

	// ---- Client -> Server Authoritative RPCs ----
	UFUNCTION(Server, Reliable) void Server_RequestPickup(ATricityWorldPickup* Pickup, const FString& TxNonce);
	UFUNCTION(Server, Reliable) void Server_RequestAddItem(FName ItemId, int32 Quantity, const FString& TxNonce);
	UFUNCTION(Server, Reliable) void Server_RequestDrop(int64 InstanceUid, int32 Quantity);
	UFUNCTION(Server, Reliable) void Server_RequestSplit(int64 InstanceUid, int32 SplitQuantity);
	UFUNCTION(Server, Reliable) void Server_RequestEquip(int64 InstanceUid);
	UFUNCTION(Server, Reliable) void Server_RequestUnequip(int64 InstanceUid);
	UFUNCTION(Server, Reliable) void Server_RequestConsume(int64 InstanceUid);
	UFUNCTION(Server, Reliable) void Server_RequestTransfer(int64 InstanceUid, int32 Quantity, UTricityInventoryComponent* Target, const FString& TxNonce);

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Inventory") FOnTricityInventoryChanged OnInventoryChanged;
	UPROPERTY(BlueprintAssignable, Category = "Tricity|Inventory") FOnTricityVisibleEquipmentChanged OnVisibleEquipmentChanged;
	UPROPERTY(BlueprintAssignable, Category = "Tricity|Inventory") FOnTricityItemConsumed OnItemConsumed;

private:
	bool IsAuthoritative() const;
	void SyncEngineToFastArray();

	UPROPERTY(EditDefaultsOnly, Category = "Tricity|Inventory") int32 MaxSlots = 24;
	UPROPERTY(EditDefaultsOnly, Category = "Tricity|Inventory") float MaxWeightKg = 60.0f;

	/** Private inventory delta-replicated ONLY to owning client (COND_OwnerOnly). */
	UPROPERTY(ReplicatedUsing=OnRep_Inventory) FTricityInventoryFastArray ReplicatedItems;

	/** Visible equipped item IDs replicated to all relevant observers (COND_None). */
	UPROPERTY(ReplicatedUsing=OnRep_VisibleEquipment) FTricityVisibleEquipmentSummary VisibleEquipment;

	tricity::domain::InventoryEngine Engine;
	TMap<FName, FTricityItemDisplayMeta> CatalogMeta;
	FString LastErrorCode;
	bool bCatalogInitialized = false;

	UFUNCTION() void OnRep_Inventory() { OnInventoryChanged.Broadcast(); }
	UFUNCTION() void OnRep_VisibleEquipment() { OnVisibleEquipmentChanged.Broadcast(VisibleEquipment); }
};
