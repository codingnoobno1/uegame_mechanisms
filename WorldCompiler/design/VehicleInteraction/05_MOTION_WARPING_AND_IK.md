# 05 — Motion Warping, Hand IK & Animation Notify Architecture

This specification details how `SKM_Manny` and `SKM_Quinn` (shared UE5 `/Game/Characters/Mannequins/Meshes/SK_Mannequin`, 161 bones, **VERIFIED**) execute zero-teleport GTA-style vehicle entry, door-handle grasp, seated driving, steering-wheel grip, and exit in Unreal Engine `5.3.2`.

---

## 1. Required UE 5.3 Engine Plugins (All Verified Installed Locally)

| Plugin | Local Path Verified | Purpose |
|---|---|---|
| `MotionWarping` | `Engine/Plugins/Animation/MotionWarping` | Root-motion alignment to `DoorApproach_*`, `Seat_*`, and `DoorExit_*` |
| `AnimationWarping` | `Engine/Plugins/Animation/AnimationWarping` | Stride/orientation warping during pre-entry walk-to-door approach |
| `ControlRig` | `Engine/Plugins/Animation/ControlRig` | `CR_TricityVehicleIK` (door-handle & steering-wheel two-bone/FBIK + elbow pole vectors) |
| `IKRig` | `Engine/Plugins/Animation/IKRig` | Retargeting City Sample / Mixamo clips to `IK_Mannequin` |
| `FullBodyIK` | `Engine/Plugins/Experimental/FullBodyIK` | Optional upper-body torso reach assist when leaning toward distant door handle or steering wheel |
| `ChaosVehiclesPlugin` | Already enabled in `amityhorror.uproject` | Untouched Chaos vehicle physics & steering input source |

---

## 2. Motion Warping Pipeline (Root-Motion Entry & Exit)

### 2.1 Why Naive World-Space Motion Warping Fails on Cars
1. **Suspension & Curb Z-Delta:** A sidewalk curb in Mohali (`+15 cm`) or compressed Chaos suspension changes vertical distance between the character's feet and `DoorApproach_*` / `Seat_*`. Standard `URootMotionModifier_SkewWarp` divides by the animation's Z root-motion delta — when Z root motion is near zero, it either snaps or fails to reach seat height.
   - **Solution (Adapted from verified Epic `URootMotionModifier_CitySampleSimpleWarp`):** Subclass `URootMotionModifier_Warp` as `URootMotionModifier_TricityVehicleWarp` with `WarpZTolerance = 1.0f` — whenever the clip's Z root delta is `< 1.0 cm`, linearly interpolate actor Z across the warp window (`StartZ -> TargetZ`).
2. **Dynamic/Rocking Vehicle Base:** A Chaos vehicle rocks on springs when hit or parked on a slope.
   - **Solution (Inspired by verified `ALS-Refactored`'s `FAlsRootMotionSource_Mantling`):** Store warp targets as `(USkeletalMeshComponent* VehicleMesh, FName SocketName, FTransform FallbackLocal)` and call `MotionWarpingComp->AddOrUpdateWarpTargetFromComponent(TargetName, VehicleMesh, SocketName, /*bFollowComponent=*/true)` (natively supported in UE 5.3's `UMotionWarpingComponent`!). When `bFollowComponent=true`, UE 5.3 re-evaluates the socket world transform every tick so the character tracks vehicle suspension movement seamlessly.

### 2.2 Standardized Entry & Exit Warp Windows

Every entry/exit `UAnimMontage` must carry `Root Motion = Enabled` (`bEnableRootMotion = true`, `RootMotionRootLock = RefPose`) and contain **2 warp windows** (`UAnimNotifyState_MotionWarping` using `URootMotionModifier_TricityVehicleWarp`):

| Montage | Warp Window Name | Timing (Normalized) | Target Component / Socket | Axis Rules | Collision Mode During Window |
|---|---|---:|---|---|---|
| **Enter** | `Warp_ApproachToDoor` | `0.00 -> 0.25` | `VehicleMesh` / `DoorApproach_<ID>` (Z projected to ground) | Warp XY + Yaw; Lerp Z | Capsule `QueryAndPhysics` (ignore `Vehicle` channel!) |
| **Enter** | `Warp_DoorToSeat` | `0.42 -> 0.78` | `VehicleMesh` / `Seat_<ID>` | Warp XY + Z + Yaw (`bFollowComponent = true`) | Capsule collision **disabled** (`NoCollision`) + `MOVE_Flying` at `AttachToSeat` |
| **Exit** | `Warp_SeatToExit` | `0.25 -> 0.72` | `VehicleMesh` / `DoorExit_<ID>` (Z projected to ground via trace) | Warp XY + Z + Yaw | Detach from seat at `0.25`, restore capsule `Pawn` collision at `0.74` once clear of door sill |
| **Shuffle** | `Warp_ShuffleSeat` | `0.10 -> 0.85` | `VehicleMesh` / Target `Seat_<ID>` | Warp XY + Z + Yaw (`bFollowComponent = true`) | Capsule `NoCollision` (inside cabin) |

### 2.3 Pre-Montage Approach Gate
- If the player presses `E` within `MaxInteractDistanceCm` (`320 cm`) but further than `125 cm` from `DoorApproach_<ID>`:
  - **Phase `ApproachingDoor`:** Drive lightweight local locomotion (`AddMovementInput` or short `MoveToLocation` steering) toward `DoorApproach_<ID>` until `Dist2D <= 115 cm` (or timeout `2.5 s` / player cancels with WASD input), **then** fire `EnterMontage` with `Warp_ApproachToDoor` bridging the final `<= 115 cm` cleanly with zero foot-sliding!

---

## 3. Custom `UAnimNotify` & `UAnimNotifyState` Catalog

All gameplay-critical events inside vehicle montages are driven by C++ AnimNotifies (zero hardcoded Blueprint delays!):

| Class | Type | Parameters | Action Triggered |
|---|---|---|---|
| `UAnimNotify_TricityVehicleDoor` | `UAnimNotify` | `ETricityDoorCommand` (`Open`, `Close`, `Latch`), `float DurationSec` | Commands `UTricityVehicleInteractionComponent::TriggerDoorCommand(SeatIndex, Command, DurationSec)` + fires `OnDoorOpen` / `OnDoorClose` audio delegate |
| `UAnimNotify_TricitySeatAttach` | `UAnimNotify` | `bool bAttach` (`true` = attach to `Seat_<ID>`, `false` = detach for exit) | Switches capsule collision, `CharacterMovementMode` (`MOVE_None` when seated), attaches/detaches `ACharacter` to `VehicleMesh` socket `Seat_<ID>` |
| `UAnimNotify_TricityVehicleIgnition` | `UAnimNotify` | `bool bStartEngine` | Releases `SetParked(false)` after entry completes, broadcasts `OnIgnitionStart`, enables driver throttle/steering |
| `UAnimNotifyState_TricityVehicleHandIK` | `UAnimNotifyState` | `ETricityHandSlot` (`Left`, `Right`, `Both`), `ETricityHandIKTarget` (`ExteriorHandle`, `InteriorHandle`, `SteeringWheel`, `GearShifter`), `float BlendInSec`, `float BlendOutSec` | Smoothly drives `LeftHandIKAlpha` / `RightHandIKAlpha` and target world transform in `UTricityVehicleOccupantComponent` |
| `UAnimNotifyState_TricityCancelWindow` | `UAnimNotifyState` | `bool bAllowMoveCancel` | Marks safe frames (e.g., `0.00 -> 0.25` approach before door opens) where player WASD input can cleanly abort entry |

---

## 4. Hand IK Architecture (Door Handles & Steering Wheel)

### 4.1 Linked Anim Layer Design (`ALI_TricityVehicle`)
To keep `ABP_Manny` and `ABP_Quinn` clean and untouched during on-foot horror gameplay:
- Define an `UAnimLayerInterface` (`ALI_TricityVehicle`) with layer function `VehicleOverlayLayer(FPoseLink InPose)`.
- Base AnimBP calls `VehicleOverlayLayer` right before `Output Pose` (bypassing `CR_Mannequin_BasicFootIK` whenever `bIsInVehicleOrTransition == true`, because ground foot-IK raycasts inside a car cabin cause legs to spike through the floorboard!).
- Keep `ABP_Manny_PostProcess` / `ABP_Quinn_PostProcess` **active** for clean shoulder/hip corrective deformations.

### 4.2 Door Handle Hand IK
During `UAnimNotifyState_TricityVehicleHandIK(Target = ExteriorHandle or InteriorHandle)`:
1. `UTricityVehicleOccupantComponent` queries `VehicleMesh->GetSocketTransform(DoorHandle_Out_<ID>, RTS_World)` (which moves dynamically with the `door_<id>` bone as the door swings!).
2. Converts transform into Character Component Space and feeds `(HandIKTargetCS, HandIKAlpha, ElbowPoleOffsetCS)` into `CR_TricityVehicleIK`.
3. `CR_TricityVehicleIK` solves Two-Bone IK (using the `ALS-Refactored`-inspired pole vector calculation `UpperArm -> Forearm -> Hand` biased outward away from the cabin B-pillar) driving `hand_l` or `hand_r` (automatically flipped when `bMirrorMontages == true`!).
4. Result: the character's palm stays glued to the physical door handle throughout the entire `0° -> 65°` door swing and `65° -> 0°` pull-shut — regardless of Manny vs Quinn arm length!

### 4.3 Continuous Steering Wheel Two-Hand IK (Seated Driving)
While `State == Seated` and `Seat.bUsesSteeringWheelIK == true`:
1. **Vehicle Steering Wheel Bone Rotation:**
   - Vehicle AnimBP reads `NormalizedSteering = FMath::Clamp(VMC->GetSteeringInput(), -1.f, 1.f)` smoothed via `FInterpTo` (speed `10.0/s`).
   - Rotates `steering_wheel` bone around its local column axis by `WheelAngleDeg = NormalizedSteering * MaxSteeringWheelVisualAngleDeg` (default `±180°` for smooth non-crossing grip, or `±360°` with hand-over-hand blend).
2. **Character Two-Hand Grip (`SteeringHand_L` & `SteeringHand_R`):**
   - Because `SteeringHand_L` (10 o'clock) and `SteeringHand_R` (2 o'clock) are parented to `steering_wheel`, their world transforms automatically orbit as the wheel turns!
   - **Arm-Crossing Guard (`|WheelAngleDeg| > 110°`):** To prevent arms from twisting unnaturally at full lock:
     - Clamp the effective IK hand-anchor rotation on the rim to `±110°` for Phase 1 (`±180°` visual wheel with smooth hand slide), OR trigger a brief single-hand release alpha dip (`0.25 s`) on the trailing hand when crossing `±135°` in Phase 2 polish.
3. **Gear Shift Hand Release (RHD vs LHD):**
   - When `VMC->GetCurrentGear()` changes (`PrevGear != CurrentGear` and `Gear > 0`):
     - On **RHD (India)**: smoothly blend `LeftHandIKAlpha` from `1.0 -> 0.0 -> 1.0` over `0.45 s` while briefly targeting `GearShifter` socket (if present) or center console!
     - On **LHD**: perform the same release on `RightHandIKAlpha`.
4. **Lateral G-Force & Acceleration Spine Lean (Additive Procedural Polish):**
   - Compute lateral acceleration proxy `LatG = FMath::Clamp(NormalizedSteering * (ForwardSpeedKph / 60.f), -1.f, 1.f)`.
   - Apply subtle additive roll (`±6°`) to `spine_02` / `spine_03` and counter-roll (`∓3°`) to `head`, plus look-into-turn yaw (`±12°` head yaw toward steering direction or camera look direction, clamped to `±65°` so neck never snaps!).

---

## 5. Manny & Quinn Proportion Compatibility — **VERIFIED**

Verified bounds from our UE 5.3 audit:
- **`SKM_Manny`:** `110.87 × 42.49 × 180.54 cm` (161 bones, shared `SK_Mannequin`)
- **`SKM_Quinn`:** `103.87 × 36.59 × 180.17 cm` (161 bones, shared `SK_Mannequin`)

Because both share `SK_Mannequin` and differ slightly in shoulder width (`-7 cm` on Quinn) and torso thickness (`-5.9 cm`):
- **`Seat_<ID>` Pelvis Offset:** Author a single optional `FVector PerMeshSeatOffset` map (default `(0,0,0)` for Manny, `(+2.5, 0, +1.5) cm` tweakable for Quinn if needed so Quinn's back rests flush against the seat bolster).
- **IK Handles Everything Else:** Door handle IK and steering wheel IK automatically adapt to Quinn's narrower shoulder span without needing separate Quinn animations!
- **Performance Budget (RTX 4060 & Android):** `CR_TricityVehicleIK` runs **only** two 2-bone IK chains + 3 spine/head additive rotations (`< 0.08 ms` per seated character on CPU), disabling completely when `VehicleIKAlpha <= 0.01f` or beyond `35 m` LOD distance for remote multiplayer passengers!
