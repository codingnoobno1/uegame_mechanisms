# Track G1 & G2 — External Asset Audit, Honest Staging Status & 1-Click DataAsset Swap Guide

**Engine:** Unreal Engine **5.3.2** (strictly locked — GASP and UE 5.4+ `Scene_RoadsideConstruction` are rejected and unused)

---

## 1. Honest Local Binary Audit (Zero Unlicensed Mirrors, Zero Fabricated Imports)

A direct binary filesystem audit on this workstation confirmed:

| External Pack | Required License / Source | Local Workstation Status (`2026-11-26`) | Action Taken in This Milestone |
|---|---|---|---|
| **Epic City Sample Vehicles (UE 5.3)** (`vehicle02_Car` / `vehicle05_Car`) | Epic Fab (Free, Epic Content License) | **Not downloaded yet** in `C:\ProgramData\Epic\EpicGamesLauncher\VaultCache` or `D:\uegame\GameplayResearch\VehicleSources\`. (`Free-City` repo contains only Git LFS text pointers + was legally excluded in M2.) | Authored a clean, positive-scale (`+1,+1,+1`), 14-bone **Indian RHD 4-Door Hero Sedan** (`SKM_TricityHeroSedan_RHD.fbx`) in local **Blender 4.0** with full 3D interior, RHD dashboard/steering/pedals on `+Y`, 4 hinged doors (`door_fr/fl/rr/rl`), and 4 Chaos wheels (`wheel_fl/fr/rl/rr`) so 100% of C++ vehicle interaction, 4 cameras, lights, audio, interior portal persistence, and multiplayer tests run live in UE 5.3.2 today. Preserved `SportsCar_Pawn` 100% untouched. |
| **Lyra Starter Game (UE 5.3)** | Epic Fab (Free, Epic Content License) | **Not downloaded yet** in VaultCache. | Built complete `Plugins/TricityAnimation` spine (`UTricityCharacterAnimInstance`, `IALI_TricityCombat`, `UTricityCombatMontageSet`, `UTricityEquipmentAnimNotify`) bound to local UE 5.3.2 `SKM_Manny` / `SKM_Quinn` / `SK_Mannequin` + `CR_Mannequin_Body` / `CR_TricityVehicleIK`. |
| **Animation Starter Pack** | Epic Fab (Free, Epic Content License) | **Not downloaded yet** in VaultCache. | All 16 required action channels (`ETricityAnimActionType`) and `UTricityCombatMontageSet` DataAsset slots are live and ready for retargeted sequences via existing `RTG_UE4Manny_UE5Manny`. |
| **FPS Weapon Bundle (UE 4.27)** | Epic Fab (Free, Epic Content License) | **Not imported yet** (explicitly confirmed — NOT assumed imported). | Built `ATricityWeaponBase` + `UTricityWeaponDefinition` DataAssets replacing `/Engine/BasicShapes/Cube` completely with local legally installed `/Game/FPWeapon/Mesh/SK_FPGun` + `FirstPersonTemplateWeaponFire02` audio. Zero hardcoded weapon meshes in Character C++. |
| **Mixamo Seated / Interaction Clips** | Adobe Mixamo (Free, Commercial OK) | **Not downloaded yet** (`D:\uegame\GameplayResearch\AnimationSources` is empty). | Built `UTricityVehicleSeatProfile::CharacterMirrorDataTable` (`UMirrorDataTable`) and `CR_TricityVehicleIK` + procedural seated steering/pedal/lean pose drivers ready for drop-in Mixamo seated/door clips. |
| **ALS-Refactored (MIT)** | GitHub (`D:\uegame\vehicle-ref-research\ALS-Refactored`) | **Cloned locally** (`HEAD 4c4b739`, MIT). | Audited read-only for locomotion/turn-in-place/linked-layer architecture patterns; kept native `UCharacterMovementComponent` + clean UE 5.3.2 `Plugins/TricityAnimation` to avoid heavy plugin/engine-version conflicts. |

---

## 2. How to Swap Official Epic Fab / Mixamo Assets In (Zero C++ Changes Required!)

1. **FPS Weapon Bundle (UE 4.27 → Temporary UE 5.3.2 Staging Project First):**
   - Download `FPS Weapon Bundle` from Epic Games Launcher into an **isolated temporary UE 5.3.2 project** (NEVER bulk-import directly into `amityhorror`).
   - Validate materials, skeleton, and sockets (`Muzzle`, `LeftHandIK`), then migrate ONLY the 1–2 selected fictional weapon meshes into `/Game/Tricity_UT/Weapons/`.
   - Open `/Game/Tricity_UT/GameplayLabs/Data/DA_Weapon_VektorP9` and assign `WeaponSkeletalMesh` — `ATricityWeaponBase` and `UTricityEquipmentManagerComponent` swap automatically everywhere (including multiplayer clients!).
2. **Epic City Sample Vehicles (`vehicle02_Car` or `vehicle05_Car` UE 5.3):**
   - Download `City Sample Vehicles` (UE 5.3) in Epic Games Launcher into a temporary UE 5.3.2 staging project.
   - Audit `vehicle02_Car` / `vehicle05_Car` bone hierarchy, interior geometry, door meshes/bones, steering wheel, and Chaos physics asset.
   - Export cabin/interior mesh to FBX and mirror ONLY the cabin/dashboard/steering/pedals sub-assembly in Blender 4.0 with **applied transforms (`Ctrl+A` → Scale + Recalculate Normals)** — **NEVER negative-scale the complete skeletal mesh or physics asset**.
   - Assign the adapted Skeletal Mesh on `ATricityVehicleBase` and tune socket transforms inside `/Game/Tricity_UT/GameplayLabs/Data/DA_SeatProfile_HeroSedan_RHD` (zero C++ changes!).
3. **Lyra 5.3 / Animation Starter Pack / Mixamo Clips:**
   - Migrate ONLY needed animation sequences into `/Game/Tricity_UT/Animation/`, retarget UE4 clips onto `SK_Mannequin` using `RTG_UE4Manny_UE5Manny` (validating bone mapping & translation retargeting scale), and bind them in `UTricityCombatMontageSet` + `DA_SeatProfile_HeroSedan_RHD::CharacterMirrorDataTable`.
