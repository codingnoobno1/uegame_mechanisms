# 01 · Existing Geographical State & Independent Source Audit

This document independently audits every previous finding against the actual project source files on disk (`D:/uegame/amityhorror`), explicitly separating **Verified Facts**, **Assumptions**, **Uncertainties**, and **Contradictions**.

---

## 1. Repository & Version-Control Audit (Baseline Check)

- **VERIFIED FACT:** `D:\uegame\amityhorror` is **not a Git repository** (`git -C d:\uegame\amityhorror status` exits with `fatal: not a git repository`). Sibling repositories exist at `D:\uegame\amityhorror-mp-repo\.git` and `D:\uegame\amityhorror-mp-worktree\.git` (untouched).
- **VERIFIED FACT:** Because `D:\uegame\amityhorror` has no `.git` directory, baseline integrity before and after this task is tracked via exact file timestamps, SHA-256 checksums of protected manifests, and recursive file-list comparison.
- **VERIFIED FACT:** Claude's active research/streaming directory exists at `WorldCompiler/design/OpenWorldStreaming/` (`baseline/`, `registries/`, `scripts/`, `visualizations/`, timestamp `2026-11-25 15:32:48`) — strictly untouched by this workstream.

---

## 2. Verification Matrix of All 13 Audited Items

| # | Item Audited | Source File(s) Inspected | Status | Exact Verified Measurement |
|---|---|---|---|---|
| 1 | **1,370 source building footprints** | `WorldData/Compiled/mohali_82a_amity/buildings.json`, `design/ArchitectureCapacity/corrected_compiled/mohali_82a_amity/corrected_buildings.json` | **VERIFIED** | Exactly `1,370` footprints preserved (`0` deleted); manifest SHA-256 unchanged (`5c860fdc...3014817`). |
| 2 | **1,197 candidate-build structures** | `corrected_manifest.json` | **VERIFIED** | `1,150` `candidate_build_clean` + `47` `candidate_build_flag_road_width_review` = **`1,197`**. Excluded/held: `101` Amity landmark zone, `53` quarantined, `19` suppressed severe road conflict. |
| 3 | **571 geometrically PG-capable footprints** | `building_spatial_eligibility.json` vs prior scratch script | **CORRECTED / CONTRADICTED** | Earlier count of `571` merely filtered `65–420 m²` & `short ≥ 5.2 m` AND mistakenly included NW Cluster `C03` (**JLPL Industrial Area Sector 82**). Under strict **exact rotated 2D containment (0 stretching)** + JLPL exclusion, exact template capacities are: `PG_Detached_8x14`: **`261`**, `PG_Attached_Row_9x16`: **`59`**, `PG_Wide_11x17`: **`178`**, `PG_Compact_Detached_7x12`: **`302`**, `PG_Narrow_Row_6x13`: **`89`**, `PG_Large_Hostel_14x20`: **`87`**. |
| 4 | **Six major spatial clusters** | `building_spatial_eligibility.json`, `WorldData/Raw/mohali_82a_amity/osm_merged.json` | **PARTIALLY CONTRADICTED** | Geometrically, 65 m proximity clustering yields 6 clusters with `≥ 14` buildable structures (`C01`–`C06`), **HOWEVER** OSM `way/540614417` (`"Labat Asia Private Limited"`, `addr:street="JLPL industrial area Sector 82"`) at ENU `(-552.8, +856.7) m` proves **Cluster `C03` (`194` buildings) is JLPL Industrial Area Sector 82**, NOT a residential PG row belt! |
| 5 | **Existing Sukhna Lake isolated map** | `Content/Tricity_UT/Simulation/Tricity_SukhnaLake.umap`, `sukhna_summary.json`, `ue_sukhna_build_report.json`, `sukhna_drive_summary.json` | **VERIFIED WITH CAVEATS** | `45,054,425` bytes; `4,032 × 4,032 m` (`X[5700..9732]`, `Y[9600..13632]`); `262` buildings, `20,413` veg, `1,001` props, `746` junctions. **Caveat:** `58 FPS` occurred ONLY on `SK2`/`SK3` at **720p `WindowsMedium`** standalone `-game`, while `SK1` averaged `40.81 fps` with `110` shader hitches (`555.7 ms` max). |
| 6 | **Existing Copernicus elevation dataset** | `WorldData/Raw/dem/Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif`, `.source.json`, `dem_survey_N30_E076.json` | **VERIFIED (DSM, NOT DTM!)** | `39,750,096` bytes, SHA-256 `1f682577...9b6142`, `3600×3600` float32, `1 arcsec` (`~26.6 × 30.9 m`), `EPSG:4326` / `EPSG:3855` EGM2008, `0` nodata pixels, covers `X[-70.2..+24.3] km`, `Y[-72.0..+40.1] km`. **Critical:** It is a **Digital Surface Model (DSM)** containing embedded building/canopy bias (`+3.18 m` spike hint at Amity; `+0.56 m` residual building bias after smoothing). |
| 7 | **Shared UTM 43N coordinate origin** | `tricity/geo.py`, `config/tricity_regions.json`, `dem_survey_N30_E076.json` | **VERIFIED** | `EPSG:32643`, Amity origin `30.641744° N, 76.738906° E`, `E₀ = 666,636.2576 m`, `N₀ = 3,391,188.3045 m`. Cross-checked against `pyproj`: **`0.0 mm`** agreement. ENU `(x, y, z)` → UE `(100x, -100y, 100z)`. |
| 8 | **Existing road generation system** | `tricity/generate_roads.py`, `tricity/road_geometry.py`, `tricity/roads_3d.py` | **VERIFIED** | Global OSM `way_id` / `node_id` IDs, centripetal Catmull-Rom splines, left-hand traffic lanes, `128 m` tiles cut by triangle centroid, 3D profile solver in `roads_3d.py` (`UNDER_ASPHALT_OFFSET_M = -0.06` / `-0.08 m`). **Gap:** Currently solved per-region without cross-region `128 m` halo boundary pinning. |
| 9 | **Existing World Partition configuration** | `Config/DefaultEngine.ini`, `build_ue_world.py` | **VERIFIED** | `Tricity_Master.umap` (`12,164` bytes + OFPA `__ExternalActors__/Tricity_UT/MasterWorld/`) created from `/Engine/Maps/Templates/OpenWorld`. `DefaultEngine.ini` sets `WorldPartitionConvertCommandlet`, `AutoStreamingThreshold = 0.0`. Runtime grid cell sizes/loading ranges belong to Claude. |
| 10 | **Global actor deletion in `build_ue_world.py`** | `build_ue_world.py` lines `287–300` | **VERIFIED (CRITICAL RISK)** | `remove_previous_generation()` loads ALL WP actor descs whose label starts with `TRC_` and destroys ALL of them globally—ignoring region, tile, or manual-authoring status! |
| 11 | **Terrain elevation mismatch** | `build_ue_world.py` line `349, 376` vs `compile_sukhna_lake.py` & `terrain_provider.py` | **VERIFIED** | `Tricity_Master` places `mohali_82a_amity` on a flat `Z = 0` slab (`z_bottom_m = 0.0`), whereas `Tricity_TerrainLab` and `Tricity_SukhnaLake` use Copernicus DEM relative to `ORIGIN_ELEV_EGM2008_M = 299.593 m` (`Z_82a ∈ [-8.66, +6.13] m`, `Z_sukhna ∈ [+38.86, +160.81] m`). |
| 12 | **Landscape component alignment mismatch** | `compile_sukhna_lake.py` lines `75–78`, `compile_terrain_lab.py` lines `76–84` | **VERIFIED** | Sukhna starts at `X = 5,700 m` (`5700 / 252 = 22.619`) and `Y = 9,600 m` (`9600 / 252 = 38.095`) — off the `252 m` component grid by `96 m` / `24 m`. TerrainLab uses `1.0 m` quad spacing starting at `(-376, 374) m` (also off-lattice). |
| 13 | **Missing coverage between Mohali & Chandigarh** | `config/tricity_regions.json`, `WorldData/Compiled/`, `global_tile_registry.json` | **VERIFIED** | Only `mohali_82a_amity` (`4` snapped tiles) and `chandigarh_sukhna` (`25` snapped tiles) have cached OSM data. All remaining **`331 / 360`** Tricity macro-tiles have **100% Copernicus DEM on disk** (`N30_E076`) but **zero cached OSM/Overture extracts**. |

---

## 3. Explicit Classification: Facts vs. Assumptions vs. Uncertainties vs. Contradictions

### Verified Facts
- Shared `EPSG:32643` Amity frame has `0.0 mm` error vs `pyproj`.
- Local Copernicus GeoTIFF (`N30_E076`) covers `100%` of the `20.16 × 18.14 km` Tricity extent with `0` nodata pixels.
- `mohali_82a_amity` OSM raw file (`osm_merged.json`, `4,252` elements) contains only **`14` named elements** (`6` CTU bus relations, `3` named roads, `2` suburb nodes, `1` park, `1` JLPL office, `1` real estate office citing `"Near Marbella Grand"`).
- Real OSRM driving routes from Amity (`30.641744, 76.738906`) to Sukhna Lake (`30.7425, 76.8105`) are **`17.38 km`** (Purv Marg) and **`19.54 km`** (Himalaya/Uttar Marg), vs **`13.43 km`** straight line.

### Assumptions (Explicitly Flagged)
- `2.0 m/quad` UE Landscape spacing (`252 m` component quantum) is assumed sufficient for citywide `Tricity_Master_WP` terrain; micro-curbs (`15 cm`) are represented by 3D Road V2 Static Meshes, not landscape vertices.
- Future OSM/Overture corridor extractions will come from live APIs (`Overpass` / `Overture`) and be cached deterministically under `WorldData/Raw/` with SHA-256 checksums.

### Uncertainties
- **Zero verified building heights** in `mohali_82a_amity` (`0 / 1,370` source heights); only `2` corridor landmarks in OSM carry `building:levels` (`Bestech Business Tower = 9`, `IISER Guest House = 8` / `Lecture Hall = 2`).
- **Exact parcel polygons** for **Marbella Grand**, **Mohali Citi Centre (MCC 1–5)**, and **JLPL Falcon View** are absent from OSM and require satellite/survey verification prior to skyline placement.
- **Sukhna Lake bathymetry** (`2.4 m` mean / `4.9 m` max) and promenade crest width (`8.0 m`) remain synthetic/unverified placeholders pending P1 site survey.
- **Sector 82A road widths** are `100%` estimated defaults on all `134` road-conflict footprints.

### Contradictions Found & Resolved
1. **Cluster `C03` Misclassification:** Earlier unsupervised spatial clustering treated NW Cluster `C03` (`183–194` buildings, `61.2%` attached, `landuse=unclassified`) as a residential PG row belt. Local OSM `way/540614417` (`"Labat Asia Private Limited, JLPL industrial area Sector 82"`) **contradicts** that assumption—`C03` is JLPL Industrial Area Sector 82 and is now **excluded from PG eligibility**.
2. **Approximate PG Sample Matches:** `4 of 6` previously listed PG sample coordinates (`ovt_e5134d95`, `ovt_afc2053e`, `ovt_8519c326`, `ovt_5dafc895`) **contradicted** the zero-stretching rule when tested with exact rotated 2D polygon containment. All `4` are formally rejected in [building_spatial_eligibility.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/building_spatial_eligibility.json).
3. **Marbella Grand Coordinate Conflict:** Local OSM `node/11892007743` (`"Plot no. 59 Near Marbella Grand It City Sector 82A"`) sits at `(30.647088, 76.743985)` (ENU `(+478, +600) m`, **inside** `mohali_82a_amity`), whereas Mapcarta lists `(30.6549, 76.7329)` (ENU `(-575, +1,460) m`, **outside** `mohali_82a_amity` by `460 m` north)—a `~1.36 km` discrepancy flagged for survey resolution before tower placement.
4. **Sukhna Lake 58 FPS Misconception:** `sukhna_drive_summary.json` shows `SK1 = 40.81 fps` (`110` hitches > 33 ms, `804` shader-compile frames) at `1280×720` `WindowsMedium`, contradicting any assumption that the complete 1080p master world runs at 58 FPS.
