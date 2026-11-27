# 01 — Reference Repository Analysis

All 6 repositories were audited via GitHub API metadata **before cloning**, then shallow-cloned with `GIT_LFS_SKIP_SMUDGE=1` (and sparse/blob filters for large repos) into an isolated directory outside the project: `D:\uegame\vehicle-ref-research\` (total footprint: **28.95 MB**, zero LFS binary blobs downloaded).

---

## 1. Pre-Clone Audit Matrix — **VERIFIED**

| Repository | Branch Audited | GitHub Size | License | Git LFS | UE Version (`uproject`/`uplugin`) | Language / Architecture | Recommended Role |
|---|---|---|---|---|---|---|---|
| `Mccrae15/City-Sample` | `main` | 78.69 MB (Git) + multi-GB LFS | None in mirror *(Original Epic Sample: UE-Only EULA)* | **Yes** (`.uasset`, `.ddc`, `.ddp`) | **UE 5.3** (`EngineAssociation: "5.3"`) | **C++ + BP + ContextualAnim + ChaosVehicles** | **PRIMARY ARCHITECTURE & ANIMATION REFERENCE** (Obtain official assets via Epic Fab, not mirror) |
| `Sixze/ALS-Refactored` | `4.13` | 281.77 MB (full history) / 0.55 MB (sparse C++) | **MIT** | No | **UE 5.3.0** (`EngineVersion: "5.3.0"`) | **Pure Modern C++ + Control Rig** | **ADAPT PATTERNS** (Hand IK Control Rig units, moving-primitive networked `FRootMotionSource`) |
| `DeUsVault/Unreal-CommonVehicle` | `main` | 0.06 MB | **MIT** | Yes (`.uasset`, `.umap`, `.fbx`) | UE 5.x (`ChaosVehiclesPlugin` + `EnhancedInput`) | **C++ Plugin** (`ACarPawn`, `ACarDriveablePawn`) | **LIGHT REFERENCE** (Enhanced Input binding hygiene only; no enter/exit/door/anim system) |
| `lorenzozanee/GTA6_Core_Logic_from_scratch` | `main` | 21.63 MB + LFS | **NONE SPECIFIED** *(All Rights Reserved by default — DO NOT COPY ASSETS/CODE)* | Yes (`.uasset`, `.umap`, `.fbx`) | **UE 5.3** | **Blueprint-Only** (imports Fab City Sample Vehicles + retargeted HeroCar anims) | **WORKFLOW PROOF ONLY** (Confirms City Sample Vehicles + HeroCar anims work cleanly in UE 5.3) |
| `KishorePaul0205/Free-City---GTA-Inspired-Game-Mechanics-in-Unreal-Engine-5` | `main` | 0.75 MB + LFS | **MIT** *(Note: bundled Epic CitySampleVehicles/MetaHuman assets remain under Epic UE EULA)* | Yes (`.uasset`, `.umap`) | **UE 5.3** | **Blueprint-Only** (same tutorial base as GTA6_Core_Logic) | **REFERENCE ONLY** (Blueprint prototype; no C++, no replication, no Motion Warping) |
| `coquigames/Drivable_Car` | `master` | 0.40 MB + LFS | **MIT** | Yes (`.uasset`) | **UE 4.22** (last push 2020-09-23) | **Legacy UE4 Blueprint + PhysX Sedan** | **REJECT** (Obsolete PhysX vehicle, instant possession teleport, no doors/seats/animations) |

---

## 2. Deep Architectural Analysis by Repository

### 2.1 `Mccrae15/City-Sample` (Epic Games City Sample — Priority Reference) — **VERIFIED**

Inspected full C++ source under `Source/CitySample/` and `Content/Crowd/Character/Anims/Interacts/` asset manifest.

#### Key C++ Classes & Patterns
1. **`ACitySampleVehicleBase` (`Vehicles/CitySampleVehicleBase.h/.cpp`)** — inherits `AWheeledVehiclePawn`:
   - **Multi-Seat Array:** `enum class ECitySampleVehicleSeat : uint8 { Driver, FrontPassenger, RearDriver, RearPassenger, MAX }` paired with `FName SeatSockets[MAX]` and `ACitySampleCharacter* Occupants[MAX]`.
   - **Door & Ignition Delegates:** Exposes `FOnDoorOpen`, `FOnDoorClose`, `FOnIgnitionStart`, `FOnPlayerEnterVehicle`, `FOnPlayerExitVehicle` so Audio (MetaSounds), VFX, and Vehicle AnimBP/ControlRig stay decoupled from gameplay logic.
   - **Ignition Delay (`PlayerDrivingDelay = 1.3f`):** On `PossessedBy`, binds `OnIgnitionStart` -> `StartParkingReleaseTimer` -> `SetParked(false)` after `1.3 s`. This prevents the player from accelerating before the door shuts and the ignition/seated pose settles!
   - **Safe Cleanup (`CleanUpUnpossessedDriver`, `ResetInputs`, `UpdateContinuousCollisionDetectionAtSpeed`):** Zeroes throttle/brake/steer/handbrake whenever input context is lost (e.g., pause menu or exit) and dynamically enables CCD above `CCDSpeedThreshold = 60 mph`.
   - **Enhanced Input Interface (`ICitySampleInputInterface`):** Implements `AddInputContext_Implementation` / `RemoveInputContext_Implementation` with a `bInputsActive` guard so queued input callbacks cannot fire after unpossessing.

2. **`UDrivableVehicleComponent` (`Vehicles/DrivableVehicleComponent.h/.cpp`)**:
   - Clean composition pattern (`UActorComponent` attached to the vehicle).
   - `DriverGetIn(ACitySampleCharacter* NewDriver)`: verifies `Driver == nullptr && Vehicle->HasAuthority()`, calls `NewDriverController->Possess(Vehicle)`, records `SetSeatOccupant(Driver, NewDriver)`, broadcasts `OnDriverEnter`.
   - `DriverGetOut()`: clears seat occupant, calls `VehicleController->Possess(Driver)`, broadcasts `OnDriverExit`.
   - **Gap for Tricity:** City Sample only implements Driver possession in C++ (`UDrivableVehicleComponent` has a single `Driver` pointer; passenger entry is handled via Contextual Anim / BP and lacks multiplayer replication of `Occupants[]` or door states).

3. **`UCitySampleInteractionComponent` & `ACitySamplePlayerController`**:
   - `UCitySampleInteractionComponent` (`USphereComponent`) implements atomic single-interactor locking (`TryToLockInteraction` / `TryToReleaseInteraction` / `FinishInteraction` / `AbortInteraction`) and a fallback `TeleportPawnToSafePlace(...)` when normal exit fails.
   - `ACitySamplePlayerController::SetPawn(APawn* InPawn)` cleanly strips the previous pawn's Enhanced Input Mapping Context (`RemovePawnInputContext`), calls `Super::SetPawn`, broadcasts `NotifyPawnChanged`, and adds the new pawn's Mapping Context (`AddPawnInputContext`).
   - `TryToUpdateInteraction` removes controller-level movement/interact input while an entry/exit interaction is active (`EInteractionState::Start` -> `RemoveInputContext()`), then restores it on `Finish` or `Abort` — preventing accidental movement or double-`E` spam mid-montage!

4. **Motion Warping (`Anim/RootMotionModifier_CitySampleSimpleWarp.h/.cpp`)**:
   - Subclasses UE 5.3's `URootMotionModifier_Warp` (`MotionWarping` plugin).
   - Adds `bIgnoreXYAxes`, `WarpZTolerance = 1.0f` (linearly lerps small Z deltas like car curb height differences instead of dividing by near-zero Z root motion!), `bLerpTranslation`, and `bIgnoreYaw`.
   - Directly solves the #1 Motion Warping bug in vehicle entry: **vertical curb/suspension height mismatch** between sidewalk and vehicle sill when the animation has small Z root motion.

5. **Driving Camera (`Camera/CitySampleCam_Driving.h`)**:
   - Extends third-person camera with speed-scaled dynamic FOV (`FOV_SpeedAdjustmentCurve`), steering-driven lateral LookAt lead, forward/reverse pivot transitions (`ForwardToReversePivotRotInterpSpeed`), lazy auto-follow after manual mouse look, and handbrake drift full-follow.

6. **Verified City Sample Animation & Contextual Anim Assets (`Content/Crowd/Character/Anims/Interacts/`)**:
   - `CAS_HeroCar`, `CAS_Truck`, `CAS_Roles` (`ContextualAnimSceneAsset`)
   - `AnimNotify_MotionWarp_Car`
   - `Vehicle_HeroCar_Enter_C`, `Vehicle_HeroCar_Enter_C_Passenger`, `Vehicle_HeroCar_Exit`, `Vehicle_HeroCar_Loop` (+ `_Montage` variants)
   - `VehTruck_Vehicle04_Enter_C`, `VehTruck_Vehicle04_Enter_C_Passenger`, `VehTruck_Vehicle04_Exit`, `VehTruck_Vehicle04_Loop`

---

### 2.2 `Sixze/ALS-Refactored` (Branch `4.13`, UE 5.3.0, MIT) — **VERIFIED**

Inspected `ALS.uplugin`, `AlsControlRigInput.h`, `AlsRigUnits.h`, `AlsRootMotionSource_Mantling.h`, `AlsAnimationInstance.h`.
- **No vehicle interaction system** inside ALS-Refactored itself, **but** contains two gold-standard UE 5.3.0 C++ animation engineering patterns under MIT license:
  1. **Control Rig Hand IK Units (`Source/ALS/Public/Nodes/AlsRigUnits.h`):**
     - `FAlsRigUnit_HandIkRetargeting`: retargets `hand_l` / `hand_r` toward `ik_hand_l` / `ik_hand_r` with configurable weight (`0..1`), directly adaptable for door-handle reach and two-hand steering wheel grip.
     - `FAlsRigUnit_CalculatePoleVector`: computes clean elbow pole vectors `(UpperArm -> Forearm -> Hand)` so elbows never invert or clip through car doors/pillars during steering or handle pulls.
  2. **Moving-Base Networked Root Motion (`FAlsRootMotionSource_Mantling`):**
     - Stores `TWeakObjectPtr<const UPrimitiveComponent> TargetPrimitive`, `TargetRelativeLocation`, `TargetRelativeRotation`, and implements `NetSerialize(...)`.
     - **Why this matters for Tricity:** Standard `MotionWarping` targets set in world space drift if the car rocks on its Chaos suspension or rolls slightly during entry. Updating the warp target in **vehicle-component-local space** every tick (or via a moving-base root motion source) keeps hands locked to the door handle and pelvis locked to the seat even on Mohali's sloped roads!

---

### 2.3 `DeUsVault/Unreal-CommonVehicle` (UE 5.x, MIT) — **VERIFIED**

Inspected every C++ file (`Vehicle.h`, `CarPawn.h`, `CarDriveablePawn.h/.cpp`, `CommonVehicleMovementComponent.h/.cpp`).
- Thin C++ wrapper around `UChaosWheeledVehicleMovementComponent` adding `PossessedBy`/`UnPossessed` Enhanced Input mapping (`AddMappingContext(CarMappingContext, 0)` / `RemoveMappingContext`), clutch/park/gear-shift/honk actions, and `IVehicle` (`Honk`, `Explode`).
- **Limitations:** Hardcodes `AutoPossessPlayer = EAutoReceiveInput::Player0`, no character enter/exit, no seats, no doors, no animation, no replication logic.
- **Takeaway:** Useful only as a concise sanity check for Enhanced Input vehicle bindings; City Sample's `ICitySampleInputInterface` + `SetPawn` pattern is strictly superior (especially in multiplayer, where `PossessedBy` runs on the server and `OnRep_Controller` / `ClientRestart` must update Enhanced Input on owning clients!).

---

### 2.4 `lorenzozanee/GTA6_Core_Logic_from_scratch` (UE 5.3, No License) — **VERIFIED**

Inspected `README.md`, `GTA6_Tutorial_Series.uproject`, and full `Content/` git tree (`git ls-tree`).
- **Blueprint-only** UE 5.3 project (zero C++ `Source/` directory).
- Proves end-to-end UE 5.3 compatibility of **Epic's free `City Sample Vehicles` pack** (`BP_vehicle01_Van` .. `BP_vehicle06_Car`, `SK_Vehicle`, `ABP_Vehicle`, `CR_Vehicle`) combined with retargeted City Sample HeroCar animations (`Vehicle_HeroCar_Enter_C`, `Vehicle_HeroCar_Enter_C_Passenger`, `Vehicle_HeroCar_Exit`, `Vehicle_HeroCar_Loop`) on UE5 Manny / MetaHuman skeletons using `BPI_VehicleInteraction`.
- **Licensing Warning:** Repository has **no LICENSE file** (all rights reserved by author). **Do NOT copy Blueprints or assets from this repo.** Instead, obtain `City Sample Vehicles` and `City Sample` directly from Epic Games / Fab under the official Unreal Engine EULA and build our C++ system cleanly from scratch.

---

### 2.5 `KishorePaul0205/Free-City---GTA-Inspired-Game-Mechanics-in-Unreal-Engine-5` (UE 5.3, MIT) — **VERIFIED**

Inspected `README.md`, `GTA.uproject`, and full `Content/` git tree.
- **Blueprint-only** UE 5.3 prototype sharing the exact same Epic `CitySampleVehicles` + `Characters/Animations/Car/Retargeted_Anims/Vehicle_HeroCar_*` structure as `GTA6_Core_Logic`.
- **Limitations:** No C++, no Motion Warping, no Hand IK, no blocked-door sweeps, no multiplayer authority, no RHD support.
- **Takeaway:** Confirms the exact list of 4 minimum animations needed to make City Sample Vehicles playable (`Enter_C`, `Enter_C_Passenger`, `Exit`, `Loop`).

---

### 2.6 `coquigames/Drivable_Car` (UE 4.22, MIT) — **VERIFIED**

Inspected `DrivableCar.uproject`, `README.md`, and full `Content/` git tree.
- Legacy UE 4.22 (2020) PhysX `Sedan_SkelMesh` Blueprint project (`BP_Car_Base`, `BP_Sedan`, `BPI_Interaction`).
- Uses instant character hide/teleport + `Possess` with **zero** vehicle animations, **zero** movable doors, **zero** Chaos Vehicle support.
- **Verdict:** **Rejected** — violates the requirement against instant teleportation and targets deprecated PhysX vehicles.

---

## 3. Architectural Synthesis for Tricity

| Capability | Adopted / Inspired Source | Tricity C++ Implementation |
|---|---|---|
| Core Vehicle Interaction Component | Epic `City-Sample` (`UDrivableVehicleComponent` + `UCitySampleInteractionComponent`) | `UTricityVehicleInteractionComponent` + `UTricityVehicleSeatProfile` (multi-seat, RHD/LHD, replicated) |
| Motion Warping with Z-Curb Compensation | Epic `City-Sample` (`URootMotionModifier_CitySampleSimpleWarp`) + `ALS-Refactored` moving-primitive tracking | Native UE 5.3 `UMotionWarpingComponent` + `UTricityVehicleWarpModifier` updating warp targets in vehicle-local space |
| Door Handle & Steering Wheel Hand IK | `ALS-Refactored` (`FAlsRigUnit_HandIkRetargeting`, `FAlsRigUnit_CalculatePoleVector`) | `CR_TricityVehicleIK` Control Rig + `UAnimNotifyState_TricityVehicleHandIK` on UE5 `SK_Mannequin` (`ik_hand_l/r`) |
| Possession & Enhanced Input Swap | Epic `City-Sample` (`ACitySamplePlayerController::SetPawn` + `ICitySampleInputInterface`) | `ATricityPlayerController` hook + `ClientRestart`/`PossessedBy` IMC swap (`IMC_OnFoot` / `IMC_VehicleTransition` / `IMC_VehicleDriver` / `IMC_VehiclePassenger`) |
| Production Animated Vehicles & Clips | Official Epic Fab **City Sample Vehicles** + **City Sample** (Free, UE EULA) | Clean import into `/Game/Tricity_UT/Vehicles/` + UE 5.3 `UMirrorDataTable` for Indian RHD support |
