# 02 · Polygon Extrusion & Multi-Wing Decomposition Design

**Engine Module:** `scripts/m1_geometry_engine.py` (`triangulate_polygon_2d`, `extrude_polygon_geom`, `decompose_into_wings`)  
**Exported Geometry Registry:** `corrected_compiled/mohali_82a_amity/polygon_extrusion_meshes.json`  
**Visual Preview:** [02_corrected_footprints_multiwing_preview.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/02_corrected_footprints_multiwing_preview.png)

---

## 1. Dual Geometric Representation Strategy

Single-OBB cubes (`Cube × ActorScale3D`) failed on `158` non-rectangular footprints (`IoU < 0.90`), creating `28,255.59 m²` of phantom mass. Phase 2 replaces single-OBB approximation with a **two-layer mathematical representation**:

1. **Exact Polygon Extrusion (`IoU = 1.0000` to corrected footprint):** Produces closed, watertight, manifold 3D roof, floor, and vertical wall meshes for *any* polygon — convex, concave, L/U/T-shaped, courtyard polygon with interior holes, or MultiPolygon. Used for exact urban massing, custom facades, and zero-error footprint containment.
2. **Multi-Wing Rectilinear Decomposition (`mean IoU = 0.9690` across the 158 irregular buildings):** Decomposes concave/stepped polygons into non-overlapping rectangular wings (`W0, W1, ...`) aligned to the building's dominant street orientation. Used by M3 (corridor spines) and M4 (modular interior room layout composition for irregular complexes).

---

## 2. Exact Polygon Extrusion Algorithm

### Pipeline (`extrude_polygon_geom`)
1. **Validation & Winding Normalization:** Input `Polygon` (with arbitrary `interiors` courtyard holes) or `MultiPolygon` is validated (`buffer(0)` if needed). Exterior rings are oriented **CCW** (in local ENU), interior hole rings **CW**.
2. **Hole- & Concavity-Safe 2D Triangulation (`triangulate_polygon_2d`):**
   - Runs Shapely's exact **Constrained Delaunay Triangulation** (`constrained_delaunay_triangles(geom)`), which respects every exterior and hole boundary segment.
   - Filters triangles strictly by `geom.covers(tri.representative_point())`, cleanly discarding triangles in exterior concavities AND inside courtyard holes.
   - Orients every kept triangle CCW in ENU (`X = East, Y = North`), which maps directly to Unreal's upward-facing front-face order when negating Y (`X_UE = 100·x, Y_UE = -100·y`), matching the verified convention in `build_ue_world.py`.
3. **Closed 3D Shell Assembly:**
   - **Roof cap:** Top vertices at `z_top`, CCW triangles (`+Z` normal).
   - **Floor cap:** Bottom vertices at `z_bottom`, reversed CW triangles (`-Z` normal).
   - **Vertical walls:** Two triangles per perimeter edge along every CCW exterior ring (outward-facing exterior facade) AND along every CW interior hole ring (inward-facing courtyard wall!).

### Verified Performance & Accuracy
- **Synthetic Benchmark Proof (`test_01_exact_extrusion_concave_hole_multipolygon`):**
  - Concave L-shape (`200.0 m²`, perimeter `72 m`): triangulated roof area = **`200.000000 m²`**, wall area = **`432.000 m²`**, volume = **`1,200.000 m³`**.
  - Courtyard polygon with interior hole (`30 × 25 m` outer minus `10 × 8 m` courtyard = `670.0 m²`, total perimeter `146 m`): `holes = 1`, roof area = **`670.000000 m²`**, wall area = `146 × 3.1 = 452.600 m²`.
  - MultiPolygon (2 detached parts, 1 with courtyard hole = `280.0 m²`): `parts = 2`, `holes = 1`, roof area = **`280.000000 m²`**.
- **Full Sector 82A Dataset (`n = 1,370` buildings):**
  - **Maximum triangulation area closure error:** **`0.000000 m²`** across all `1,370` buildings!
  - **Total triangle budget:** **`24,288` triangles** for ALL `1,370` buildings (**`21,556` triangles** for the `1,197` candidate-build buildings) — an average of just **`17.7` triangles per building**, easily mobile-safe without Nanite!
  - Even the largest 32-vertex `10,635 m²` complex (`ovt_1f5b8407`) extrudes cleanly in **`124` triangles** with **`IoU = 1.000`**.

---

## 3. Multi-Wing Rectilinear Decomposition Algorithm

### Pipeline (`decompose_into_wings`)
1. Rotate the footprint into its dominant MRR axis frame (`-yaw_enu_deg`).
2. Fast path: if `area / local_bbox_area ≥ 0.96`, emit `1` exact rectangle (`W0`).
3. For concave / L / U / T / stepped polygons:
   - Cluster all exterior and hole vertex X and Y coordinates (`snap_tol = 0.35 m`) to build a clean rectilinear partition grid without micro-slivers.
   - Mark grid cells occupied where `area(poly ∩ cell) / area(cell) ≥ 0.50`.
   - Greedily extract maximal-area contiguous rectangular blocks (`W0, W1, ...`, largest wing first) until all occupied cells are covered (`min_wing_area = 4.0 m²`).
   - Rotate each wing back to world ENU coordinates and compute exact `wing_union_iou = Area(∪W_k ∩ P) / Area(∪W_k ∪ P)`.

### Multi-Wing Distribution Across Sector 82A (`n = 1,370`)

| Wing Count | Buildings | Role in Future Phase 3 Generation |
|---:|---:|---|
| **`1` wing** | `1,130` (`82.5%`) | Clean rectangular archetypes (Kiosks, Houses, PGs, SCOs, Kothis, Apartments, Offices) |
| **`2` wings (L-shape / T-step)** | `175` (`12.8%`) | Two-wing modular composition (primary room wing + return wing joined at stair/lobby knuckle) |
| **`3` wings (U / T / stepped)** | `39` (`2.8%`) | Three-wing modular composition |
| **`4–6` wings** | `18` (`1.3%`) | Multi-wing institutional / commercial complexes |
| **`7–37` wings** | `8` (`0.6%`) | Bespoke macro complexes (e.g., `ovt_1f5b8407` `10,635 m²`, `ovt_595eee7b` `3,632 m²`) — best served by exact polygon extrusion shell + modular facade paneling |

- **Accuracy on the `158` Phase-1 `IoU < 0.90` irregular buildings:** Mean multi-wing union IoU rises to **`0.9690`** (with `ovt_eebedab6` rising from OBB `0.477` to **`1.000`** in 6 wings, `ovt_595eee7b` from `0.490` to **`0.996`**, and `ovt_343c72aa` from `0.598` to **`1.000`** in 4 wings).
- *Note on non-orthogonal diagonal wings:* On the few footprints with angled diagonal wings (`ovt_704a889a`, wing IoU `0.752`; `ovt_f7788427`, wing IoU `0.786`), exact polygon extrusion still delivers **`IoU = 1.000`**, so exact extrusion is always used for the exterior shell while rectilinear wings inform interior zoning.
