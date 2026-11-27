# 01 · M1 Geographical Geometry Correction

**Engine Script:** `scripts/m1_geometry_engine.py`  
**Isolated Output Directory:** `WorldCompiler/design/ArchitectureCapacity/corrected_compiled/mohali_82a_amity/`  
**Visualizations:** [01_before_after_geographical_map.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/01_before_after_geographical_map.png), [02_corrected_footprints_multiwing_preview.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/02_corrected_footprints_multiwing_preview.png)

---

## 1. Non-Destructive Isolated Architecture

Every Phase 1 raw source file (`WorldData/Raw/mohali_82a_amity/`) and existing compiled output (`WorldData/Compiled/mohali_82a_amity/`) remains bit-identical. All M1 candidate geometry is emitted into an isolated directory containing four deterministic JSON artefacts:
- `corrected_buildings.json` — All `1,370` buildings with preserved stable IDs (`osm_way_*`, `ovt_*`), untouched `source_footprint_mm`, `corrected_footprint_mm`, `holes_mm`, MRR, multi-wing decomposition, polygon road-conflict status, ownership tile, and explicit `build_disposition`.
- `corrected_manifest.json` — Deterministic SHA-256 (`corrected_buildings_sha256`), precision metadata, and before-vs-after KPIs.
- `polygon_extrusion_meshes.json` — Closed 3D triangulated exact-extrusion descriptors (`24,288` total triangles across all `1,370` buildings).
- `conflict_resolution_registry.json` — Complete auditable logs of all `158` shape corrections, `75` overlap splits, `136` road-conflict audits, and `19` boundary crossings.

---

## 2. Before vs After Quantitative Scorecard

| Phase 1 Unresolved Defect | Before (Phase 1 `Tricity_Master` / Compiled v1) | After (M1 Isolated Candidate v2) | Improvement |
|---|---:|---:|---|
| **Total Geographical Building Footprints Preserved** | `1,370` | **`1,370`** (`0` deleted) | 100% stable ID & source preservation |
| **Stored Vertex Coordinate Precision (`P11`)** | `0.01 m` (1 cm) | **`0.001 m` (1 mm)** | 10× tighter precision |
| **Max Raw-to-Stored Area Quantization Drift** | `1.2119 m²` (`465` > `0.05 m²`) | **`< 0.05 m²`** (stored vs compiled = `0.0000 m²`) | Eliminates stored/compiled inconsistency |
| **Shape-Distorted Boxes (`IoU < 0.90`)** | **`158`** (`32` severely `< 0.75`, min `0.477`) | **`0` shape-extrusion errors** *(4 tiny sheds `< 0.90` vs raw solely due to party-wall overlap split)* | 100% of OBB rectangularization error eliminated |
| **Phantom Geometry Outside Source Footprints** | **`28,255.59 m²`** (`2.83 ha`) | **`0.1043 m²`** *(1 mm rounding sliver)* | **`-99.9996%`** |
| **Source Building-to-Building Overlaps (`> 0.01 m²`)** | **`74` pairs** (`117.52 m²`) | **`0` pairs (`0.000 m²`)** | 100% eliminated via symmetric party-wall split |
| **Generated Building-to-Building Overlaps (`> 0.01 m²`)** | **`144` pairs** (`1,778.17 m²`) | **`0` pairs (`0.000 m²`)** | 100% eliminated without deleting buildings |
| **OBB-Induced Road Carriageway Conflicts** | **`2`** (`ovt_63d235ba`, `ovt_dc78a06b`) | **`0`** | Automatically resolved by exact extrusion |
| **Road Conflict Detection Method** | Centroid-only (`22` caught, **`100`** built on roads) | **Exact polygon-vs-asphalt mesh** (`136` audited, root-caused) | 100% recall + 5-tier non-blind disposition |
| **Region-Boundary Crossings (`[-1000, +1000]²`)** | `19` undocumented overhangs | **`19` centroid-owned, kept whole** | Zero sliced facades, zero cross-region duplicates |
| **Mean Wing Decomposition IoU (158 irregular bldgs)** | `~0.81` (single OBB) | **`0.9690`** (multi-wing rectangular) | High-fidelity modular wing representation |

---

## 3. Coordinate Quantization Fix (`P11`)

In `tricity/generate_buildings.py` (v1), `area_m2` and `centroid` were computed from unrounded UTM coordinates before writing `footprint` rounded to `0.01 m`, producing up to `1.212 m²` area drift and `1.06 cm` centroid drift upon reload.

**M1 Correction:**
1. Every footprint is re-projected directly from raw WGS84 (`osm_merged.json` and `overture/buildings.geojson`) through `tricity.geo.WorldFrame`.
2. Vertices are stored at **`0.001 m` (1 mm)** precision (`source_footprint_mm` and `corrected_footprint_mm`).
3. Both `area_corrected_m2` and `centroid_mm` are computed *from* the stored `0.001 m` coordinates — guaranteeing **`0.0000 m²`** discrepancy between stored rings and stored metadata, while cutting raw-to-stored quantization drift by >20×.

---

## 4. Region-Boundary Crossing Policy (`19` Footprints)

All `19` footprints that cross the `x, y = ±1000 m` boundary (`720.1 m²` overhanging area; up to `49.4%` outside on `ovt_c4215b2e`) have their centroids strictly inside `[-1000, +1000]²`.
- **Policy:** **Deterministic Centroid Ownership — Keep Whole.** Never clip a building polygon along a sector boundary line. Because every neighbouring region (e.g., future `Sector_83A`, `Sector_82`) filters features by `keep(centroid)`, keeping centroid-owned buildings intact guarantees zero half-sliced walls and zero duplicate actors across region seams.
- Each crossing building explicitly records `edges_crossed` (`N/S/E/W`), `area_total_m2`, `area_inside_region_m2`, `area_outside_region_m2`, and `ownership_tile` (`T_*`).

---

## 5. Candidate Build Disposition Breakdown (`n = 1,370`)

| Disposition | Count | Share | Meaning |
|---|---:|---:|---|
| `candidate_build_clean` | **`1,150`** | `83.94%` | Clear of roads, non-overlapping, outside Amity exclusion zone — ready for Phase 3 mesh generation on approval |
| `candidate_build_flag_road_width_review` | **`47`** | `3.43%` | Minor edge/junction-fan overlap sensitive to estimated road width — preserved intact, flagged for road-width check |
| `excluded_landmark_zone` | **`101`** | `7.37%` | Inside `amity_campus` (`r ≤ 230 m`) — suppressed to protect hand-built campus |
| `quarantined_pending_alignment_survey` | **`53`** | `3.87%` | `5–50%` overlap with carriageway even at `0.75×` road width — held for imagery/registration check (not deleted) |
| `suppressed_severe_road_conflict` | **`19`** | `1.39%` | Centroid or `≥ 50%` of footprint directly on carriageway — suppressed from candidate generation |
