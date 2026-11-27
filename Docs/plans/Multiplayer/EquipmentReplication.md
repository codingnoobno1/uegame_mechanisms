# Tricity Phase 3E — Networked Fictional Weapon Gameplay Framework (E8)

**Implementation:** [`TricityEquipmentManagerComponent.h`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityWeapons/Source/TricityWeapons/Public/TricityEquipmentManagerComponent.h), [`TricityEquipmentManagerComponent.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityWeapons/Source/TricityWeapons/Private/TricityEquipmentManagerComponent.cpp), [`TricityHealthComponent.h`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityWeapons/Source/TricityWeapons/Public/TricityHealthComponent.h)

## 1. Representative Data-Driven Fictional Items (Video-Game Simulation Scope)
| Weapon ID | Display Name | Category | Magazine / Ammo | Cooldown | Reload | Damage | Range |
|---|---|---|---|---:|---:|---:|---:|
| `wep.vektor_p9` | **Vektor P9** | `HandheldRanged` | `12` (`item.ammo.9mm_abstract`) | `0.26 s` | `1.45 s` | `22` | `50 m` |
| `wep.tactical_machete` | **Tactical Machete** | `Melee` | Infinite (`0`) | `0.52 s` | N/A | `35` | `2.4 m` |

## 2. Authoritative Server Rules & Replication
- Replicates `EquippedWeaponId`, `ActiveCategory`, `AnimState`, `ReplicatedMagAmmo`, `ReplicatedMaxMag`, `bIsReloading`, and `TotalShotsFired` (`COND_None`).
- **Anti-Cheat Authority:** Clients cannot assign damage, health, magazine count, or ownership. All actions submit via `Server_EquipWeaponById`, `Server_UnequipWeapon`, `Server_SetAiming`, `Server_RequestFire`, and `Server_RequestReload`.
- **Kernel & Inventory Binding:** `TryFireAuthoritative()` enforces `tricity::domain::WeaponState::TryFire()` cooldown/reload lock, clamps aim origin within `220 cm` of authoritative character eye height, executes server-side line trace (ranged) or `48 cm` sphere sweep (melee), and applies damage strictly via `UTricityHealthComponent::ServerApplyDamage()`. `TryReloadFromInventory()` atomically deducts `Consumed` rounds from `UTricityInventoryComponent::RemoveItemById()`.
- **Visible Attachment & Cosmetic Fan-Out:** `OnRep_EquippedWeapon()` attaches a distinct proportioned static mesh to `hand_r` (skipped on dedicated server); `Multicast_OnWeaponAction` broadcasts unreliable audio/VFX cues to relevant observers.
