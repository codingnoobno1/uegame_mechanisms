# 09 — Implementation Roadmap, Verification & Performance Plan

This roadmap sequences implementation from zero-asset C++ architecture verification on `Tricity_VehicleLab` through full City Sample rigged vehicles, Indian RHD support, horror polish, and `TricityNetworking` multiplayer integration.

---

## 1. Required Project & Module Configuration Changes (For Implementation Phase Only)

*(Not applied during this Phase 1–4 analysis; apply cleanly at Milestone M0.)*

### 1.1 `amityhorror.uproject` Plugin Additions (All Verified Installed in UE 5.3.2)
```json
{ "Name": "MotionWarping", "Enabled": true },
{ "Name": "AnimationWarping", "Enabled": true },
{ "Name": "ControlRig", "Enabled": true },
{ "Name": "IKRig", "Enabled": true },
{ "Name": "FullBodyIK", "Enabled": true }
```
*(Optional later: `"ContextualAnimation"` if multi-NPC squad vehicle boarding is added.)*

### 1.2 `amityhorror.Build.cs` Module Dependencies
Add to `PrivateDependencyModuleNames` / `PublicDependencyModuleNames`:
- `"MotionWarping"`, `"ControlRig"`, `"AnimGraphRuntime"`, `"ChaosVehicles"`, `"EnhancedInput"`, `"GameplayTags"`, `"NetCore"` (for `FFastArraySerializer`).

### 1.3 Proposed C++ Code Layout (Cleanly Isolated)
Place inside `Source/amityhorror/VehicleInteraction/` (or isolated plugin `Plugins/TricityVehicleInteraction/` if sharing directly across the multiplayer worktree):
- `TricityVehicleInteractionTypes.h` — Enums (`ETricitySeatRole`, `ETricityVehicleSide`, `ETricityDriveHandedness`, `ETricityVehicleInteractState`, `ETricityDoorState`), `FTricityDoorConfig`, `FTricitySeatDefinition`, replicated `FFastArraySerializer` structs.
- `TricityVehicleSeatProfile.h/.cpp` — `UTricityVehicleSeatProfile` (`UPrimaryDataAsset`).
- `TricityVehicleInteractionComponent.h/.cpp` — Vehicle-side seat registry, door swing interpolator, clearance sweeps, blocked-door/exit resolver, delegates, `ITricityInteractableInterface` hooks.
- `TricityVehicleOccupantComponent.h/.cpp` — Character-side state machine, Motion Warping target tracking, Hand IK & Steering IK solver inputs, possession/IMC/camera handoff, watchdog recovery.
- `RootMotionModifier_TricityVehicleWarp.h/.cpp` — Curb/suspension-safe Z-lerp Motion Warping modifier (adapted from City Sample).
- `TricityVehicleAnimNotifies.h/.cpp` — `UAnimNotify_TricityVehicleDoor`, `UAnimNotify_TricitySeatAttach`, `UAnimNotify_TricityVehicleIgnition`, `UAnimNotifyState_TricityVehicleHandIK`, `UAnimNotifyState_TricityCancelWindow`.
- `TricityVehicleAnimInstance.h/.cpp` — Lightweight `UVehicleAnimationInstance` subclass exposing `DoorAngles[]` and `SteeringWheelAngleDeg` directly to Vehicle AnimBP/ControlRig without Blueprint Tick overhead!

---

## 2. Phased Milestones (M0 – M6)

| Milestone | Deliverable | Verification Gate |
|---|---|---|
| **M0 — Plugins & Scaffolding** | Enable `MotionWarping`, `AnimationWarping`, `ControlRig`, `IKRig`, `FullBodyIK`; create C++ types, `UTricityVehicleSeatProfile`, `UTricityVehicleInteractionComponent`, `UTricityVehicleOccupantComponent`, custom notifies, and `URootMotionModifier_TricityVehicleWarp`. | Clean `amityhorrorEditor` + `amityhorror` Win64 compile (`-NoXGE`, 0 warnings/errors). Existing `Tricity_VehicleLab` drive test passes with zero regression. |
| **M1 — Asset Acquisition & Rigging** | Download Epic free **City Sample Vehicles** + migrate City Sample vehicle interacts from staging project on `F:\`. Retarget `Vehicle_HeroCar_*` & `VehTruck_Vehicle04_*` to UE5 `SK_Mannequin` (`Manny` + `Quinn`). Build `MDT_UE5Mannequin` mirror table and bake RHD (`_R`) clips. Configure `BP_TricitySedan_RHD` (and `_LHD`) inheriting `AWheeledVehiclePawn` with Chaos physics preserved and all canonical sockets (`DoorApproach_*`, `DoorHandle_*`, `Seat_*`, `DoorExit_*`, `SteeringHand_L/R`). | Visual inspection in `Tricity_VehicleLab`: doors swing smoothly `0° -> 65°`, steering wheel rotates smoothly with Chaos `IA_Steering`, Manny & Quinn both preview cleanly on `SK_Mannequin`. |
| **M2 — End-to-End Single-Player Entry/Exit** | Wire `IA_VehicleInteract` (`E`), `IMC_OnFoot` / `IMC_VehicleTransition` / `IMC_VehicleDriver` / `IMC_VehiclePassenger`, smooth `SetViewTargetWithBlend` camera handoffs, Motion Warping (`Warp_ApproachToDoor`, `Warp_DoorToSeat`, `Warp_SeatToExit`), door notifies, and `PlayerDrivingDelay` parking hold. | Live interactive test on `Tricity_VehicleLab` with both `SKM_Manny` and `SKM_Quinn` on both **RHD** and **LHD** profiles: 0 teleportation, 0 foot-slide, smooth camera blend, clean Chaos driving immediately after door closes, clean exit & re-possession. |
| **M3 — Hand IK, Steering IK & Driving Polish** | Implement `ALI_TricityVehicle` linked anim layer + `CR_TricityVehicleIK` Control Rig (`ik_hand_l/r` + elbow pole vectors), door-handle contact tracking during door swing, continuous steering-wheel two-hand IK, RHD left-hand gear-shift release, lateral G-force spine lean, and interior dashboard camera mode. | Close-up camera verification on `Tricity_VehicleLab`: hands stay locked to door handle through full `0°–65°` swing and track rotating steering wheel smoothly without elbow inversion; `CR_Mannequin_BasicFootIK` disabled while seated. |
| **M4 — Edge Cases, Blocked Doors & Multi-Seat** | Implement door-arc clearance sweeps, blocked-door passenger-side slide-across shuffle, exit ground/capsule validation, flipped-car safe crawl-out fallback, high-speed bailout, and montage interruption watchdog recovery (`4.5 s`). | Automated test suite in `Tricity_VehicleLab`: park car `25 cm` from wall on driver side -> character automatically enters opposite door & shuffles to driver seat; block both sides -> graceful HUD message; interrupt montage -> clean state recovery with zero soft-lock. |
| **M5 — `TricityNetworking` Multiplayer Integration** | Implement `FFastArraySerializer` seat/door replication, bind `ITricityInteractableInterface` to `UTricityInteractionComponent` atomic locks, enforce Driver-possess vs Passenger-attach (`bReplicateMovement=false` while seated), late-joiner state snapping, and disconnect/death ejection. | Automated 2-client & 4-client PIE/standalone tests (`TricityNetworking` suite): simultaneous `E` spam at same door awards seat to exactly 1 player; Driver drives while Passenger looks around with 0 seat jitter at `150 ms` RTT + `5%` packet loss; late-joining client sees driver/passenger seated and doors closed cleanly. |
| **M6 — `Tricity_Master` Open-World Integration & Indian Fleet** | Place drivable `BP_TricitySedan_RHD` near Amity Campus Gate 1 & Sector 82A roads in `Tricity_Master`; verify World Partition streaming while driving; integrate into horror gameplay (`AM_Veh_Car_DoorLocked_Try`, vehicle headlights in night lighting, horror triggers inside car). | Live RTX 4060 benchmark via `UAmityPerfBenchmarkSubsystem` confirming `>= 60 FPS` on Medium preset with zero extra GPU hitches while entering, driving across Sector 82A cells, and exiting. |

---

## 3. Automated Testing Strategy (`Tricity_VehicleLab`)

Extend our existing C++ automation patterns (`UTricityDriveTestSubsystem` + Unreal `IMPLEMENT_SIMPLE_AUTOMATION_TEST`):
1. **`Tricity.VehicleInteract.RHDAndLHDEntryExit`** — Spawns Manny & Quinn beside RHD and LHD profiles; triggers `TryEnterVehicle`, asserts full state progression (`ApproachingDoor -> OpeningDoor -> EnteringSeat -> ClosingDoor -> Seated`) without skipping states, verifies `PC->GetPawn() == Vehicle`, drives 10 m via Chaos inputs, triggers `TryExitVehicle`, verifies `PC->GetPawn() == Character` and `MOVE_Walking` restored.
2. **`Tricity.VehicleInteract.BlockedDoorShuffle`** — Places blocking static mesh `20 cm` from driver door; verifies door sweep returns `< 45°`, redirects to opposite door, executes shuffle, and ends in Driver seat.
3. **`Tricity.VehicleInteract.BlockedExitFallback`** — Surrounds vehicle on both sides; verifies safe exit rejection or emergency roof/safe-point recovery without trapping player.
4. **`Tricity.VehicleInteract.MovingVehicleAbort`** — Accelerates vehicle above `180 cm/s` mid-approach; verifies entry cleanly aborts, door closes, and seat reservation releases.
5. **`Tricity.VehicleInteract.MultiplayerSeatRace`** (in `TricityNetworking` test suite) — Two clients send `ServerRequestInteract` on the same tick; asserts atomic server lock grants Seat 0 to Player A and Seat 1 (Passenger) to Player B without possession conflict.

---

## 4. Performance & Hardware Budgets

| Resource | Windows Target (RTX 4060 8 GB, 60 FPS) | Android ARM64 Target (30 FPS) |
|---|---|---|
| `UTricityVehicleInteractionComponent` Tick | **< 0.05 ms** (tick disabled completely when empty & all doors closed!) | **< 0.10 ms** |
| `CR_TricityVehicleIK` Control Rig (per seated char) | **< 0.08 ms** (2× Two-Bone IK + additive spine/head) | **< 0.15 ms** (LOD off beyond 25 m) |
| Door / Exit Sweeps | Event-driven only (on `E` press, never per-frame) | Same (event-driven) |
| Vehicle Mesh Budget (Hero Car) | `60k–120k` tris LOD0 with 4 authored LODs (no Nanite dependency!) | LOD1/LOD2 `15k–30k` tris, 1K textures |
| Additional VRAM (8 retargeted anims + 1 hero vehicle) | `< 120 MB` (fits comfortably inside our `3584 MB` Medium pool) | `< 45 MB` (ASTC compressed) |

---

## 5. Risk Register & Mitigations

| Risk | Severity | Mitigation |
|---|---|---|
| **`SportsCar_Pawn` has no doors/interior** (Verified) | High | Do not hack `SKM_SportsCar`; use Fab free `City Sample Vehicles` for production visuals while keeping `SportsCar_Pawn` intact for Chaos drive regression tests. |
| **City Sample vehicles are LHD while Tricity India is RHD** | Medium | Data-driven `UTricityVehicleSeatProfile` + `UMirrorDataTable` handles both LHD (stock City Sample interior) and RHD (future Indian cars / mirrored interiors) with zero code rewrites. |
| **Disk space on `D:` (25.8 GB free)** if downloading full City Sample (~100 GB) | High | Stage City Sample download on `F:` (`64.9 GB` free) or download **City Sample Vehicles** standalone (~3–5 GB) first + migrate only the 8 animation `.uasset`s (~50 MB) into `D:\uegame\amityhorror`. |
| **UE4 Mesh vs UE5 AnimBP mismatch on `BP_ThirdPersonCharacter`** (Verified) | Medium | Standardize player character onto `SKM_Manny` / `SKM_Quinn` (`SK_Mannequin`, 161 bones) before wiring `ALI_TricityVehicle` and `CR_TricityVehicleIK`. |
| **Seated passenger jitter in multiplayer** | High | Set `bReplicateMovement = false` and `MOVE_None` while attached to `Seat_<ID>`; rely on vehicle movement replication + `FFastArraySerializer` seat state. |
| **Unreal Editor PIE vs Standalone Enhanced Input conflicts** | Low | Manage IMC swaps inside local owning `ClientRestart` / `OnRep_SeatState` with `bInputsActive` guards (matching City Sample) and never conflict with `AmityStartMenu`'s `P`/`Tab`/`F10` menu hotkeys. |
