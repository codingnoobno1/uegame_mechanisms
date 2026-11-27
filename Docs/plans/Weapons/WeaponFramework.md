# Weapons — Modular Fictional Video-Game Weapon & Tool Framework

- Scope: Pure Unreal gameplay mechanics (`UTricityWeaponDefinition` Primary Data Asset + `UTricityEquipmentManagerComponent`), NOT physical firearm engineering.
- Supported Categories (`ETricityWeaponCategory`): `Melee` (baton), `HandheldRanged` (fictional sidearm), `LongRange` (fictional rifle), `NonCombatTool` (flashlight/repair wrench), `Throwable` (signal flare).
- Data-driven parameters: `FireCooldownSec`, `MaxMagazine`, `ReloadDurationSec`, `BaseGameplayDamage`, `EffectiveRangeCm`, `AbstractAmmoItemId`, `EquipSlot`, `VisualMeshSoftPtr`, `FireAudioTag`, `ImpactVfxTag`.
