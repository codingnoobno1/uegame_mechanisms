# 07 · Human Scale Baseline (Measured from Actual Unreal Character Assets)

**Machine-Readable Source:** [human_scale_baseline.json](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/human_scale_baseline.json)  
**Raw Read-Only Unreal Measurements:** `raw/ue_dump.json`, `raw/ue_dump_pass2.json`, `raw/ue_skeletal_vertices.json`

---

## 1. Active Playable Character Audit

Inspecting `Config/DefaultEngine.ini` and `Tricity_Master`'s `WorldSettings` read-only:
- `DefaultEngine.ini`: `GlobalDefaultGameMode = /Game/ThirdPerson/Blueprints/BP_ThirdPersonGameMode.BP_ThirdPersonGameMode_C`
- `Tricity_Master` `WorldSettings.DefaultGameMode`: `None` → inherits `BP_ThirdPersonGameMode` → Default Pawn **`/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter`** (whereas `BP_TricityLabGameMode` spawns `SportsCar_Pawn` for vehicle tests, and `BP_FirstPersonGameMode` spawns `BP_FirstPersonCharacter`).
- **Key Finding:** `BP_ThirdPersonCharacter`'s default assigned skeletal mesh is the legacy UE4 mannequin **`/Game/Characters/Mannequin_UE4/Meshes/SK_Mannequin`**, NOT `SKM_Manny` or `SKM_Quinn`! Both UE5 mannequins (`SKM_Manny` and `SKM_Quinn` in `/Game/Characters/Mannequins/Meshes/`) are also present in the project (used as scale figures in `Tricity_PGLab`) and were measured independently alongside `SK_Mannequin`.

---

## 2. Exact Vertex- and Bone-Measured Character Dimensions

Every skeletal mesh was copied via `GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh` (LOD 0 reference A-pose, read-only) to extract exact vertex bounds, deltoid/chest cross-sections, and world-space bone positions inside `BP_ThirdPersonCharacter`. **Nothing was assumed to be 180 cm.**

| Measurement | `SK_Mannequin` *(Active Default Pawn Mesh)* | `SKM_Manny` *(UE5 Male Mannequin)* | `SKM_Quinn` *(UE5 Female Mannequin)* |
|---|---:|---:|---:|
| **Skeletal Mesh Vertex Count (LOD 0)** | `23,297` | `46,098` | `43,761` |
| **Bone Count** | `68` | `161` | `161` |
| **Actor Scale / Mesh Component Scale** | `(1.0, 1.0, 1.0)` / `(1.0, 1.0, 1.0)` | `(1.0, 1.0, 1.0)` / `(1.0, 1.0, 1.0)` | `(1.0, 1.0, 1.0)` / `(1.0, 1.0, 1.0)` |
| **Mesh Relative Location / Rotation** | `(0, 0, -89.0) cm` / `Yaw 270°` | `(0, 0, -89.0) cm` / `Yaw 270°` | `(0, 0, -89.0) cm` / `Yaw 270°` |
| **Vertex Z Bounds (asset space)** | `-0.037` to `+182.530 cm` | `-0.020` to `+180.524 cm` | `-0.031` to `+180.138 cm` |
| **Standing Skeletal Mesh Height** | **`182.57 cm` (`1.8257 m`)** | **`180.54 cm` (`1.8054 m`)** | **`180.17 cm` (`1.8017 m`)** |
| **Sole Height Above Capsule Floor** | `+0.96 cm` | `+0.98 cm` | `+0.97 cm` |
| **Top of Head Above Floor (standing in actor)** | **`183.53 cm` (`1.8353 m`)** | **`181.52 cm` (`1.8152 m`)** | **`181.14 cm` (`1.8114 m`)** |
| **Head Protrusion Above 180 cm Capsule Top** | **`+3.53 cm`** | **`+1.52 cm`** | **`+1.14 cm`** |
| **Ref-Pose Lateral Span (fingertip-to-fingertip, A-pose)** | `138.73 cm` (`1.387 m`) | `110.87 cm` (`1.109 m`) | `103.87 cm` (`1.039 m`) |
| **Front-to-Back Mesh Depth (ref pose)** | `36.72 cm` (`0.367 m`) | `42.49 cm` (`0.425 m`) | `36.59 cm` (`0.366 m`) |
| **Biacromial Shoulder Joint Distance (`upperarm_l ↔ r`)** | `38.99 cm` (`0.390 m`) | `37.34 cm` (`0.373 m`) | `32.35 cm` (`0.324 m`) |
| **Bideltoid Shoulder Width (mesh breadth at shoulder joint Z)** | **`55.94 cm` (`0.559 m`)** | **`54.14 cm` (`0.541 m`)** | **`47.32 cm` (`0.473 m`)** |
| **Torso / Chest Breadth (first clean slice below axilla)** | `37.76 cm` (`0.378 m`) | `33.82 cm` (`0.338 m`) | `27.74 cm` (`0.277 m`) |
| **Head Bone Height Above Floor** | `167.63 cm` | `163.40 cm` | `163.24 cm` |
| **BaseEyeHeight (Engine Property)** | `64.0 cm` above origin → **`154.0 cm`** above floor | **`154.0 cm`** above floor | **`154.0 cm`** above floor |
| **CrouchedEyeHeight (Engine Property)** | `32.0 cm` above origin → **`72.0 cm`** above crouched floor | **`72.0 cm`** | **`72.0 cm`** |

*(Note: `BP_FirstPersonCharacter` also exists in `Content/FirstPerson/Blueprints/` for `BP_FirstPersonGameMode` only: capsule radius `55.0 cm` (`D = 110.0 cm`), half-height `96.0 cm` (`full height = 192.0 cm`), camera at `(-10, 0, +60) cm` → `156.0 cm` above floor, `FOV = 90°`. It is NOT the active pawn for `Tricity_Master`.)*

---

## 3. Collision Capsule, Camera, and Movement Clearance Profile (`BP_ThirdPersonCharacter`)

| System | Parameter | Measured Value (UE cm) | Metric (m) | Spatial Clearance Significance |
|---|---|---:|---:|---|
| **Collision Capsule** | Unscaled & Scaled Radius | `35.0 cm` | `0.35 m` | Minimum half-width clearance to any wall/obstacle |
| | Capsule Diameter | **`70.0 cm`** | **`0.70 m`** | Absolute minimum physical opening (`PG_001` bath doors are `75 cm` → only `2.5 cm` margin per side!) |
| | Capsule Half-Height | `90.0 cm` | `0.90 m` | Actor origin sits `90.0 cm` above floor |
| | Capsule Full Standing Height | **`180.0 cm`** | **`1.80 m`** | `3.53 cm` *shorter* than `SK_Mannequin`'s visual head (`183.53 cm`); door lintels must exceed visual head + camera margin |
| | Capsule Projected Horizontal Area ($\pi r^2$) | `3,848.45 cm²` | **`0.3848 m²`** | Reference area for human-scale ratio math |
| | Crouched Half-Height / Full Height | `40.0 cm` / `80.0 cm` | `0.40 m` / `0.80 m` | Minimum low-crawl opening height |
| **Third-Person Camera** | `CameraBoom` Relative Location | `(0.0, 0.0, +8.49) cm` | `0.985 m` above floor | Boom pivot sits at waist/navel height (`98.49 cm` above floor) |
| | `CameraBoom` Target Arm Length | `400.0 cm` | `4.00 m` | Pulls camera inward on interior collisions (`DoCollisionTest = True`) |
| | `FollowCamera` Relative Location along Boom | `(+191.88, 0.0, 0.0) cm` | `+1.919 m` forward | **Net unobstructed camera distance behind pivot = `208.12 cm` (`2.08 m`)** |
| | `FollowCamera` Horizontal FOV / Aspect | `90.0°` / `16:9` (`1.778`) | — | Wide horizontal FOV; in rooms narrower than `~2.6 m`, `2.08 m` boom compresses aggressively |
| | `CameraBoom` Collision Probe Size | `12.0 cm` radius | `0.12 m` | Adds `12 cm` camera-to-wall standoff buffer |
| **Movement & Navigation** | `MaxWalkSpeed` | **`500.0 cm/s`** | **`5.00 m/s`** (`18 km/h`) | Fast sprint-like default walk speed; tight corridors feel narrow at `5 m/s` |
| | `MaxWalkSpeedCrouched` | `300.0 cm/s` | `3.00 m/s` | — |
| | `MaxAcceleration` / `BrakingDecelerationWalking` | `1,500` / `2,000 cm/s²` | `15` / `20 m/s²` | **Stopping distance from full walk speed = `62.5 cm` (`0.625 m`)** |
| | `RotationRate.Yaw` (`OrientRotationToMovement = True`) | `500.0 °/s` | `0.36 s` per 180° turn | Fast turning; `UseControllerRotationYaw = False` |
| | `MaxStepHeight` | **`45.0 cm`** | **`0.45 m`** | Easily clears standard `15–18 cm` stair risers (`PG_001` riser = `17.2 cm`) and `18 cm` road kerbs |
| | `WalkableFloorAngle` (`WalkableFloorZ`) | `44.77°` (`0.710`) | — | Exceeds standard residential stair pitch (`~31.6°` in `PG_001`) |
| | `JumpZVelocity` / `GravityScale` | `700.0 cm/s` / `1.75` | Apex **`1.429 m`** | Jump apex (`1.43 m`) + standing height (`1.84 m`) = `3.26 m` → player's head hits a `2.95 m` ceiling on full jump |
| | `NavAgentRadius` / `NavAgentHeight` | `35.0 cm` / `180.0 cm` | `0.35 m` / `1.80 m` | Matches collision capsule |

---

## 4. Canonical Human-Scale Reference Standard (For Phase 2 Consumption)

Without modifying the player, Phase 1 freezes the following canonical reference constants (from `BP_ThirdPersonCharacter` + `SK_Mannequin`, with `SKM_Manny` / `SKM_Quinn` variants retained in `human_scale_baseline.json`):

- **Canonical Standing Height ($H_p$):** **`1.82567 m`** (`182.57 cm` mesh height; `1.8353 m` top-of-head above floor)
- **Canonical Collision Capsule:** radius $r_c = 0.35\text{ m}$, diameter $D_c = 0.70\text{ m}$, full height $H_c = 1.80\text{ m}$, projected area $A_c = \pi r_c^2 = 0.384845\text{ m}^2$
- **Canonical Shoulder Breadth:** `0.5594 m` (`SK_Mannequin`) / `0.5414 m` (`Manny`) / `0.4732 m` (`Quinn`)
- **Canonical Eye Height:** `1.540 m` above floor (`BaseEyeHeight`)
- **Canonical Unobstructed Third-Person Camera Radius:** `2.081 m` behind pivot (`+0.12 m` probe) at `90°` FOV
- **Important Flag for Phase 2:** Because `BP_ThirdPersonCharacter`'s default mesh sits at `Z = -89.0 cm` inside a `±90.0 cm` capsule, the mesh soles float `0.96 cm` off the ground and the head rises `3.53 cm` above the collision capsule top (`1.52 cm` for Manny, `1.14 cm` for Quinn). Also, `PG_001`'s `0.75 m` bathroom door gives only `2.5 cm` collision clearance on each side of the `0.70 m` capsule — a key spatial input for Phase 2 interior clearance analysis.
