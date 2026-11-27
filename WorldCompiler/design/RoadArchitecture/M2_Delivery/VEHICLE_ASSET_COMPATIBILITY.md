# Vehicle Asset Compatibility & Selection Report (Track B)

**Project:** Tricity (`D:/uegame/amityhorror`)  
**Engine Target:** Unreal Engine **5.3.2** (Locked — zero UE 5.4+ dependencies)  
**Scope:** Research & compatibility engineering ONLY — existing `/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn` preserved 100% untouched; zero bulk asset imports executed.  
**Cross-Reference:** Verified against live UE 5.3.2 AssetRegistry audit ([`GameplayArchitecture/01_EXISTING_GAMEPLAY_AUDIT.md`](file:///d:/uegame/amityhorror/GameplayArchitecture/01_EXISTING_GAMEPLAY_AUDIT.md)) and local research staging (`D:/uegame/vehicle-ref-research/`).

---

## 1. Audit of Existing Project Vehicle (`SportsCar_Pawn` / `SKM_SportsCar`)

| Property | Verified Value | Suitability for Animated Enter/Exit |
|---|---|---|
| Blueprint / Mesh | `/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn` · `/Game/Vehicles/SportsCar/SKM_SportsCar` | **Keep untouched** for Chaos RoadLab / VehicleLab regression suite |
| Geometry | `69,000` tris, `61,064` verts, `1` LOD, `470.85 × 228.16 × 135.22 cm` (`14.9 MB`) | Exterior shell only |
| Skeleton (`SportsCar_Skeleton`) | `27` bones: `Root`, `Phys_Wheel_FL/FR/BL/BR` (+`_end`), `Axle_Front/Back`, `Axle_Damper_*`, `Damper_*` | **0 door hinge bones, 0 steering wheel bone, 0 sockets** |
| Interior & Glass | `5` exterior material slots (`ChassisMaterial`, opaque `GlassMaterial`, `BodyMaterial`, `WheelMaterial`, `TireMaterial`) | **FAIL — No modeled interior, no seats, no dashboard, no pedals** |
| Chaos Vehicle Physics | `UChaosWheeledVehicleMovementComponent`, `SportsCar_PhysicsAsset` (`5` bodies, `4` constraints, `1,500 kg`) | **PASS — Validated Chaos baseline** |

**Verdict:** Do **not** overwrite or hack `SportsCar_Pawn`. Preserve it permanently as the deterministic automated drive-test harness while introducing a dedicated animated hero vehicle via a modular `ATricityVehicleBase` + `UTricityVehicleDefinition` + existing `Plugins/TricityVehicleInteraction`.

---

## 2. Commercially Licensed UE 5.3.2 Vehicle Candidates Compared

| Candidate Pack / Model | UE 5.3.2 Native? | Complete Interior? | Rigged / Separate Doors? | Steering Wheel Bone? | Driver & Passenger Seats? | Wheel Bones + Chaos Setup? | Default Handedness | License & Cost | Storage Footprint | Verdict |
|---|:---:|:---:|:---:|:---:|:---:|:---:|---|---|---:|---|
| **1. Epic `City Sample Vehicles` (`BP_vehicle02_Car` / `BP_vehicle05_Car`)** | **YES** (Official UE 5.3 Fab release) | **YES** (`M_veh_interior`, full cabin, dash, console, transparent `M_veh_glass`) | **YES** (Separate hinged doors & panels on shared `SK_Vehicle` / `CR_Vehicle`) | **YES** (Rigged steering column/wheel) | **YES** (4 seats: FL, FR, RL, RR) | **YES** (`UChaosWheeledVehicleMovementComponent` + `ABP_Vehicle` + `CR_Vehicle`) | **LHD** *(RHD conversion path detailed in §4)* | **Unreal Engine EULA** (UE-Only, **$0**, commercially usable in UE games) | `~2–4 GB` staged (`~400–800 MB` for 1 hero sedan migrated) | **SELECTED PRIMARY HERO CANDIDATE** |
| **2. Epic `Vehicle Variety Pack` (Vol. 1/2)** | Partial (UE 4.27/5.0 → opens in 5.3; requires PhysX→Chaos conversion on older versions) | **NO / Minimal** (Tinted opaque glass on stock `SK_Hatchback` / `SK_SUV`) | **NO** (Single exterior chassis mesh; no door hinge bones) | **NO** | **NO** | Wheels only (requires Chaos retuning) | N/A | UE EULA (**$0**) | `~1.5 GB` | **REJECT for Hero Enter/Exit** (Useful only for distant traffic LOD meshes) |
| **3. Sketchfab / Fab CC-BY 4.0 Indian RHD Sedan / Hatchback (e.g., Maruti Suzuki Swift / Dzire / WagonR fan meshes)** | Requires Blender FBX/GLTF rigging + Chaos PhysicsAsset authoring | Varies (most free RHD Indian models have empty or low-poly interiors; real car brand trademarks!) | Rarely pre-rigged for UE Chaos | Rarely rigged | Often merged mesh | **NO** (Manual bone skinning, Chaos wheel setup, LODs required) | **RHD** | **CC-BY 4.0** (attribution required; **TRADEMARK RISK** if real OEM badges/grilles retained!) | `~50–150 MB` | **SECONDARY / POST-G3 RHD FLEET OPTION** (Debadged fictionalized Indian hatchback/auto-rickshaw after proving pipeline on City Sample Car) |
| **4. `coquigames/Drivable_Car` (GitHub)** | **NO** (UE 4.22 PhysX `WheeledVehicle` removed in UE5) | **NO** | **NO** | **NO** | **NO** | **NO** (Deprecated PhysX) | LHD | MIT (BP only; Epic sedan asset) | `< 1 MB` + LFS | **REJECT** |
| **5. `Uncorv/UE5_Driving` (GitHub)** | **NO** (UE 5.7 forward-incompatible) | **NO** (Re-uploads `SKM_SportsCar`) | **NO** | **NO** | **NO** | Same as local `SportsCar` | N/A | **NO LICENSE (All Rights Reserved)** | `12 MB` | **REJECT (Illegal + Wrong Engine)** |

---

## 3. Recommended Hero Vehicle Selection (`City Sample Vehicles` — `vehicle02_Car` / `vehicle05_Car`)

### Why `vehicle02_Car` (4-Door Compact/Midsize Sedan) or `vehicle05_Car` (4-Door Modern Sedan) Wins for Milestone G2–G3
1. **100% UE 5.3.2 Native Chaos Architecture:** Verified in local research (`D:/uegame/vehicle-ref-research/Free-City/Content/CitySampleVehicles/`): ships with shared `Rig/SK_Vehicle`, `Rig/ABP_Vehicle`, `Rig/CR_Vehicle`, `M_veh_interior`, `M_veh_glass`, `M_veh_carPaint`, `M_veh_bulb`, `M_veh_light`, and 3 built-in LOD material tiers (`M_veh02_lod01`, `M_veh02_lod02`).
2. **Zero Trademark / Brand Liability:** Fictional modern unbranded sedan styling — legally clean for commercial release under Unreal Engine EULA at `$0`.
3. **Fits Local Disk Budget (`D: 75.20 GB` free):** Standalone `City Sample Vehicles` pack is only `~2–4 GB` unpacked (avoiding the `90–100 GB` full `City Sample` project blocker!). Migrating **one single hero sedan** into `Content/Tricity_UT/Vehicles/HeroSedan/` costs `< 500 MB`.
4. **Drop-In Compatibility with Existing `Plugins/TricityVehicleInteraction`:**
   - `UTricityVehicleAnimInstance` subclasses `UVehicleAnimationInstance` directly (preserving City Sample's Chaos wheel spin/steer/suspension while adding `DoorAngle_FL/FR/RL/RR` and `SteeringWheelAngleDeg`).
   - `UTricityVehicleSeatProfile` maps arbitrary vehicle bone/socket names (`HingeBoneName`, `SteeringWheelBoneName`, `DoorApproach_*`, `Seat_*`, `DoorExit_*`) purely in DataAssets — zero hardcoded mesh names in C++.
   - `UTricityEnvironmentSubsystem` discovers any `AWheeledVehiclePawn` automatically and applies dry/wet monsoon Chaos tyre traction (`FTricityWheelBaseline`) with zero changes!

---

## 4. Indian Right-Hand-Drive (RHD) Support Plan

Chandigarh, Mohali, and Panchkula use **Left-Hand Traffic (LHT)** and **Right-Hand-Drive (RHD)** vehicles (`Driver = Front-Right (+Y)`, `Front Passenger = Front-Left (-Y)`, gear shifter operated by **left hand**).

| Phase | RHD Implementation Strategy | Asset / C++ Scope | Risk |
|---|---|---|---|
| **Stage 1 (G2 Lab Validation — Day 1)** | Run stock `vehicle02_Car` using `UTricityVehicleSeatProfile` configured with `Handedness = LeftHandDrive` (`FL` driver) first to verify door swings, Motion Warping, and Chaos physics without geometry edits, while simultaneously testing `UTricityVehicleSeatProfile::CreateDefaultRHDProfile()` logic in unit/automation tests. | Zero mesh edits; DataAsset swap only | Very Low |
| **Stage 2 (G3 RHD Hero Conversion — Recommended)** | Export `vehicle02_Car`'s interior dash/steering column sub-mesh (or build a clean mirrored RHD variant in Blender: mirror interior cockpit mesh across local `XZ` plane `Y -> -Y`, flip normals, relocate `steering_wheel` bone & `SteeringHand_L/R`, `Pedal_Gas/Brake/Clutch` sockets to `+Y` right side, keep `GearShifter` on center console, set `UTricityVehicleSeatProfile::Handedness = RightHandDrive`). | 1 Blender RHD interior pass + 1 `UMirrorDataTable` (`MDT_UE5Mannequin`) to mirror LHD enter/exit montages cleanly to right-side driver entry! | Low |
| **Stage 3 (Post-G7 Indian Signature Fleet)** | Reuse the identical `ATricityVehicleBase` + `UTricityVehicleDefinition` + `UTricityVehicleSeatProfile` contract across native RHD debadged fictional Indian classes: Hatchback, Compact SUV, CTU City Bus, Motorcycle, and 3-Wheel Auto-Rickshaw (all 8 `ETricityVehicleCategory` slots already architected). | DataAsset + mesh per vehicle; **zero C++ rewrites** | Low |

---

## 5. Required Socket & Bone Verification Checklist (Before G2 Import)

Every vehicle candidate imported into `Content/Tricity_UT/Vehicles/` MUST pass this automated Python/AssetRegistry contract check:
- **Chaos Wheel Bones:** `Phys_Wheel_FL`, `Phys_Wheel_FR`, `Phys_Wheel_BL`, `Phys_Wheel_BR` (or mapped via `UChaosWheeledVehicleMovementComponent::WheelSetups`)
- **Door Hinge Bones:** `door_fl`, `door_fr`, `door_rl`, `door_rr` (mapped in `FTricityDoorConfig::HingeBoneName`)
- **Steering & Controls:** `steering_wheel` bone + sockets `SteeringHand_L`, `SteeringHand_R`, `GearShifter`, `Pedal_Accel`, `Pedal_Brake`, `Pedal_Clutch`
- **Seat & Interaction Sockets (per seat `ID ∈ {FR, FL, RR, RL}`):** `DoorApproach_<ID>`, `DoorHandle_Out_<ID>`, `DoorHandle_In_<ID>`, `Seat_<ID>`, `DoorExit_<ID>`, `Camera_Interior_<ID>`
- **Physics Separation:** Exterior chassis uses simple convex hulls (`SportsCar_PhysicsAsset` pattern); door bones do **not** generate self-colliding ragdoll impulses against the seated character capsule (`ECC_Vehicle` ignored during approach; `NoCollision` on character capsule while seated).
