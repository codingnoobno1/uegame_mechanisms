# 00 · Master Audit — Geographical Mathematics and Building Box Capacity

**Project:** `D:/uegame/amityhorror`  
**Engine:** Unreal Engine `5.3.2-29314046+++UE5+Release-5.3`  
**Active Compiled Region:** `mohali_82a_amity` (Sector 82A, Sahibzada Ajit Singh Nagar / Mohali, Punjab, India)  
**Target Unreal Map Audited (read-only):** `/Game/Tricity_UT/MasterWorld/Tricity_Master`  
**Audit Date:** 2026-11-25  
**Phase Status:** Phase 1 complete — strictly read-only inspection, mathematical verification, offline visualization, and documentation. **No Unreal maps, meshes, materials, player settings, terrain, roads, or PG_001 assets were modified.**

---

## 1. Executive Purpose & Non-Mutation Verification

Before generating architectural archetypes, repairing generated building boxes, placing `PG_001`, or designing interior layouts, this audit measures the exact physical space that exists in the compiled geographic dataset and the generated Unreal Engine 5.3.2 world.

- **Read-only integrity check:** A SHA-256 manifest of all 3,697 tracked files under `Content/` (`Tricity_Master.umap`, its `__ExternalActors__`/`__ExternalObjects__`, `Tricity_UT/Buildings/PG/**`, `Characters/Mannequins/Meshes/**`, `ThirdPerson/Blueprints/**`) was captured before and after the headless Unreal inspection runs (`raw/content_fingerprint_before.txt` vs `raw/content_fingerprint_after.txt`).
  - Before SHA-256: `293A725A2679C55A7CD7AF0B29DA562D6BB8168365FB713A9FF82D5A9F0ED154`
  - After SHA-256: `293A725A2679C55A7CD7AF0B29DA562D6BB8168365FB713A9FF82D5A9F0ED154` (bit-identical)
- **Independent mathematical verification:** 16 read-only unit and dataset-wide cross-check tests in `tests/test_spatial_mathematics.py` compare pure-Python geometry (`spatial_lib.py`) against `Shapely 2.2.0`, `PyProj 3.8.0`, compiled WorldData JSONs, and raw Unreal Engine actor transforms. Result: **16/16 passed** (`raw/verification_report.json`).

---

## 2. Inspected Source & Data Inventory

| Layer | Discovered Actual Path | Key Contents / Scope |
|---|---|---|
| Region & origin config | `WorldCompiler/config/tricity_regions.json` | Single origin `30.641744°N, 76.738906°E`, `EPSG:32643`, `mohali_82a_amity` (`half_size_m = 1000`, `tile_size_m = 128`) |
| Overrides | `WorldCompiler/config/landmark_overrides.json` | `amity_campus` circular exclusion zone (`r = 230 m` around origin, `suppress: ["buildings"]`) |
| Extraction & projection | `WorldCompiler/tricity/geo.py`, `geom.py`, `validate_geodata.py`, `overture.py`, `generate_buildings.py`, `generate_roads.py`, `generate_landuse.py`, `road_geometry.py`, `compile_region.py`, `build_ue_world.py` | Pure-Python UTM 43N Krüger series ($n^4$), OSM + Overture merge, spline Roads v2, Unreal greybox builder |
| Raw OSM | `WorldCompiler/WorldData/Raw/mohali_82a_amity/osm_merged.json` | 3,716 nodes, 530 ways, 6 bus-route relations (0 multipolygon relations) |
| Raw Overture | `WorldCompiler/WorldData/Raw/mohali_82a_amity/overture/buildings.geojson` | Release `2026-11-18.0`, 1,786 `Polygon` features (0 holes, 0 `MultiPolygon`, 0 height/floor values) |
| Raw DEM | `WorldCompiler/WorldData/Raw/dem/Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif` | Copernicus GLO-30 DSM, `EPSG:4326` / `EPSG:3855` (EGM2008); **not yet applied to `Tricity_Master`** (0 Landscape actors) |
| Compiled region | `WorldCompiler/WorldData/Compiled/mohali_82a_amity/` | `manifest.json`, `buildings.json` (1,370), `roads.json` (401 ways / 1,503 segs / 578 intersections), `landuse.json` (45 polygons + 1 river), `lanes.json` (1,400 lanes), 256 `tiles/T_*.json`, 211 `roads_v2/T_*.json` |
| Unreal Master Map | `/Game/Tricity_UT/MasterWorld/Tricity_Master` | 3,416 World Partition actor descriptors (49 HLOD descriptors + 3,367 loaded actors incl. 1,250 `TRC_Bldg_*`, 625 `TRC_RoadMesh_*`, 1,400 `TRC_Lane_*`, 43 `TRC_Land_*`, 1 `TRC_Ground_*`, 19 markers, 20 labels) |
| Playable Character | `/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter` (+ `SK_Mannequin`, `SKM_Manny`, `SKM_Quinn`) | Active default pawn via `BP_ThirdPersonGameMode`; default mesh is UE4 `SK_Mannequin` (not Manny/Quinn) |
| Reference PG_001 | `/Game/Tricity_UT/Buildings/PG/PG_001/SM_PG001_{Exterior,Interior,Site}` & `Tricity_PGLab` | Structural wall-line `8.00 × 14.00 m`, exterior envelope `8.90 × 15.61 × 14.20 m`, site mesh extends `3.60 m` outside plot |

*(Note: Two additional terrain/lake lab compiled directories exist in `WorldData/Compiled/` — `tricity_terrainlab_82a` (16 buildings) and `chandigarh_sukhna` — which are separate test labs, not `Tricity_Master`.)*

---

## 3. Master Numerical Summary

| Metric | Measured Value (SI) | Secondary / Derived Units |
|---|---|---|
| **Configured Region Dimensions** | `2,000.0 × 2,000.0 m` (`x, y ∈ [-1000, +1000]`) | `4.0000 km²` · `400.00 ha` · `43,055,641.67 ft²` · `4,783,960.19 yd²` |
| **Tile Grid Dimensions** | `16 × 16 = 256` tiles of `128 × 128 m` (`2,048 × 2,048 m`) | `4.1943 km²` · `419.43 ha` · `45,147,114.23 ft²` · `5,016,346.03 yd²` |
| **Ground Slab in `Tricity_Master`** | `2,100.0 × 2,100.0 × 1.0 m` (`Z ∈ [-1.0, 0.0] m`) | `4,410,000 m²` (`441.00 ha`) |
| **Building-Covered Area (source polygon union, clipped)** | `223,863.42 m²` (`5.60%` of region) | `22.39 ha` · `2,409,645.8 ft²` · `267,738.4 yd²` |
| **Road Surface Area (carriageway+kerb+pavement union)** | `527,500.76 m²` (`13.19%` of region) | `52.75 ha` · `5,677,971.0 ft²` · `630,885.7 yd²` (excl. footpaths `15,905.5 m²`) |
| **Classified Open Space (parks/grass + sports + scrub, excl.)** | `241,098.47 m²` (`6.03%` of region) | `24.11 ha` · `2,595,162.4 ft²` · `288,351.4 yd²` |
| **Exclusion Zone (`amity_campus`, r = 230 m)** | `166,190.25 m²` analytic (`4.15%` of region) | `16.62 ha` · `1,788,857.0 ft²` · `198,761.9 yd²` (101 footprints inside) |
| **Unclassified Land (NOT available construction land)** | `2,942,355.83 m²` (`73.56%` of region) | `294.24 ha` · `31,671,254.6 ft²` · `3,519,028.3 yd²` |
| **Total Geographical Building Footprints** | **1,370** (`935` Google Open Buildings · `415` Microsoft ML · `20` OSM) | `224,833.48 m²` raw polygon sum (`970.06 m²` outside region / overlapping) |
| **Total Generated Unreal Building Boxes** | **1,250** (`120` not built: `98` Amity zone, `19` road conflict, `3` both) | `234,053.73 m²` box sum (`+28,255.59 m²` box area outside source footprints) |
| **Footprint Area (Min / Median / Mean / Max)** | `10.07` / `81.72` / `164.11` / `10,636.01 m²` | Median `879.7 ft²` (`97.7 yd²`); Mean `1,766.5 ft²` (`196.3 yd²`) |
| **Most Common Frontage / Depth Ranges** | Frontage `4–6 m` (`247`), second `8–10 m` (`221`); Depth `15–20 m` (`237`) | Median frontage `9.12 m`; median depth `9.85 m` |
| **Inaccurate Generated Boxes (`IoU < 0.90`)** | **158** of `1,250` (`12.64%`; `32` severely inaccurate `IoU < 0.75`) | Min IoU `0.477`; median IoU `0.997` (1,030 accurate `IoU ≥ 0.95`) |
| **Verified Source Heights / Verified Plot Boundaries** | **0 / 1,370** heights · **0 / 1,370** plots | 100% of Unreal box heights (`3.2`, `6.4`, `9.6 m`) are seeded guesses |
| **Carriageway Conflicts (`> 0.5 m²` overlap)** | **134** source footprints · **102** built Unreal boxes | Compiler centroid check caught only `22`; **100** overlapping footprints were still built |
| **Building-to-Building Overlaps (`> 0.01 m²`)** | **74** source pairs (`117.5 m²`) → **144** UE box pairs (`1,778.2 m²`) | OBB box inflation multiplied overlap area by **15.1×** |
| **Potential PG Footprints (inferred union, geometric only)** | **423** (`378` outside Amity zone) | `29` narrow · `218` standard · `176` large (not claims of actual use) |
| **Potential SCO or Office Footprints (inferred union)** | **263** (`240` outside Amity zone) | `80` SCO · `183` office (only `1` OSM building verified as `office`) |
| **PG_001 Compatible Footprints (`8 × 14 m` building)** | **483** any rotation (`420` frontage-aligned; `63` rotation-only) | Hypothetical `10 × 20 m` plot clear of roads/neighbours: **287** (`259` outside Amity zone) |
| **Active Player Baseline (`BP_ThirdPersonCharacter` / `SK_Mannequin`)** | Standing height `182.57 cm` (`183.53 cm` above floor); Capsule `r = 35 cm`, `D = 70 cm`, `H = 180 cm` | Head protrudes `+3.53 cm` above capsule top (`Manny`: `180.54 cm`, `Quinn`: `180.17 cm`) |

---

## 4. Document & Deliverable Index

### Markdown Reports (`WorldCompiler/design/SpatialMathematics/`)
1. [01_COORDINATE_AND_UNIT_STANDARD.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/01_COORDINATE_AND_UNIT_STANDARD.md) — CRS, UTM 43N cross-check, axis conventions, scale error, Unreal transform audit, exact SI/imperial unit constants.
2. [02_GENERATED_MAP_AREA.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/02_GENERATED_MAP_AREA.md) — Map & tile extents, terrain DEM baseline, polygon-union land coverage partition, overlaps, exclusion zone, unclassified land.
3. [03_BUILDING_FOOTPRINT_ANALYSIS.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/03_BUILDING_FOOTPRINT_ANALYSIS.md) — All 1,370 footprints, five distinct geometry classes, frontage/depth extraction, nearest road & neighbour geometry.
4. [04_GENERATED_BOX_ACCURACY.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/04_GENERATED_BOX_ACCURACY.md) — Projected Unreal box vs source footprint IoU, centroid & orientation errors, AABB inflation pitfall, shape-correction list.
5. [05_BUILDING_DIMENSION_DISTRIBUTION.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/05_BUILDING_DIMENSION_DISTRIBUTION.md) — 11 area categories, frontage/depth/height distributions, population percentiles, spatial quadrant breakdown.
6. [06_BUILDING_SHAPE_CLASSIFICATION.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/06_BUILDING_SHAPE_CLASSIFICATION.md) — Aspect ratio, rectangularity, compactness, convexity, shape classes, and preliminary inferred architectural possibilities.
7. [07_HUMAN_SCALE_BASELINE.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/07_HUMAN_SCALE_BASELINE.md) — Exact vertex and bone measurements for `SK_Mannequin`, `SKM_Manny`, `SKM_Quinn`, capsule, camera, and kinematics.
8. [08_BUILDING_TO_HUMAN_RATIOS.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/08_BUILDING_TO_HUMAN_RATIOS.md) — Scale ratios relative to canonical player height and collision capsule (explicitly distinguished from occupancy).
9. [09_GROSS_FLOOR_CAPACITY.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/09_GROSS_FLOOR_CAPACITY.md) — Hypothetical G / G+1 / G+2 / G+3 gross floor area scenarios, height uncertainty, and plot ground-coverage limitations.
10. [10_PG_001_FOOTPRINT_COMPATIBILITY.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/10_PG_001_FOOTPRINT_COMPATIBILITY.md) — Verified `PG_001` static mesh geometry, building containment vs hypothetical complete property fit, site-mesh overshoot finding.
11. [11_GEOGRAPHICAL_CONFLICTS.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/11_GEOGRAPHICAL_CONFLICTS.md) — Road-carriageway, pavement/footpath, building-building, OBB-induced, and region-boundary conflicts.
12. [12_MATHEMATICAL_FINDINGS.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/12_MATHEMATICAL_FINDINGS.md) — Synthesis of major mathematical findings, verification test results, discrepancies, and unresolved problems blocking Phase 2.
13. [13_CONTINUATION_STATE.md](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/13_CONTINUATION_STATE.md) — Complete file manifest, reproducibility commands, approval gate checklist, and handoff inputs for Phase 2.

### Machine-Readable Outputs & Visuals
- JSON/CSV registries: `world_area_summary.json`, `building_geometry_registry.json`, `building_dimension_registry.csv`, `building_shape_metrics.csv`, `building_box_accuracy.csv`, `building_capacity_candidates.json`, `human_scale_baseline.json`, `pg_001_compatible_footprints.csv`, `geographical_conflicts.json`.
- Offline visualizations (`visualizations/`): 14 analytical maps (`01`–`13`, plus `08b_orientation_rose.png`) and 4 statistical chart sheets (`14`–`17`).
- Validation tests: `tests/test_spatial_mathematics.py` (16/16 passing) and `raw/verification_report.json`.
