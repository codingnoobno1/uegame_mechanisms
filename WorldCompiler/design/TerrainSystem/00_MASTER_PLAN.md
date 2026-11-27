# 00 · Tricity TerrainSystem — Master Plan

**Project:** `D:/uegame/amityhorror` (Amity Horror → Tricity Open World)  
**Engine:** Unreal Engine **5.3.2** (CL `29314046`, `++UE5+Release-5.3`, DX12 SM6 Windows / Android Mobile target)  
**Production Master World:** `/Game/Tricity_UT/MasterWorld/Tricity_Master` (UNMODIFIED in this phase)  
**Status:** Analysis, Architecture & Documentation Complete — **No production world, ground slab, vehicle lab, or Amity map modified**  
**Date:** 2026-11-25

---

## 1. Objective & Scope

This architecture suite specifies the deterministic, offline-compiled migration of the Tricity WorldCompiler from its current flat static-mesh ground slab (`TRC_Ground_mohali_82a_amity`, top at `Z = 0.0 m`) to a geographically grounded Unreal Engine 5.3.2 **Landscape, Hydrology, Vegetation, and Weather-Aware Material System** spanning:

- **Mohali alluvial plains** (`Sector_82A`, `Sector_83A`, `AirportRoad`, `Sectors 66–68`)
- **Chandigarh planned sectors & Sukhna Lake hero landmark** (`Sector_01/17/22/34`, `SukhnaLake`, `RoseGarden`, `RockGarden`)
- **Panchkula & Shivalik piedmont/foothills** (`Sector_05/10/20`, `NadaSahib`, `MansaDeviTemple`, future mountainous relief)

Every design decision in this directory is grounded in direct, read-only inspection of:
1. The live `WorldCompiler/` Python pipeline and compiled `WorldData/Compiled/mohali_82a_amity/` artifacts.
2. Raw OpenStreetMap downloads for both `mohali_82a_amity` and `SukhnaLake`.
3. Direct disk & package inspection of `/Game/Tricity_UT/MasterWorld/Tricity_Master` (`3,416` ExternalActors) and UE 5.3.2 engine headers (`Landscape.h`, `LandscapeProxy.h`, `LandscapeEditorUtils.h`, `Water.uplugin`, `PCG.uplugin`).
4. The live C++ Environment Director (`source/amityhorror/TricityEnvironmentSubsystem.{h,cpp}`, `TricityWeatherTypes.h`, `Config/DefaultDeviceProfiles.ini`, and `MPC_TricityEnvironment`).
5. Complete asset-registry inventories across `D:/uegame/amityhorror`, `F:/pro1/pro/MyProject7`, local Quixel Bridge Library (`214` Tier2 packages), and `VaultCache`.

---

## 2. Critical Findings from Phase 1 Audit (Reconciling Stale Assumptions)

Direct inspection uncovered **five critical facts** that contradict or extend earlier documentation (`TRICITY_FOUNDATION.md`) and directly shape this architecture:

| # | Finding (Verified) | Evidence | Architectural Impact |
|---|---|---|---|
| **F1** | **49 stale OpenWorld Landscape HLOD actors remain in `Tricity_Master`** | Direct scan of `Content/__ExternalActors__/Tricity_UT/MasterWorld/Tricity_Master/` (`3,416` files): `0` live `ALandscape`/`ALandscapeStreamingProxy` actors, but **`49` `AWorldPartitionHLOD` actors** (`OpenWorld_MainGrid_L0_X-3..3_Y-3..3`) still contain baked `ULandscapeMeshProxyComponent` geometry from UE's demo template. `build_ue_world.py` only deleted loaded `Landscape` actors on creation and never purged template HLODs. | Stale template hills can pop in outside `LoadingRange`. Migration MUST purge all 49 stale template `AWorldPartitionHLOD` actors and rebuild HLODs cleanly after new Landscape creation. |
| **F2** | **Waterway geometry ALREADY exists in compiled Sector 82A data, and is 100% ignored in UE** | `landuse.json` contains `osm_way_323889771` (`waterway=river`, `1,363` OSM nodes, **`2,852.2 m`** inside Sector 82A across `23` tiles, intersecting `construction` roads at **`6` geometric crossing points**). `build_ue_world.py` loops only over `landuse["landuse"]` and never reads `landuse["waterways"]`. Furthermore, `validate_geodata.py` ignores all OSM `relation` elements (e.g., Sukhna Lake `relation/8421510`). | `HydrologyCompiler` has immediate real Sector 82A test geometry AND requires OSM multipolygon relation support before compiling Chandigarh/Sukhna Lake. |
| **F3** | **Roads V2 leaves straight runs unsubdivided (up to `165.6 m` single span) and leaked 1 outlier tile (`T_m0009_m0006`)** | `road_geometry.py` skips subdivision when `bend <= 0.02`. `roads_v2/` has **`211` tile files** (not `210` as documented in `TRICITY_FOUNDATION.md`) because 1 `165.6 m` kerb wall span crossed `x = -1024 m` into `ix = -9`. Also `manifest.json` has `2,784` lane connections (not `2,756`) and `Tricity_Master` has `3,416` ExternalActors (not `2,913`). | On non-flat terrain, unsubdivided straight road spans will slice through hills or float over valleys. Roads V2 3D migration MUST enforce longitudinal subdivision (`<= 4.0 m`) regardless of horizontal curvature and clip triangles strictly to region bounds. |
| **F4** | **Compiler tile grid (`128 m`) does NOT divide `±1000 m` cleanly and does NOT match UE valid Landscape component sizes (`126 m` / `127 m`)** | `256` tiles (`ix, iy ∈ [-8, 7]`) cover `[-1024, +1024] m` (`2048 × 2048 m`), clipping outer boundary tiles to `104 m` inside `±1000 m`. A UE `2017 × 2017` Landscape at `1.00 m/quad` uses `16 × 16` components of **`126 m`** (`2016 × 2016 m`, covering `[-1008, +1008] m`). | **Do not distort Landscape XY scale to force 126 → 128 m.** Keep exact `1.00 m/quad` (`ScaleXY = 100.0`) and decouple `TerrainGrid` Landscape Streaming Proxies from `128 m` compiler feature tiles. |
| **F5** | **`UTricityEnvironmentSubsystem` and `MPC_TricityEnvironment` ALREADY EXIST in C++ and Content** | Verified `source/amityhorror/TricityEnvironmentSubsystem.{h,cpp}`, `TricityWeatherTypes.h`, `Config/DefaultDeviceProfiles.ini`, and `/Game/Tricity_UT/Environment/Materials/MPC_TricityEnvironment` (`11` scalars, `4` vectors) + `6` Chandigarh/Mohali climate DataAssets. | Landscape, water, and foliage master materials MUST bind directly to the existing `MPC_TricityEnvironment` (with additive, backwards-compatible extensions only) rather than inventing a parallel weather contract. |

---

## 3. End-to-End Architecture Overview

```mermaid
flowchart TD
    subgraph OfflineRaw["Stage 1: Offline Raw Acquisition (Cached + SHA-256)"]
        OSM["OSM API v0.6\n(nodes, ways, relations)"]
        OVT["Overture Maps\n(building footprints)"]
        DEM["Copernicus GLO-30 DEM\n(AWS Open Data COG GeoTIFF,\nWGS84 / EGM2008)"]
        OVR["Manual Registries\n(landmark_overrides.json,\nterrain_override_registry.json)"]
    end

    subgraph OfflineCompile["Stage 2: Offline Deterministic WorldCompiler (.venv + Pure Python)"]
        GEO["WorldFrame EPSG:32643\nShared Origin: Amity Punjab\n(30.641744N, 76.738906E, Z0=origin_elev_m)"]
        TC["TerrainCompiler\n(Reproject, Bare-Earth Filter,\nHydro-Condition, Pad & Road Grade)"]
        TEP["Shared TerrainElevationProvider\n(Exact z(x,y) & normal queries)"]
        HC["HydrologyCompiler\n(Rivers, Lakes, Bathymetry,\nBank Slopes, Water Meshes/SDF)"]
        R2["Roads V2 3D Compiler\n(Junction-First Solver, Smoothed Grade,\nSubdivided Carriageways, Bridges, 3D Lanes)"]
        BG["Building Foundation Solver\n(Plinth/Terrace/Retaining Pads)"]
        VC["VegetationCompiler\n(OSM Landuse + Exclusion Masks +\nSlope/Biome Filters -> Tile HISM Lists)"]
        WM["Weightmap & Mask Rasterizer\n(10 Semantic Landscape Layers)"]
    end

    subgraph CompiledData["Stage 3: Deterministic Compiled Artifacts (WorldData/Compiled/<region>/)"]
        TM["terrain_manifest.json +\nheightmap_u16.r16/.png +\nweightmaps/*.r8"]
        WR["waterbody_registry.json +\nwater_meshes/T_*.json"]
        RM["roads_v2/T_*.json +\nlanes.json (3D) +\nbuildings.json (z_pad)"]
        VR["vegetation_registry.json +\nvegetation_tiles/T_*.json"]
        LM["landscape_material_registry.json"]
    end

    subgraph UEBuild["Stage 4: Unreal Engine 5.3.2 Build & Runtime"]
        IMP["C++ Editor Bridge\n(ALandscape::Import +\n5 Edit Layers + Proxies)"]
        MAT["M_TricityLandscape_Master\n(10 Layers, RVT Win / 4-Layer Mobile,\nBound to MPC_TricityEnvironment)"]
        WAT["Tiled Water Meshes\n(SLW Win / Opaque Mobile)\n+ Optional WaterBody Adapter"]
        FOL["Tile-Scoped HISM Actors +\nLandscapeGrassType\n(Zero 1-Actor-Per-Tree)"]
        ENV["UTricityEnvironmentSubsystem\n(6 Climate Presets +\nWindows/Android Profiles)"]
        WP["World Partition Streaming\n(TerrainGrid + MainGrid +\nClean Rebuilt HLODs)"]
    end

    OSM & OVT & DEM & OVR --> GEO
    GEO --> TC
    TC --> TEP
    TEP --> HC & R2 & BG
    HC --> TC
    R2 --> TC
    BG --> TC
    TEP & HC & R2 & BG --> WM
    TEP & HC & R2 & BG & WM --> VC
    TC & WM --> TM
    HC --> WR
    R2 & BG --> RM
    VC --> VR
    TM --> IMP --> WP
    LM --> MAT --> IMP
    ENV --> MAT & WAT & FOL
    WR --> WAT --> WP
    RM --> WP
    VR --> FOL --> WP
```

---

## 4. Core Engineering Invariants

1. **Single Shared Origin & Coordinate Contract**: All terrain, water, roads, buildings, and vegetation share `WorldFrame` (`EPSG:32643`, Amity University Punjab `30.641744° N, 76.738906° E`, `origin_easting = 666636.2576 m`, `origin_northing = 3391188.3045 m`). Local ENU metres `(x East, y North, z Up)` map to Unreal centimetres `(X = x·100, Y = -y·100, Z = z·100)`.
2. **Single Vertical Datum**: All DEM inputs are normalized to **EGM2008 orthometric height (`EPSG:3855`)** prior to subtracting `origin_elev_m`. `Z = 0.0 m` in Unreal corresponds to the locked Amity origin elevation so the hand-built Amity campus requires zero vertical re-authoring.
3. **Global Consistent Landscape Z-Scale**: Recommend locking `ZScale = 200.0` (`[-512 m, +512 m]` vertical span around `origin_elev_m`, `1.5625 cm` quantization step) across all Tricity landscapes so Sector 82A, Sukhna Lake, and future Shivalik/Panchkula hills share identical quantization without cross-region seam steps (see `03_HEIGHTMAP_GENERATION.md`).
4. **Non-Destructive Layered Terrain**: Native `ALandscape` with **Edit Layers** separates procedural layers (`TRC_Base_DEM`, `TRC_Hydro_Carve`, `TRC_Infra_Grading`, `TRC_Exclusion_Amity`) from hand-authored art (`TRC_Manual_Overrides`). Re-running the compiler never destroys manual hero edits.
5. **Strict Precedence & Exclusion Enforcement**:
   - Terrain elevation precedence: `Base DEM` < `Hydro Carve` < `Building Pad` < `Road Corridor` (bridges exempt!) < `Amity Plateau` < `Manual Overrides`.
   - Vegetation exclusion masks: `0%` tolerance for spawning inside buildings (`+1.5 m`), carriageways (`+1.0 m`), parking polygons, water surfaces, or the `amity_campus` exclusion circle (`r = 230 m`).
6. **Zero Runtime Internet & Zero 1-Actor-Per-Plant**: All DEM, OSM, Overture, and instancing compilations happen offline and ship cooked. All vegetation renders via tile-scoped **HISM** components and **LandscapeGrassType**.
7. **Honest Provenance & Unmeasured Targets**: Verified OSM/DEM data is strictly separated from synthetic procedural estimates (river depth, road widths, default building levels) via explicit `provenance` / `estimated` fields. No performance gains are claimed without measurement via Unreal Insights and `AmityPerfBenchmark`.

---

## 5. First Implementation Milestone (`Tricity_TerrainLab`)

Before touching `Tricity_Master`, all subsystems will be integrated and verified inside an isolated non-WP test map: **`/Game/Tricity_UT/Simulation/Tricity_TerrainLab`** (full design in `17_IMPLEMENTATION_ROADMAP.md`):

- **Verified Sector 82A Site**: Local centre `(-250.0, 500.0) m`, span `x ∈ [-376.0, -124.0]`, `y ∈ [374.0, 626.0]` (**`252 × 252 m`**, exact match for a valid UE 5.3 **`253 × 253`** Landscape = `2 × 2` components of `63 × 63` quads × `2 × 2` sections at `1.00 m/quad`).
- **Clear of Amity Campus**: Minimum corner distance to `(0, 0)` is `394.0 m` (`0` overridden buildings).
- **Real Geographical Contents**:
  - `~324.5 m` of real OSM river channel (`osm_way_323889771`) with carved riverbed, banks, water surface, and riverbank vegetation.
  - `1` test bridge crossing over a verified geometric road-river crossing (`osm_way_1363419999` / `osm_way_1363794471`).
  - `48` road segments across `18` OSM ways (`tertiary`, `residential`, `construction`, `footway`) and `38` lane splines migrated to 3D.
  - `16` real Overture buildings with graded foundations and plinth skirts.
  - `1` real OSM park (`osm_way_1229286572`, `4,463.1 m²`) + residential plots populated with locally available grasses, shrubs, and multi-variety stand-in trees via HISM.
  - Full `MPC_TricityEnvironment` weather integration and `UTricityDriveTestSubsystem` Chaos vehicle traversal + collision tests.

---

## 6. Document & Schema Index

| File | Scope |
|---|---|
| `00_MASTER_PLAN.md` | This document — executive architecture, audit discoveries, invariants |
| `01_EXISTING_TERRAIN_AUDIT.md` | Phase 1 read-only forensic audit of code, manifests, OSM, and `Tricity_Master` |
| `02_ELEVATION_DATA_SOURCES.md` | Phase 2 Copernicus GLO-30 vs SRTM/FABDEM/ALOS, datums, DSM artifacts, Python GIS stack |
| `03_HEIGHTMAP_GENERATION.md` | Phase 2 reproducible GeoTIFF → UTM 43N → bare-earth → 16-bit PNG/RAW pipeline & Z-scale math |
| `04_LANDSCAPE_ARCHITECTURE.md` | Phase 3 `TerrainCompiler`, valid UE 5.3 resolutions, Edit Layers, C++ import bridge, safe spawning |
| `05_ROAD_ELEVATION_MIGRATION.md` | Phase 4 Roads V2 3D migration: elevation provider, junction solver, smoothing, grading, bridges/tunnels |
| `06_BUILDING_FOUNDATIONS.md` | Phase 4 tiered building pad grading, plinth skirts, retaining walls, Amity plateau protection |
| `07_HYDROLOGY_ENGINE.md` | Phase 5 OSM hydrology audit, `HydrologyCompiler`, UE 5.3 Water plugin evaluation, dual Windows/Android water |
| `08_SUKHNA_LAKE_TERRAIN.md` | Phase 5 Sukhna Lake hero landmark terrain, synthetic bathymetry, bund/promenade manual overrides |
| `09_VEGETATION_ENGINE.md` | Phase 6 OSM-driven `VegetationCompiler`, exclusion masks, slope/biome filters, HISM vs PCG vs Foliage |
| `10_INDIAN_VEGETATION_ASSETS.md` | Phase 6 verified local asset inventory (amityhorror, MyProject7, Bridge, VaultCache) + North Indian botany |
| `11_LANDSCAPE_MATERIALS.md` | Phase 7 10-layer `M_TricityLandscape_Master`, verified Megascans bindings, RVT/Mobile 16-sampler budget |
| `12_WEATHER_INTEGRATION.md` | Phase 7 live `MPC_TricityEnvironment` & `UTricityEnvironmentSubsystem` integration across 6 climate presets |
| `13_WORLD_PARTITION_STREAMING.md` | Phase 3/8 World Partition grids, Landscape Streaming Proxies, stale HLOD purge, 20 km Tricity scaling |
| `14_WINDOWS_ANDROID_PERFORMANCE.md` | Platform scalability budgets (`WindowsMedium/High/Cinematic`, `AndroidLow`), memory, shader/cook rules |
| `15_ASSET_GAP_REPORT.md` | Verified local vs migratable vs unloadable vs missing assets with prioritized acquisition gates |
| `16_TESTING_STRATEGY.md` | Offline unit/determinism tests, `validate_world.py` upgrades, Chaos vehicle & collision verification |
| `17_IMPLEMENTATION_ROADMAP.md` | Phase 9 `Tricity_TerrainLab` full specification & phased M0–M8 roadmap with approval gates |
| `18_CONTINUATION_STATE.md` | Exact project state, untouched safety verification, open user decisions, and next-session entry points |
| `schemas/terrain_manifest.schema.json` | JSON Schema (Draft 2020-12) for compiled `terrain_manifest.json` |
| `schemas/vegetation_registry.schema.json` | JSON Schema (Draft 2020-12) for `vegetation_registry.json` |
| `schemas/waterbody_registry.schema.json` | JSON Schema (Draft 2020-12) for `waterbody_registry.json` |
| `schemas/landscape_material_registry.schema.json` | JSON Schema (Draft 2020-12) for `landscape_material_registry.json` |
| `schemas/terrain_override_registry.schema.json` | JSON Schema (Draft 2020-12) for `terrain_override_registry.json` |
