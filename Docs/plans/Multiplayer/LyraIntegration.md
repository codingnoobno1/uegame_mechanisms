# Tricity Phase 3E — Lyra UE 5.3 Architectural Pattern Integration

No proprietary Lyra content, meshes, branding, or bulk Blueprint assets were copied into Tricity. Only verified UE 5.3 architectural patterns were adapted clean-room into native C++ plugins.

## 1. Item Definition vs. Item Instance Separation (`TricityInventory`)
- **Static Definitions:** Immutable metadata (`tricity::domain::ItemDef`, `UTricityItemDefinition`, `FTricityItemDisplayMeta`) covering all 8 required item categories (Food, Drink, Key, Tool, Medical, Document, FictionalWeapon, VehicleRepair + GameAmmo).
- **Private Delta-Replicated Instances:** `FTricityInventoryFastArray` (`FFastArraySerializer`) replicates with `COND_OwnerOnly` and performs in-place `MarkItemDirty()` diffing rather than clearing the array on mutation.
- **Public Visible Equipment Summary:** `FTricityVisibleEquipmentSummary` replicates with `COND_None` so relevant remote observers see held equipment without ever receiving private inventory data.
- **Single Rules Authority:** `TricityDomainKernel.h` (pure C++17, `4/4` standalone suites passing) remains the single source of inventory & weapon rules wrapped by authoritative Unreal `UActorComponent`s.

## 2. Authoritative Equipment & Combat Framework (`TricityWeapons`)
- **GAS Evaluation:** `GameplayAbilities` exists in UE 5.3.2 (`AbilitySystemComponent.h`, 105,429 bytes), but Tricity's two-item fictional combat verification scope (`Vektor P9` ranged + `Tactical Machete` melee) and existing pure C++17 `tricity::domain::WeaponState` are served more deterministically by `UTricityEquipmentManagerComponent` + `UTricityHealthComponent` with `FGameplayTag` metadata hooks for future GAS expansion.
- **Server-Only Combat & Ammo Rules:** Clients submit `Server_RequestFire` / `Server_RequestReload` / `Server_EquipWeaponById` RPCs; server enforces cooldowns, sanitizes aim origin within 220 cm of authoritative eye height, deducts reserve ammo from `UTricityInventoryComponent`, runs authoritative line-trace / melee sphere sweep, applies health delta via `UTricityHealthComponent::ServerApplyDamage`, and fans out cosmetic cues via `Multicast_OnWeaponAction`.

## 3. Layered UI Ownership (`TricityUI` + `TricityNetwork`)
- Independent Slate layers (`GameplayHUD`, `VehicleHUD`, `InventoryOverlay`, `FullScreenMap`, `PhoneOverlay`, `PauseMenu`, `ModalDialog`, `LoadingScreen`) registered via factories into `UTricityUIManagerSubsystem` with deterministic Z-order and controlled `GameOnly` / `GameAndUI` input modes.
