# 12 · Mathematical Findings, Verification Summary & Unresolved Problems

**Validation Suite:** `WorldCompiler/design/SpatialMathematics/tests/test_spatial_mathematics.py`  
**Machine-Readable Verification Log:** `WorldCompiler/design/SpatialMathematics/raw/verification_report.json`

---

## 1. Mathematical Verification Test Results (`16 / 16` Passed)

All 15 required verification domains plus discrepancy logging were tested using independent methods (`spatial_lib.py` pure Python vs `Shapely 2.2.0` vs `PyProj 3.8.0` vs compiled `WorldData` vs read-only Unreal Engine `5.3.2` actor dump). Execution time: `0.361 s` — **16/16 OK**.

| Test | Verification Scope | Independent Methods Compared | Verified Agreement / Reported Discrepancy |
|---|---|---|---|
| `test_01` | Known rectangle area (`8 × 14 m`) | `spatial_lib.shoelace` vs `Shapely` vs `tricity.geom` | Exact (`< 10⁻¹² m²`), CW/CCW invariant, MRR/aspect/compactness exact |
| `test_02` | Rotated rectangle area (6 angles) | Pure Python vs `Shapely` vs analytic AABB formula | Exact invariance (`200.0 m²`); proved AABB strictly inflates rotated boxes |
| `test_03` | Irregular polygon area (L-shape + all `1,370` real footprints) | Pure shoelace vs `Shapely` vs unrounded raw reprojection vs `buildings.json` | Shoelace vs `Shapely`: **`1.26 × 10⁻¹⁰ m²`**; MRR vs `Shapely`: **`2.26 × 10⁻⁹ m²`**. **Discrepancy reported:** 0.01 m vertex quantization in `buildings.json` shifts recomputed area up to **`1.212 m²`** (`465` footprints > `0.05 m²`) relative to compiled `area_m2` (which was computed pre-rounding). |
| `test_04` | Polygon holes (`750 − 48 − 20 = 682 m²`) | Pure Python vs `Shapely` | Exact area (`682.0 m²`), perimeter (`156.0 m`), and hole-weighted centroid (`< 10⁻¹⁰ m`) |
| `test_05` | Multipolygon area & region union closure | Pure Python vs `Shapely` + `world_area_summary.json` | Synthetic exact (`280.0 m²`); region closure `4,000,000.000 m²` exact. **Discrepancy reported:** `roads_v2` unclipped asphalt triangle sum (`456,505.6 m²`) exceeds clipped polygon union (`452,627.1 m²`) by **`3,878.5 m²`**. |
| `test_06` | `ft²`, `yd²`, `cm²`, `ha`, `km²` conversions | Exact constants vs `0.3048²`, `0.9144²`, linear vs area check | Exact (`1 yd² = 9 ft²`, `1 m² = 10,000 cm² ≠ 100`) |
| `test_07` | Geographic projection (UTM 43N) | `tricity.geo` vs `PyProj 3.8.0` vs WGS84 `Geod` | Max error across `10,135` Overture vertices: **`0.000051 mm`**; round-trip **`2.95 × 10⁻¹³°`**; confirmed `-57.45 ppm` UTM scale factor (`-5.74 cm/km`) |
| `test_08` | Unreal centimetre conversion (`1 m = 100 uu`) | `WorldSettings`, `local_to_unreal`, all `1,250` `TRC_Bldg_*` actors | `world_to_meters = 100.0`; max actor position error **`< 0.01 uu`** across all `1,250` actors |
| `test_09` | Building box overlap & IoU closure | Synthetic + spot-check of `geographical_conflicts.json` + all `1,250` boxes | Overlap area matches to `≤ 0.002 m²`; `(inter + outside) == box_area` within `< 10⁻⁶ m²` |
| `test_10` | Footprint containment (Minkowski erosion) | `rect_fits` vs `Shapely.covers()` on convex + concave L-shape + CSV | Concave `156 m²` L-shape correctly rejected for `8 × 14 m`; all `483` PG fits verified `area ≥ 112 m²` |
| `test_11` | Centroid accuracy (synthetic + all `1,370` buildings) | Pure Python vs `Shapely` vs raw unrounded vs `buildings.json` | Pure vs `Shapely`: **`2.12 × 10⁻⁹ m`**; unrounded raw vs compiled: `0.00691 m < 0.00707 m`. **Discrepancy reported:** 0.01 m vertex rounding adds `0.0035 m` drift (max `0.0106 m`). |
| `test_12` | Actor transform scaling | `unreal_box_ground_footprint` vs Unreal `world_aabb` across all `1,250` actors | Max extent error **`0.000113 uu`** (`0.0011 mm`) |
| `test_13` | Human-scale ratios | `spatial_lib.human_ratios` vs `building_dimension_registry.csv` | All 6 ratio formulas exact for `H_p = 1.82567 m`, `r_c = 0.35 m` |
| `test_14` | Missing height data handling | `spatial_lib` + raw OSM/Overture + CSV audit | Verified `0 / 1,370` source heights; all `source_height_m` and `h_over_playerH` left `None`/blank |
| `test_15` | Missing property boundary data handling | `spatial_lib.ground_coverage` + JSON/CSV audit | Verified `0 / 1,370` plots; all `known_plot` = `null`, `plot_area_m2` = `unknown`, `ground_coverage_pct` = blank |
| `test_16` | Audit discrepancy log completeness | Cross-audit summary | Confirmed all discovered pipeline/asset discrepancies are explicitly logged, never silently hidden |

---

## 2. Core Mathematical Findings

1. **Geodetic and Unreal Coordinate Precision is Sub-Millimetre Solid:** `tricity/geo.py` agrees with `PyProj` to `51 nm` across all `10,135` Overture vertices, `1 m = 100 uu` holds identically across all `1,250` spawned building actors, and UTM scale distortion at Sector 82A (`-5.74 cm/km`, or `-10.45 cm/km` combined with ~300 m elevation) is completely negligible for game-scale architecture.
2. **Only 26.44% of the 4.00 km² Map Has Classified Surface Cover:** Buildings occupy `5.60%` (`22.39 ha`), roads + kerbs + pavements occupy `13.19%` (`52.75 ha`), footpaths `0.40%`, and classified open space `6.03%` (`24.11 ha`). The remaining **`73.56%` (`294.24 ha`) is unclassified land** — containing private yards, unmapped setbacks, alleys, vacant parcels, and medians — and must never be treated as free construction land.
3. **The Building Population Is Strongly Bimodal:** `38.4%` (`526`) of footprints are `< 50 m²` small structures (`median = 81.72 m²`, `mean = 164.11 m²`), while `29.8%` (`408`) occupy the `150–500 m²` core urban band (`49.3%` of built ground area). Frontages peak at `4–6 m` (`247`) and `8–10 m` (`221`); depths peak at `15–20 m` (`237`).
4. **OBB Rectangularization Severely Distorts 12.64% of Generated Boxes:** While `82.4%` (`1,030`) of boxes are accurate (`IoU ≥ 0.95`), **`158` boxes have `IoU < 0.90`** (`32` severely inaccurate `< 0.75`, min `0.477`), generating **`28,255.59 m²`** of phantom building mass outside real footprints, inflating building-to-building overlaps **15.1×** (`117.5` → `1,778.2 m²`), and pushing `2` otherwise-clear buildings onto carriageways.
5. **One Archetype (`PG_001`) Cannot Cover the Sector:** `PG_001` (`8 × 14 m` building, `10 × 20 m` plot) fits strictly inside only `420` (`30.7%`) footprints frontage-aligned (`483` at any rotation), and only **`287`** (`259` outside Amity zone) even clear surrounding roads and neighbours under a hypothetical `10 × 20 m` plot test. Furthermore, `33.7%` (`462`) of footprints sit within `1.0 m` of a neighbour, confirming that **zero-side-setback / attached-row archetypes** and **narrow-frontage / small-plot archetypes** are mathematically mandatory in Phase 2.

---

## 3. Major Unresolved Mathematical & Data Problems (Blocking Architectural Generation Until Addressed)

| # | Unresolved Problem | Quantitative Impact | Required Resolution Path (Post-Phase 1) |
|---:|---|---|---|
| **P1** | **Zero Verified Building Heights or Floor Counts** | `0 / 1,370` source heights; all `1,250` UE boxes (`3.2 / 6.4 / 9.6 m`) are deterministic hash guesses; max generated height is artificially capped at `9.6 m` | Acquire height/floor evidence (field survey, GMADA sector bylaws/FAR rules, stereo/LiDAR DSM-DTM subtraction, or OSM tagging) |
| **P2** | **Zero Verified Property Plot Boundaries** | `0 / 1,370` legal parcels; `ground_coverage_pct` is uncalculable across the entire map; `73.56%` land unclassified | Import/digitize Sector 82A cadastral/GMADA plot layout or adopt explicit, conservative clearance-envelope rules |
| **P3** | **Near-Zero Verified Building Use Tags** | Only **`1 / 1,370`** building has a verified use tag (`osm_way_540614417`, `office`); `1,350` ML classes are area guesses | Field/OSM survey for actual PGs, SCO markets, commercial corridors, and institutional blocks |
| **P4** | **102 Live Built Unreal Boxes Encroach on Carriageways (`1,016.3 m²`)** | Centroid-only check caught `22` of `134` overlaps; `100` overlapping footprints were still built + `2` OBB-induced | Upgrade `road_geometry.carriageway_conflicts()` to polygon-intersection testing AND audit class-default road widths vs imagery |
| **P5** | **158 Inaccurate Oversized Boxes (`IoU < 0.90`, `+28,256 m²` phantom mass)** | `151` L/notched + `15` irregular footprints cannot be represented by single cubes; causes `144` UE box-to-box collisions (`1,778 m²`) | Replace single-OBB extrusion with exact polygon extrusion / multi-wing decomposition for `IoU < 0.90` footprints |
| **P6** | **74 Source Building-to-Building Overlaps (`117.5 m²`) & 19 Boundary Crossings** | Google vs Microsoft ML footprints partially overlap (`overture.py` doesn't deduplicate ML-vs-ML) | Add polygon-intersection deduplication/resolution inside `overture.py` and explicit region-edge policy |
| **P7** | **Flat `Z = 0` Master Map vs `8.05 m` Real Relief (`Tricity_Master` has `0` Landscapes)** | Every actor sits at `Z = 0.0 m`, whereas Copernicus GLO-30 DEM spans `290.94–305.73 m` (P05–P95 `8.05 m`) | Integrate terrain pipeline (`terrain_compiler.py` + `roads_3d.py` foundations) into `Tricity_Master` before final building placement |
| **P8** | **Unmodeled Water Width & Road Medians** | `2,815.9 m` river (`osm_way_323889771`) has no width (`0 m²` areal water); dual-carriageway medians are `0 m²` classified | Assign surveyed/estimated channel width and classify dual-carriageway medians |
| **P9** | **Active Player Mesh Mismatch & Capsule Head Protrusion** | `BP_ThirdPersonCharacter` uses legacy UE4 `SK_Mannequin` (`182.57 cm`, head `183.53 cm` above floor = **`+3.53 cm` above 180 cm capsule**, soles `+0.96 cm` off floor); `5.0 m/s` walk speed; `75 cm` `PG_001` bath door leaves only `2.5 cm`/side for `70 cm` capsule | Confirm whether UE5 `SKM_Manny`/`SKM_Quinn` will replace `SK_Mannequin`, align capsule/mesh Z offset, and size Phase 2 doors/corridors for both capsule (`70 cm`) and camera boom (`2.08 m`) |
| **P10** | **`PG_001` Site Mesh Overshoots Its Own `10 × 20 m` Plot** | `SM_PG001_Site` extends `3.60 m` left (sliding-gate track, colliding on `73 / 420` tested sites) and `1.34 m` into the street (electric pole); exterior overhangs reach `8.90 × 15.61 m` | Decouple external sliding-gate track and street pole from the parcel asset in a future PG revision (after Phase 1 approval) |
| **P11** | **`0.01 m` Stored Vertex Quantization Drift in `buildings.json`** | Recomputing areas from rounded stored footprints drifts up to `1.21 m²` vs pre-rounded `area_m2` | Store `0.001 m` (mm) vertices in `buildings.json` in a future compiler revision so stored rings and areas are bit-consistent |
