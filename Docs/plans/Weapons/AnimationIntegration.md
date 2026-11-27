# Weapons — Character Animation & Placeholder Mesh Integration

- Integrates with existing UE5 ThirdPerson Manny skeleton via socket attachment (`hand_r` / `weapon_r`), exposing `ETricityWeaponAnimState` (`Unarmed`, `EquippedIdle`, `Aiming`, `Firing`, `Reloading`, `MeleeSwing`) for AnimBP state machines.
- Uses clean geometric placeholder meshes during initial verification; honestly flags full custom weapon meshes/animations as pending dedicated art integration.
