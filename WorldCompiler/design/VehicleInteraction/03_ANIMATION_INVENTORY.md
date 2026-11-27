# 03 — Character Skeleton & Animation Inventory

All local skeleton, rig, and animation entries below are **VERIFIED** directly via UE 5.3.2 Python AssetRegistry and bone inspection on `D:\uegame\amityhorror`.

---

## 1. Local Character Skeletons & Rigs — **VERIFIED**

| Asset | Package Path | Skeleton | Bone Count | Triangles / LODs | Built-in IK Bones | Status |
|---|---|---|---:|---:|---|---|
| **UE5 Manny** | `/Game/Characters/Mannequins/Meshes/SKM_Manny` (+ `SKM_Manny_Simple`) | `/Game/Characters/Mannequins/Meshes/SK_Mannequin` | **161** | 92,178 / 4 LODs | `ik_foot_root`, `ik_foot_l`, `ik_foot_r`, `ik_hand_root`, `ik_hand_gun`, `ik_hand_l`, `ik_hand_r` | **Primary Male Rig (READY)** |
| **UE5 Quinn** | `/Game/Characters/Mannequins/Meshes/SKM_Quinn` (+ `SKM_Quinn_Simple`) | `/Game/Characters/Mannequins/Meshes/SK_Mannequin` (shared!) | **161** | 87,280 / 4 LODs | Identical IK chain (`ik_hand_l/r`, `ik_foot_l/r`) | **Primary Female Rig (READY)** |
| **UE4 Mannequin** | `/Game/Characters/Mannequin_UE4/Meshes/SK_Mannequin` | `/Game/Characters/Mannequin_UE4/Meshes/SK_Mannequin_Skeleton` | **68** | 41,052 / 4 LODs | `ik_foot_root`, `ik_foot_l/r`, `ik_hand_root`, `ik_hand_gun`, `ik_hand_l/r` | **Legacy (Currently assigned to `BP_ThirdPersonCharacter`!)** |
| **FirstPersonArms** | `/Game/FirstPersonArms/Character/Mesh/SK_Mannequin_Arms` | `SK_Mannequin_Arms_Skeleton` | N/A | Arms only | Arms-only FP rig | **Not suitable** for 3P vehicle entry/exit |
| **Paragon Heroes** | `ParagonGreystone`, `ParagonSevarog`, `ParagonSparrow`, `ParagonSunWukong` | UE4-derived custom skeletons | N/A | Combat heroes | Custom | Out of scope for Tricity civilian/horror player |

### Important Verified Rig Finding (`BP_ThirdPersonCharacter`)
`BP_ThirdPersonCharacter` (`/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter`) currently configures `CharacterMesh0` as:
- **SkeletalMesh:** `/Game/Characters/Mannequin_UE4/Meshes/SK_Mannequin` (UE4 68-bone mesh)
- **AnimClass:** `/Game/Characters/Mannequins/Animations/ABP_Quinn` (UE5 `SK_Mannequin` AnimBP)
- **Relative Transform:** `Loc = (0, 0, -89)`, `Rot = (0, 270, 0)` (facing `+X` of capsule).

**Design Implication:** All new Tricity vehicle animations, Control Rigs, and IK setups **must target UE5 `/Game/Characters/Mannequins/Meshes/SK_Mannequin`** so both **`SKM_Manny`** and **`SKM_Quinn`** share 100% of montages and Control Rigs automatically (with zero duplicate retargets between Manny and Quinn!), and `BP_ThirdPersonCharacter` (or a new `BP_TricityPlayerCharacter`) should use `SKM_Manny` / `SKM_Quinn` rather than the legacy UE4 mesh.

---

## 2. Reusable Local IK, Control Rig & Retargeting Assets — **VERIFIED**

All of the following UE 5.3 rigging infrastructure already exists inside `D:\uegame\amityhorror\Content\Characters\`:

| Asset | Package Path | Role in Tricity Vehicle Interaction |
|---|---|---|
| `IK_Mannequin` | `/Game/Characters/Mannequins/Rigs/IK_Mannequin` | Target `IKRigDefinition` for retargeting City Sample / Mixamo / UE4 animations onto Manny & Quinn |
| `RTG_Mannequin` | `/Game/Characters/Mannequins/Rigs/RTG_Mannequin` | Base UE5 Mannequin IK Retargeter |
| `IK_UE4_Mannequin` | `/Game/Characters/Mannequin_UE4/Rigs/IK_UE4_Mannequin` | Source IK Rig for retargeting any free UE4 Marketplace / Mixamo-UE4 vehicle clips |
| `RTG_UE4Manny_UE5Manny` | `/Game/Characters/Mannequin_UE4/Rigs/RTG_UE4Manny_UE5Manny` | Ready-to-use UE4 -> UE5 Mannequin retargeter |
| `CR_Mannequin_BasicFootIK` | `/Game/Characters/Mannequins/Rigs/CR_Mannequin_BasicFootIK` | Existing foot IK Control Rig (disable while seated in vehicle; re-enable on exit!) |
| `CR_Mannequin_Body` | `/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body` | Full-body Control Rig — can be used directly inside UE 5.3 Sequencer to author/polish driving poses and steering-wheel grip offsets! |
| `CR_Mannequin_Procedural` | `/Game/Characters/Mannequins/Rigs/CR_Mannequin_Procedural` | Procedural Control Rig template for building `CR_TricityVehicleIK` |
| `ABP_Manny_PostProcess` / `ABP_Quinn_PostProcess` | `/Game/Characters/Mannequins/Rigs/ABP_*_PostProcess` | Corrective pose-driver post-process AnimBPs (shoulder/thigh/clavicle deformation — keep active in vehicle seats so seated hips and bent elbows deform cleanly!) |
| `ABP_Manny` / `ABP_Quinn` | `/Game/Characters/Mannequins/Animations/ABP_*` | Base locomotion AnimBPs; extend with a **Linked Anim Layer** (`ALI_TricityVehicle`) so locomotion stays untouched |

---

## 3. Complete Local Animation Asset Audit — **VERIFIED**

Every non-pose-driver `AnimSequence` and `BlendSpace1D` in `/Game/Characters/`:

| Asset | Skeleton | Length (s) | Root Motion | Usable for Vehicle? |
|---|---|---:|:---:|---|
| `MM_Idle`, `MF_Idle` | `SK_Mannequin` | 7.57 / 4.33 | False | On-foot approach idle only |
| `MM_Walk_Fwd`, `MM_Walk_InPlace`, `MF_Walk_Fwd` | `SK_Mannequin` | 2.73 / 1.87 | False | Approach walk to door before warp |
| `MM_Run_Fwd`, `MF_Run_Fwd` | `SK_Mannequin` | 1.90 / 1.77 | False | Sprint approach to vehicle |
| `BS_MM_WalkRun`, `BS_MF_Unarmed_WalkRun` | `SK_Mannequin` | BlendSpace1D | False | Approach locomotion blend |
| `MM_Jump`, `MM_Fall_Loop`, `MM_Land` | `SK_Mannequin` | 0.87 / 3.00 / 0.87 | False | Bailout / fall recovery |
| `MM_T_Pose` | `SK_Mannequin` | 0.033 | False | IK Rig retarget calibration |
| `Jog_Fwd` (UE4) | `SK_Mannequin_Skeleton` | 1.97 | False | Unused |

### Local Vehicle Animation Coverage Summary — **VERIFIED**
| Required Animation Category | Count Locally Available |
|---|---:|
| Vehicle entry animations (Driver / Passenger) | **0** |
| Vehicle exit animations (Driver / Passenger) | **0** |
| Seated driving / passenger idle poses | **0** |
| Door handle open / close animations | **0** |
| Steering left / right / reverse look-back animations | **0** |
| Vehicle interaction AnimMontages / Notifies | **0** |

---

## 4. Reusable Epic City Sample Animation Catalog (Available Free via Fab) — **VERIFIED**

Confirmed directly in `D:\uegame\vehicle-ref-research\City-Sample` (`git ls-tree HEAD Content/Crowd/Character/Anims/Interacts`):

| Asset Name | Type | Purpose | Skeleton / Retarget Target |
|---|---|---|---|
| `Vehicle_HeroCar_Enter_C` (+ `_Montage`) | `AnimSequence` / `AnimMontage` | Driver-side car entry (open door, step in, sit, close door) | City Sample Crowd/MetaHuman -> Retarget to UE5 `SK_Mannequin` (`Manny`/`Quinn`) |
| `Vehicle_HeroCar_Enter_C_Passenger` (+ `_Montage`) | `AnimSequence` / `AnimMontage` | Passenger-side car entry | City Sample -> Retarget to `SK_Mannequin` |
| `Vehicle_HeroCar_Exit` | `AnimSequence` | Car exit (open door, step out, stand up, close door) | City Sample -> Retarget to `SK_Mannequin` |
| `Vehicle_HeroCar_Loop` | `AnimSequence` | Seated driving idle loop (hands positioned for wheel) | City Sample -> Retarget to `SK_Mannequin` |
| `VehTruck_Vehicle04_Enter_C` (+ `_Montage`) | `AnimSequence` / `AnimMontage` | High-cab truck/SUV driver climb-in entry (ideal for Mahindra Scorpio/Bolero/trucks!) | City Sample -> Retarget to `SK_Mannequin` |
| `VehTruck_Vehicle04_Enter_C_Passenger` (+ `_Montage`) | `AnimSequence` / `AnimMontage` | High-cab truck/SUV passenger entry | City Sample -> Retarget to `SK_Mannequin` |
| `VehTruck_Vehicle04_Exit` | `AnimSequence` | High-cab truck/SUV exit | City Sample -> Retarget to `SK_Mannequin` |
| `VehTruck_Vehicle04_Loop` | `AnimSequence` | High-cab seated driving loop | City Sample -> Retarget to `SK_Mannequin` |
| `AnimNotify_MotionWarp_Car` | `AnimNotify` | Motion Warping sync marker inside entry montages | Reference blueprint for our C++ `UAnimNotifyState_TricityVehicleWarp` |
| `CAS_HeroCar`, `CAS_Truck`, `CAS_Roles` | `ContextualAnimSceneAsset` | Multi-actor synchronized entry/exit scene definitions | Optional reference; our C++ state machine works with or without `ContextualAnimation` |

### LHD ↔ RHD Mirroring Strategy Using UE 5.3 Native `UMirrorDataTable`
Because City Sample's `Vehicle_HeroCar_Enter_C` enters from the **left side** (US driver side, `-Y`) and `Vehicle_HeroCar_Enter_C_Passenger` enters from the **right side** (`+Y`):
1. On an **Indian Right-Hand Drive (RHD)** vehicle (driver sits at `+Y` right side):
   - **Driver entry** uses **`UMirrorDataTable` (`MDT_Mannequin`)** applied to `Vehicle_HeroCar_Enter_C` (or `Vehicle_HeroCar_Enter_C_Passenger` with steering-hand IK blend-in!) so the character enters from the **right door**, grabs the handle naturally with the left/right hand, slides into the right-hand driver seat, and reaches onto the RHD steering wheel.
   - **Passenger entry** mirrors cleanly onto the left door (`-Y`).
   - UE 5.3's `UAnimMontage` / AnimGraph `Mirror` node (`FAnimNode_Mirror`) supports runtime bone-mirroring across the YZ plane for `SK_Mannequin` (all `*_l` <-> `*_r` bones + `ik_hand_l` <-> `ik_hand_r` + `ik_foot_l` <-> `ik_foot_r`!), halving the total animation authoring budget for RHD + LHD!
2. Full missing-clip gap list and authoring workflow are detailed in [08_MISSING_ANIMATION_ASSETS.md](08_MISSING_ANIMATION_ASSETS.md).
