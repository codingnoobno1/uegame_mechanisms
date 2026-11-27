# 06 — Vehicle Interaction State Machine & C++ Component Design

This document specifies the reusable C++ components, complete state machine, possession & Enhanced Input transitions, camera handoffs, blocked-door/exit resolution, and failure/interruption recovery.

---

## 1. Component Ownership Split

| Component | Attached To | Responsibility |
|---|---|---|
| **`UTricityVehicleInteractionComponent`** | Any `AWheeledVehiclePawn` (e.g., City Sample vehicle, Indian RHD car, `SportsCar_Pawn`) | Owns `UTricityVehicleSeatProfile`, runtime seat array (`Seats`), door angle interpolators, blocked-door & exit-ground sweeps, interaction prompts, server-authoritative reservation, and vehicle-side audio/AnimBP delegates (`OnDoorAngleChanged`, `OnIgnitionStarted`, `OnSeatOccupancyChanged`). |
| **`UTricityVehicleOccupantComponent`** | Any `ACharacter` (Manny, Quinn, `ATricityCharacter`) | Owns local/replicated `ETricityVehicleInteractState`, Motion Warping target updates, montage playback & notify callbacks, Hand IK / Steering IK target computation, capsule/movement mode toggling, and interruption/abort cleanup. |
| **`UTricityVehicleSeatProfile`** | `UPrimaryDataAsset` | Reusable per-vehicle-class configuration (RHD/LHD, doors, seats, sockets, montages, speed limits). |

---

## 2. State Machine Specification (`ETricityVehicleInteractState`)

```mermaid
stateDiagram-v2
    [*] --> OnFoot
    OnFoot --> ValidatingEntry : Press Interact (E)
    ValidatingEntry --> OnFoot : Rejected (Full / Moving Too Fast / All Doors Blocked)
    ValidatingEntry --> ApproachingDoor : Dist > 115cm
    ValidatingEntry --> OpeningDoor : Dist <= 115cm
    ApproachingDoor --> OnFoot : Player Cancels (WASD) / Timeout 2.5s / Vehicle Moves Away
    ApproachingDoor --> OpeningDoor : Reached DoorApproach (Dist <= 115cm)
    OpeningDoor --> EnteringSeat : Notify DoorOpen + Warp_DoorToSeat
    OpeningDoor --> AbortingEntry : Vehicle Hit / Character Damaged / Speed > Threshold
    EnteringSeat --> ClosingDoor : Notify SeatAttach (Possess if Driver)
    EnteringSeat --> AbortingEntry : Montage Interrupted / Vehicle Destroyed
    ClosingDoor --> Seated : Notify DoorClose + Ignition Ready
    Seated --> ShiftingSeat : Switch Seat / Blocked Primary Exit Shuffle
    ShiftingSeat --> Seated : Shuffle Montage Done
    Seated --> ValidatingExit : Press Exit (E)
    ValidatingExit --> Seated : All Exits Blocked (Show HUD Notice)
    ValidatingExit --> EmergencyBailout : Speed > MaxSafeExitSpeed (250 cm/s)
    ValidatingExit --> OpeningDoorForExit : Speed <= MaxSafeExitSpeed & Exit Clear
    OpeningDoorForExit --> ExitingSeat : Notify DoorOpen + DetachFromSeat + Warp_SeatToExit
    ExitingSeat --> ClosingDoorAfterExit : Ground Reached + Restore Pawn Collision + Possess Character
    ClosingDoorAfterExit --> OnFoot : Montage Complete / Early Blend Out via WASD
    AbortingEntry --> OnFoot : Close Door, Release Seat Lock, Restore Collision & OnFoot IMC
    EmergencyBailout --> OnFoot : Detach + Apply Vehicle Velocity + Ragdoll/Tumble Recovery
```

### State Invariants Table

| State | Character Movement Mode | Capsule Collision | Attached To | Controller Possesses | Active Enhanced Input Context |
|---|---|---|---|---|---|
| `OnFoot` | `MOVE_Walking` | `Pawn` | World | `ACharacter` | `IMC_OnFoot` |
| `ApproachingDoor` | `MOVE_Walking` | `Pawn` (ignore target vehicle) | World | `ACharacter` | `IMC_VehicleTransition` (allows cancel via WASD) |
| `OpeningDoor` | `MOVE_Walking` (RootMotion + Warp) | `Pawn` (ignore target vehicle) | World | `ACharacter` | `IMC_VehicleTransition` (look only; interact locked) |
| `EnteringSeat` | `MOVE_Flying` -> `MOVE_None` | `NoCollision` | `VehicleMesh` (`Seat_<ID>`) at `Notify_SeatAttach` | `ACharacter` -> **`Vehicle` (Driver only)** at `Notify_SeatAttach` | `IMC_VehicleTransition` |
| `ClosingDoor` | `MOVE_None` | `NoCollision` | `VehicleMesh` (`Seat_<ID>`) | `Vehicle` (Driver) / `ACharacter` (Passenger) | `IMC_VehicleDriver` (parked until `Notify_Ignition`!) / `IMC_VehiclePassenger` |
| `Seated` | `MOVE_None` | `NoCollision` | `VehicleMesh` (`Seat_<ID>`) | `Vehicle` (Driver) / `ACharacter` (Passenger) | `IMC_VehicleDriver` / `IMC_VehiclePassenger` |
| `OpeningDoorForExit` | `MOVE_None` | `NoCollision` | `VehicleMesh` (`Seat_<ID>`) | Still `Vehicle` (Driver: brakes applied!) | `IMC_VehicleTransition` |
| `ExitingSeat` | `MOVE_Flying` (RootMotion + Warp) | `NoCollision` -> `Pawn` at ground | Detached from `VehicleMesh` | **`ACharacter`** (Driver re-possessed cleanly!) | `IMC_VehicleTransition` |
| `ClosingDoorAfterExit` | `MOVE_Walking` | `Pawn` | World | `ACharacter` | `IMC_OnFoot` (early blend-out on WASD like GTA!) |

---

## 3. Safe Player Possession Switching (Driver vs Passenger)

### 3.1 Driver Seat (`ETricitySeatRole::Driver`)
**Critical Rule:** Never call `PC->Possess(Vehicle)` on the same frame the player presses `E` outside the car! Calling `Possess` too early destroys the character's camera framing mid-approach and lets the car drive away before the character is seated.
- **Exact Entry Possession Sequence:**
  1. Player presses `E` -> Character remains possessed during `ApproachingDoor`, `OpeningDoor`, and `Warp_DoorToSeat`.
  2. At `UAnimNotify_TricitySeatAttach(bAttach = true)` (pelvis seated inside cabin):
     - Character disables `CharacterMovement` (`MOVE_None`) and capsule collision, attaches to `VehicleMesh` socket `Seat_<ID>` (`SnapToTargetNotIncludingScale`).
     - Server/Standalone calls **`PC->Possess(Vehicle)`** with **`SetViewTargetWithBlend(Vehicle, 0.45f, VTBlend_Cubic)`** so the camera glides smoothly from shoulder view to driving chase/interior view!
     - Vehicle holds `VMC->SetParked(true)` and zeroed inputs until `UAnimNotify_TricityVehicleIgnition` (or `1.2 s` fail-safe timer, matching City Sample's `PlayerDrivingDelay = 1.3f`) fires after the door closes!
- **Exact Exit Possession Sequence:**
  1. Driver presses `E` -> Vehicle zeroes throttle/steering (`ResetInputs()`), engages handbrake/park (`SetParked(true)`).
  2. Door opens (`OpeningDoorForExit`).
  3. At `UAnimNotify_TricitySeatAttach(bAttach = false)` (feet planting outside):
     - Character detaches from `Seat_<ID>`, begins `Warp_SeatToExit` onto validated `DoorExit_<ID>` ground transform.
     - Server/Standalone calls **`PC->Possess(Character)`** with **`SetViewTargetWithBlend(Character, 0.35f, VTBlend_Cubic)`** while keeping the vehicle's `AutoPossessPlayer = Disabled`!
  4. Once `ExitingSeat` finishes (or early blend-out on WASD during door-close), full `IMC_OnFoot` control resumes.

### 3.2 Passenger Seats (`FrontPassenger`, `RearPassenger`)
**Critical Rule:** **Passengers NEVER possess the `AWheeledVehiclePawn`!**
- Only one `AController` can possess an `APawn` in Unreal Engine.
- A passenger stays possessing their own `ACharacter` (`PC->GetPawn() == Character`), attached to `Seat_<ID>` with `MOVE_None` and `NoCollision`.
- Camera switches to a passenger-offset view (`SetViewTargetWithBlend` or `CameraBoom` seat offset), and Enhanced Input swaps `IMC_OnFoot` -> `IMC_VehiclePassenger` (look around, press `E` to exit, press `Tab`/`1–4` to switch seats, use horror flashlight/items).

---

## 4. Enhanced Input Mapping Context Switching

Adopted and hardened from Epic City Sample's `ICitySampleInputInterface` + `ACitySamplePlayerController::SetPawn`:

| Mapping Context | Priority | Active When | Bound Actions |
|---|---:|---|---|
| `IMC_Global` | `0` | Always | Pause Menu (`P`/`Tab`/`F10`), Minimap (`M`), Perf HUD (`F8`), Camera Look |
| `IMC_OnFoot` | `1` | `State == OnFoot` | `IA_Move`, `IA_Jump`, `IA_Sprint`, `IA_Interact` (`E`), Flashlight |
| `IMC_VehicleTransition` | `2` | Entry / Exit / Shuffle montages | `IA_LookAround`, `IA_CancelEntry` (WASD during cancel window only); blocks duplicate `E` spam! |
| `IMC_VehicleDriver` | `1` | Seated in Driver seat | `IA_Throttle`, `IA_Brake`, `IA_Steering`, `IA_Handbrake`, `IA_ToggleCamera`, `IA_VehicleExit` (`E`), `IA_Horn`, `IA_Headlights`, `IA_Reset` |
| `IMC_VehiclePassenger` | `1` | Seated in Passenger seat | `IA_LookAround`, `IA_ToggleCamera`, `IA_VehicleExit` (`E`), `IA_SwitchSeat`, Flashlight |

**Multiplayer Input Rule:** Never swap Enhanced Input Mapping Contexts solely inside `PossessedBy()` (server-only!). Always execute `UEnhancedInputLocalPlayerSubsystem::AddMappingContext / RemoveMappingContext` on the **local owning client** inside `OnRep_Controller()` / `ClientRestart()` / `OnRep_SeatState()` (fixing the bug seen in `Unreal-CommonVehicle`'s `ACarDriveablePawn::PossessedBy`!).

---

## 5. Camera Transition Architecture

1. **On-Foot -> Entry Orbit:** During `OpeningDoor` / `EnteringSeat`, smoothly blend camera arm length (`400 -> 520 cm`) and slight side offset so the player clearly sees the door swing open and the character climb inside.
2. **Entry -> Driving Camera:** At `Notify_SeatAttach`, call `PC->SetViewTargetWithBlend(Vehicle, 0.45f, EViewTargetBlendFunction::VTBlend_Cubic, 2.0f, true)` (keeping outgoing camera rotation aligned with player's current look yaw so there is **zero camera snap!**).
3. **Driving Camera Modes (`IA_ToggleCamera`):**
   - **Mode 0 — Chase Camera (Default):** Adapts City Sample's `UCitySampleCam_Driving` patterns: lazy auto-follow behind vehicle velocity after `1.5 s` without mouse input, subtle speed-based FOV (`90° -> 102°` from `40 -> 120 km/h`), reverse camera swing-around, and collision probe so camera never clips Sector 82A buildings.
   - **Mode 1 — Interior / Driver Dashboard Camera:** Anchored to `Camera_Interior_<ID>` socket (or `FrontCamera` fallback), with clamped head-look (`±80°` yaw, `-25°..+35°` pitch) and optional character head-bone hide (`HideBoneByName("head")`) so the player sees their own hands gripping the steering wheel without clipping inside the skull!
4. **Exit -> On-Foot:** `SetViewTargetWithBlend(Character, 0.35f, VTBlend_Cubic)` while preserving world camera yaw.

---

## 6. Blocked-Door, Blocked-Exit & Interruption Recovery

### 6.1 Seat Selection Priority on Entry (`E` Pressed)
1. Identify all unoccupied seats in `UTricityVehicleSeatProfile::Seats`.
2. Rank candidate seats:
   - **Driver Priority Rule (GTA-style):** If the Driver seat is empty and player taps `E` (short press), prefer Driver seat even if standing near the passenger door — **if** Driver door is clear (walk around) or passenger door is clear + `ShuffleAcrossMontage` exists (enter passenger door and slide across!).
   - If the player holds `E` (or Driver seat is already occupied by a co-op teammate), pick the **nearest unoccupied Passenger seat** with a clear door.
3. Run §6.1 Door Swing Sweep (`AvailableOpenAngleDeg >= 45°`):
   - Primary door clear -> enter directly.
   - Primary door blocked, `PairedShuffleSeatId` clear -> enter via opposite door and trigger `ShiftingSeat` shuffle!
   - All doors blocked -> reject cleanly with HUD toast `"Vehicle doors blocked"`.

### 6.2 Blocked-Exit Resolution Cascade
1. Test occupant's own `DoorExit_<ID>` (door sweep + ground trace + standing capsule overlap).
2. If blocked -> test `PairedShuffleSeatId` door (if unoccupied -> slide across and exit!).
3. If blocked -> test any other unobstructed door.
4. If vehicle is **flipped upside down** (`FVector::DotProduct(VehicleUp, FVector::UpVector) < 0.35f`) or completely wedged between obstacles -> execute safe emergency crawl-out to nearest clear NavMesh/road point within `300 cm` (City Sample `TeleportPawnToSafePlace` fallback) with brief screen fade so players are **never permanently trapped**!

### 6.3 Animation Interruption & Failure Recovery
Every transitional state carries a **hard watchdog timer (`MaxTransitionDurationSec = 4.5 s`)** and binds `UAnimInstance::OnMontageBlendingOut` / `OnMontageEnded`:

| Interruption Event | Recovery Action |
|---|---|
| Montage interrupted unexpectedly (damage, horror scare, ragdoll) | Abort transition -> detach if partially attached -> restore capsule collision + `MOVE_Walking` -> smoothly close door -> release seat reservation -> restore `IMC_OnFoot` |
| Vehicle accelerated above `MaxEntrySpeedCmPerSec` (`180 cm/s`) during `ApproachingDoor` or `OpeningDoor` | Auto-abort entry, close door, return character to `OnFoot` cleanly |
| Vehicle destroyed / streamed out / player disconnects mid-entry | `EndPlay` / `OnPlayerDisconnected` iterates all seats, calls `ForceEjectAllOccupants()`, releases locks, restores controllers |
| Player presses `E` while moving fast (`> 250 cm/s`) | Trigger `EmergencyBailout` (open door briefly, detach character with `0.65 × VehicleVelocity`, brief tumble/ragdoll or fall-recovery animation, re-possess character) — optional toggleable horror-realism feature |
