# Reusable Vehicle Animation Framework & Inventory (Track B)

**Project:** Tricity (`D:/uegame/amityhorror`)  
**Engine Target:** Unreal Engine **5.3.2** (Locked — `MotionWarping`, `AnimationWarping`, `ControlRig`, `IKRig`, `FullBodyIK`, `ChaosVehiclesPlugin` all verified enabled in `amityhorror.uproject`)  
**Existing C++ Spine Verified:** `Plugins/TricityVehicleInteraction/` (already compiled!) + `Plugins/TricityNetwork/UTricityNetworkedVehicleComponent` (already compiled!)

---

## 1. Reuse-First Audit: What Tricity Already Has Compiled

Before writing any custom vehicle animation code, we audited `Plugins/TricityVehicleInteraction/Source/TricityVehicleInteraction/Public/`:

| Existing Compiled C++ Class | Verified Capabilities Already Implemented | Remaining Gaps to Fill in G2–G3 |
|---|---|---|
| **`UTricityVehicleInteractionComponent`** | Atomic server seat reservation (`ServerTryReserveSeat`), `FFastArraySerializer` replicated seats & doors (`FTricityVehicleSeatRepArray`, `FTricityDoorRepArray`), obstacle-aware door arc sweeps (`EvaluateDoorClearance`), grounded exit capsule validation (`EvaluateExitClearance`), steering/shifter world transforms, `IsVehicleFlipped()`, `ForceEjectAllOccupants()`, `bParkWhenDriverAbsent` | Add `GetPedalFootWorldTransform()` for Foot/Pedal IK; expose `ITricityStreamingVehicleTelemetry` read-only hook |
| **`UTricityVehicleOccupantComponent`** | Complete 13-state `ETricityVehicleInteractState` FSM (`OnFoot`..`EmergencyBailout`), Motion Warping target binder, `FTricityVehicleHandIKState` telemetry (`Left/RightHandIKAlpha`, `SteeringNormalized`, `LateralGSpineRollDeg`, `HeadLookIntoTurnYawDeg`), driver possession transfer/restore, `QuinnSeatOffsetCm` | Add longitudinal accel/brake pitch lean; unify Enhanced Input IMC switching (`IMC_Driving` / `IMC_Passenger`) |
| **`UTricityVehicleSeatProfile`** | `UPrimaryDataAsset` supporting `ETricityDriveHandedness::RightHandDrive` (default) & `LeftHandDrive`, per-door swing curves, per-seat `EnterMontage` / `ExitMontage` / `ShuffleAcrossMontage` / `SeatedIdleAnim`, `bMirrorMontages`, `MaxSteeringHandIKAngleDeg = 110°` | Author concrete `.uasset` profiles (`DA_SeatProfile_HeroSedan_RHD`, `_LHD`) + compose inside `UTricityVehicleDefinition` |
| **`UTricityVehicleAnimInstance`** | Subclasses `UVehicleAnimationInstance` (preserves Chaos wheels/suspension!), exposes `DoorAngle_FL/FR/RL/RR`, `DoorAnglesById`, `SteeringWheelAngleDeg`, `bHasDriver` | Add `PedalThrottleAlpha`, `PedalBrakeAlpha`, `SuspensionCompression[4]`, light/indicator states |
| **`URootMotionModifier_TricityVehicleWarp`** + **`TricityVehicleAnimNotifies`** | Dynamic vehicle-local Motion Warping & synchronized door/seat/hand-IK AnimNotifies | Bind directly onto imported G2 vehicle montages |

**Critical Coexistence Guard:** Legacy single-player `Source/amityhorror/TricityVehicleEnterExit.*` (`UTricityVehicleEnterExitSubsystem`) MUST stay preserved for `Tricity_VehicleLab` automated C3 baselines while remaining auto-disabled whenever `UTricityVehicleOccupantComponent` is present on the character.

---

## 2. Reusable 10-Stage Vehicle Animation Framework Design

Every required stage maps cleanly onto our existing C++ FSM, UE 5.3.2 `MotionWarping`, `ControlRig` (`CR_TricityVehicleIK`), and `UMirrorDataTable` (`MDT_UE5Mannequin` for Indian RHD):

| # | Required Vehicle Behavior | FSM State (`ETricityVehicleInteractState`) | Animation & Procedural Driver | IK / Motion Warping / Notifies |
|---:|---|---|---|---|
| 1 | **Approach vehicle** | `ApproachingDoor` | Existing `MM_Walk_Fwd` / `MF_Walk_Fwd` (`SK_Mannequin`) + local nav/steering toward `DoorApproach_<ID>` (`Dist > 115 cm`; cancelable via WASD) | `Warp_ApproachToDoor` engages within `<= 115 cm`; capsule ignores `ECC_Vehicle` |
| 2 | **Open door** | `OpeningDoor` | Entry montage opening section (mirrored via `UMirrorDataTable` for RHD `FR` seat) | `AnimNotify_TricityVehicleDoor(Open)` triggers `TriggerDoorCommand(Open)` clamped by `EvaluateDoorClearance`; `HandIK -> ExteriorHandle` |
| 3 | **Enter vehicle** | `EnteringSeat` | Root-motion seat entry montage (or `ShuffleAcrossMontage` if primary door blocked `< 45°`) | `URootMotionModifier_TricityVehicleWarp` (`Warp_DoorToSeat` in vehicle-local space so gentle suspension bounce never drifts alignment!) |
| 4 | **Sit** | `EnteringSeat -> ClosingDoor` | Blend to `SeatedIdleAnim` + `ABP_Manny/Quinn_PostProcess` pose-driver corrective hips | `AnimNotify_TricitySeatAttach(true)` attaches to `Seat_<ID>`, sets `MOVE_None`, disables ground Foot IK (`bDisableGroundFootIK = true`), applies `QuinnSeatOffsetCm` |
| 5 | **Close door** | `ClosingDoor` | Reach-and-pull door closing section of entry montage | `AnimNotify_TricityVehicleDoor(Close)` latches door; `HandIK -> InteriorHandle` blends out to steering/lap |
| 6 | **Drive** | `Seated` (Driver) | `ALI_TricityVehicle` Linked Anim Layer: `AS_Driver_SeatedIdle` base + `LateralGSpineRollDeg` + longitudinal accel/brake lean + `HeadLookIntoTurnYawDeg` + optional RHD left-hand `GearShifter` upper-body montage | Driver `PC->Possess(Vehicle)` + `IMC_Driving`; `1.2 s` ignition ramp (`IgnitionDrivingDelaySec`) before Chaos throttle unlocks |
| 7 | **Procedural steering** | `Seated` (Driver) | **`CR_TricityVehicleIK` (UE 5.3 Control Rig + Full Body IK)**: reads `SteeringHand_L` / `SteeringHand_R` world sockets rotated by `SteeringWheelAngleDeg` (clamped to `±110°` via `MaxSteeringHandIKAngleDeg` to prevent forearm crossover!) + shoulder/clavicle follow-through + Pedal Foot IK (`Pedal_Accel`/`Pedal_Brake`) | Driven live from `FTricityVehicleHandIKState` (`UTricityVehicleOccupantComponent`) — works identically on Sedans, SUVs, Trucks, and future RHD vehicles with **zero hand-keyed steering clips needed!** |
| 8 | **Passenger seating** | `Seated` (Front/Rear Passenger) | `ALI_TricityVehicle` passenger idle (`AS_Passenger_SeatedIdle` + subtle inertial G-lean & look-at head aim) | Passenger **never** possesses vehicle (`bReplicateMovement = false`, `MOVE_None`, `IMC_Passenger`) — zero rubber-banding at 150+ km/h! |
| 9 | **Park** | `Seated -> OpeningDoorForExit` | Zero Chaos inputs + `SetParked(true)` / handbrake engaged (`Speed <= 250 cm/s`) before exit validation | `EvaluateDoorClearance` + `EvaluateExitClearance` (ground trace + slope `Normal.Z >= 0.65` + standing capsule sweep + Sukhna water rejection) |
| 10 | **Exit vehicle** | `OpeningDoorForExit -> ExitingSeat -> ClosingDoorAfterExit -> OnFoot` | Exit montage (`UMirrorDataTable` for RHD `FR`) -> `Warp_SeatToExit` onto grounded exit transform -> restore `PC->Possess(Character)`, `MOVE_Walking`, capsule collision, `IMC_OnFoot` (with early WASD cancel on door close!) | High-speed `> 250 cm/s` branches to `EmergencyBailout` (`0.65x` velocity + dive roll); flipped vehicle branches to `EmergencyCrawlOut` |

---

## 3. Exact Vehicle Animation Inventory & Source Matrix

**Canonical Target Skeleton:** `/Game/Characters/Mannequins/Meshes/SK_Mannequin` (`161` bones — shared by `SKM_Manny` and `SKM_Quinn`).  
**Current Local Inventory on Disk:** **`0` vehicle character animations** (only `12` unarmed on-foot clips + `56` corrective pose drivers exist locally).

### Critical Research Finding: Mixamo & Free Repository Reality Check
- **Adobe Mixamo:** Does **NOT** have comprehensive multi-side car enter/exit sets on a root bone (`mixamorig:Hips` has **no `root` bone**!). Available Mixamo clips (`Driving`, `Sitting Idle`, `Entering Car` / `Sit To Stand`, `Dive Roll`) are commercially usable at `$0`, **require a 1-time Blender root-bone insertion (`Hips XY -> root`)** for any Motion-Warped enter/exit clip, and serve cleanly as **Tier 1 Lean** assets (`~15–25 MB`).
- **CMU Mocap Database:** Contains **0** car door enter/exit animations.
- **Quaternius / KinemIQ Universal Animation Library (`CC0 1.0 Public Domain`):** Provides clean CC0 seated/driving idle loops usable without attribution; lacks door-interaction enter/exit.
- **Epic `City Sample` (`Content/Crowd/Character/Anims/Interacts/`):** Contains 8 AAA UE 5.3 mocap clips (`Vehicle_HeroCar_Enter_C`, `Vehicle_HeroCar_Enter_C_Passenger`, `Vehicle_HeroCar_Loop`, `Vehicle_HeroCar_Exit`, plus `VehTruck_Vehicle04_*`). **Storage constraint:** Full `City Sample` is `~90–100 GB`, which exceeds free space on `D: (75.20 GB)` and `F: (64.94 GB)` — therefore treated as an **optional Tier 2 upgrade** (only if temporary external staging is provided) rather than a hard blocker!
- **In-Engine UE 5.3 Sequencer (`CR_Mannequin_Body`, already local!):** Already exists at `/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body` (`11.3 MB`) — enables zero-cost, zero-retarget-drift authoring of exact RHD enter/exit keyframes, center-console shuffle, left-hand gear shift, and locked-door pull directly on `SK_Mannequin`!

### Complete Animation Asset Plan (Zero Paid Assets)

| Asset Name (Planned) | Role | Local Status | Primary Zero-Cost Source (Tier 1 Lean) | Optional Upgrade (Tier 2) | Retarget / RHD Pipeline |
|---|---|---:|---|---|---|
| `MM_Walk_Fwd` / `MF_Walk_Fwd` | Approach Vehicle | **LOCAL** | Existing UE5 `SK_Mannequin` | — | Native |
| `AM_Veh_Enter_Sedan_RHD` | Open + Enter + Close (`FR` Driver) | Missing | `CR_Mannequin_Body` Sequencer OR Mixamo `Entering Car` (+ root-bone transfer) | City Sample `Vehicle_HeroCar_Enter_C` | `UMirrorDataTable` (`MDT_UE5Mannequin`) + `Warp_DoorToSeat` |
| `AM_Veh_Enter_Sedan_LHD` | Open + Enter + Close (`FL` Passenger) | Missing | Mirrored `AM_Veh_Enter_Sedan_RHD` (same clip!) | City Sample `Vehicle_HeroCar_Enter_C_Passenger` | `UMirrorDataTable` (`bMirrorMontages = true`) |
| `AM_Veh_Exit_Sedan_RHD` | Open + Exit + Close (`FR` Driver) | Missing | `CR_Mannequin_Body` Sequencer OR Mixamo `Exiting Car` (+ root transfer) | City Sample `Vehicle_HeroCar_Exit` | `UMirrorDataTable` + `Warp_SeatToExit` |
| `AM_Veh_Exit_Sedan_LHD` | Open + Exit + Close (`FL` Passenger) | Missing | Mirrored `AM_Veh_Exit_Sedan_RHD` | City Sample `Vehicle_HeroCar_Exit` | `UMirrorDataTable` |
| `AS_Veh_Driver_Idle` | Seated Driver Base Pose | Missing | Mixamo `Driving` or Quaternius CC0 Driving Loop + `CR_Mannequin_Body` pose fix | City Sample `Vehicle_HeroCar_Loop` | `IK_Mixamo -> IK_Mannequin` + `CR_TricityVehicleIK` |
| `AS_Veh_Passenger_Idle` | Seated Passenger Base Pose | Missing | Mixamo `Sitting Idle` | City Sample Crowd seated | `IK_Mixamo -> IK_Mannequin` |
| `CR_TricityVehicleIK` | Procedural Steering + Door Handle IK + Pedal Foot IK + Inertial Spine Lean | Missing (New Asset) | Native UE 5.3.2 Control Rig + FullBodyIK (adapting MIT `ALS-Refactored 4.13` pole-vector math) | — | **Native `SK_Mannequin` (0 external clips needed!)** |
| `AM_Veh_GearShift_RHD` | Left-Hand RHD Gear Shift (`0.45 s` UpperBody) | Missing | Native `CR_Mannequin_Body` Sequencer + `GearShifter` Hand IK | — | Native `SK_Mannequin` |
| `AM_Veh_ShuffleAcross` | Blocked-Door Cabin Slide (`FL <-> FR`) | Missing | Native `CR_Mannequin_Body` Sequencer (`1.1 s`) | — | `UMirrorDataTable` for opposite direction |
| `AM_Veh_EmergencyBailout` | High-Speed Exit Roll (`> 250 cm/s`) | Missing | Mixamo `Dive Roll` / `Falling To Roll` | — | `IK_Mixamo -> IK_Mannequin` |

---

## 4. Character-to-Vehicle Possession & Input Handoff Architecture

```mermaid
sequenceDiagram
    participant C as ATricityMultiplayerCharacter
    participant VO as UTricityVehicleOccupantComponent
    participant VI as UTricityVehicleInteractionComponent
    participant PC as ATricityMultiplayerPlayerController
    participant V as ATricityVehicleBase (Chaos)

    C->>VO: Interact Pressed (E)
    VO->>VI: ServerTryReserveSeat(Character, Auto/RHD FR)
    VI-->>VO: SeatIndex=0 (FR), DoorId=FR, ClampedAngle=65deg
    VO->>C: Play AM_Veh_Enter_Sedan_RHD (MotionWarp -> Door -> Seat)
    Note over VO,VI: AnimNotify_DoorOpen -> VI->TriggerDoorCommand(FR, Open)
    Note over VO,C: AnimNotify_SeatAttach -> AttachToComponent(Seat_FR), Capsule=NoCollision, DisableGroundFootIK
    Note over VO,VI: AnimNotify_DoorClose -> VI->TriggerDoorCommand(FR, Close)
    VO->>PC: Server Possess(V) (Driver ONLY; Passengers stay on C!)
    PC->>PC: Client OnRep -> Clear IMC_OnFoot/IMC_Combat, Add IMC_Driving
    Note over V: 1.2s IgnitionDelay -> Unpark Chaos Movement -> Drive!
    Note over C,V: Driving Loop: CR_TricityVehicleIK tracks SteeringHand_L/R + Pedals + LateralG
```

**Why This Architecture Is Reusable Across All Future Vehicles:**
Swapping a Sedan for a Hatchback, SUV, Truck, or Auto-Rickshaw changes **only** the `UTricityVehicleDefinition` + `UTricityVehicleSeatProfile` DataAssets (and optional vehicle-height enter montage) — zero C++ character, controller, replication, or AnimBP rewrites!
