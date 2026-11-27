# 01 · Existing Terrain Audit (Phase 1)

**Audit Method:** Direct, read-only inspection of Python sources, compiled manifests, raw OSM downloads, `Config/*.ini`, `amityhorror.uproject`, and on-disk `.umap` / `__ExternalActors__` packages. No map, asset, or running Unreal process was modified.

---

## 1. Inspected File Inventory

All requested Phase 1 sources were located at their expected paths under `D:/uegame/amityhorror/`:

| File | Verified Path | Purpose |
|---|---|---|
| `build_ue_world.py` | `WorldCompiler/build_ue_world.py` (447 lines) | Headless UE 5.3 builder for `Tricity_Master` |
| `compile_region.py` | `WorldCompiler/compile_region.py` (157 lines) | Offline deterministic region compiler |
| `geo.py` | `WorldCompiler/tricity/geo.py` (137 lines) | Pure-Python WGS84 ↔ UTM 43N (`EPSG:32643`) ↔ Unreal `WorldFrame` |
| `road_geometry.py` | `WorldCompiler/tricity/road_geometry.py` (459 lines) | Roads V2 spline, junction, kerb, marking, and lane graph generator |
| Supporting compiler modules | `tricity/{validate_geodata,classify_features,generate_buildings,generate_roads,generate_landuse,generate_tiles}.py`, `extract_map.py`, `validate_world.py` | Geodata parsing, feature classification, tiling, and integrity validation |
| Region configuration | `WorldCompiler/config/tricity_regions.json`, `config/landmark_overrides.json` | Single origin, city/sector hierarchy, region bounds, Amity exclusion zone |
| Compiled manifest & features | `WorldCompiler/WorldData/Compiled/mohali_82a_amity/{manifest,buildings,roads,landuse,lanes}.json`, `tiles/*.json`, `roads_v2/*.json` | Current compiled Sector 82A dataset |
| Raw geographic data | `WorldData/Raw/mohali_82a_amity/osm_merged.json`, `design/SukhnaLake/data/osm_raw/*.json` | Cached OSM API v0.6 raw downloads |
| Unreal master world | `Content/Tricity_UT/MasterWorld/Tricity_Master.umap`, `Tricity_Master_HLOD0_Instancing.uasset`, `__ExternalActors__/Tricity_UT/MasterWorld/Tricity_Master/` (`3,416` files) | Live production WP level |
| Reference docs | `TRICITY_FOUNDATION.md`, `WorldCompiler/README.md`, `WorldCompiler/VEHICLE_LAB_STATUS.md` | Prior status reports (cross-checked against disk) |

---

## 2. Existing Ground Slab Analysis

In `WorldCompiler/build_ue_world.py` (lines 35, 302–318, 346–350):

```python
c = manifest["boundary"]["center_local_m"]       # [0.0, 0.0]
size = manifest["boundary"]["half_size_m"] * 2 + 100  # 1000 * 2 + 100 = 2100 m
spawn_box(cube, "Ground_" + REGION, base_folder, c[0], c[1], -1.0, size, size, 1.0, 0.0,
          mats["Ground"], ["TricityGenerated", REGION, "ground"], spatially_loaded=False)
```

| Property | Verified Value | Source |
|---|---|---|
| Actor Label | `TRC_Ground_mohali_82a_amity` | ExternalActor `C/W3/ZEVGPFH22R8HYP8IBLK5IH.uasset` (4,817 B) |
| Static Mesh | `/Engine/BasicShapes/Cube.Cube` (`100 × 100 × 100 uu` cube, pivot at centre) | `build_ue_world.py:35` |
| Material | `/Game/Tricity_UT/Shared/Materials/MI_Greybox_Ground` (flat colour `(0.20, 0.24, 0.14)`, roughness `0.85`) | `build_ue_world.py:40, 350` |
| World Location (UE cm) | `(0.0, 0.0, -50.0)` cm (`z_bottom_m = -1.0`, `height_m = 1.0`, centre at `(-1.0 + 0.5) * 100`) | `build_ue_world.py:305` |
| Actor Scale 3D | `(2100.0, 2100.0, 1.0)` | `build_ue_world.py:308` |
| Horizontal Dimensions | **`2,100 × 2,100 m`** (`[-1050, +1050] m` in both X and Y; `50 m` margin outside `±1000 m` region) | `build_ue_world.py:348` |
| Vertical Elevation | Bottom `Z = -1.00 m (-100 uu)`, **Top walkable surface `Z = 0.00 m (0 uu)`** everywhere | `build_ue_world.py:305, 349` |
| Collision | Default `/Engine/BasicShapes/Cube` `BodySetup`: `KBoxElem` simple box (`AggGeom.BoxElems`) + `CTF_UseSimpleAndComplex`, profile `BlockAll`. | `Cube.uasset` inspection |
| World Partition Streaming | **`bIsSpatiallyLoaded = False`** (always loaded so players/vehicles never fall through before cells stream) | `build_ue_world.py:315, 350` & actor package |
| Tags | `TricityGenerated`, `mohali_82a_amity`, `ground` | Actor package & `build_ue_world.py:350` |

**Limitations of the Flat Slab:**
- Cannot represent real elevation changes (Mohali gentle drainage gradients, Sukhna Lake basin and bund, Panchkula/Shivalik foothills).
- Single monolithic mesh prevents per-tile terrain LOD, weightmap material blending, riverbed carving, or `LandscapeGrassType` GPU instancing.
- Any real terrain migration must preserve the always-loaded anti-fall safety guarantee currently provided by `bIsSpatiallyLoaded = False`.

---

## 3. Road Elevation Calculation Audit

Roads exist in two modes (`TRICITY_ROAD_MODE`), defaulting to **`mesh` (Roads V2)**:

### 3.1 Hardcoded Planar Z Offsets (`road_geometry.py:25`, `build_ue_world.py:241`)
Every single vertex in Roads V2 receives a constant hardcoded height above `Z = 0.0 m`:

| Layer | Compiled Z (m) | Unreal Z (cm) | Collision | Shadow Cast | Notes |
|---|---:|---:|---|---|---|
| `footpath` | `0.020` | `2.0` | Complex-as-Simple, double-sided | `False` | Sits below asphalt at crossings |
| `asphalt` | `0.030` | `3.0` | Complex-as-Simple, double-sided | `False` | Verified across all `80,495` road triangles |
| `marking` | `0.050` (`0.052` stop/give-way) | `5.0` (`5.2`) | `NO_COLLISION` | `False` | `2 cm` offset above asphalt prevents Z-fighting |
| `lane` (`SplineComponent`) | `0.060` | `6.0` | None | N/A | `1,400` actors, 2D `[x, y]` in `lanes.json` lifted to `0.06 * M` in `build_ue_world.py:245` |
| `pavement` | `0.150` | `15.0` | Complex-as-Simple, double-sided | `True` | Arterials (`primary/secondary/tertiary`) only |
| `kerb` | `0.030` (base) → `0.180` (top) | `3.0` → `18.0` | Complex-as-Simple, double-sided | `True` | Vertical wall quads connect asphalt to kerb top |

### 3.2 Critical Road Geometry Findings for Non-Flat Terrain Migration
1. **Unsubdivided Straight Spans (`road_geometry.py:72`)**: `catmull_rom()` sets `k = 1` whenever `bend <= 0.02`. Straight segments are emitted as 2-endpoint quads regardless of length. Direct inspection of `roads_v2/T_m0009_m0006.json` revealed a single kerb triangle spanning **`165.6 m`**. On sloped or undulating terrain, unsubdivided spans will pierce hillsides and bridge across dips.
2. **Outlier Tile Spillover (`T_m0009_m0006`)**: `road_geometry.py:169–177` (`TileMeshes.wall()`) checks `keep()` on the edge midpoint `(a+b)/2`, but bins each triangle by its 3-vertex centroid `cx`. A long kerb wall near `x = -1000 m` had its midpoint at `x = -997.2 m` (passing `keep`) while its triangle centroid landed at `x = -1024.83 m`, creating an unintended **211th tile (`T_m0009_m0006`, `ix = -9, iy = -6`)** outside the `16 × 16` (`[-8..7]`) manifest tile grid.
3. **2D-Only Lanes & Bridges Ignored**: `lanes.json` stores 2D `[x, y]` points only. `generate_roads.py:49` already extracts `bridge` and `layer` flags, but `road_geometry.py` never reads them (`0` bridges and `0` non-zero `layer` roads exist in `mohali_82a_amity` raw OSM, whereas **`7` bridges and `2` tunnels** exist in `SukhnaLake` raw OSM).
4. **Hardcoded Flat Validators**:
   - `build_ue_world.py:195` (`collision_self_test`): asserts `abs(hit[4].z - 3.0) < 0.5` cm.
   - `validate_world.py:122`: asserts global `min(marking_z) > max(asphalt_z)`, which immediately breaks as soon as terrain relief exceeds `2 cm`!

---

## 4. Building Foundation Elevation Audit

In `build_ue_world.py:366–380`:
- Every non-overridden, non-conflicting building spawns a scaled `/Engine/BasicShapes/Cube.Cube` with **`z_bottom_m = 0.0`**, centred at `(o["cx"], o["cy"])`, height `b["height_m"]` (`levels * 3.2 m`), yaw `-o["yaw_deg"]`.
- Verified counts in `WorldData/Compiled/mohali_82a_amity/buildings.json`:
  - **Total compiled footprints:** `1,370` (`935` Google Open Buildings, `415` Microsoft ML Buildings, `20` OpenStreetMap).
  - **Skipped by `amity_campus` exclusion zone (`r = 230 m`):** `101`.
  - **Skipped by `road_conflict` (centroid on carriageway):** `22` (`3` overlap with Amity override).
  - **Actually spawned in `Tricity_Master`:** **`1,250`** (`TRC_Bldg_*` actors verified in `__ExternalActors__`).
- Zero ground-elevation sampling, plinth extension, or foundation flattening exists today.

---

## 5. Land-Use Boxes Audit

In `generate_landuse.py` and `build_ue_world.py:382–391`:
- `landuse.json` contains **`45` polygons**: `24` `park` (`leisure=park`), `6` `grass` (`landuse=grass`), `4` `sports` (`leisure=pitch`), `4` `construction` (`landuse=construction`), `4` `scrub` (`natural=scrub`), `2` `residential` (`landuse=residential`, areas `3.48 km²` and `0.53 km²`), `1` `parking` (`amenity=parking`).
- `build_ue_world.py:384` skips any class not in `LANDUSE_MAT` (so `residential`, `farmland`, `forest`, `commercial`, `industrial`, `institutional` are skipped) and any polygon with `area_m2 > 200,000`.
- Result: **`43` land-use slabs** spawned as approximate minimum-area oriented bounding boxes (`approx_obb`) using `/Engine/BasicShapes/Cube.Cube` at `z_bottom_m = -0.05 m`, `height_m = 0.06 m` (top at `+0.01 m = +1 cm`).
- Because these are coarse OBB rectangles (not true polygon geometry), they overlap neighbouring roads and buildings visually and must be replaced by Landscape weightmaps + vector polygon rasterization masks in the new TerrainSystem.

---

## 6. Waterway Geometry Audit (Extracted vs Ignored)

### 6.1 Sector 82A (`mohali_82a_amity`)
- **Compiled geodata (`landuse.json` → `waterways`):** **YES, waterway geometry already exists!**
  - `osm_way_323889771`: `waterway=river`, `name=None`, `1,363` nodes in raw download (`65.9 km` total downloaded span), **`132` nodes and `2,852.2 m` length inside `[-1000, +1000] m`**, traversing `x ∈ [-984.5, -12.8] m`, `y ∈ [-216.5, 991.5] m` across **`23` compiled tiles**.
  - **Geometric road-river crossings inside Sector 82A:** **`6` verified intersections** with OSM `highway=construction` ways (`osm_way_1363419999` ×4, `osm_way_1363420000` ×1, `osm_way_1363794471` ×1). None carry `bridge=yes` in OSM yet.
  - **Other raw hydrology tags in `mohali_82a_amity`:** `1` node `ford=yes` (`node/10081129415` on `way/323889771`, located outside the region at `(-5001.3, -3729.7) m`). `0` lakes, `0` ponds, `0` wetlands, `0` culverts, `0` `ele=*` tags.
- **Unreal generation (`build_ue_world.py`):** **100% IGNORED.** `build_ue_world.py` reads `landuse["landuse"]` only and never references `landuse["waterways"]`.

### 6.2 Sukhna Lake Reference Region (`design/SukhnaLake/data/osm_raw/`)
Direct audit of the cached `13,931` OSM elements around Sukhna Lake proves what future regions require:
- **Multipolygon relations (`validate_geodata.py` currently ignores ALL `relation` elements!):**
  - `relation/8421510` (`natural=water`, `water=lake`, `Sukhna Lake` — 1 outer way + 4 inner islet rings)
  - `relation/15062460` (`natural=wood`)
- **Ways:** `12` `natural=water`, `8` `water=pond`, `1` `water=reservoir`, `1` `water=river`, `3` `waterway=canal`, `2` `waterway=stream`, `1` `waterway=dam`, `2` `natural=wetland`, `7` `bridge=yes`, `2` `tunnel=yes`, `14` `natural=tree_row`, `7` `landuse=forest`, `5` `natural=wood`, `57` `leisure=park`, `8` `leisure=garden`.

---

## 7. Existing Landscape, World Partition & HLOD Audit of `Tricity_Master`

Direct binary & filename audit of `Content/Tricity_UT/MasterWorld/Tricity_Master.umap` (`12,164 B`), `Tricity_Master_HLOD0_Instancing.uasset` (`1,769 B`), and all **`3,416`** ExternalActor `.uasset` files:

| Actor Category | Verified Count | Details |
|---|---:|---|
| `TRC_Bldg_*` | `1,250` | Greybox building OBB cubes |
| `TRC_Lane_*` | `1,400` | Left-hand traffic `SplineComponent` actors |
| `TRC_RoadMesh_*` | `625` | Roads V2 static mesh actors (`80,495` tris, `241,485` verts across `211` tile JSONs) |
| `TRC_Land_*` | `43` | Open-space OBB cubes |
| `TRC_Label_*` | `20` | 19 Tricity landmark labels + 1 `TRC_Label_AmityOrigin` |
| `TRC_Marker_*` | `19` | 60 m red landmark pillars |
| `TRC_Ground_mohali_82a_amity` | `1` | Always-loaded `2,100 × 2,100 m` cube slab |
| **Subtotal `TRC_*` Generated** | **`3,358`** | Managed/regenerated by `build_ue_world.py` |
| OpenWorld Template Infrastructure | `9` | `DirectionalLight`, `SkyLight`, `SkyAtmosphere`, `VolumetricCloud`, `ExponentialHeightFog`, `SM_SkySphere`, `WorldDataLayers`, `WorldPartitionMiniMap`, template `PlayerStart` |
| Live `ALandscape` / `ALandscapeStreamingProxy` | **`0`** | Destroyed when `Tricity_Master` was created |
| **Stale `AWorldPartitionHLOD` (Template Landscape)** | **`49`** | **`HLOD0_Instancing/OpenWorld_MainGrid_L0_X-3..3_Y-3..3` containing baked `ULandscapeMeshProxyComponent` referencing `LandscapeStreamingProxy_D7T4VF4LBP34PHV9XOEVM5TIG_1_0_0..1_7_7`** |
| **Total ExternalActors** | **`3,416`** | **100% accounted for (`3,358 + 9 + 0 + 49 = 3,416`)** |

### World Partition & HLOD Interaction Findings
- `Tricity_Master.umap` uses `WorldPartitionRuntimeSpatialHash` with `MainGrid` and `DefaultHLODLayer = /Game/Tricity_UT/MasterWorld/Tricity_Master_HLOD0_Instancing` (`HLODBuilderInstancingSettings`).
- Binary property inspection shows serialized grid constants (`12800`, `25600`, `76800` present from the OpenWorld template defaults; exact `MainGrid.CellSize` and `LoadingRange` should be verified/set via Python `WorldSettings` in the editor once unlocked, noting `TRICITY_FOUNDATION.md §6` still lists setting `LoadingRange = 38400` as an unexecuted manual step!).
- **Why the 49 Stale Landscape HLODs Survived**: `build_ue_world.py:280–282` only iterated over `actors_sub.get_all_level_actors()` and checked for `Landscape` / `LandscapeProxy`. The `49` pre-baked `AWorldPartitionHLOD` actors copied from `/Engine/Maps/Templates/OpenWorld` do not inherit from `ALandscapeProxy` and were not deleted.
- **Risk:** At runtime, once a camera/vehicle moves far enough for HLOD0 cells to activate, the template's baked demo mountain `LandscapeMeshProxyComponent` actors can render over Tricity's flat world!

---

## 8. Discrepancies Found Against Prior Reports

| Metric | `TRICITY_FOUNDATION.md` Claim | Verified Current State (2026-11-25) |
|---|---|---|
| `Tricity_Master` ExternalActors | `2,913` | **`3,416`** (`3,358` `TRC_*` + `9` template + `49` stale HLODs) |
| Roads V2 tile count | `210` | **`211`** (includes `T_m0009_m0006` kerb spillover) |
| Roads V2 lane connections | `2,756` | **`2,784`** (`manifest.json:169`) |
| Built buildings in UE | `1,269` (before Roads V2 conflict skip) | **`1,250`** (`1,370 - 101 override - 22 conflict + 3 overlap`) |
| Template demo landscape removed? | "removed from this new map only" | Live actors = `0`, but **`49` baked Landscape `AWorldPartitionHLOD` actors remain!** |

---

## 9. Tile Grid Dimensions Verification

Per Phase 3 instructions (*verify actual compiler tile dimensions rather than assuming every tile is 128 × 128 m*):
- All `256` tile files in `WorldData/Compiled/mohali_82a_amity/tiles/T_*.json` were inspected programmatically.
- **Declared `bounds_m`:** 256/256 tiles are exactly **`128 × 128 m`**, covering `ix ∈ [-8, 7]` (`16` cols) × `iy ∈ [-8, 7]` (`16` rows), total grid extent `[-1024, +1024] m` = **`2,048 × 2,048 m`**.
- **Effective active region inside boundary tiles:** Because `half_size_m = 1000` is not a multiple of `128` (`1000 / 128 = 7.8125`), the `60` perimeter tiles (`ix ∈ {-8, 7}` or `iy ∈ {-8, 7}`) have only **`104 m`** of active region along the clipped axis (`[-1000, -896]` and `[+896, +1000]`), leaving a `24 m` empty outer strip.
- **Outlier road mesh tile:** `roads_v2/T_m0009_m0006.json` sits at `ix = -9, iy = -6` (`[-1152, -1024] × [-768, -640]`) with 1 leaked kerb triangle.
