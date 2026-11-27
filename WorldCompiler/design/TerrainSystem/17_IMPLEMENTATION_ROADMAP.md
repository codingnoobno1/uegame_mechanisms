# 17 · Implementation Roadmap & Isolated `Tricity_TerrainLab` Design (Phase 9)

This document defines (1) the complete engineering specification for the first isolated implementation milestone (**`Tricity_TerrainLab`**, `~250 × 250 m`) and (2) the phased implementation roadmap (`M0 → M8`) with explicit user approval gates. **Do NOT build `Tricity_TerrainLab` or modify `Tricity_Master` until this architecture is approved.**

---

## 1. Phase 9 — Isolated `Tricity_TerrainLab` Design (`252 × 252 m`)

### 1.1 Verified Sector 82A Site Selection (Real Geographic Data!)
After sweeping the entire `2 × 2 km` Sector 82A dataset, the optimal site combining real elevation, real Roads V2 arterials + residential streets, real buildings, a real OSM park, AND a real OSM river with verified road-river crossings is:

| Parameter | Verified Exact Value |
|---|---|
| **Unreal Map Asset** | `/Game/Tricity_UT/Simulation/Tricity_TerrainLab` (non-World-Partition isolated lab, following `Tricity_VehicleLab` & `Tricity_EnvironmentLab` pattern!) |
| **Local ENU Centre** | **`(-250.0, 500.0) m`** (`30.646289° N, 76.736379° E`) |
| **Local ENU Bounds** | `x ∈ [-376.0, -124.0] m`, `y ∈ [374.0, 626.0] m` (**`252.0 × 252.0 m`**) |
| **WGS84 BBox** | `76.735044–76.737713° E`, `30.645170–30.647408° N` |
| **Unreal World Bounds** | `X ∈ [-37600, -12400] cm`, `Y ∈ [-62600, -37400] cm` |
| **Amity Exclusion Clearance** | Minimum corner distance from `(0, 0)` = **`394.0 m`** (`> 230 m` radius → **`0` overridden buildings**, zero interference with Amity!) |
| **UE 5.3.2 Landscape Resolution** | **`253 × 253`** vertices = `2 × 2` components of `63 × 63` quads/section × `2 × 2` sections/component (`126 m/component` at `ScaleXY = 100.0`, **`ZScale = 200.0`**) — **exact same component geometry as production `2017 × 2017`!** |
| **Intersecting 128 m Compiler Tiles** | `9` tiles: `T_m0003_p0002..p0004`, `T_m0002_p0002..p0004`, `T_m0001_p0002..p0004` |

### 1.2 Verified Geographic Features Inside the Lab Window
| Feature Category | Exact Verified Contents Inside `[-376, -124] × [374, 626]` |
|---|---|
| **Real Elevation Terrain** | Copernicus GLO-30 (`N30_E076`) bare-earth conditioned heightmap + optional toggleable `terrain_override_registry.json` synthetic `+6 m` stress slope mound in NW corner so hill-climbing, retaining walls, and building terracing are thoroughly tested alongside real flat Mohali DEM! |
| **Real River Channel** | **`osm_way_323889771`** (`waterway=river`, `9` segments, **`~324.5 m`** running diagonally through the window), carved into `TRC_Hydro_Carve` (`12–14 m` synthetic top width, `1.8 m` depth, `1:3.5` banks, `M_TricityWater_SLW` Win / `M_TricityWater_Mobile` Android, `ATricityWaterVolume`). |
| **Real Bridge Crossing (`1` Test Bridge)** | Verified geometric road-river crossing at **`(-323.9, 517.9)`** (`osm_way_1363419999` crossing `osm_way_323889771`; alternate crossing `(-319.5, 482.5)` on `osm_way_1363794471`). Upgraded from flat construction road to a `24 m` span 3D bridge deck (`+2.2 m` soffit clearance above `z_water`, `0.9 m` parapets with collision, approach embankments, riverbed piers). |
| **Existing Roads V2 Adapted to 3D** | **`48` road segments across `18` OSM ways**: `2` kerbed `tertiary` arterials (`osm_way_1102518141/1102518142`, `7.5 m`), `10` `residential` roads (`6.0 m`), `3` `construction` roads (`6.0 m`), `3` `footways` (`2.0 m`); **`38` touching 3D lane splines** (longest continuous driveable runs: `osm_way_929187293` ~`190 m` and `osm_way_1363419999` bridge approach ~`184 m`). |
| **Building Foundations** | **`16` real Overture buildings** (`14` residential, `2` minor; `0` overrides, `0` road conflicts) graded with Tier A/B plinth pads + buried plinth skirts (`z_plinth_bottom <= z_min - 0.5 m`). |
| **Vegetation (100% Local Assets — Zero Downloads)** | Real OSM park **`osm_way_1229286572`** (`leisure=park`, `4,463.1 m²`) + residential plots + riverbanks + verges populated deterministically via tile-scoped **HISM** + **`ULandscapeGrassType`**:<br>• **Grass:** `PN_OpenWorldFoliage` grasses/flowers + `Megascans/Thatching_Grass_uddmcgbia` (+ Bridge `wiljearqx` Kikuyu & `xjfgdhaqx` Xeric if P0 local add approved).<br>• **Bushes & Riverbank Flora:** `STF/SM_bush01`, `SM_grass_bush01..04`, `SM_WeathGroup01..02` (tall reeds stand-in), `Watermills/SM_Fern01..03` (collision stripped!), `Automotive/SM_Weeds_05` (+ Bridge `xdkgfgtqx` Leptadenia if approved).<br>• **Multiple Tree Varieties (`>= 3`):** `STF/SM_green-tree01`, `STF/SM_green-tree02`, `EuropeanBeech/SimpleWind/SM_EuropeanBeech_Forest_08` & `Sapling_01..03` (Win only, 2K capped; + `MyProject7/Venice/SM_maple_tree_001..005` & `PBG/SM_Aspen_Tree_01` if local migrate approved). |
| **Weather-Compatible Materials** | `M_TricityLandscape_Master` (all 10 layers bound to `/Game/Tricity_UT/Environment/Materials/MPC_TricityEnvironment`), `M_TricitySurface_Weather` (existing Roads V2 weather instances), `M_TricityWater_SLW` / `_Mobile`, `M_TricityFoliage_Master`. Tagged `TricityEnvironmentDirector` so `UTricityEnvironmentSubsystem` activates automatically! |
| **Chaos Vehicle & Collision Tests** | GameMode `BP_TricityLabGameMode` (`SportsCar_Pawn`), `PlayerStart` snapped to 3D lane `osm_way_1363419999:12624191170-10088743865:f0` approaching the bridge crossing; automated `UTricityDriveTestSubsystem` route traversing residential road → bridge crossing → arterial kerb → off-road park grass → shallow riverbank edge → deep-water stall test! |

### 1.3 `Tricity_TerrainLab` Acceptance Gate (All Must Pass Before Touching `Tricity_Master`)
1. `0` Python/C++ errors or shader compile failures across Windows SM6 and Android ES3.1/Vulkan preview.
2. `200/200` asphalt collision traces hit `RoadMesh` first within `±1.5 cm` (0 terrain poke-through, 0 misses).
3. `0` vegetation instances inside buildings, roads, parking, or deep water.
4. Chaos `SportsCar_Pawn` completes full bridge + slope + park route with `0` fall-throughs, `0` kerb/junction snags, and clean water depth stall response.
5. `Tricity_Master`, `Tricity_VehicleLab`, `Tricity_EnvironmentLab`, and all Amity maps verify bit-unchanged.

---

## 2. Phased Implementation Roadmap (`M0 → M8`)

```mermaid
flowchart LR
    M0["M0: GIS Venv &\nGLO-30 DEM Extract\n(APPROVAL GATE)"]
    M1["M1: TerrainCompiler &\nElevationProvider +\nC++ Landscape Bridge"]
    M2["M2: Roads V2 3D &\nBuilding Foundations"]
    M3["M3: HydrologyCompiler\n(River, Carve, Dual Water)"]
    M4["M4: 10-Layer Landscape\nMaterial + Weather MPC"]
    M5["M5: VegetationCompiler\n(HISM + GrassType)"]
    M6["M6: Build & Verify\nTricity_TerrainLab\n(Chaos + Perf + 6 Presets)"]
    M7["M7: Migrate Tricity_Master\n& Purge 49 Stale HLODs\n(APPROVAL GATE)"]
    M8["M8: Expand Sukhna Lake\n& Panchkula Foothills\n+ Indian Tree Kit"]

    M0 --> M1 --> M2 --> M6
    M1 --> M3 --> M6
    M1 --> M4 --> M6
    M2 & M3 & M4 --> M5 --> M6
    M6 --> M7 --> M8
```

| Milestone | Key Deliverables | Touches `Tricity_Master`? | Approval Gate Required? |
|---|---|---:|---|
| **M0 — Elevation Acquisition** | Install `rasterio`, `pyproj`, `scipy`, `Pillow` in `WorldCompiler/.venv`; write `extract_dem.py`; download Copernicus GLO-30 `N30_E076` (~25 MB COG) with `.source.json`; measure & lock `world_origin.elevation_m` at Amity. | No | **YES** (pip packages + ~25 MB DEM download) |
| **M1 — `TerrainCompiler` Core** | Implement `tricity/terrain_compiler.py`, `tricity/terrain_provider.py` (pure Python), `compile_terrain.py`, JSON schema validation, `tests/test_terrain.py`, and `WITH_EDITOR` C++ `UTricityTerrainEditorLibrary` (`ALandscapeProxy::Import` + 5 Edit Layers). | No | **YES** (C++ editor library compile when Unreal Editor is closed) |
| **M2 — 3D Roads & Foundations** | Upgrade `road_geometry.py` (subdivision `<= 4 m`, clip fix, junction-first solver, grade smoother, retaining walls, bridges, 3D `lanes.json`), `generate_buildings.py` (Tier A/B/C plinths), `validate_world.py`, `tests/test_roads_buildings_3d.py`. | No | No (offline compiler + tests) |
| **M3 — `HydrologyCompiler`** | Add OSM multipolygon relation parsing in `validate_geodata.py`, build `tricity/hydrology_compiler.py` (`waterbody_registry.json`, `TRC_Hydro_Carve`, tiled water meshes + vertex depth/flow, `ATricityWaterVolume`), build `M_TricityWater_SLW` + `M_TricityWater_Mobile`. | No | No |
| **M4 — Landscape Material & Weather** | Channel-pack 10 verified local Megascans sets into 2K BC/N/ORD arrays, build `M_TricityLandscape_Master` (RVT Win / 4-layer Mobile ES3.1), add 4 additive parameters to `MPC_TricityEnvironment`, assign `UPhysicalMaterial`s. | No | No |
| **M5 — `VegetationCompiler`** | Optional P0 local Bridge add (`wiljearqx`, `xdkgfgtqx`, etc.) & `MyProject7` Migrate (`PlantsPack`, `Venice` trees); implement `tricity/vegetation_compiler.py` (exclusion masks, slope/weight filters, tile HISM JSONs, `ULandscapeGrassType`). | No | **YES** (for local Bridge/MyProject7 migration into `Content/`) |
| **M6 — `Tricity_TerrainLab` Integration & QA** | Write `setup_terrain_lab.py`; build `/Game/Tricity_UT/Simulation/Tricity_TerrainLab` (`252 × 252 m`); execute `T-COL-01/02`, `T-MAT-01`, `T-DRV-01` Chaos vehicle drive, `T-ENV-01` 6-preset captures, `T-PERF-01` Unreal Insights benchmark (`WinMed/High/AndroidLow`). | No | **YES** (review lab captures & benchmark before M7) |
| **M7 — `Tricity_Master` Production Migration** | Backup `Tricity_Master` ExternalActors; purge `49` stale OpenWorld Landscape HLODs; configure `TerrainGrid` + `MainGrid` + `LandmarkGrid`; import `2017 × 2017` Landscape + 3D Roads V2 + Buildings + River `way/323889771` + Vegetation HISM; remove legacy `TRC_Ground_mohali_82a_amity` AFTER passing collision/drive verification; rebuild clean HLODs. | **YES** | **MANDATORY USER SIGN-OFF** |
| **M8 — Sukhna Lake, Foothills & P1 Indian Flora** | Acquire approved P1 Indian broadleaf tree pack (`GAP-01`) & reeds (`GAP-02`); compile `chandigarh_sukhna` (`4033 × 4033`) with Sukhna Lake manual overrides + Panchkula Shivalik foothills; enable optional `bFollowTerrainBaseElevation` fog tuning for hills. | **YES** | **YES** (asset acquisition + multi-region expansion) |
