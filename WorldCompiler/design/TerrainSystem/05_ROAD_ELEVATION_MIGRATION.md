# 05 · Road Elevation Migration (Roads V2 → 3D Terrain) (Phase 4)

This document specifies how `WorldCompiler/tricity/road_geometry.py`, `WorldCompiler/build_ue_world.py`, and `WorldCompiler/validate_world.py` evolve from flat `Z = 0` geometry to full 3D terrain-following road infrastructure while preserving **100% of stable geographic IDs** (`osm_way_<id>:<n1>-<n2>:<dir><idx>`) and **horizontal `(x, y)` alignment**.

---

## 1. Failure Analysis of Current Roads V2 on Non-Flat Terrain

Direct audit of `tricity/road_geometry.py` (`459` lines) identified **seven breaking assumptions**:

| # | Current Code Location | Flat-World Assumption | Failure on Real Terrain |
|---|---|---|---|
| 1 | `road_geometry.py:25` | Constant `Z = {"footpath": 0.02, "asphalt": 0.03, "marking": 0.05, "pavement": 0.15, "kerb": 0.18}` | Roads slice underground in hills and float in mid-air over valleys. |
| 2 | `road_geometry.py:72` | Straight runs (`bend <= 0.02`) are NOT subdivided (`k = 1`, spans up to `165.6 m` verified in `T_m0009_m0006.json`!) | Long straight triangles bridge over terrain dips and get buried by crests. |
| 3 | `road_geometry.py:169–177` | `TileMeshes.wall()` clips on midpoint, bins on centroid, causing `T_m0009_m0006` spillover outside `[-1000, +1000]`. | Road meshes spill outside Landscape boundaries and float over void. |
| 4 | `road_geometry.py:260–375` | Junction patches (`corners[n]`) have no elevation solver; edges don't share smoothed vertical tangents at junctions. | Step discontinuities (`5–50 cm` cliffs) at intersections launch or flip Chaos vehicles. |
| 5 | `generate_roads.py:49`, `road_geometry.py:282` | `bridge` and `layer` flags are extracted in `generate_roads.py` but ignored in `road_geometry.py`. | Bridges crash down into riverbeds instead of spanning clear above water. |
| 6 | `road_geometry.py:396–400`, `build_ue_world.py:241–245` | `lanes.json` stores 2D `[x, y]` points lifted to hardcoded `0.06 m`. | AI/traffic splines and `TricityDriveTest` routes float above or sink below 3D asphalt. |
| 7 | `validate_world.py:122`, `build_ue_world.py:195` | Checks global `min(marking_z) > max(asphalt_z)` and `abs(hit.z - 3.0) < 0.5 cm`. | Both automated validators fail immediately on any non-flat terrain. |

---

## 2. Two-Pass Coupled Road–Terrain Elevation Pipeline

Roads and terrain must be compiled in a deterministic **two-pass coupled solve** so roads never float and terrain never pokes through asphalt:

```mermaid
flowchart TD
    P1["Pass 1: Base Conditioned DEM\n(Bare-earth GLO-30 + Hydro Carve)"]
    P2["Step 1: Graph Subdivision\nEnforce max 4.0 m longitudinal step\non ALL edges (even horizontally straight!)"]
    P3["Step 2: Bridge / Tunnel / Crossing Classifier\nDetect OSM bridge=yes, tunnel=yes,\nlayer!=0, or river intersections"]
    P4["Step 3: Junction-First Elevation Solver\nCompute canonical z_node for every\nintersection node (smoothed & grade-clamped)"]
    P5["Step 4: Longitudinal Road Profile Smoother\nCubic Hermite / Savitzky-Golay per edge\nEndpoint-pinned to z_node, grade <= 8%/12%"]
    P6["Step 5: Terrain Corridor Grading (TRC_Infra_Grading)\nBake road cross-section bench + -0.04 m subgrade\ndepression + cosine cut/fill side slopes into heightmap"]
    P7["Step 6: 3D Road Mesh & Lane Emission\nBuild asphalt, markings, kerbs, pavements,\nretaining walls, bridge decks & 3D lanes.json"]

    P1 --> P2 --> P3 --> P4 --> P5 --> P6 --> P7
```

---

## 3. Detailed Subsystem Designs

### 3.1 Mandatory Longitudinal Subdivision (Fixing the 165 m Span Bug)
- Upgrade `catmull_rom(points, step=3.0, max_straight_step=4.0)`:
  - Curved runs (`bend > 0.02`): continue sampling every `<= 3.0 m` (horizontal alignment unchanged).
  - Horizontally straight runs (`bend <= 0.02`): **subdivide every `<= 4.0 m`** (or `<= 2.0 m` wherever vertical curvature $|d^2z/ds^2| > 0.005\text{ m}^{-1}$ or on bridge approaches).
  - **Region Clipping Fix:** Clip every road/kerb polyline strictly against `[-half_size_m, +half_size_m]` before triangulating, eliminating `T_m0009_m0006` spillover permanently.

### 3.2 Junction-First Elevation Consistency
At every node $v$ with degree $\ge 2$ (intersections and roundabout entries):
1. Sample bare-earth DEM across a disc of radius $R_v = \max(\text{incident half-widths}) + 4.0\text{ m}$ around $v$ (excluding carved riverbed pixels near bridges) to obtain a stable local mean $\bar{z}_v$.
2. Run `3` iterations of **graph Laplacian relaxation** across connected road nodes weighted by class priority (`primary` > `secondary` > `tertiary` > `residential` > `service`), clamping average edge grades:
   - Arterials (`motorway`, `trunk`, `primary`, `secondary`, `tertiary`): **`|grade| <= 8.0%`** (`4.57°`).
   - Residential / local / service: **`|grade| <= 12.0%`** (`6.84°`).
   - Footpaths (`footway`, `path`): **`|grade| <= 15.0%`** (or stepped stairs above `15%`).
3. **Zero-Crack Junction Patch Guarantee:**
   - The junction centre vertex sits at $(x_v, y_v, z_v + 0.03\text{ m})$.
   - Every incident edge trimmed at radius $r_v$ computes its exact end elevation $z_{\text{trim}}$ along a **locally planar junction tangent plane** $(z_v, \nabla z_v)$ passing through $z_v$ (flat when incident slopes $< 3\%$, or least-squares tilted plane up to $6\%$ on hillsides).
   - Both edge carriageway corners and the junction fan patch share **identical 3D `(x, y, z)` coordinates rounded to `0.001 m` (`1 mm`)** — guaranteeing zero steps and smooth Chaos wheel traversal.

### 3.3 Smoothed Longitudinal Road Profiles
Along each trimmed edge $s \in [0, L]$ between endpoint elevations $(z_0, z_1)$ and slopes $(g_0, g_1)$:
1. Sample bare-earth terrain $z_{\text{raw}}(s_i)$ at each subdivided vertex $s_i$.
2. Apply a **1D Savitzky-Golay / Gaussian low-pass filter** (`window = 15–21 m` arterials, `9–13 m` residential) to strip residual 30 m DEM ripples.
3. Enforce **endpoint C1 clamping** (blending smoothly over the first/last `8 m` into $(z_0, g_0)$ and $(z_1, g_1)$ via cubic Hermite interpolation).
4. Enforce **vertical curvature cap**: $|\Delta g / \Delta s| \le 0.015\text{ m}^{-1}$ (minimum vertical curve radius `~67 m`) so low-slung vehicles (`SportsCar_Pawn`, wheel radius `39 cm`) never scrape bumpers or go airborne at crest transitions.

### 3.4 Transverse Cross-Section, Kerbs, Pavements & Markings
Every road sample $i$ has centreline elevation $z_c(s_i)$ and level cross-section across the carriageway width:
- **Graded Landscape Subgrade beneath carriageway:** **`z_c(s_i) - 0.04 m`** (`-4 cm` depression). **Critical anti-poke-through invariant:** even as Landscape transitions from LOD0 to LOD2 at distance, terrain triangles stay below the asphalt mesh.
- **Footpath mesh:** `z_c(s_i) + 0.02 m` (snaps to `pavement` elevation where meeting arterials).
- **Asphalt carriageway mesh:** `z_c(s_i) + 0.03 m`.
- **Road markings (`marking`):** **`z_c(s_i) + 0.05 m`** (`+2 cm` above local asphalt; stop/give-way lines `+0.052 m`), sampled at the exact same subdivided longitudinal stations so markings follow hills cleanly without Z-fighting.
- **Pavement (`pavement`):** `z_c(s_i) + 0.15 m`.
- **Kerb (`kerb`):** top `z_c(s_i) + 0.18 m`, inner vertical wall `z_c(s_i) + 0.03 → +0.18 m`, **PLUS outer skirt wall** extending down from `z_c(s_i) + 0.15 m` (outer pavement edge) to **`min(z_c(s_i) - 0.25 m, z_terrain_outer - 0.15 m)`** so no visual gap opens between road edges and terrain.

### 3.5 Road Corridor Terrain Grading (`TRC_Infra_Grading` Layer)
For every non-bridge, non-tunnel road edge:
1. Compute signed perpendicular distance $d$ from each `1 m` Landscape vertex $(x, y)$ to the road centreline polyline, obtaining closest station $s^*$ and road elevation $z_c(s^*)$.
2. **Flat Subgrade Bench ($|d| \le W_{\text{bench}}$):** Where $W_{\text{bench}} = \text{half\_width} + (\text{kerb} + \text{pavement if arterial else } 0) + 1.0\text{ m shoulder}$:
   - Under carriageway ($|d| \le \text{half\_width} - 0.2\text{ m}$): target = **`z_c(s^*) - 0.04 m`**.
   - Under kerb/pavement/shoulder: smoothly rise to `z_c(s^*) - 0.02 m`.
3. **Cut / Fill Transition Batter ($W_{\text{bench}} < |d| \le W_{\text{bench}} + W_{\text{blend}}$):**
   - Blend width scales dynamically: $W_{\text{blend}} = \text{clamp}(2.5 \cdot |z_c(s^*) - z_{\text{base}}|, \; 3.0\text{ m}, \; 14.0\text{ m})$ (`~1:2.5` earthwork slope).
   - Smooth cosine blend $w(t) = 0.5(1 + \cos(\pi t))$ transitions naturally into surrounding terrain.
4. **Weightmap Painting:** Paint `UrbanGround` / `Gravel` along `W_bench + 1.5 m` and `DrySoil` / `Rock` along steep cut slopes (`slope > 28°`).

### 3.6 Retaining Walls (Constrained Cut/Fill)
Where $|z_c(s^*) - z_{\text{base}}| > 1.5\text{ m}$ AND horizontal space is constrained by an adjacent building footprint or parallel road:
- Clamp $W_{\text{blend}}$ to available clearance (`>= 1.0 m`).
- Automatically emit a deterministic **retaining wall static mesh** (`layer = "retaining_wall"`, `SM_<tile>_retaining_wall`) extending from `z_pavement + 0.15 m` (or `+0.90 m` safety parapet on steep drop-offs) down to `z_terrain - 0.50 m`, textured with verified Megascans concrete/stone wall (`MI_River_Stone_Wall_vfvkdcto_2K` or `MI_Concrete_Pavement_wlrvaf3_2K`).

### 3.7 Bridges & Tunnels
- **Bridge Detection:** Triggered by OSM `bridge=yes` (7 in Sukhna Lake), `layer > 0`, `terrain_override_registry.json`, OR a **geometric river crossing** (6 crossings of `osm_way_323889771` in Sector 82A!).
  - Detaches from `TRC_Infra_Grading` (`grade_terrain = False` across span `[s_abut_start, s_abut_end]`).
  - Smooth deck profile guaranteeing minimum soffit clearance **`>= 2.0 m` above design river water surface** (`>= 5.0 m` above underpassing road).
  - Emits solid thick deck (`0.65 m` slab), `0.90 m` side parapets with blocking collision, abutment headwalls embedded `1.5 m` into approach embankments, and riverbed piers (`15 m` spacing).
  - Riverbed channel passes unobstructed beneath the span.
- **Tunnel Detection:** Triggered by OSM `tunnel=yes` (excluding `culvert`) or `layer < 0` (2 in Sukhna Lake):
  - Terrain remains intact above tunnel (`grade_terrain = False`); portal approaches use a `LandscapeVisibilityMask` hole into a procedural concrete tunnel liner (`4.8 m` clearance).

### 3.8 Lane Spline (`lanes.json`) 3D Upgrade
- Upgrade `lanes.json` coordinates from `[x, y]` to **`[x, y, z]`**, where `z = round(z_asphalt(x, y) + 0.03, 3)` (`+3 cm` above local asphalt, matching `0.06 m` on flat ground).
- Preserve all stable lane IDs, successor links, `speed_kph`, and `drive:left` tags.
- Backwards compatibility: `build_ue_world.py` falls back to `0.06 * M` if a legacy 2D tuple is read.

---

## 4. Updated Validation & Collision Safety Contracts

| Check | Old Flat-World Rule | New 3D Terrain Rule |
|---|---|---|
| `validate_world.py` marking clearance | Global `min(marking_z) > max(asphalt_z)` | Per-marking-vertex spatial check against local asphalt: `0.015 m <= (z_mark - z_asphalt) <= 0.030 m` |
| `validate_world.py` grade limits | None | Assert arterial max grade `<= 8.5%`, residential `<= 12.5%`, junction mismatch `< 0.002 m` |
| `validate_world.py` terrain clearance | None | Assert `z_landscape(x, y) <= z_asphalt(x, y) - 0.015 m` at all carriageway centroids (zero terrain poke-through) |
| `build_ue_world.py` `collision_self_test` | `abs(hit.z - 3.0) < 0.5 cm` | Trace from `z_expected + 50 m` down: MUST hit `TRC_RoadMesh_*` first (never `Landscape` above asphalt) within `±1.5 cm` of expected `z` across 100+ samples, `0` misses |
