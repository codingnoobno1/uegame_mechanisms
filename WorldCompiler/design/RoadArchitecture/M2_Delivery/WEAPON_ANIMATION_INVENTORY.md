# Weapon & Character Animation Inventory & Architecture (Track C)

**Project:** Tricity (`D:/uegame/amityhorror`)  
**Engine Target:** Unreal Engine **5.3.2** (Locked — **Epic GASP / Game Animation Sample Project is UE 5.4+ ONLY and explicitly excluded!**)  
**Canonical Target Skeleton:** `/Game/Characters/Mannequins/Meshes/SK_Mannequin` (`161` bones on `SKM_Manny` & `SKM_Quinn`, `89` bones on `*_Simple`)

---

## 1. Honest Audit of Local Weapon & Character Assets (Verified on Disk)

### 1.1 `FPS Weapon Bundle` Audit Finding
- **CRITICAL FACT:** **`FPS_Weapon_Bundle` is NOT currently imported anywhere in `D:/uegame/amityhorror/Content/`** (confirmed via full `Content/` scan and live UE 5.3.2 AssetRegistry audit of `22,744` assets).
- **Only Weapon Assets Currently in Project:**
  - `/Game/FPWeapon/Mesh/SK_FPGun` (`10,317` tris, `6` bones on `SK_FPGun_Skeleton`, sockets `Muzzle` & `GripPoint`, **`0` animations**).
  - `/Game/FPWeapon/Mesh/FirstPersonProjectileMesh` (`528` tris).
  - `Plugins/TricityWeapons/UTricityEquipmentManagerComponent::RefreshVisualWeaponAttachment()` currently spawns a scaled **`/Engine/BasicShapes/Cube.Cube`** placeholder attached to `hand_r`.
- **Safe Acquisition Path (Zero Cost, G1 Milestone):** Acquire Deadghost Interactive's free **`FPS Weapon Bundle` (UE 4.27)** via Epic Games Launcher → Library / Fab Vault → *Show all projects* → lightweight empty UE 5.3 staging project at `D:/uegame/GameplayResearch/AnimationSources/Staging_UE53/` → validate/resave skeletal meshes (`SK_AR4`, `SK_SMG`, `SK_Shotgun`, `SK_Pistol`, `SK_Knife` with moving `b_gun_bolt`/`b_gun_mag`/`b_gun_trigger` bones) → migrate **only** required weapon meshes & textures (`~180–260 MB`) into `Content/Tricity_UT/Weapons/`.

### 1.2 Local Character Skeletons & Retargeting Infrastructure (Verified Ready!)
| Asset Path | Role | Verified Status |
|---|---|---|
| `/Game/Characters/Mannequins/Meshes/SK_Mannequin` (`SKM_Manny`, `SKM_Quinn`) | **Canonical 3P Character Skeleton (`161` bones)** | **READY** (`weapon_r_muzzle`, `foot_l_Socket`, `foot_r_Socket` exist; add `WeaponGrip_R`, `Holster_*` in G1) |
| `/Game/Characters/Mannequins/Rigs/IK_Mannequin` & `RTG_Mannequin` | Target UE5 IK Rig & Retargeter | **ALREADY IN PROJECT** |
| `/Game/Characters/Mannequin_UE4/Rigs/IK_UE4_Mannequin` & `RTG_UE4Manny_UE5Manny` | **Ready UE4 → UE5 IK Retargeter** (for `Animation Starter Pack`!) | **ALREADY IN PROJECT** |
| `/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body` / `BasicFootIK` / `Procedural` | Full-body Control Rig & Ground Foot IK | **ALREADY IN PROJECT** |
| `/Game/Characters/Mannequins/Rigs/ABP_Manny_PostProcess` & `ABP_Quinn_PostProcess` | Corrective shoulder/hip pose drivers (`56` PoseAssets) | **ALREADY IN PROJECT (Keep Active!)** |
| `/Game/Characters/Mannequins/Animations/{Manny,Quinn}/*` | `12` unarmed base clips (`Idle`, `Walk`, `Run`, `Jump`, `Fall`, `Land`, `T_Pose`) + `2` 1D BlendSpaces | **ONLY LOCAL 3P CLIPS (`0` weapon/combat/crouch/strafe clips locally)** |
| `/Game/FirstPersonArms/` (`13` FP-arms clips) & `Paragon*` (`159` UE4 fantasy hero clips) | Incompatible rigs (arms-only / non-humanoid hero rigs) | **EXCLUDED FROM 3P INVENTORY** |

---

## 2. Exact Available Free Animation Asset Inventory (All 10 Required Categories)

Every required weapon/character action has verified `$0` commercial-safe UE 5.3.2 coverage across **Epic Lyra Starter Game 5.3** (native `SK_Mannequin` — zero retargeting!), **Epic Animation Starter Pack** (62 clips via existing `RTG_UE4Manny_UE5Manny`), **Adobe Mixamo** (`IK_Mixamo -> IK_Mannequin`), and **UE 5.3 Procedural Control Rig**:

| # | Required Action Category | Local Status | Exact Available Free Animation Assets (Source & Clip Names) | Skeleton Compatibility with `SK_Mannequin` |
|---:|---|---|---|---|
| 1 | **Equip** | Missing | **Lyra 5.3:** `AM_MM_Pistol_Equip`, `AM_MM_Rifle_Equip`, `AM_MM_Shotgun_Equip` · **AnimStarterPack:** `Equip_Rifle_Standing` · **Mixamo:** `Withdraw Sword / Equip` (melee) | **100% Native** (Lyra) · Low-cost existing `RTG_UE4Manny_UE5Manny` (ASP) · `IK_Mixamo` (Melee) |
| 2 | **Holster** | Missing | **Lyra 5.3:** Reverse-blended / unequip montages (`AM_MM_*_Unequip` / reverse `Equip` curve + `AnimNotify_TricityHolsterAttach`) · **Mixamo:** `Sheath Sword` (melee) | Native `SK_Mannequin` |
| 3 | **Aim (Standing / Walking / Crouching + Aim Offsets)** | Missing | **Lyra 5.3:** `MM_Pistol_Idle_ADS`, `MM_Rifle_Idle_ADS`, `MM_Shotgun_Idle_ADS`, `AO_MM_Pistol`, `AO_MM_Rifle`, `AO_MM_Shotgun` (2D AimOffset Yaw × Pitch) · **AnimStarterPack:** `Aim_Space_Hip`, `Aim_Space_Ironsights`, `Crouch_Idle_Rifle_Ironsights` | **100% Native** (Lyra) · Existing `RTG_UE4Manny_UE5Manny` (ASP) |
| 4 | **Shooting (Fire + Recoil)** | Missing | **Lyra 5.3:** `MM_Pistol_Fire`, `MM_Rifle_Fire`, `MM_Shotgun_Fire` (additive montages) · **AnimStarterPack:** `Fire_Rifle_Hip`, `Fire_Rifle_Ironsights`, `Fire_Shotgun_Hip` · **Procedural:** `CR_TricityWeaponIK` 2nd-order recoil spring (`FTricityRecoilProfile`) | **100% Native** (Lyra) + Procedural Control Rig |
| 5 | **Reload** | Missing | **Lyra 5.3:** `AM_MM_Pistol_Reload`, `AM_MM_Rifle_Reload`, `AM_MM_Shotgun_Reload` · **AnimStarterPack:** `Reload_Rifle_Hip`, `Reload_Rifle_Ironsights` · **FPS Weapon Bundle:** Weapon-local `b_gun_mag` / `b_gun_bolt` skeletal animations | **100% Native** (Lyra) · `LeftHandIK` disabled during mag swap via `UAnimNotifyState_TricityDisableLeftHandIK` |
| 6 | **Crouching (Idle + 8-Way Walk + Aim)** | Missing | **Lyra 5.3:** `MM_Unarmed_Crouch_Idle`, `MM_Pistol_Crouch_*`, `MM_Rifle_Crouch_*` (4/8-way crouch locomotion) · **AnimStarterPack:** `Crouch_Idle_Rifle_Hip/Ironsights`, `Crouch_Walk_Fwd/Bwd/Lt/Rt_Rifle_*` (`8` directional clips) | **100% Native** (Lyra) · Existing `RTG_UE4Manny_UE5Manny` (ASP) |
| 7 | **Movement While Equipped (8-Way Strafe, Jog, Sprint, Start/Stop/Pivot, Turn-In-Place)** | Partial (Unarmed Fwd only) | **Lyra 5.3:** Complete `MM_Pistol_*`, `MM_Rifle_*`, `MM_Shotgun_*`, `MM_Unarmed_*` cardinal `Fwd/Bwd/Left/Right` Walk/Jog/Sprint + Starts/Stops/Pivots + `TurnInPlace_90/180` · **AnimStarterPack:** `Walk/Jog_Fwd/Bwd/Lt/Rt_Rifle`, `Sprint_Fwd_Rifle` | **100% Native** (Lyra) + UE 5.3 `OrientationWarping` / `StrideWarping` (already enabled!) |
| 8 | **Equipment Switching** | Missing | Chained **Holster Montage** (`AnimNotify_TricityHolsterAttach` -> move old `ATricityWeaponBase` to `Holster_*`) → **LinkAnimClassLayers(NewDef->LinkedAnimLayerClass)** → **Equip Montage** (`AnimNotify_TricityEquipAttach` -> snap new actor to `WeaponGrip_R`) | Native `SK_Mannequin` + Lyra Linked Layer hot-swap |
| 9 | **Equipment Pickup** | Missing | **Mixamo:** `Picking Up Object` / `Taking Item` (upper-body & full-body variants) synced with `ATricityWorldPickup::ExecuteInteraction` | `IK_Mixamo -> IK_Mannequin` (`< 2 MB`) |
| 10 | **Hit Reactions (4-Dir)** | Missing | **AnimStarterPack:** `Hit_React_1`..`4` (Front/Back/Left/Right) · **Mixamo:** `Hit Reaction`, `Flinch`, `Stagger` (additive slot `HitReaction`) | Existing `RTG_UE4Manny_UE5Manny` + `IK_Mixamo` |

**Non-Firearm Tricity Equipment Coverage:** Melee (`Tactical Machete` / baton: Mixamo `Standing Melee Attack Horizontal/Slash`), Flashlight (`Holding Flashlight` additive single-arm pose), Medical (`Bandaging`/`Drinking` upper-body montage + `AnimNotify_TricityConsumeCommit`).

---

## 3. Animation Blueprint, IK Retargeter, Linked Layers & Montage Architecture

### 3.1 IK Retargeting Pipeline (UE 5.3.2 Native)
1. **Lyra UE 5.3 Assets:** **Zero retargeting required** — directly share `/Game/Characters/Mannequins/Meshes/SK_Mannequin` (`161` bones).
2. **Epic Animation Starter Pack (UE4 68-bone `SK_Mannequin_Skeleton`):** Batch-retarget using the **already-installed** `/Game/Characters/Mannequin_UE4/Rigs/RTG_UE4Manny_UE5Manny` (verify `spine_01..05` chain distribution and `ik_hand_gun` / `ik_foot_*` alignment; save retargeted clips cleanly under `Content/Tricity_UT/Animations/Retargeted_ASP/`).
3. **Adobe Mixamo (`mixamorig:*` 65-bone, no root bone):** Create one reusable `IK_Mixamo` + `RTG_Mixamo_To_UE5Manny` retargeter using `Y Bot` T-Pose matching `MM_T_Pose`; enable `Translation Mode: Globally Scaled` on `Pelvis` and map all 5 finger chains; pass root-motion clips through 1-time Blender root-bone insertion before import.

### 3.2 Base AnimBP + Lyra-Style Linked Animation Layers (`ALI_TricityCombat`)
```mermaid
flowchart LR
    LOC["ALI_TricityLocomotion\n(8-Way Strafe / Crouch / Jump / Turn-In-Place\n+ OrientationWarping + StrideWarping)"]
    VEH["ALI_TricityVehicle\n(Driver/Passenger Seated + G-Lean)"]
    CMB["ALI_TricityCombat (Hot-Swapped via LinkAnimClassLayers)\nABP_Layer_{Unarmed,Sidearm,Rifle,Shotgun,Melee,Flashlight,Utility,Medical}"]
    LBPB["Layered Blend Per Bone\n(spine_01, MeshSpaceRotationBlend=true)"]
    AO["2D Aim Offset\n(AimYaw x AimPitch)"]
    MTG["Montage Slots\nFullBody | UpperBody | AdditiveHitReact"]
    IK["Control Rig Pass\nCR_Mannequin_BasicFootIK (On-Foot)\nOR CR_TricityVehicleIK (In-Car)\n+ CR_TricityWeaponIK (LeftHandIK + Recoil Spring)"]
    PP["ABP_Manny / Quinn_PostProcess\n(Corrective Pose Drivers)"]

    LOC --> LBPB
    CMB --> LBPB
    LBPB --> AO --> MTG --> IK
    VEH --> IK
    IK --> PP
```

### 3.3 Strict Decoupling: Fictional Weapon Gameplay vs. Visual Asset Bundles
Per Track C requirements and existing `Plugins/TricityWeapons/` design:
- **Authoritative Gameplay Kernel (`TricityDomainKernel.h` + `UTricityEquipmentManagerComponent`):** Owns all fictional Tricity weapon IDs (`wep.vektor_p9`, `wep.tactical_machete`, `wep.carbine_ar4`, `wep.pump_tactical`), fire cooldowns, magazine sizes, deterministic damage/range, server-authoritative ammo deduction from `UTricityInventoryComponent`, and GameplayTags (`Tricity.Equip.State.*`).
- **Visual Bundle Isolation:** `UTricityWeaponDefinition` references visual assets **exclusively via soft pointers** (`TSoftObjectPtr<USkeletalMesh>`, `TSoftClassPtr<ATricityWeaponBase>`, `TSoftClassPtr<UAnimInstance>`). Swapping `FPS Weapon Bundle` for custom Tricity firearms in a future milestone requires **changing zero C++ gameplay logic** — only updating the `DA_Wep_*` DataAssets and ensuring the standard 5 weapon sockets (`GripPoint`, `Muzzle`, `LeftHandIK`, `AmmoEject`, `AimSight`) exist on the replacement skeletal mesh!
