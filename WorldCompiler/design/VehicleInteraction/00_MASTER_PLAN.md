# Tricity — Animated Vehicle Interaction System: Master Plan

- **Project:** `D:/uegame/amityhorror` (Amity Horror / Tricity Open World: Mohali, Chandigarh, Panchkula)
- **Engine:** Unreal Engine `5.3.2` (Chaos Vehicles, Enhanced Input, Control Rig, Motion Warping, IK Rig)
- **Existing Vehicle:** `/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn` (`SKM_SportsCar`)
- **Existing Test Map:** `/Game/Tricity_UT/Simulation/Tricity_VehicleLab`
- **Status:** **Phase 1–4 Research & Architecture Design Complete (Read-Only Audit, 2026-11-25).** Zero project assets, maps, Chaos vehicle physics, road geometry, or multiplayer worktree files have been modified.

Every factual claim in this folder uses the project's verification labels:

| Label | Meaning |
|---|---|
| **VERIFIED** | Directly inspected from primary sources in this session: UE 5.3 Python asset/bone dump of `amityhorror`, `git`/GitHub API metadata and source trees of the 6 reference repos in `D:\uegame\vehicle-ref-research\`, or `TricityNetworking` C++ headers. |
| **INFERRED** | Engineering derivation grounded in verified data (e.g., socket offsets derived from `SKM_SportsCar` bounding box and wheelbase). |
| **UNVERIFIED** | Not directly inspected in UE runtime (e.g., third-party LFS binary blueprints not checked out, or Fab assets not yet downloaded locally). |

---

## 1. Executive Summary & Core Findings

### 1.1 Existing Vehicle Verdict (`SportsCar_Pawn` / `SKM_SportsCar`) — **VERIFIED**
Direct UE 5.3 Python skeleton, material, PhysicsAsset, and Blueprint component inspection proves that the current Chaos `SportsCar_Pawn` **cannot support animated doors or interior seating out of the box**:
- **27 bones total**: `Root`, 4 wheel physics bones (`Phys_Wheel_FL/FR/BL/BR` + `_end`), 2 axles (`Axle_Front/Back`), and 8 damper bones (`Axle_Damper_*`, `Damper_*`).
- **0 door hinge bones**, **0 steering wheel bones**, **0 seat meshes**, **0 mesh sockets**, **0 interior material slots** (only 5 exterior/wheel slots: `ChassisMaterial`, `GlassMaterial`, `BodyMaterial`, `WheelMaterial`, `TireMaterial`).
- **PhysicsAsset (`SportsCar_PhysicsAsset`)**: 5 bodies and 4 constraints (single solid chassis + 4 wheels).
- **Keep Chaos Physics**: `UChaosWheeledVehicleMovementComponent` (`mass = 1500 kg`, 4 wheels, `SportsCar_AnimBP` inheriting `UVehicleAnimationInstance`) works reliably in `Tricity_VehicleLab` and **must NOT be replaced**.

### 1.2 Local Asset & Plugin Availability — **VERIFIED**
- **Characters:** UE5 Mannequins `SKM_Manny` (161 bones, 92,178 tris, 4 LODs) and `SKM_Quinn` (161 bones, 87,280 tris, 4 LODs) sharing `/Game/Characters/Mannequins/Meshes/SK_Mannequin` with full `ik_hand_root/gun/l/r` and `ik_foot_root/l/r` chains, plus `IK_Mannequin`, `RTG_Mannequin`, `CR_Mannequin_BasicFootIK`, `CR_Mannequin_Body`, `CR_Mannequin_Procedural`, and UE4↔UE5 retargeters (`RTG_UE4Manny_UE5Manny`).
- **Existing Blueprint Mismatch Discovered:** `BP_ThirdPersonCharacter` currently binds the **UE4 Mannequin** mesh (`/Game/Characters/Mannequin_UE4/Meshes/SK_Mannequin`, 68 bones) to UE5 `ABP_Quinn`. Vehicle interaction must target the UE5 `SK_Mannequin` skeleton (`SKM_Manny` / `SKM_Quinn`) as primary while preserving retargeting compatibility.
- **Animations Locally Available:** **0** vehicle entry, exit, door-interaction, seated driving, or steering animations exist in `amityhorror` or sibling project `MyProject7`.
- **UE 5.3 Engine Plugins Already Installed Locally (Zero Download):** `MotionWarping`, `AnimationWarping`, `ControlRig`, `IKRig`, `FullBodyIK`, `ContextualAnimation`, `ChaosVehiclesPlugin`, `EnhancedInput`.

### 1.3 Best Free Reusable Assets & Reference Architecture — **VERIFIED**
1. **Primary Architectural Blueprint:** **Epic City Sample** (`Mccrae15/City-Sample`, UE 5.3) — verified C++ source (`ACitySampleVehicleBase`, `UDrivableVehicleComponent`, `UCitySampleInteractionComponent`, `ACitySamplePlayerController`, `URootMotionModifier_CitySampleSimpleWarp`, `UCitySampleCam_Driving`) + Contextual Animation vehicle interacts (`Vehicle_HeroCar_Enter_C`, `Vehicle_HeroCar_Enter_C_Passenger`, `Vehicle_HeroCar_Exit`, `Vehicle_HeroCar_Loop`, `VehTruck_Vehicle04_*`).
2. **Primary Free Production Vehicle Pack:** **Epic Games `City Sample Vehicles` (Free on Fab, UE-Only EULA)** — verified via `GTA6_Core_Logic` and `Free-City` manifests to provide **6 Chaos-rigged vehicles** (`vehicle01_Van` through `vehicle06_Car`) with interiors, doors, shared `SK_Vehicle` / `ABP_Vehicle` / `CR_Vehicle`, and direct compatibility with City Sample's entry/exit/loop animations.
3. **Secondary C++ Technique Reference (MIT, UE 5.3.0):** **`Sixze/ALS-Refactored` (branch `4.13`)** — provides production Control Rig Hand IK units (`FAlsRigUnit_HandIkRetargeting`, `FAlsRigUnit_CalculatePoleVector`) and moving-primitive networked `FRootMotionSource_Mantling` patterns ideal for entering/exiting moving or bumped vehicles in multiplayer.
4. **Tricity Right-Hand Drive (RHD) Requirement:** Chandigarh/Mohali/Panchkula traffic is **left-hand traffic / Right-Hand Drive (driver on vehicle +Y right side)**. Because Epic City Sample vehicles and animations are **Left-Hand Drive (LHD)**, our design natively supports **both RHD and LHD** via data-driven `UTricityVehicleSeatProfile` DataAssets and UE 5.3 `UMirrorDataTable` montage mirroring.

---

## 2. High-Level System Architecture

```mermaid
flowchart TD
    PlayerChar["ACharacter (Manny / Quinn)"] --> OccComp["UTricityVehicleOccupantComponent<br/>(MotionWarping + AnimState + HandIK)"]
    PlayerChar --> InterComp["UTricityInteractionComponent<br/>(Authoritative E-Key Validation)"]
    Vehicle["AWheeledVehiclePawn<br/>(Chaos Vehicle Physics Untouched)"] --> VehIntComp["UTricityVehicleInteractionComponent<br/>(Seat State, Door Driver, Sweeps, Profiles)"]
    VehIntComp --> SeatProfile["UTricityVehicleSeatProfile (DataAsset)<br/>RHD / LHD Seats, Sockets, Montages, IK"]
    VehIntComp --> DoorAnim["Vehicle AnimBP / ControlRig<br/>(Door Hinge Angles + Steering Wheel Bone)"]
    OccComp --> CharAnim["Character AnimBP + CR_TricityVehicleIK<br/>(Root-Motion Entry/Exit + Handle & Wheel IK)"]
    PC["APlayerController / ATricityPlayerController"] -->|"Driver Only: Possess(Vehicle)<br/>Passenger: Keep Char Possessed"| VehIntComp
    PC --> IMC["Enhanced Input Context Swap<br/>IMC_OnFoot <-> IMC_VehicleTransition <-> IMC_VehicleDriver/Passenger"]
    PC --> Cam["Camera Blend Manager<br/>OnFoot -> Entry Orbit -> Chase/Interior Driving Cam"]
    VehIntComp -.->|"Future MP Hook"| Net["TricityNetworking<br/>ITricityInteractableInterface + Replicated Seats"]
```

---

## 3. Core Design Pillars

1. **Zero Instant Teleportation:** Characters always approach the door via root-motion **Motion Warping** (`Warp_ApproachToDoor` -> `Warp_DoorToSeat`), grasp the handle via **Hand IK**, swing the door via synchronized notifies/curves, sit cleanly in the seat socket, close the door, and grip the steering wheel via **Two-Hand Steering IK**.
2. **Chaos Physics Preserved:** `UChaosWheeledVehicleMovementComponent` remains untouched. During entry/exit, the vehicle can be softly braked/parked via `SetParked(true)` (like City Sample's `PlayerDrivingDelay`) when stationary, or abort/bail safely if moving above threshold speed.
3. **Reusable, Vehicle-Agnostic Component Architecture:** Any `AWheeledVehiclePawn` gains full GTA-style entry/exit by adding `UTricityVehicleInteractionComponent` and assigning a `UTricityVehicleSeatProfile` DataAsset (supporting 2-door sports cars, 4-door sedans/SUVs, vans, trucks, and future Indian auto-rickshaws/buses).
4. **RHD & LHD Parity:** Every seat defines `SeatSide` (`Left` / `Right` / `Center`), `SeatRole` (`Driver` / `FrontPassenger` / `RearLeft` / `RearRight` / `Bench`), `bMirrorEntryExitMontage`, and explicit bone/socket bindings.
5. **Multiplayer-First Authoritative Contracts:** Every state transition routes through server-authoritative seat reservation (`FTricityVehicleSeatRuntimeState`), compatible with `ATricityPlayerController::ServerRequestInteract` and `ITricityInteractableInterface` in `Plugins/TricityNetworking/`.

---

## 4. Document Index (`WorldCompiler/design/VehicleInteraction/`)

| # | Document | Scope |
|---|---|---|
| `00` | `00_MASTER_PLAN.md` | Executive summary, verified findings, architecture overview, index |
| `01` | `01_REPOSITORY_ANALYSIS.md` | Pre-clone metadata & deep C++/BP/asset analysis of all 6 reference repositories |
| `02` | `02_EXISTING_VEHICLE_RIG.md` | UE 5.3 verified audit of `SportsCar_Pawn` / `SKM_SportsCar` & replacement vehicle selection |
| `03` | `03_ANIMATION_INVENTORY.md` | Verified local skeleton/animation/rig audit (`Manny`, `Quinn`, `UE4_Mannequin`) & City Sample anim catalog |
| `04` | `04_DOOR_AND_SEAT_SOCKET_SPEC.md` | Standardized vehicle bone/socket naming, RHD/LHD coordinate conventions, `UTricityVehicleSeatProfile`, door curves & sweeps |
| `05` | `05_MOTION_WARPING_AND_IK.md` | Motion Warping windows, Door Handle Hand IK, Steering Wheel Two-Hand IK, Control Rig & AnimNotify specs |
| `06` | `06_VEHICLE_INTERACTION_STATE_MACHINE.md` | Complete C++ component APIs, state machine, possession switching, Enhanced Input, cameras, blocked doors & abort recovery |
| `07` | `07_MULTIPLAYER_COMPATIBILITY.md` | Integration with `TricityNetworking`, authoritative seat ownership, Driver vs Passenger replication, late-join & Android budgets |
| `08` | `08_MISSING_ANIMATION_ASSETS.md` | Exact animation gap table, 3 free acquisition/retargeting workflows, RHD `UMirrorDataTable` pipeline |
| `09` | `09_IMPLEMENTATION_ROADMAP.md` | Phased M0–M6 build plan, `Tricity_VehicleLab` automated verification tests, budgets & risk register |
