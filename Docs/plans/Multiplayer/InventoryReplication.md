# Tricity Phase 3E — Authoritative Inventory & Item System (E7)

**Implementation:** [`TricityInventoryComponent.h`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityInventory/Source/TricityInventory/Public/TricityInventoryComponent.h), [`TricityInventoryComponent.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityInventory/Source/TricityInventory/Private/TricityInventoryComponent.cpp), [`TricityWorldPickup.h`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityInventory/Source/TricityInventory/Public/TricityWorldPickup.h)

## 1. Domain Kernel Parity & Delta Replication
- Embeds `tricity::domain::InventoryEngine` (`TricityDomainKernel.h`, `4/4` standalone C++17 suites passing) as the single rule engine for stacking, weight/slot bounds, transaction-nonce replay prevention, stack splitting, equipment slots, transfers, and serialization.
- **Private Delta Replication:** `FTricityInventoryFastArray` (`FFastArraySerializer`) replicates with `COND_OwnerOnly` and diffs entries in-place via `MarkItemDirty()` so non-owning clients never receive private backpack contents.
- **Public Visible Equipment:** `FTricityVisibleEquipmentSummary` replicates with `COND_None` so remote observers see equipped primary/melee/tool IDs.

## 2. Eight Representative Item Categories Registered
1. **Food:** `item.food.masala_paratha`
2. **Drinks:** `item.drink.water_bottle`, `item.drink.masala_chai`, `item.drink.energy_drink`
3. **Keys:** `item.key.pg_room_101`, `item.key.garage_key`
4. **Tools:** `item.tool.flashlight`, `item.tool.lockpick_kit`, `item.tool.binoculars`
5. **Medical:** `item.medical.first_aid`
6. **Documents:** `item.document.amity_id`, `item.document.data_drive`
7. **Fictional Weapons & Abstract Ammo:** `item.weapon.vektor_p9`, `item.weapon.tactical_machete`, `item.ammo.9mm_abstract`
8. **Vehicle Repair:** `item.vehicle.repair_kit`

## 3. Anti-Duplication & Authority Enforcement
- Every mutating function verifies `IsAuthoritative()` (`!GetOwner() || GetOwner()->HasAuthority()`).
- `ATricityWorldPickup::ServerTryCollect()` sets an atomic `bClaimed = true` guard BEFORE calling `AddItem` and enforces distance `<= 380 cm`, preventing two simultaneous players from duplicating a world pickup.
- Transfers enforce `<= 600 cm` range, valid distinct target, positive quantity, and replay-nonce rejection.
- Full save/restore (`ExportSaveData` / `ImportSaveData`) persists through `UTricityPersistenceSubsystem` across disconnect and reconnect.
