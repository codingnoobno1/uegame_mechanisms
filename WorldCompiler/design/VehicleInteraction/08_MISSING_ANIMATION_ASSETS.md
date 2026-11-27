# 08 — Missing Animation Assets & Acquisition / Authoring Plan

As **VERIFIED** in [03_ANIMATION_INVENTORY.md](03_ANIMATION_INVENTORY.md), `D:\uegame\amityhorror` currently contains **zero** vehicle entry, exit, door-interaction, seated driving, or steering animations. This document catalogs every missing clip and defines the exact free acquisition, retargeting, RHD mirroring, and placeholder-validation strategy.

---

## 1. Complete Missing Animation Matrix (Target Skeleton: UE5 `SK_Mannequin` — Manny & Quinn)

| Priority | Clip ID | Type | Root Motion | Purpose | Source Available Free? |
|---|---|---|:---:|---|---|
| **P0 (MVP)** | `AM_Veh_Car_Enter_Driver_L` | `AnimMontage` | **Yes** | Approach, open left door, step in, sit, close door | **YES** — Epic City Sample `Vehicle_HeroCar_Enter_C` (Free on Fab) |
| **P0 (MVP)** | `AM_Veh_Car_Enter_Driver_R` *(Indian RHD)* | `AnimMontage` | **Yes** | Right-side driver entry (Mohali/Chandigarh RHD) | **DERIVED FREE** via UE 5.3 `UMirrorDataTable` (`MDT_Mannequin`) on `Enter_Driver_L` or `Enter_Passenger_R` |
| **P0 (MVP)** | `AM_Veh_Car_Exit_Driver_L` | `AnimMontage` | **Yes** | Open left door, swing legs out, stand up, close door | **YES** — Epic City Sample `Vehicle_HeroCar_Exit` (Free on Fab) |
| **P0 (MVP)** | `AM_Veh_Car_Exit_Driver_R` *(Indian RHD)* | `AnimMontage` | **Yes** | Right-side driver exit | **DERIVED FREE** via `UMirrorDataTable` on `Exit_Driver_L` |
| **P0 (MVP)** | `AS_Veh_Car_Drive_Idle` | `AnimSequence` (Loop) | No | Seated driving base pose (pelvis/legs/torso; arms driven by Steering IK!) | **YES** — Epic City Sample `Vehicle_HeroCar_Loop` (Free on Fab) |
| **P1 (Co-op)** | `AM_Veh_Car_Enter_Pass_R` / `_L` | `AnimMontage` | **Yes** | Passenger entry (front & rear doors) | **YES** — Epic City Sample `Vehicle_HeroCar_Enter_C_Passenger` + Mirror |
| **P1 (Co-op)** | `AS_Veh_Car_Passenger_Idle` | `AnimSequence` (Loop) | No | Relaxed seated passenger pose (hands on lap/armrest; allows flashlight overlay) | **AUTHOR / FREE** — Mixamo *"Sitting Idle"* or 1-frame Control Rig pose from `CR_Mannequin_Body` + breathing additive |
| **P1 (SUV/Truck)** | `AM_Veh_Truck_Enter_L/R`, `Exit`, `Loop` | `AnimMontage` / `Seq` | **Yes** / No | High-cab climb-in for SUVs/vans/trucks (Scorpio/Bolero/Van) | **YES** — Epic City Sample `VehTruck_Vehicle04_Enter_C`, `_Passenger`, `_Exit`, `_Loop` |
| **P2 (Polish)** | `AS_Veh_Car_Steer_Left` / `Steer_Right` | `AnimSequence` (Additive/BS1D) | No | Subtle shoulder/torso twist synced with steering wheel IK | **AUTHOR** in UE 5.3 Sequencer using existing `CR_Mannequin_Body` (~30 min!) |
| **P2 (Polish)** | `AS_Veh_Car_Reverse_LookBack` | `AnimSequence` | No | Head/torso twist looking over inner shoulder while reversing | **AUTHOR** in UE 5.3 Sequencer using `CR_Mannequin_Body` (~15 min!) |
| **P2 (Blocked Door)** | `AM_Veh_Car_Shuffle_LtoR` / `RtoL` | `AnimMontage` | **Yes** | Slide across center console when driver door is blocked | **AUTHOR** in Sequencer (`CR_Mannequin_Body`) or Mixamo/Cascadeur |
| **P2 (Driving)** | `AM_Veh_Car_GearShift_L` *(RHD)* / `_R` *(LHD)* | `AnimMontage` (UpperBody Slot) | No | Quick `0.45 s` hand drop to gear stick on gear change | **AUTHOR** in Sequencer (`CR_Mannequin_Body`, ~15 min!) |
| **P3 (Horror/Action)** | `AM_Veh_Car_Bailout_L/R` | `AnimMontage` | **Yes** | High-speed jump/roll out of moving car | **FREE** — Mixamo *"Dive Roll"* / *"Jump Out"* retargeted + Physics Ragdoll blend |
| **P3 (Horror)** | `AM_Veh_Car_DoorLocked_Try` | `AnimMontage` | No | Pull locked door handle twice and step back (horror tension!) | **AUTHOR** in Sequencer (`CR_Mannequin_Body`) + Handle IK (~15 min!) |

---

## 2. Ranked Acquisition & Retargeting Paths (Zero Paid Purchases Needed)

### Path 1 (Recommended Primary): Official Epic `City Sample` + `City Sample Vehicles` from Fab (Free, UE-Only EULA)
1. **Acquire cleanly via Epic Games Launcher / Fab** (NOT from unlicensed third-party GitHub mirrors!):
   - Add **City Sample Vehicles** (smaller standalone pack: 6 Chaos vehicles with doors, interiors, `SK_Vehicle`, `ABP_Vehicle`, `CR_Vehicle`).
   - Add **City Sample** into a temporary staging project on `F:\` (`64.9 GB` free!) and **Migrate ONLY** the `Content/Crowd/Character/Anims/Interacts/` folder (~8 vehicle animations + skeleton + IK rig) into `D:\uegame\amityhorror\Content\Tricity_UT\Animations\Vehicles\Source_CitySample\`.
   - Delete the staging project on `F:\` once migrated so disk stays clean!
2. **Retarget to UE5 `SK_Mannequin` (Manny & Quinn):**
   - Create `IK_CitySampleCrowd` -> `RTG_CitySample_to_UE5Manny` targeting existing `/Game/Characters/Mannequins/Rigs/IK_Mannequin`.
   - Export retargeted clips into `/Game/Tricity_UT/Animations/Vehicles/Mannequin/` (`AS_Veh_Car_Enter_L`, `AS_Veh_Car_Exit_L`, `AS_Veh_Car_Drive_Idle`, `AS_Veh_Truck_*`).
   - Verify on every retargeted entry/exit clip:
     - `EnableRootMotion = true`
     - `ForceRootLock = false`
     - `RefPose` pelvis height matches `SKM_Manny` (`Z ≈ 90 cm` standing) with zero floating feet.
3. **Generate Indian RHD Variants via Native UE 5.3 `UMirrorDataTable`:**
   - Create `MDT_UE5Mannequin` (`MirrorDataTable` -> Auto-Populate from `SK_Mannequin`, verify `_l <-> _r` pairs including `ik_hand_l <-> ik_hand_r`, `ik_foot_l <-> ik_foot_r`, `thigh_l <-> thigh_r`, `clavicle_l <-> clavicle_r`).
   - Bake mirrored `AnimSequence`s (`_R` variants) OR apply `Mirror` AnimGraph node at runtime when `FTricitySeatDefinition::bMirrorMontages == true`. Baking static `_R` sequences is preferred for P0 because it allows independent AnimNotify tweaks and zero runtime mirror CPU cost on Android!

### Path 2 (Zero-Download Supplemental Clips): Free Mixamo / MocapOnline
- Use Adobe Mixamo (free, royalty-free commercial license) for supplemental clips not in City Sample:
  - *Sitting Idle* -> Passenger Idle (`AS_Veh_Car_Passenger_Idle`)
  - *Driving* -> Backup steering/seated pose if City Sample download is deferred
  - *Entering Car* / *Exiting Car* (note: Mixamo's car animations lack root motion by default — requires transferring `Hips` XY translation to `root` bone in Blender or UE 5.3 Control Rig before enabling Motion Warping!).
- Retarget Mixamo FBX -> `IK_Mixamo` -> existing `IK_Mannequin` (`SK_Mannequin`).

### Path 3 (In-Engine Polish & Horror-Specific Clips): UE 5.3 Sequencer + Existing `CR_Mannequin_Body`
- `D:\uegame\amityhorror` **already contains** `/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body` (**VERIFIED**)!
- Authoring `GearShift`, `Reverse_LookBack`, `Steer_Left/Right` additive poses, `DoorLocked_Try`, and `Shuffle_LtoR` directly in UE 5.3 Sequencer using `CR_Mannequin_Body` takes < 2 hours total, produces native `SK_Mannequin` animations with zero retarget drift, and requires zero external software!

---

## 3. Required Animation Montage Authoring Checklist

Before any entry/exit montage is marked production-ready, verify all 7 items:
1. **Skeleton:** `/Game/Characters/Mannequins/Meshes/SK_Mannequin` (works identically on `SKM_Manny` and `SKM_Quinn`).
2. **Root Motion:** `bEnableRootMotion = true` on entry, exit, and shuffle clips; smooth root trajectory from door approach into seat origin.
3. **Motion Warp Windows:** `Warp_ApproachToDoor` + `Warp_DoorToSeat` (Entry) and `Warp_SeatToExit` (Exit) configured with `URootMotionModifier_TricityVehicleWarp`.
4. **Door Sync Notifies:** `UAnimNotify_TricityVehicleDoor(Open)` aligned with exact frame hand pulls handle; `UAnimNotify_TricityVehicleDoor(Close)` aligned with interior hand pull.
5. **Hand IK NotifyStates:** `UAnimNotifyState_TricityVehicleHandIK` spanning contact frames on `ExteriorHandle` and `InteriorHandle` (`BlendIn = 0.12 s`, `BlendOut = 0.15 s`).
6. **Attach / Detach Notify:** `UAnimNotify_TricitySeatAttach(true)` at pelvis contact with seat; `UAnimNotify_TricitySeatAttach(false)` right before legs step onto ground.
7. **Cancel & Early-Blend-Out Windows:** `UAnimNotifyState_TricityCancelWindow` on approach frames (`0.00–0.22`) and post-exit door-close tail (`0.82–1.00`) so movement feels crisp and GTA-responsive.

---

## 4. Phase-A Engineering Unblocker (Before Fab Download)
While the Epic Fab download of `City Sample Vehicles` + `City Sample` is queued, Milestone M1–M2 C++ development can proceed immediately using **procedural Control Rig prototype poses** (`CR_Mannequin_Body` 3-keyframe test montages with real root motion + notifies + `Warp_DoorToSeat`) — **explicitly NOT instant teleportation** — validating every C++ state transition, warp modifier, door curve, Hand IK solver, possession handoff, and multiplayer lock on `Tricity_VehicleLab`, then dropping in the retargeted City Sample montages with zero C++ changes!
