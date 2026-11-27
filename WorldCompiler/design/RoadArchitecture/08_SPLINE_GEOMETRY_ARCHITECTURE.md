# 08 — Spline Generation and Geometry Engine (R7)

**Machine-Readable Policy:** [`spline_placement_policy.json`](spline_placement_policy.json)

---

## 1. Evaluation of UE 5.3.2 Road Geometry Approaches

| Technology | Verdict for Tricity (~366–400 km²) | Engineering Evidence & Tradeoffs |
|---|---|---|
| **Offline Python Stabilized 3D Builder → Merged `UStaticMesh` (`252 m` chunks)** | **PRIMARY — Carriageways, Kerbs, Pavements, Markings, Junctions, Bridges** | Proven in `SukhnaLake_Realism` (`160.9 FPS` uncapped, `0` buried verts, `0` shader hitches, `0.0 m` junction seams). Full control over lateral twin-boulevard coupling (`<=2.5%`), roundabout planarization (`<=2.0%`), C1 cross-section transitions, exact Chaos `ComplexAsSimple` collision, and deterministic SHA-256 diffing. |
| **`USplineMeshComponent`** | **REJECT for Global Road Network** | Creates one scene component + draw call + per-segment deformed collision body per 10–30 m span (~30,000+ components for 400 km²), bloats `AddToWorld` cell spikes, and breaks seamless multi-leg junction polygons. Acceptable *only* for isolated artist-tweaked Hero/Q7 bridge railings or manual overrides. |
| **`USplineComponent` (Per-Lane Actors)** | **DEPRECATE IMMEDIATELY** | Legacy `Tricity_Master` spawned **`1,400` individual `USplineComponent` actors** for `4 km²` alone, driving `2,311+` draw calls and `35–45 ms` WP registration spikes. Replace with compact serialized `lanes_3d` / `ZoneGraph` data assets! |
| **UE `Landscape Splines`** | **REJECT for Primary Roads** | Mutates `ALandscape` edit layers dynamically (incompatible with our proven `bEnableEditLayers=False` single-permutation landscape invariant and offline deterministic `uint16` heightmap seam parity with dedicated server). |
| **`UHierarchicalInstancedStaticMeshComponent` (HISM)** | **PRIMARY — ALL Rigid Roadside Infrastructure & Vegetation** | Proven in `SukhnaLake_Realism` (`42,848` vegetation + `3,861` street props at `5.53 ms` GPU). Zero spline deformation distortion; automatic per-instance LOD & culling; grouped per `252 m` cell. |
| **UE 5.3 Experimental `PCG`** | **SECONDARY / OPTIONAL — Micro Verge Detail Only** | Installed in UE 5.3.2 (`Plugins/Experimental/PCG`), useful at editor-time for subtle organic verge weeds/gravel scatter *inside* pre-graded buffers, but NEVER owns road topology, widths, collision, or deterministic cross-tile portals. |

---

## 2. Unified Stabilized Geometry Engine Architecture (`tricity/road_solver_v3.py`)

Phase 4B consolidates the currently fragmented `road_geometry.py`, `roads_3d.py`, and `design/SukhnaStabilization/scripts/compile_sukhna_stab.py` into **one canonical offline Python builder** (`tricity/road_solver_v3.py`):

1. **Bare-Earth Reference DEM (`build_road_ref_dem`):** Preserves the proven `sigma=20 m` DSM canopy/roof filter on urban slopes `<8°`, blending smoothly back to raw GLO-30 DEM on Shivalik hills `>16°` and lake shorelines `<26 m`.
2. **Restored Bridge, Flyover & Retaining-Wall Solver:** Re-integrates `roads_3d.py`'s `bridge_deck`, `bridge_parapet`, `bridge_pier`, `approach_ramp (24 m)`, and `retaining_wall (drop > 1.8 m)` layers directly into the stabilized constraint solver (removing the temporary `bridges = []` stub in `compile_sukhna_stab.py:637`) so the `17.31 km` Amity→Sukhna corridor crosses *N-Choe*, *Sukhna Choe*, *Ghaggar*, and grade-separated interchanges cleanly.
3. **Local Steep Stub Fix:** Adds local endpoint relaxation weight + short-edge subdivision when two nearby nodes have steep DEM delta (eliminating the `15.7%` Sector 82A and `42.9%` Sukhna hillside local stub outliers while strictly keeping arterials `<=6.0%` and roundabouts `<=3.5%`).
4. **Curvature-Adaptive Sampling (Replaces Fixed `3.0 m` / `4.0 m` Steps):**
   - Straight tangent runs ($\kappa < 0.001\text{ m}^{-1}$): up to **`12.0 m`** vertex spacing (cuts straight highway triangle count by `~65%`!).
   - Moderate curves: **`3.5 m`** spacing.
   - Tight urban turns & roundabouts ($\kappa > 0.02\text{ m}^{-1}$): **`1.25 m`** spacing, capped by max chord sagitta error $\le \mathbf{0.03\text{ m}}$.
   - **Strict Topology Protection:** Every junction node (`deg >= 3`) and every `1,008 m` macro-tile boundary portal `(x, y, z, yaw)` is **hard-pinned**—smoothing NEVER shifts intersection connectivity or breaks cross-tile seams (`0.0000 m` seam invariant).
5. **Cumulative Chainage Engine ($s$):** Every vertex carries cumulative distance $s$ from the road's stable start node, driving:
   - World-space UV continuity across curved carriageways and `252 m` chunk boundaries.
   - Exact non-stretched lane markings (`3.0 m` dash / `4.5 m` gap).
   - Individual rigid prop placement (lamps, signs, bollards, trees) sampled at discrete chainage stations $s_i$ with upright world-Z alignment (`Pitch=0, Roll=0` for poles/trees; terrain-tangent alignment for low curbs/drains/barriers).

---

## 3. Collision & Surface Normals Guarantees

- **Smooth Vertex Normals:** Computed analytically from local cross-section tangent $\mathbf{T}(s)$ and crossfall-tilted binormal $\mathbf{B}(s)$ across `252 m` tile cuts so chunk seams are 100% invisible under specular wet asphalt lighting (`MPC_TricityEnvironment`).
- **Mandatory UE 5.3 Chaos Cook Sequence:** Every `252 m` collision mesh (`asphalt + beveled_kerb + pavement + bridge_deck`) undergoes the verified `enable_section_collision(sm, False, 0, 0) -> True` pass; `marking`, `visual_skirt`, and `footpath` strictly keep `NO_COLLISION`.
