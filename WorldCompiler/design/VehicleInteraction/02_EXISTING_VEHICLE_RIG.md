# 02 — Existing Vehicle Rig Inspection (`SportsCar_Pawn`)

All measurements, bone names, material slots, PhysicsAsset counts, and Blueprint components below are **VERIFIED** directly via a read-only UE 5.3.2 Python audit executed against `D:\uegame\amityhorror\amityhorror.uproject` (`SKM_SportsCar`, `SportsCar_Pawn`, `VehicleAdvPawn`, `SportsCar_AnimBP`).

---

## 1. Phase 2 Verification Checklist — **VERIFIED**

| Inspection Item | Present on `SportsCar_Pawn`? | Verified Engine Evidence |
|---|---|---|
| **Separate movable doors** | **NO** | Single monolithic body mesh in `SKM_SportsCar`; `SportsCar_Pawn` has 0 door components. |
| **Door hinge bones** | **NO** | `SportsCar_Skeleton` has exactly **27 bones** — strictly root, wheels, axles, and suspension dampers (full list in §2). |
| **Interior geometry** | **NO** | Only **5 material slots**: `ChassisMaterial`, `GlassMaterial` (mapped to opaque/emissive `M_SportsCar_Lights`), `BodyMaterial`, `WheelMaterial`, `TireMaterial`. No cabin, seats, dashboard, or interior materials exist. |
| **Steering wheel bone** | **NO** | 0 steering wheel bones in `SportsCar_Skeleton`. |
| **Driver and passenger seats** | **NO** | 0 seat meshes, 0 seat bones, **0 mesh sockets** (`mesh_sockets: []`). |
| **Door handle geometry** | **NO** | Exterior shell only; no separate door handle geometry, bone, or socket. |
| **Animation Blueprint** | **YES (Wheels/Suspension Only)** | `/Game/Vehicles/SportsCar/SportsCar_AnimBP` (`ParentClass: /Script/ChaosVehicles.VehicleAnimationInstance`) driving wheel spin/steer + `SportsCar_CtrlRig` for damper/axle alignment. |
| **Collision configuration** | **YES (Chaos Vehicle Base)** | `VehicleMesh`: CollisionProfile=`Vehicle`, `CollisionEnabled=QueryAndPhysics`, `SimulatePhysics=True`. `SportsCar_PhysicsAsset`: **5 Bodies, 4 Constraints** (1 chassis hull + 4 wheel bodies; 0 door collision bodies). |

> **Conclusion:** `SportsCar_Pawn` is a **sealed exterior Chaos physics showcase car**. It is excellent for keeping Chaos road-handling tests in `Tricity_VehicleLab`, **but it CANNOT deliver realistic animated doors, interior seating, or steering-wheel IK without replacing the vehicle mesh/rig**.

---

## 2. Complete Verified Rig & Component Breakdown (`SKM_SportsCar` / `SportsCar_Pawn`)

### 2.1 Mesh & Chaos Physics Metrics — **VERIFIED**
- **Asset:** `/Game/Vehicles/SportsCar/SKM_SportsCar`
- **Geometry:** `69,000` triangles, `61,064` vertices, `1` LOD, `0` morph targets.
- **Bounds Origin:** `(12.092, 0.0, 53.341) cm`
- **Bounding Box Size (`L × W × H`):** **`470.85 × 228.16 × 135.22 cm`** (`4.71 m × 2.28 m × 1.35 m`).
- **Wheelbase:** `264.2 cm` (`FL X = +135.0 cm` to `BL X = -129.2 cm`).
- **Track Width:** `180.0 cm` (`FL Y = -90.0 cm` to `FR Y = +90.0 cm`).
- **Chaos Movement Component (`VehicleMovementComp`, `UChaosWheeledVehicleMovementComponent`):**
  - `Mass = 1500.0 kg`, `ChassisWidth = 180.0 cm`, `ChassisHeight = 144.0 cm`, `DragCoefficient = 0.31`
  - 4 Wheel Setups: `Phys_Wheel_FL` (`SportsCar_WheelsFront_C`), `Phys_Wheel_FR` (`SportsCar_WheelsFront_C`), `Phys_Wheel_BL` (`SportsCar_WheelsRear_C`), `Phys_Wheel_BR` (`SportsCar_WheelsRear_C`).

### 2.2 Complete 27-Bone Hierarchy (`SportsCar_Skeleton`) — **VERIFIED**

| Index | Bone Name | Parent | Component Location `(X, Y, Z) cm` | Purpose |
|---:|---|---|---|---|
| 0 | `Root` | `None` | `(0.0, 0.0, 0.0)` | Vehicle chassis root |
| 1–2 | `Phys_Wheel_FL` / `_end` | `Root` / `Phys_Wheel_FL` | `(135.0, -90.0, 25.0)` | Front-left Chaos wheel |
| 3–4 | `Phys_Wheel_BL` / `_end` | `Root` / `Phys_Wheel_BL` | `(-129.2, -90.0, 26.5)` | Rear-left Chaos wheel |
| 5–6 | `Phys_Wheel_FR` / `_end` | `Root` / `Phys_Wheel_FR` | `(135.0, +90.0, 25.0)` | Front-right Chaos wheel |
| 7–8 | `Phys_Wheel_BR` / `_end` | `Root` / `Phys_Wheel_BR` | `(-129.2, +90.0, 26.5)` | Rear-right Chaos wheel |
| 9 | `Axle_Front` | `Root` | `(135.0, -90.0, 25.0)` | Front axle rig reference |
| 10–13 | `Axle_Damper_FL/FR` + `_end` | `Axle_Front` | `(135.0, ±61.0, 41.0)` | Front suspension lower mounts |
| 14 | `Axle_Back` | `Root` | `(-129.2, -90.0, 26.5)` | Rear axle rig reference |
| 15–18 | `Axle_Damper_BL/BR` + `_end` | `Axle_Back` | `(-129.0, ±66.5, 42.0)` | Rear suspension lower mounts |
| 19–22 | `Damper_FL/FR` + `_end` | `Root` | `(135.0, ±59.0, 70.0)` | Front shock towers |
| 23–26 | `Damper_BL/BR` + `_end` | `Root` | `(-129.0, ±64.0, 70.0)` | Rear shock towers |

*Coordinate Axis Verification:* `+X` is vehicle Forward (`FL = +135`, `BL = -129.2`), `+Y` is vehicle Right (`FR = +90`, `FL = -90`), `+Z` is Up (`Root = 0`, `Damper = +70`).

### 2.3 Blueprint Component Tree (`SportsCar_Pawn` & `VehicleAdvPawn`) — **VERIFIED**
1. `VehicleMesh` (`USkeletalMeshComponent`, Root) — `SKM_SportsCar`, `SportsCar_AnimBP_C`, Profile `Vehicle`, `SimulatePhysics=True`
2. `VehicleMovementComp` (`UChaosWheeledVehicleMovementComponent`)
3. `FrontSpringArm` (`rel_loc=[30, 0, 120]`, `arm_length=0`) -> `FrontCamera` (hood/interior proxy cam)
4. `BackSpringArm` (`rel_loc=[0, 0, 140]`, `arm_length=650`, `socket_offset=[0, 0, 150]`) -> `BackCamera` (chase cam)

### 2.4 Existing Enhanced Input Actions (`Content/VehicleTemplate/Input/`) — **VERIFIED**
- `IMC_Default` mapping `IA_Throttle`, `IA_Brake` (+ duplicate `IA_Break`), `IA_Steering`, `IA_Handbrake`, `IA_LookAround`, `IA_ToggleCamera`, `IA_Reset`.
- **Missing Input Action:** No `IA_VehicleInteract` / `IA_ExitVehicle` action exists yet in `VehicleTemplate/Input/` or `ThirdPerson/Input/`.

---

## 3. Existing Asset Library & Replacement Vehicle Evaluation

### 3.1 Locally Available Alternatives Checked — **VERIFIED**
| Local Source | Vehicle Assets Found | Suitable for Animated Doors & Interior? |
|---|---|---|
| `D:\uegame\amityhorror\Content` | Only `SportsCar` (`SKM_SportsCar`) | **No** (no doors, no interior, no steering wheel) |
| `F:\pro1\pro\MyProject7` & `UE_5.3\Templates\TP_VehicleAdv` | `OffroadCar` (`SKM_Offroad`, `SM_Offroad_Body`, `Offroad_AnimBP`) | **No** (open-frame dune buggy with no doors; wheel/suspension template rig — exact bone list **UNVERIFIED** in this session) |
| `AutomotiveBridgeScene` / `Scene_RoadsideConstruction` | Static props only (`SM_Ind_War_Handtruck_*`, bridge architecture) | **No** |
| `C:\ProgramData\Epic\EpicGamesLauncher\VaultCache` | `ParagonSevarog`, `QuarryCollections`, empty `FabLibrary` | **No** (no vehicle packs cached locally yet) |

### 3.2 Recommended Replacement Vehicle Library (Zero-Cost, UE 5.3-Native, Chaos-Ready)

| Option | Source & License | Doors / Interior / Steering Wheel | Chaos Physics | Indian RHD Fit | Verdict |
|---|---|---|---|---|---|
| **1. Epic Games `City Sample Vehicles` (Fab — Free)** | Official Epic Fab pack (UE-Only EULA), **VERIFIED** UE 5.3-compatible via `GTA6_Core_Logic` & `Free-City` | **YES** — 6 production vehicles (`vehicle01_Van`, `vehicle02_Car`, `vehicle03_Car`, `vehicle04_Truck`, `vehicle05_Car`, `vehicle06_Car`) sharing `SK_Vehicle`, `ABP_Vehicle`, `CR_Vehicle` with full interiors, rigged doors, and steering wheels (**VERIFIED** via manifest; exact bone names **UNVERIFIED** until downloaded into project) | **YES** (`UChaosWheeledVehicleMovementComponent` out of the box) | Ships as **LHD**; supports RHD prototype via mirrored seat profile or custom interior swap for Tricity hero car | **RECOMMENDED PRIMARY HERO & TRAFFIC BASE** |
| **2. Free Open-Source / Fab Indian-Class Vehicles (e.g., Sedan / Hatchback / SUV with separable doors)** | Fab / Sketchfab CC-BY / Blender rig export to UE5 Chaos skeleton | Requires 1-time Blender rig pass adding our standardized `door_fl/fr/rl/rr` and `steering_wheel` bones (spec in Doc `04`) | Wrap in `AWheeledVehiclePawn` + existing `SportsCar` Chaos tuning curves | **Native RHD** (driver on `+Y`, Indian license plates `PB-65` / `CH-01` / `HR-03`) | **RECOMMENDED FOR PHASE-2 INDIAN FLEET** (Swift/Dzire, Scorpio, Bolero, CTU Bus) |
| **3. Keep `SportsCar_Pawn` as Phase-A C++ Test Harness Only** | Already in `D:\uegame\amityhorror` | Virtual sockets added via `UTricityVehicleSeatProfile` (no door mesh); validates state machine, Motion Warping, possession, input swap, and multiplayer seat locking before Fab download | **YES** (already passes `TricityDriveTest`) | Tests both LHD & RHD profiles via DataAsset toggle | **USE FOR PHASE-A C++ HARNESS ONLY (NOT FINAL VISUAL CAR)** |

### 3.3 Actionable Recommendation
1. **Do NOT modify `SKM_SportsCar`** — keep `SportsCar_Pawn` intact so `Tricity_VehicleLab` automated drive tests remain regression-free.
2. **Download Epic's free `City Sample Vehicles` pack from Fab** (via Epic Games Launcher -> Vault -> Add to Project or isolated staging project, then migrate only `BP_vehicle02_Car` or `BP_vehicle05_Car` + shared `SK_Vehicle`/`ABP_Vehicle`/`CR_Vehicle` to stay light on disk — note `D:` has 25.8 GB free, `F:` has 64.9 GB free!).
3. **Standardize all future Indian RHD vehicles** onto the bone & socket contract defined in [04_DOOR_AND_SEAT_SOCKET_SPEC.md](04_DOOR_AND_SEAT_SOCKET_SPEC.md) so `UTricityVehicleInteractionComponent` works identically across `City Sample Vehicles`, `SportsCar_Pawn` test rigs, and custom Mohali/Chandigarh vehicles.
