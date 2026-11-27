# 03 — Junction Connectivity & Curb-Fillet Geometry Validation Report (Milestone M1)

**Navigation Artifacts:**
- [`navigation/junctions_v3.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_pilot/mohali_82a_amity/navigation/junctions_v3.json)
- [`navigation/roundabouts_v3.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_pilot/mohali_82a_amity/navigation/roundabouts_v3.json)
- [`navigation/lanes_3d.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_pilot/mohali_82a_amity/navigation/lanes_3d.json)
- [`navigation/ped_graph.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_pilot/mohali_82a_amity/navigation/ped_graph.json)
- [`navigation/cycle_graph.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_pilot/mohali_82a_amity/navigation/cycle_graph.json)
- [`navigation/parking_slots.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_pilot/mohali_82a_amity/navigation/parking_slots.json)

---

## 1. Replacement of Legacy `+1.0 m` Elevated Fan Patches

### Root-Cause Defect Fixed in V3
Legacy Gen 1/2/3 computed a single uniform trim radius `radius[n] = max(width_incident) / 2 + 1.0 m` across all legs at a junction and spanned straight chords across corners. In addition, feeding sparse 90° L-shaped OSM road polylines directly into `catmull_rom` caused up to `15 m` of spline bowing off the surveyed OSM alignment.

### V3 Analytical Curb-Fillet + Corner-Guard Solution
1. **Per-Leg Analytical Intersection Trims (`_compute_junction_leg_trims`):** Intersects each CCW adjacent pair `(leg_i left edge, leg_j right edge)` analytically to compute exact minimal per-leg trim setbacks clamped to `<= 0.42 × edge_length`. Narrow alleys meeting wide arterials stop cleanly at the arterial carriageway edge with **zero `+1.0 m` bloat**.
2. **Inward Tangent-Continuous ($G^1$) Quadratic Bézier Curb Fillets:** Inserts concave inward fillet arcs (`4` segments) tangent to both adjacent carriageway edges (`R <= 0.85 m` residential, `<= 1.80 m` collector, `<= 3.00 m` arterial).
3. **Deterministic Concave Ear-Clipping (`triangulate_polygon_2d`):** Projects every boundary vertex strictly onto the planar junction tangent plane (`<= 2.0%` tilt roundabout, `<= 3.0%` standard, `0.0%` on tight `< 16 m` stub junctions) and triangulates without self-intersections.
4. **Corner-Guard Spline Anchors (`catmull_rom_v3`):** Inserts `4.5 m` guard points before/after sharp bends (`> 20°`) on long OSM segments (`> 10 m`), eliminating `15 m` spline bowing while preserving every surveyed OSM node.

---

## 2. Validated Junction Geometry Summary (Mohali Sector 82A)

| Validation Metric | Measured V3 Value | Acceptance Criterion | Status |
|---|---:|---|---|
| Total Validated Junctions | **`415`** | All `deg >= 3` interior nodes | **PASS** |
| Shapely-Valid Simple Polygons | **`415 / 415` (`100.0%`)** | `100%` valid | **PASS** |
| Self-Intersecting Junction Polygons | **`0`** | `0` | **PASS** |
| Max Edge-to-Junction Seam Error | **`0.000000 m`** | `<= 0.001 m` | **PASS** |
| Junction Deck Triangles | **`4,222`** | Planar CCW upward | **PASS** |
| Legacy `+1.0 m` Fan Over-Expansions | **`0`** | `0` | **PASS** |
| Legacy Fan/Overshoot 7 Overlap Area | **`0.949 m²`** (was `85.814 m²`, `-98.9%`) | Eliminate corner bloat | **PASS** |

### Junction Family Breakdown (`junction_schema.json` Taxonomy)

| Junction Family | Count | Signalized Controllers |
|---|---:|---:|
| `JF01_ThreeWay_T_Y` | `364` | `0` |
| `JF02_FourWay_Unsignalized` | `5` | `0` |
| `JF04_Small_Residential_V6` | `11` | `0` |
| `JF05_MultiLane_Arterial_Divided` | `12` | **`12`** (1 controller anchor each; `0` per-bulb actors) |
| `JF06_Chandigarh_Roundabout_Chowk` | `23` | `0` (give-way yield markings) |
| **Total** | **`415`** | **`12`** |

---

## 3. Exact OSM-Radius Roundabout Verification (LHT Clockwise)

All `3` real Mohali Sector 82A roundabouts preserve their exact surveyed OSM ring coordinates (never replaced with a fixed prefab radius), planarized to `<= 2.0%` tilt with 100% LHT clockwise circulation:

| Roundabout ID | Center ENU (m) | Elevation (m) | Measured OSM Radius (m) | Min–Max Radius (m) | Plane Tilt (%) | Clockwise / CCW Edges | LHT Valid |
|---|---|---:|---:|---|---:|---:|---|
| `RB_002` | `[-679.35, -514.66]` | `-0.314` | **`20.70 m`** | `18.50–23.31 m` | `0.306%` | `9 / 0` | **YES** |
| `RB_017` | `[321.13, 177.18]` | `+2.172` | **`20.18 m`** | `18.28–22.25 m` | `0.488%` | `9 / 0` | **YES** |
| `RB_040` | `[-248.18, -212.78]` | `+1.041` | **`24.36 m`** | `23.18–25.80 m` | `0.765%` | `8 / 0` | **YES** |

---

## 4. Multi-Modal Navigation Graph Connectivity

- **Vehicular 3D Lanes (`lanes_3d.json`):** `1,420` LHT lanes preserving exact legacy ID format `<edge_id>:<dir><idx>` plus `stable_road_id`, `road_class`, `speed_kph`, and `is_bridge`.
- **Lane-to-Lane Junction Connectors:** `2,851` validated LHT turning/through connectors across all `415` junctions (`0` `USplineComponent` runtime actors required).
- **Pedestrian Network (`ped_graph.json`):** `301` segments (`221` kerbed arterial sidewalks + `80` V7 footpaths).
- **Cycle Network (`cycle_graph.json`):** `513` low-speed shared street segments (and dedicated V8 cycleway stream verified in `road_classifier_v3.py`).
- **Parking Bay Anchors (`parking_slots.json`):** `2,278` parallel/angled commercial parking slot coordinates decoupled from road meshes.
- **Cross-Tile Macro Portals:** **`97 / 97` (`100.0%`)** Sector 82A `1,008 m` `MT_*` portals preserved verbatim.
