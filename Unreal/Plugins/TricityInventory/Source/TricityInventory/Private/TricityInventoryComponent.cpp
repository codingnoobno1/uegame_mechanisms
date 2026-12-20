#include "TricityInventoryComponent.h"
#include "TricityWorldPickup.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

UTricityInventoryComponent::UTricityInventoryComponent()
	: Engine(24, 60.0)
{
	SetIsReplicatedByDefault(true);
	RegisterDefaultTricityCatalog();
}

void UTricityInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
	RegisterDefaultTricityCatalog();
}

void UTricityInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UTricityInventoryComponent, ReplicatedItems, COND_OwnerOnly);
	DOREPLIFETIME(UTricityInventoryComponent, VisibleEquipment);
}

bool UTricityInventoryComponent::IsAuthoritative() const
{
	const AActor* Owner = GetOwner();
	return (Owner == nullptr) || Owner->HasAuthority();
}

void UTricityInventoryComponent::RegisterDefaultTricityCatalog()
{
	if (bCatalogInitialized) return;
	bCatalogInitialized = true;

	const TArray<FTricityItemDisplayMeta> Defaults = {
		// Food
		{ TEXT("item.food.masala_paratha"), TEXT("Masala Paratha"), TEXT("Consumables"), TEXT("COMMON"), TEXT("Warm roadside Sector 82A paratha. Restores stamina and health."), 5, 0.35f, NAME_None, true, 15.0f },
		// Drinks
		{ TEXT("item.drink.water_bottle"), TEXT("Water Bottle"), TEXT("Consumables"), TEXT("COMMON"), TEXT("Chilled mineral water for Tricity afternoons."), 6, 0.50f, NAME_None, true, 10.0f },
		{ TEXT("item.drink.masala_chai"), TEXT("Masala Chai"), TEXT("Consumables"), TEXT("UNCOMMON"), TEXT("Hot street-side cutting chai from Mohali 82A."), 6, 0.30f, NAME_None, true, 18.0f },
		{ TEXT("item.drink.energy_drink"), TEXT("Energy Drink"), TEXT("Consumables"), TEXT("UNCOMMON"), TEXT("High-caffeine boost drink."), 6, 0.35f, NAME_None, true, 20.0f },
		// Medical
		{ TEXT("item.medical.first_aid"), TEXT("Medkit"), TEXT("Consumables"), TEXT("RARE"), TEXT("Field trauma kit restoring 45 HP."), 4, 0.80f, NAME_None, true, 45.0f },
		// Keys
		{ TEXT("item.key.pg_room_101"), TEXT("PG Room 101 Key"), TEXT("Key Items"), TEXT("KEY"), TEXT("Brass key for Sector 82A student PG room 101."), 1, 0.05f, NAME_None, false, 0.0f },
		{ TEXT("item.key.garage_key"), TEXT("Garage Key"), TEXT("Key Items"), TEXT("KEY"), TEXT("Remote key fob for Tricity safe-house garage."), 1, 0.06f, NAME_None, false, 0.0f },
		// Documents
		{ TEXT("item.document.amity_id"), TEXT("Amity Campus ID"), TEXT("Key Items"), TEXT("KEY"), TEXT("Student access pass for Sector 82A campus."), 1, 0.02f, NAME_None, false, 0.0f },
		{ TEXT("item.document.data_drive"), TEXT("Data Drive"), TEXT("Key Items"), TEXT("EPIC"), TEXT("Encrypted USB drive recovered from Sector 82A."), 1, 0.04f, NAME_None, false, 0.0f },
		// Tools
		{ TEXT("item.tool.flashlight"), TEXT("Tactical Flashlight"), TEXT("Tools"), TEXT("COMMON"), TEXT("High-lumen LED torch for night exploration."), 1, 0.45f, TEXT("ToolSlot"), false, 0.0f },
		{ TEXT("item.tool.lockpick_kit"), TEXT("Lockpick Kit"), TEXT("Tools"), TEXT("RARE"), TEXT("Precision field bypass toolset."), 2, 0.30f, TEXT("ToolSlot"), false, 0.0f },
		{ TEXT("item.tool.binoculars"), TEXT("Binoculars"), TEXT("Tools"), TEXT("UNCOMMON"), TEXT("Long-range scouting optics for Sukhna & Shivalik ridge."), 1, 0.70f, TEXT("ToolSlot"), false, 0.0f },
		// Vehicle Repair
		{ TEXT("item.vehicle.repair_kit"), TEXT("Repair Kit"), TEXT("Tools"), TEXT("RARE"), TEXT("Restores Chaos vehicle structural durability in the field."), 3, 2.20f, NAME_None, true, 0.0f },
		// Fictional Weapons + Abstract Game Ammo
		{ TEXT("item.weapon.vektor_p9"), TEXT("Vektor P9"), TEXT("Weapons"), TEXT("RARE"), TEXT("Fictional compact sidearm for Tricity simulation testing."), 1, 1.15f, TEXT("PrimaryWeapon"), false, 0.0f },
		{ TEXT("item.weapon.tricity_carbine"), TEXT("Tricity Mk-4 Carbine"), TEXT("Weapons"), TEXT("EPIC"), TEXT("Fictional ballistic projectile carbine with ADS optics."), 1, 3.10f, TEXT("PrimaryWeapon"), false, 0.0f },
		{ TEXT("item.weapon.tactical_machete"), TEXT("Tactical Machete"), TEXT("Weapons"), TEXT("UNCOMMON"), TEXT("Fictional close-quarters utility blade."), 1, 0.90f, TEXT("MeleeWeapon"), false, 0.0f },
		{ TEXT("item.ammo.9mm_abstract"), TEXT("9mm Ammo"), TEXT("Weapons"), TEXT("COMMON"), TEXT("Abstract simulation rounds for Vektor P9."), 120, 0.01f, NAME_None, false, 0.0f },
		// Legacy Phase 3C alias support
		{ TEXT("item.weapon.fictional_pistol"), TEXT("Vektor P9"), TEXT("Weapons"), TEXT("RARE"), TEXT("Alias for Vektor P9."), 1, 1.15f, TEXT("PrimaryWeapon"), false, 0.0f },
		{ TEXT("item.game_ammo.standard"), TEXT("9mm Ammo"), TEXT("Weapons"), TEXT("COMMON"), TEXT("Abstract simulation rounds."), 120, 0.01f, NAME_None, false, 0.0f }
	};

	for (const auto& M : Defaults)
	{
		RegisterCatalogEntry(M);
	}
}

void UTricityInventoryComponent::RegisterCatalogEntry(const FTricityItemDisplayMeta& Meta)
{
	CatalogMeta.Add(Meta.ItemId, Meta);
	tricity::domain::ItemDef D;
	D.id = TCHAR_TO_UTF8(*Meta.ItemId.ToString());
	D.display_name = TCHAR_TO_UTF8(*Meta.DisplayName);
	D.category = TCHAR_TO_UTF8(*Meta.CategoryLabel);
	D.max_stack = FMath::Max(1, Meta.StackLimit);
	D.unit_weight_kg = FMath::Max(0.0, static_cast<double>(Meta.UnitWeightKg));
	D.equip_slot = Meta.EquipSlot.IsNone() ? "" : TCHAR_TO_UTF8(*Meta.EquipSlot.ToString());
	D.consumable = Meta.bConsumable;
	Engine.RegisterItem(D);
}

void UTricityInventoryComponent::RegisterItemDefinition(const UTricityItemDefinition* Def)
{
	if (!Def) return;
	FTricityItemDisplayMeta M;
	M.ItemId = Def->StableItemId;
	M.DisplayName = Def->DisplayName.ToString();
	M.Description = Def->Description.ToString();
	M.CategoryLabel = TEXT("Tools");
	M.RarityLabel = TEXT("COMMON");
	M.StackLimit = FMath::Max(1, Def->StackLimit);
	M.UnitWeightKg = FMath::Max(0.0f, Def->UnitWeightKg);
	M.EquipSlot = Def->EquipmentSlot;
	M.bConsumable = (Def->Category == ETricityItemCategory::Consumable || Def->Category == ETricityItemCategory::Food || Def->Category == ETricityItemCategory::Drink || Def->Category == ETricityItemCategory::Medical);
	RegisterCatalogEntry(M);
}

void UTricityInventoryComponent::SyncEngineToFastArray()
{
	const auto Snapshot = Engine.Serialize();

	// Build lookup of current UIDs to preserve FastArray item replication IDs for true delta updates.
	TSet<int64> AliveUids;
	AliveUids.Reserve(static_cast<int32>(Snapshot.size()));
	FTricityVisibleEquipmentSummary NewVis;

	for (const auto& E : Snapshot)
	{
		AliveUids.Add(E.instance_uid);
		const FName ItemName(UTF8_TO_TCHAR(E.item_id.c_str()));
		const FName EquipSlotName = E.equipped_slot.empty() ? NAME_None : FName(UTF8_TO_TCHAR(E.equipped_slot.c_str()));

		if (EquipSlotName == TEXT("PrimaryWeapon") || EquipSlotName == TEXT("PrimaryHand")) NewVis.PrimaryWeaponItemId = ItemName;
		else if (EquipSlotName == TEXT("MeleeWeapon")) NewVis.MeleeWeaponItemId = ItemName;
		else if (EquipSlotName == TEXT("ToolSlot")) NewVis.ActiveToolItemId = ItemName;

		FTricityInventoryEntry* Existing = ReplicatedItems.Items.FindByPredicate([&](const FTricityInventoryEntry& Row) {
			return Row.InstanceUid == E.instance_uid;
		});
		if (Existing)
		{
			const bool bChanged = (Existing->ItemId != ItemName || Existing->Quantity != E.quantity ||
				!FMath::IsNearlyEqual(Existing->Durability, static_cast<float>(E.durability)) ||
				Existing->SlotIndex != E.slot_index || Existing->EquippedSlot != EquipSlotName);
			if (bChanged)
			{
				Existing->ItemId = ItemName;
				Existing->Quantity = E.quantity;
				Existing->Durability = static_cast<float>(E.durability);
				Existing->SlotIndex = E.slot_index;
				Existing->EquippedSlot = EquipSlotName;
				ReplicatedItems.MarkItemDirty(*Existing);
			}
		}
		else
		{
			FTricityInventoryEntry& Added = ReplicatedItems.Items.AddDefaulted_GetRef();
			Added.InstanceUid = E.instance_uid;
			Added.ItemId = ItemName;
			Added.Quantity = E.quantity;
			Added.Durability = static_cast<float>(E.durability);
			Added.SlotIndex = E.slot_index;
			Added.EquippedSlot = EquipSlotName;
			ReplicatedItems.MarkItemDirty(Added);
		}
	}

	bool bRemovedAny = false;
	for (int32 i = ReplicatedItems.Items.Num() - 1; i >= 0; --i)
	{
		if (!AliveUids.Contains(ReplicatedItems.Items[i].InstanceUid))
		{
			ReplicatedItems.Items.RemoveAtSwap(i);
			bRemovedAny = true;
		}
	}
	if (bRemovedAny)
	{
		ReplicatedItems.MarkArrayDirty();
	}

	if (VisibleEquipment.PrimaryWeaponItemId != NewVis.PrimaryWeaponItemId ||
		VisibleEquipment.MeleeWeaponItemId != NewVis.MeleeWeaponItemId ||
		VisibleEquipment.ActiveToolItemId != NewVis.ActiveToolItemId)
	{
		VisibleEquipment = NewVis;
		OnVisibleEquipmentChanged.Broadcast(VisibleEquipment);
	}

	OnInventoryChanged.Broadcast();
}

bool UTricityInventoryComponent::AddItem(FName ItemId, int32 Quantity, const FString& TxNonce)
{
	if (!IsAuthoritative()) { LastErrorCode = TEXT("NOT_AUTHORITY"); return false; }
	const auto Res = Engine.AddItem(TCHAR_TO_UTF8(*ItemId.ToString()), Quantity, TCHAR_TO_UTF8(*TxNonce));
	LastErrorCode = UTF8_TO_TCHAR(Res.code.c_str());
	if (Res.ok) SyncEngineToFastArray();
	return Res.ok;
}

bool UTricityInventoryComponent::RemoveItem(int64 InstanceUid, int32 Quantity)
{
	if (!IsAuthoritative()) { LastErrorCode = TEXT("NOT_AUTHORITY"); return false; }
	const auto Res = Engine.RemoveItemByUid(InstanceUid, Quantity);
	LastErrorCode = UTF8_TO_TCHAR(Res.code.c_str());
	if (Res.ok) SyncEngineToFastArray();
	return Res.ok;
}

bool UTricityInventoryComponent::RemoveItemById(FName ItemId, int32 Quantity)
{
	if (!IsAuthoritative() || Quantity <= 0) { LastErrorCode = TEXT("INVALID_REMOVE"); return false; }
	if (GetItemCount(ItemId) < Quantity) { LastErrorCode = TEXT("INSUFFICIENT_QUANTITY"); return false; }
	int32 Remaining = Quantity;
	const auto Snapshot = Engine.Serialize();
	const std::string TargetStr = TCHAR_TO_UTF8(*ItemId.ToString());
	for (const auto& E : Snapshot)
	{
		if (Remaining <= 0) break;
		if (E.item_id == TargetStr)
		{
			const int32 Take = FMath::Min(Remaining, E.quantity);
			if (Engine.RemoveItemByUid(E.instance_uid, Take).ok)
			{
				Remaining -= Take;
			}
		}
	}
	SyncEngineToFastArray();
	LastErrorCode = (Remaining == 0) ? TEXT("OK") : TEXT("PARTIAL_REMOVE");
	return Remaining == 0;
}

bool UTricityInventoryComponent::SplitStack(int64 InstanceUid, int32 SplitQuantity)
{
	if (!IsAuthoritative()) { LastErrorCode = TEXT("NOT_AUTHORITY"); return false; }
	const auto Res = Engine.SplitStack(InstanceUid, SplitQuantity);
	LastErrorCode = UTF8_TO_TCHAR(Res.code.c_str());
	if (Res.ok) SyncEngineToFastArray();
	return Res.ok;
}

bool UTricityInventoryComponent::EquipItem(int64 InstanceUid)
{
	if (!IsAuthoritative()) { LastErrorCode = TEXT("NOT_AUTHORITY"); return false; }
	const auto Res = Engine.Equip(InstanceUid);
	LastErrorCode = UTF8_TO_TCHAR(Res.code.c_str());
	if (Res.ok) SyncEngineToFastArray();
	return Res.ok;
}

bool UTricityInventoryComponent::UnequipItem(int64 InstanceUid)
{
	if (!IsAuthoritative()) { LastErrorCode = TEXT("NOT_AUTHORITY"); return false; }
	auto Snapshot = Engine.Serialize();
	bool bFound = false;
	for (auto& E : Snapshot)
	{
		if (E.instance_uid == InstanceUid && !E.equipped_slot.empty())
		{
			E.equipped_slot.clear();
			bFound = true;
			break;
		}
	}
	if (!bFound) { LastErrorCode = TEXT("NOT_EQUIPPED"); return false; }
	Engine.LoadFrom(Snapshot);
	SyncEngineToFastArray();
	LastErrorCode = TEXT("OK");
	return true;
}

bool UTricityInventoryComponent::ConsumeItem(int64 InstanceUid)
{
	if (!IsAuthoritative()) { LastErrorCode = TEXT("NOT_AUTHORITY"); return false; }
	FName FoundItemId = NAME_None;
	for (const auto& Row : ReplicatedItems.Items)
	{
		if (Row.InstanceUid == InstanceUid)
		{
			FoundItemId = Row.ItemId;
			break;
		}
	}
	FTricityItemDisplayMeta Meta;
	if (FoundItemId.IsNone() || !GetItemDisplayMeta(FoundItemId, Meta) || !Meta.bConsumable)
	{
		LastErrorCode = TEXT("NOT_CONSUMABLE");
		return false;
	}
	if (!RemoveItem(InstanceUid, 1))
	{
		return false;
	}
	OnItemConsumed.Broadcast(FoundItemId, Meta.HealAmount, GetItemCount(FoundItemId));
	return true;
}

ATricityWorldPickup* UTricityInventoryComponent::DropItem(int64 InstanceUid, int32 Quantity)
{
	if (!IsAuthoritative() || Quantity <= 0 || !GetOwner() || !GetWorld())
	{
		LastErrorCode = TEXT("INVALID_DROP");
		return nullptr;
	}
	FName FoundItemId = NAME_None;
	for (const auto& Row : ReplicatedItems.Items)
	{
		if (Row.InstanceUid == InstanceUid && Row.Quantity >= Quantity)
		{
			FoundItemId = Row.ItemId;
			break;
		}
	}
	if (FoundItemId.IsNone()) { LastErrorCode = TEXT("ITEM_NOT_FOUND"); return nullptr; }
	if (!RemoveItem(InstanceUid, Quantity)) return nullptr;

	const FVector DropLoc = GetOwner()->GetActorLocation() + GetOwner()->GetActorForwardVector() * 110.0f + FVector(0.0f, 0.0f, 20.0f);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ATricityWorldPickup* Pickup = GetWorld()->SpawnActor<ATricityWorldPickup>(ATricityWorldPickup::StaticClass(), DropLoc, FRotator::ZeroRotator, Params);
	if (Pickup)
	{
		Pickup->ItemId = FoundItemId;
		Pickup->Quantity = Quantity;
		FTricityItemDisplayMeta Meta;
		Pickup->DisplayLabel = GetItemDisplayMeta(FoundItemId, Meta) ? Meta.DisplayName : FoundItemId.ToString();
	}
	return Pickup;
}

bool UTricityInventoryComponent::TransferItemTo(int64 InstanceUid, int32 Quantity, UTricityInventoryComponent* Target, const FString& TxNonce)
{
	if (!IsAuthoritative() || !Target || Target == this || Quantity <= 0)
	{
		LastErrorCode = TEXT("UNAUTHORIZED_TRANSFER");
		return false;
	}
	if (GetOwner() && Target->GetOwner())
	{
		if (FVector::Dist(GetOwner()->GetActorLocation(), Target->GetOwner()->GetActorLocation()) > 600.0f)
		{
			LastErrorCode = TEXT("TRANSFER_OUT_OF_RANGE");
			return false;
		}
	}
	const auto Res = Engine.TransferTo(InstanceUid, Quantity, Target->Engine, TCHAR_TO_UTF8(*TxNonce));
	LastErrorCode = UTF8_TO_TCHAR(Res.code.c_str());
	if (Res.ok)
	{
		SyncEngineToFastArray();
		Target->SyncEngineToFastArray();
	}
	return Res.ok;
}

int32 UTricityInventoryComponent::GetItemCount(FName ItemId) const
{
	if (IsAuthoritative())
	{
		return Engine.CountItem(TCHAR_TO_UTF8(*ItemId.ToString()));
	}
	int32 Total = 0;
	for (const auto& Row : ReplicatedItems.Items)
	{
		if (Row.ItemId == ItemId) Total += Row.Quantity;
	}
	return Total;
}

float UTricityInventoryComponent::GetCurrentWeightKg() const
{
	float Total = 0.0f;
	for (const auto& Row : ReplicatedItems.Items)
	{
		if (const FTricityItemDisplayMeta* Meta = CatalogMeta.Find(Row.ItemId))
		{
			Total += Meta->UnitWeightKg * static_cast<float>(Row.Quantity);
		}
	}
	return Total;
}

bool UTricityInventoryComponent::GetItemDisplayMeta(FName ItemId, FTricityItemDisplayMeta& OutMeta) const
{
	if (const FTricityItemDisplayMeta* Found = CatalogMeta.Find(ItemId))
	{
		OutMeta = *Found;
		return true;
	}
	return false;
}

void UTricityInventoryComponent::ExportSaveData(TArray<FTricitySavedInventorySlot>& OutSlots) const
{
	OutSlots.Reset();
	if (IsAuthoritative())
	{
		for (const auto& E : Engine.Serialize())
		{
			FTricitySavedInventorySlot S;
			S.InstanceUid = E.instance_uid;
			S.ItemId = FName(UTF8_TO_TCHAR(E.item_id.c_str()));
			S.Quantity = E.quantity;
			S.Durability = static_cast<float>(E.durability);
			S.SlotIndex = E.slot_index;
			S.EquippedSlot = E.equipped_slot.empty() ? NAME_None : FName(UTF8_TO_TCHAR(E.equipped_slot.c_str()));
			OutSlots.Add(S);
		}
	}
	else
	{
		for (const auto& Row : ReplicatedItems.Items)
		{
			FTricitySavedInventorySlot S;
			S.InstanceUid = Row.InstanceUid;
			S.ItemId = Row.ItemId;
			S.Quantity = Row.Quantity;
			S.Durability = Row.Durability;
			S.SlotIndex = Row.SlotIndex;
			S.EquippedSlot = Row.EquippedSlot;
			OutSlots.Add(S);
		}
	}
}

bool UTricityInventoryComponent::ImportSaveData(const TArray<FTricitySavedInventorySlot>& InSlots)
{
	if (!IsAuthoritative()) return false;
	RegisterDefaultTricityCatalog();
	std::vector<tricity::domain::InvEntry> Vec;
	Vec.reserve(InSlots.Num());
	for (const auto& S : InSlots)
	{
		Vec.push_back({
			S.InstanceUid,
			TCHAR_TO_UTF8(*S.ItemId.ToString()),
			S.Quantity,
			S.Durability,
			S.SlotIndex,
			S.EquippedSlot.IsNone() ? "" : TCHAR_TO_UTF8(*S.EquippedSlot.ToString())
		});
	}
	if (!Engine.LoadFrom(Vec)) return false;
	SyncEngineToFastArray();
	return true;
}

void UTricityInventoryComponent::Server_RequestPickup_Implementation(ATricityWorldPickup* Pickup, const FString& TxNonce)
{
	if (Pickup && GetOwner())
	{
		Pickup->ServerTryCollect(GetOwner(), TxNonce);
	}
}

void UTricityInventoryComponent::Server_RequestAddItem_Implementation(FName ItemId, int32 Quantity, const FString& TxNonce)
{
	// Restricted strictly to bounded positive debug/test amounts; gameplay pickups use Server_RequestPickup!
	if (Quantity <= 0 || Quantity > 120) return;
	AddItem(ItemId, Quantity, TxNonce);
}

void UTricityInventoryComponent::Server_RequestDrop_Implementation(int64 InstanceUid, int32 Quantity)
{
	DropItem(InstanceUid, Quantity);
}

void UTricityInventoryComponent::Server_RequestSplit_Implementation(int64 InstanceUid, int32 SplitQuantity)
{
	SplitStack(InstanceUid, SplitQuantity);
}

void UTricityInventoryComponent::Server_RequestEquip_Implementation(int64 InstanceUid)
{
	EquipItem(InstanceUid);
}

void UTricityInventoryComponent::Server_RequestUnequip_Implementation(int64 InstanceUid)
{
	UnequipItem(InstanceUid);
}

void UTricityInventoryComponent::Server_RequestConsume_Implementation(int64 InstanceUid)
{
	ConsumeItem(InstanceUid);
}

void UTricityInventoryComponent::Server_RequestTransfer_Implementation(int64 InstanceUid, int32 Quantity, UTricityInventoryComponent* Target, const FString& TxNonce)
{
	TransferItemTo(InstanceUid, Quantity, Target, TxNonce);
}
