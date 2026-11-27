# Phase 5 Offline Audit — Geographical Connectivity, Material Library, Vehicle Animation & GPS Contracts

- **Date:** 2026-11-26
- **Project:** `D:\uegame\amityhorror` (UE 5.3.2, `EPSG:32643` UTM Zone 43N, origin `30.641744°N, 76.738906°E` → `E=666636.2576, N=3391188.3045`, Unreal axes `X=East, Y=South, Z=Up`, `100 uu = 1 m`)
- **Machine-Readable Audit:** `D:\uegame\amityhorror_build\V4_G1_Hardened\phase5_offline_audit.json`
- **Scope:** Completed purely offline while `UNREAL_EXCLUSIVE.lock` was occupied by parallel agents (`antigravity-matlib`, `claude-ows`, `antigravity-m3-g1-g2`). Zero production maps or portal C++ files touched.

---

## 1. Geographical Map Inventory (41 `.umap` Assets under `Content/Tricity_UT/`)

| Domain | Count | Maps |
| --- | ---: | --- |
| **Production Master** | 1 | `Content/Tricity_UT/MasterWorld/Tricity_Master.umap` |
| **PG / Building Labs** | 5 | `PG001_Interior`, `Tricity_PGLab`, `Tricity_PGScale_010`, `Tricity_PGScale_050`, `Tricity_PGScale_100` |
| **Gameplay & G1 Portal Labs** | 3 | `LV_ExpandedInterior_G1`, `LV_ExpandedInterior_G1_WP`, `L_INT_EXP_PG_001` |
| **Material Library Lab** | 1 | `Content/Tricity_UT/MaterialLibrary_India/MaterialLab/L_MaterialLab_India.umap` |
| **OWS Phase 3A Labs & Sublevels** | 11 | `EOW_Lab`, `EOW_HLODLab`, `EOW_HLODLab_WP`, `OWS_ConstructionSW`, `OWS_LODLab`, `OWS_PilotSouth_Src`, `OWS_RefStreet`, `L_INT_499b775d`, `L_INT_749b7532`, `L_INT_97c9e83d`, `L_MIS_749b7532_v1` |
| **RoadLab / WP Cell Scaling Labs** | 13 | `Tricity_RefRoadLab`, `128m_Src(_WP)`, `252m_Src(_WP)`, `252m_M30_LGS1/2/4_Src(_WP)`, `256m_Src(_WP)`, `Endurance_252m_Src(_WP)` |
| **Simulation / Regional Vertical Slices** | 7 | `Tricity_EnvironmentLab`, `Tricity_NetworkLab`, `Tricity_SukhnaLake`, `Tricity_SukhnaLake_Realism`, `Tricity_SukhnaLake_Stab`, `Tricity_TerrainLab`, `Tricity_VehicleLab` |

---

## 2. Compiled Regional Bounds & Adjacency Matrix

Five compiled regions exist under `WorldCompiler/WorldData/Compiled/` (all ENU metres relative to Mohali Sector 82A Amity origin):

| Region | East Min–Max (m) | North Min–Max (m) | Footprint | Halo |
| --- | ---: | ---: | ---: | ---: |
| `mohali_82a_amity` | `-1000 .. +1000` | `-1000 .. +1000` | 2.0 × 2.0 km | — |
| `tricity_terrainlab_82a` | `-376 .. -124` | `+374 .. +626` | 252 × 252 m | 128 m |
| `chandigarh_sukhna` | `+5700 .. +9732` | `+9600 .. +13632` | 4.03 × 4.03 km | 128 m |
| `chandigarh_sukhna_realism` | `+5700 .. +9732` | `+9600 .. +13632` | 4.03 × 4.03 km | 128 m |
| `chandigarh_sukhna_stab` | `+5700 .. +9732` | `+9600 .. +13632` | 4.03 × 4.03 km | 128 m |

### Region-to-Region Adjacency & Gap Matrix

| From \ To | `mohali_82a_amity` | `tricity_terrainlab_82a` | `chandigarh_sukhna*` |
| --- | :---: | :---: | :---: |
| `mohali_82a_amity` | Overlap (`0 m`) | Overlap (`0 m`, nested inside 82A) | **DISCONNECTED: 9,800.5 m gap** (`ΔE = 4,700 m`, `ΔN = 8,600 m`) |
| `tricity_terrainlab_82a` | Overlap (`0 m`) | Overlap (`0 m`) | **DISCONNECTED: 10,698.2 m gap** (`ΔE = 5,824 m`, `ΔN = 8,974 m`) |
| `chandigarh_sukhna*` | **9,800.5 m gap** | **10,698.2 m gap** | Overlap (`0 m`, all 3 variants share exact bounds) |

---

## 3. Existing Regional Connectivity & Missing Corridor Tiles

- **Place Coverage (21 Tricity target places):**
  - **5 Covered:** Mohali `Sector_82A` (`[0,0]`), `Sector_83A` (`[-1,-1]`); Chandigarh `Sector_01` (`[5,13]`), `SukhnaLake` (`[7,11]`), `RockGarden` (`[6,12]`).
  - **14 Uncovered:**
    - Mohali: `AirportRoad` (`[-1,2]`), `Sector_67` (`[-1,4]`), `Sector_68` (`[-2,4]`), `PunjabCricketStadium` (`[-1,5]`).
    - Chandigarh: `Sector_34` (`[2,8]`), `ElanteMall` (`[5,7]`), `Sector_22` (`[2,10]`), `Sector_17` (`[4,10]`), `RoseGarden` (`[3,11]`).
    - Panchkula: `Sector_20` (`[11,2]`), `Sector_10` (`[10,5]`), `Sector_05` (`[11,6]`), `NadaSahib` (`[13,6]`), `MansaDeviTemple` (`[11,9]`).
  - **2 Unresolved Geocodes:** `Mohali/Sector_66`, `Mohali/VRPunjab` (need explicit OSM/lat-lon overrides in the place registry).
- **Exact Missing 1 km × 1 km Corridor Tiles (Mohali Sector 82A → Chandigarh Sukhna Lake):**
  - Minimum diagonal corridor bridge requires **12 missing 1 km × 1 km tiles**:
    `[0,1]`, `[1,1]`, `[1,2]`, `[2,3]`, `[2,4]`, `[3,4]`, `[3,5]`, `[4,6]`, `[4,7]`, `[5,7]`, `[5,8]`, `[6,9]`
  - Real-world road alignment along this corridor: **Amity University Mohali (Sector 82A) → Airport Road (PR-7) → Dakshin Marg / Tribune Chowk (near `[5,7]` Elante Mall) → Purv Marg / Madhya Marg → Uttar Marg → Sukhna Lake (`[7,11]`)**.
  - Note: Tile `[5,7]` directly unlocks **Elante Mall** (`E=5833.8 m, N=7153.6 m`) as a mid-corridor landmark!
  - Recommended World Partition grid for corridor expansion: **252 m streaming cell size** (matching `Tricity_RoadLab_252m_*` and `UTricityMapDataSubsystem::ComputeCell252Id` predictive collision cells).

---

## 4. Indian Material Library Inventory, Procedural & Complex Texture Requirements

Source root: `D:\uegame\amityhorror\ArtProduction\Tricity_India_Material_Kit\`

- **Total Manifest IDs:** `104` base materials + `75` Indian regional colour variants (`config/material_manifest.json`, `config/colour_variants.json`).
- **Resolution Strategy Breakdown:**
  - `PROCEDURAL_STARTER` (**26**): Generated deterministically via `scripts/generate_textures.py` (tileable PBR BC/N/ORM sets — plasters, road asphalt, lane paint, kerbs, basic masonry).
  - `SHADER/INSTANCE` (**35**): Parameterized Material Instances (`MIC_*`) over shared Master Materials (`M_IN_*`) driven by `colour_variants.json` and global wetness/dust MPC.
  - `REUSE` (**29**): Verified reuse of existing project Megascans/StarterContent/AutomotiveBridgeScene packs (indexed in `audit/asset_resolution_registry.json`).
  - `COMPLEX_MISSING` (**14** classified; **13** active in `audit/complex_texture_queue.json`): Require high-detail orthographic 2048×2048 seamless PBR source generation (BC, N, ORM, optional H):

| Priority | ID | Material | Category | Repeat (m) | Roughness (Dry) | Blocker / Notes |
| :---: | --- | --- | --- | :---: | :---: | --- |
| **P0** | `EXT08` | Dark slate cladding | Residential exteriors | 1.2 × 1.2 | 0.68 | Staggered charcoal split-face strips |
| **P0** | `EXT09` | Sandstone cladding | Residential exteriors | 1.2 × 1.2 | 0.72 | **Blocks child `INST01`**; buff panels + fine joints |
| **P0** | `INT05` | White marble-look porcelain | PG/residential interiors | 1.2 × 1.2 | 0.24 | 2×2 600 mm tiles, fine grey veins & thin grout |
| **P0** | `INT06` | Grey marble bathroom wall tiles | PG/residential interiors | 1.2 × 1.2 | 0.32 | 300×600 mm stagger-free grid, white veins |
| **P0** | `INT19` | Cotton bedsheet floral | PG/residential interiors | 1.2 × 1.2 | 0.85 | Small muted Indian cotton floral print |
| **P0** | `KERB05` | Red-grey interlocking pavers | Roundabouts/footpaths | 2.0 × 2.0 | 0.82 | 100×200 mm Indian zigzag blocks |
| **P0** | `KERB06` | Grey rectangular pavers | Roundabouts/footpaths | 2.0 × 2.0 | 0.82 | 100×200 mm herringbone concrete pavers |
| **P0** | `INST05` | Institutional Kota stone | University/institutional | 1.2 × 1.2 | 0.48 | 600 mm blue-green-grey Kota limestone slabs |
| **P1** | `INT08` | Patterned bathroom accent tiles | PG/residential interiors | 1.2 × 1.2 | 0.46 | 300 mm muted blue-grey geometric ceramic |
| **P1** | `INT10` | White kitchen backsplash | PG/residential interiors | 1.2 × 1.2 | 0.30 | 300×600 mm pale marble-vein ceramic |
| **P1** | `TERR04` | Dry grass terrain | Terrain/landscaping | 4.0 × 4.0 | 0.93 | Sparse straw-coloured Punjab grass on dry earth |
| **P1** | `TERR11` | Tree bark | Terrain/landscaping | 1.0 × 1.0 | 0.90 | Vertical grey-brown North Indian shade tree bark |
| **P1** | `UTIL02` | Rusty iron utility surface | Utility/infrastructure | 1.0 × 1.0 | 0.85 | Needs separate bare-metal vs dielectric-rust mask |

---

## 5. Vehicle Animation & Interaction Asset Analysis

| Location | File Count | Key Animation / Interaction Assets & C++ Architecture |
| --- | ---: | --- |
| `Content/Vehicles` | 33 | `SportsCar/SportsCar_Skeleton.uasset`, `SportsCar/SportsCar_AnimBP.uasset` (Chaos wheel-spin & suspension bone rig — verified 4/4 road wheel contact at 21.2 km/h in G1 live traffic!) |
| `Content/VehicleTemplate` | 17 | Enhanced Input mapping (`IA_Steering`, throttle/brake/handbrake) |
| `Plugins/TricityVehicleInteraction` | 141 (10 Public headers, 10 Private `.cpp`) | Complete modular C++ vehicle interaction framework: `UTricityVehicleInteractionComponent`, `UTricityVehicleOccupantComponent`, `UTricityVehicleSeatProfile`, `UTricityVehicleAnimInstance`, `UTricityVehicleAnimNotifies`, `URootMotionModifier_TricityVehicleWarp` (Motion Warping door-entry alignment), `ATricityVehicleBase`, `UTricityPersistentVehicleRegistry`, plus automated tests (`TricityVehicleInteractionTests.cpp`). |

### Key Gap Identified for Next Sprint (Post-G1)
- **Character Enter/Exit & Driving Montages:** While the C++ motion-warping, seat-profile, and AnimNotify infrastructure in `Plugins/TricityVehicleInteraction` is already built and compiled for Win64 + Android, `Content/Vehicles` currently only contains the vehicle-side `SportsCar_AnimBP` — character-side seated driving poses, steering-wheel hand IK targets, and left/right Indian RHD (right-hand drive!) door enter/exit montages need to be bound into `UTricityVehicleSeatProfile` data assets for each Indian vehicle archetype (sedan, hatchback, auto-rickshaw, Activa scooter).

---

## 6. GPS Navigation & Portal-Aware Logical Coordinate Contracts

### Existing GPS Engine (`Plugins/TricityMap/Source/TricityMap/Public/TricityMapDataSubsystem.h`)
- **Data-only lane-aware road graph** (`LoadCorridorNavGraph` — zero `USplineComponent` actor overhead).
- **Indian LHT convention baked in:** `FTricityNavRouteSegment::RecommendedLaneIndex = 0` = leftmost Indian Left-Hand Traffic travel lane.
- **Coordinate conversion:** `UnrealWorldCmToEnuM(WorldLocCm) = (X * 0.01, -Y * 0.01)` and `EnuMToUnrealWorldCm(EnuM, ZCm) = (E * 100, -N * 100, Z)`.
- **Live Guidance & Predictive Streaming:** `UpdateGpsTelemetry(CurrentWorldLocCm, VelocityCmPerSec, Mode)` computes remaining distance, ETA, `ETricityGpsTurnDirection` (including `EnterRoundabout` & `ArriveParking`), off-route auto-recalc (`38 m` threshold), parking guidance (`250 m` radius), and **6-second lookahead 252 m collision cells** (`PredictedCollisionCells252m`, `PredictedStreamingFocusWorldCm`).

### New Portal-Aware GPS / Minimap Contract (Integrating Claude's `FTricityLogicalLocation`)
Because expanded remote interiors (Mode B, e.g., `EXP_PG_001`) reside 2 km away in a reserved non-geographic lab slot (`+2000 m East`), passing the pawn's raw `GetActorLocation()` directly into `UTricityMapDataSubsystem` would show the player 2 km off-map (`OutsidePlayableArea` / false off-route recalculation!).

Claude has now exposed the exact shared coordinate contract in `TricityPortal.h`:

```cpp
// Shared interface owned by Claude (source/amityhorror/TricityPortal.h):
FTricityLogicalLocation Logical = UTricityPortalSubsystem::ResolveLogicalLocation(WorldContext, Pawn->GetActorLocation());
```

**Required Consumer Contract for Minimap, Full-Screen Map, GPS & Savegames:**
1. **Resolve Physical → Logical First:** Every GPS/Minimap tick resolves `Pawn->GetActorLocation()` via `UTricityPortalSubsystem::ResolveLogicalLocation`.
2. **Geographic Pin & Heading:**
   - Use `Logical.LogicalLocation` (converted via `UnrealWorldCmToEnuM`) for the player's world map pin and active GPS route origin (`SelectDestinationById` / `UpdateGpsTelemetry`).
   - Add `Logical.LogicalYawOffset` to the pawn/camera physical yaw for compass & minimap heading rotation.
3. **Off-Route Suppression While Indoors:** When `Logical.bInExpandedInterior == true`:
   - Suppress GPS off-route recalculation (`bIsOffRoute = false`, freeze `PredictedCollisionCells252m` at the exterior building entrance cell).
   - Display `Indoor · <Logical.BuildingId>` badge on the minimap/radar (optionally switching to a floor-plan overlay using `Logical.InteriorLocal`).
4. **Save/Load Invariant:** Persist `{ LogicalLocation, bInExpandedInterior, BuildingId, InteriorLocal }` so resuming a save inside an expanded interior asynchronously streams `BuildingId`'s remote sublevel and validates floor/capsule clearance before spawning the player.


---

## 7. Procedural Texture QA, VRAM Budget & Indian RHD Seat Profile Contract (Deep Offline Audit)

### 7.1 Material Library VRAM Budget (`audit/texture_memory_estimate.json`)
- **Zero 4K/8K textures** (`max_texture_resolution = 2048`, 100% streamable, **0.0 MB** extra VRAM for all 75 colour variants).
- **Starter procedural textures (`76` unique maps):** `52.83 MB` desktop / `16.83 MB` mobile (`512` cap).
- **Reused existing pack textures (`55` unique maps):** `194.66 MB` desktop / `50.00 MB` mobile (`1K` cap).
- **Combined worst-case all-resident budget:** **`247.49 MB` desktop / `66.83 MB` mobile**.

### 7.2 Procedural Starter QA Findings (`audit/starter_metrics.json`, 42 materials)
- **Normal Convention:** `42/42` verified `DirectX (+Y down)` (`corr ≈ -0.997` to `-0.999`).
- **Tiling Seam Outliers Requiring Wrap-Fix in `scripts/generate_textures.py`:**
  - `KERB07` (Red footpath pavers, `tile` recipe): `bc_seam = 12.86`, `n_seam = 25.36` (highest edge discontinuity — fix grout-line phase wrapping at `x=0 / y=0`).
  - `EXT05` (Exposed red brick, `brick` recipe): `bc_seam = 14.04`, `n_seam = 15.28` (staggered course boundary wrap).
  - `EXT13` (Terracotta facing tile, `brick` recipe): `bc_seam = 10.25`, `n_seam = 15.07`.

### 7.3 Vehicle Animation & Indian RHD Socket Contract (`UTricityVehicleSeatProfile`)
From `Plugins/TricityVehicleInteraction/Source/TricityVehicleInteraction/Public/TricityVehicleSeatProfile.h`:
- **Handedness & Mirroring:** Defaults to `ETricityDriveHandedness::RightHandDrive` and mirrors LHD character enter/exit montages cleanly via `TSoftObjectPtr<UMirrorDataTable> CharacterMirrorDataTable` (never negative-scaling the vehicle skeleton).
- **Required Skeleton Bones / Sockets for Next-Sprint Vehicle Assets:**
  - Bones: `steering_wheel`, `pedal_accel`, `pedal_brake`
  - Sockets: `SteeringHand_L`, `SteeringHand_R`, `GearShifter` (`SteeringWheelRadiusCm = 17.5`, `MaxSteeringWheelVisualAngleDeg = 180.0`, `MaxSteeringHandIKAngleDeg = 110.0`)
  - Profiles already wired in C++: `CreateDefaultRHDProfile` (`SportsCar_Pawn`), `CreateDefaultHeroSedanRHDProfile` (`SKM_TricityHeroSedan_RHD`), `CreateDefaultLHDProfile`.
