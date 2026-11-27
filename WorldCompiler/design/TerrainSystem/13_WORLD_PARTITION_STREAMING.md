# 13 · World Partition Streaming, Proxies & Multi-Region Scaling (Phase 3 / 8)

This document details how native UE 5.3.2 Landscapes, Landscape Streaming Proxies, Roads V2, Hydrology water meshes, Vegetation HISM tiles, and HLODs integrate cleanly into `/Game/Tricity_UT/MasterWorld/Tricity_Master`'s World Partition architecture and scale across the full ~`20 × 20 km` Tricity metropolitan area.

---

## 1. Current `Tricity_Master` World Partition & HLOD Audit Summary

From `01_EXISTING_TERRAIN_AUDIT.md`:
- `Tricity_Master.umap` uses **`UWorldPartitionRuntimeSpatialHash`** with a single `MainGrid`, One File Per Actor (`3,416` ExternalActors), and `DefaultHLODLayer = /Game/Tricity_UT/MasterWorld/Tricity_Master_HLOD0_Instancing`.
- **Stale Template Contamination Confirmed:** `49` pre-baked `AWorldPartitionHLOD` actors (`OpenWorld_MainGrid_L0_X-3..3_Y-3..3`) containing `ULandscapeMeshProxyComponent` meshes from UE's `/Engine/Maps/Templates/OpenWorld` demo landscape still sit in `__ExternalActors__`.
- **Mandatory Pre-Migration Cleanup (Milestone M7 ONLY — do NOT run yet!):**
  1. Load and delete all `49` stale `OpenWorld_MainGrid_*` `AWorldPartitionHLOD` actors via `UTricityTerrainEditorLibrary::PurgeStaleTemplateHLODs()`.
  2. Delete the legacy flat `TRC_Ground_mohali_82a_amity` actor ONLY AFTER the new `ALandscape` + `ALandscapeStreamingProxy` + 3D `TRC_RoadMesh_*` pass all collision and Chaos drive tests!
  3. Rebuild HLODs cleanly via headless `WorldPartitionHLODsBuilder` commandlet.

---

## 2. Multi-Grid World Partition Runtime Hash Design

A single `MainGrid` (`128 m` cells, `384 m` loading range) cannot simultaneously optimize high-density urban props, fast-moving vehicle terrain collision, and distant Shivalik landmarks. Configure **three specialized Spatial Hash Runtime Grids** in `Tricity_Master`:

| Runtime Grid Name | Cell Size (uu / m) | Loading Range — Windows | Loading Range — Android Low | Assigned Actors | Rationale |
|---|---:|---:|---:|---|---|
| **`TerrainGrid`** | `25,600 uu` (`256 m`) | **`76,800 uu` (`768 m`)** | **`38,400 uu` (`384 m`)** | `ALandscapeStreamingProxy` (`2×2` comps = `252 m` each), Water Surface Tile Meshes (`SM_Water_*`), `ATricityWaterVolume` | Terrain & riverbeds load **2× farther** than buildings/vehicles (`768 m` = `23 s` lookahead at `120 km/h`!), guaranteeing zero fall-through and clean rolling horizon. |
| **`MainGrid`** (existing) | `12,800 uu` (`128 m`) | **`38,400 uu` (`384 m`)** | **`25,600 uu` (`256 m`)** | `TRC_RoadMesh_*`, `TRC_Bldg_*`, `TRC_Lane_*`, `ATricityVegetationTileActor` (HISM trees/shrubs), Bridges, Retaining Walls | Aligns 1:1 with the compiler's `128 m` feature tile IDs (`T_pXXXX_pYYYY`), keeping per-cell actor counts compact (`~15–40` actors/cell). |
| **`LandmarkGrid`** | `51,200 uu` (`512 m`) | **`204,800 uu` (`2,048 m`)** | **`76,800 uu` (`768 m`)** | Hero landmarks (Amity Level Instance, Sukhna Lake Complex/Dam, PCA Stadium, Elante Mall, Mansa Devi Temple), Landmark Markers | Ensures iconic Tricity skyline silhouettes remain visible across sectors before HLOD fallback. |

> **Streaming Source Margin at Highway Speeds:** At `120 km/h` (`33.3 m/s`), `MainGrid`'s `384 m` loading range provides `11.5 s` of streaming lead time and `TerrainGrid`'s `768 m` provides `23.0 s`. Per `TRICITY_FOUNDATION.md`, do NOT build a custom predictive C++ streaming source until real driving benchmarks in Unreal Insights reveal streaming hitches!

---

## 3. Landscape Streaming Proxy Sizing Trade-Off

For `mohali_82a_amity` (`2017 × 2017` vertices = `16 × 16` components of `126 m` = `2,016 × 2,016 m`):

| `WorldPartitionLandscapeGridSize` | Proxy Span | Proxies per `2×2 km` Region | Active Proxies in `768 m` Radius (Win) | Active Proxies in `384 m` Radius (Android) | Recommendation |
|---|---:|---:|---:|---:|---|
| `1` component | `126 m` | `256` | ~`116` | ~`30` | Too many proxy actors across a `20×20 km` Tricity (`~25,600` actors!) |
| **`2` components (RECOMMENDED)** | **`252 m`** | **`64`** | **~`29`** | **~`9`** | **Optimal balance of streaming granularity, low memory spikes on Android, and manageable actor count (`~6,400` across 20×20 km).** |
| `4` components | `504 m` | `16` | ~`9` | ~`4` | Good alternative for low-RAM PC/Android if proxy actor overhead dominates; coarser unload step (`504 m`). |

---

## 4. HLOD Strategy (Landscape, Structures & Distant Foliage)

Replace the stale template HLODs with a clean **two-layer World Partition HLOD hierarchy** (`Content/Tricity_UT/MasterWorld/HLOD/`):

| HLOD Layer Asset | Builder Type | Cell Size / Loading Range | Applies To | Visual Behavior Beyond Runtime Range |
|---|---|---|---|---|
| `HLOD0_Terrain` | Landscape HLOD (`Instancing` / `SimplifiedMesh` with `LandscapeLOD = 3` or `4`) | `51,200 uu` (`512 m`) / **`400,000 uu` (`4 km` Win, `1.5 km` Android)** | `ALandscapeStreamingProxy` + large Water Lakes (Sukhna) | Renders continuous distant Mohali plains and Shivalik mountain silhouettes cleanly up to 4 km (beyond fog horizon!). |
| `HLOD0_Urban` | `HLODBuilderInstancingSettings` (already exists as `Tricity_Master_HLOD0_Instancing`) or `HLODBuilderMeshMergeSettings` | `25,600 uu` (`256 m`) / **`150,000 uu` (`1.5 km` Win, `600 m` Android)** | `TRC_Bldg_*`, `TRC_RoadMesh_asphalt`, Bridges, Major Tree Impostors | Merges distant sector blocks and arterials into low-draw-call proxies. **Exclude** road markings, kerbs, lane splines, small weeds, and shrubs (`bIncludeInHLOD = false`!). |

**Headless HLOD Rebuild Command (Post-M7):**
```powershell
& "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" ^
  "D:\uegame\amityhorror\amityhorror.uproject" ^
  /Game/Tricity_UT/MasterWorld/Tricity_Master ^
  -run=WorldPartitionBuilderCommandlet -Builder=WorldPartitionHLODsBuilder -SetupHLODs -BuildHLODs -unattended -nosplash
```

---

## 5. Multi-Region Tricity Scaling (`2 km` → `20 × 20 km`)

Current resolved Tricity landmarks span `14.81 km` from the Amity origin (`Mansa Devi Temple` at `14.81 km`, `Sukhna Lake` at `13.43 km`, `Sector 17` at `11.68 km`).

### Macro-Region Tiling Plan
1. **Shared Origin & LWC:** UE 5.3's Large World Coordinates (`double` precision transforms) handle `±20 km` (`±2,000,000 cm`) with sub-micrometre precision. Zero world-origin rebasing is needed!
2. **Macro Landscape Grid (`2,016 m` or `4,032 m` Snap):**
   - `mohali_82a_amity` occupies macro tile `(0, 0)`: `[-1008, +1008] × [-1008, +1008] m` (`2017 × 2017`).
   - Adjacent expansion sectors (`Sector_83A`, `AirportRoad`, `Sector_66–68`, `Chandigarh`, `SukhnaLake`, `Panchkula`) snap to exact integer offsets of `2,016 m`:
     `x_min = -1008 + K_x × 2016`, `y_min = -1008 + K_y × 2016`.
   - Every adjacent region shares its exact boundary vertex row/column (`vertex[2016]` of West == `vertex[0]` of East), compiled from the same global `EPSG:32643` Copernicus GLO-30 mosaic with a `128 m` conditioning halo!
3. **Global Data Layers (Future Compatibility):**
   - `DL_Terrain_Base` (always active)
   - `DL_Day` / `DL_NightHorror` / `DL_Missions` (already planned in `TRICITY_FOUNDATION.md`) remain orthogonal to `TerrainGrid` proxies so horror/gameplay toggles never unload terrain collision!
4. **Multiplayer & Networking Compatibility:**
   - Because all terrain heightmaps, 3D roads, bridge collision, and HISM tree trunk transforms are compiled deterministically offline and cooked into the level, dedicated servers and all clients load bit-identical physics geometry with **zero terrain replication bandwidth**.
