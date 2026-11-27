# 00 · Master Plan — Phase 2: Spatial Correction and Architectural Capacity Engine

**Project:** `D:/uegame/amityhorror` (UE 5.3.2)  
**Region:** `mohali_82a_amity` (Sector 82A, Mohali, Punjab — `2,000 × 2,000 m`, `1,370` source footprints)  
**Predecessor:** Phase 1 `SpatialMathematics` Audit (approved)  
**Date:** 2026-11-25  
**Phase Status:** Phase 2 design, isolated spatial correction, mathematical solvers, UE5 read-only validations, and drawings complete — **STOPPED FOR APPROVAL before generating or replacing any Unreal architectural or furniture meshes.**

---

## 1. Mission & Strict Non-Mutation Compliance

Phase 2 resolves the mathematical and geometric foundation issues (`P1–P11`) uncovered in Phase 1 without touching any production map, Blueprint, or asset:

- **`Tricity_Master`:** Untouched (`0` changes across map & `__ExternalActors__`).
- **`WorldData/Raw/` & `WorldData/Compiled/mohali_82a_amity/`:** Untouched (`manifest.json` SHA-256 unchanged: `5c860fdc...3014817`). All corrected candidate geometry lives strictly in `WorldCompiler/design/ArchitectureCapacity/corrected_compiled/mohali_82a_amity/`.
- **Existing Character Assets & Blueprints (`BP_ThirdPersonCharacter`, `SK_Mannequin`, `SKM_Manny`, `SKM_Quinn`):** Untouched. Live UE5 capsule-sweep and camera-clearance validations ran inside a transient unsaved world (`raw/ue_human_validation.json`).
- **`PG_001` Assets & Furniture Meshes:** Audited read-only (`131` UE5 static meshes in `raw/ue_furniture_audit.json`); zero `.uasset` meshes created or modified.

---

## 2. Executive Milestone Summary (M1–M6)

| Milestone | Key Engineering Achievement | Verified Before → After Metric |
|---|---|---|
| **M1 — Geographical Geometry Correction** | Isolated corrected compiler output at `0.001 m` (1 mm) precision with exact CDT polygon extrusion (concave, holes, multipolygons), multi-wing decomposition, symmetric party-wall overlap bisection, polygon road-conflict attribution, and centroid-ownership boundary rules | `158` `IoU < 0.90` boxes → **`0`** shape-extrusion errors (`4` tiny overlap-split trims vs raw); **`28,255.59 m²`** phantom geometry outside source → **`0.10 m²`** (`-99.9996%`); **`144`** box overlaps (`1,778 m²`) & **`74`** source overlaps (`117.5 m²`) → **`0`** overlaps (`0.00 m²`); **`2`** OBB-only road conflicts eliminated; all **`134`** source road overlaps attributed by root cause; `1.212 m²` quantization drift → **`0.043 m²`** max; **`24,288`** total extrusion triangles across all `1,370` buildings |
| **M2 — UE5 Manny & Quinn Human-Scale Standard** | Isolated transient UE5 physics capsule-sweep (`60–100 cm` doors × `0–8 cm` offsets), camera-boom compression (`150–500 cm` rooms), and bone-based limb/reach validation for `SKM_Manny` & `SKM_Quinn` | Canonical capsule: **`r = 34 cm` (`D = 68 cm`), `H = 182 cm`**, mesh bottom `Z = 0` (`0 cm` sole gap; head safely `+1.46 / +1.83 cm` inside capsule). Proved existing `PG_001` `61 cm` bath clear door **blocks all capsules**; established **`80 cm` bath / `85 cm` room / `96 cm` main** clear openings and **`160 cm` indoor / `240 cm` outdoor** camera boom |
| **M3 — Architectural Usable Area Mathematics** | Exact geometric deduction across all `1,370` corrected polygons (inward wall inset, structural column grid, Minkowski stair-core containment, wing-based corridor, utility shafts, partition walls — **zero flat % deductions**) | `G_only` gross `224,718.6 m²` → **`185,781.0 m²` net usable** (`64.56%–90.87%` efficiency range, median `81.31%`). **`1,073`** buildings stair-feasible vs **`297`** proven single-storey-only. Strictly hypothetical multi-floor net usable: `G+1` **`330,331.7 m²`**, `G+2` **`492,254.2 m²`**, `G+3` **`654,176.5 m²`** (`0` verified heights) |
| **M4 — Archetype Size Matrix & Room Capacity Solver** | Discrete unstretched mathematical layouts across all **11 required archetypes** (`22` variants, `stretching_allowed = False`) matched via exact containment & multi-wing decomposition | **`1,048 / 1,370` (`76.5%`)** footprints matched within `45–100%` unstretched fill (`322` micro/bespoke flagged); `257` irregular footprints routed to L/U/T multi-wing solver (`mean wing IoU = 0.969`) |
| **M5 — Furniture & Object Mathematics** | Read-only UE5 audit of **`131`** project meshes across all **12 object categories** + exact 2D Minkowski player-walkability & door-sweep solver | `28` native-ready, `5` uniform-scale, **`23` oversized/mismatched assets flagged** (e.g., `3.81 m` sofa, `2.99 m` bed, `0.95 m` bucket, `0.61 m` bath door). **`10/10`** canonical room templates pass 0-collision, 0-door-block & `r = 0.34 m` continuous walkability |
| **M6 — `PG_001` Mathematical Repair Design** | Audited `PG_001 v1` (proving `0.61 m` impassable bath door, front-room bed/cupboard/wall collisions, `-3.60 m` gate overshoot, street pole coupling) and designed **Detached v2 (`8×14 m`, 13 comfortable beds)** & **Attached Row v2 (`9×16 m`, 18 beds, OTS shaft)** | Gate overshoot `-3.60 m` (`73` conflicts) → **`0.00 m` (`0` conflicts)**; street pole decoupled; bath doors widened to **`0.80 m` clear**; Attached Row v2 opens **`293` clear Sector 82A row lots** (`483` combined detached/attached PG footprint union) |

---

## 3. Document & Registry Index (`WorldCompiler/design/ArchitectureCapacity/`)

### Design Reports (`00`–`12`)
- [01_GEOGRAPHICAL_CORRECTION.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/01_GEOGRAPHICAL_CORRECTION.md) — M1 isolated corrected dataset, quantization fix, boundary policy, before-vs-after metrics
- [02_POLYGON_EXTRUSION_DESIGN.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/02_POLYGON_EXTRUSION_DESIGN.md) — Exact CDT extrusion (concave, holes, multipolygons) & multi-wing decomposition architecture
- [03_CONFLICT_RESOLUTION.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/03_CONFLICT_RESOLUTION.md) — Root-cause attribution of 134 road conflicts, 74→0 source overlaps, and 144→0 box overlaps
- [04_HUMAN_SCALE_STANDARD.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/04_HUMAN_SCALE_STANDARD.md) — M2 UE5 Manny & Quinn canonical capsule, reach, camera, and door/corridor clearance standard
- [05_USABLE_AREA_MATHEMATICS.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/05_USABLE_AREA_MATHEMATICS.md) — M3 exact geometric subtraction formulas, per-band efficiency, and hypothetical floor scenarios
- [06_ARCHETYPE_SIZE_MATRIX.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/06_ARCHETYPE_SIZE_MATRIX.md) — M4 all 11 architectural archetypes, 22 unstretched variants, and corrected-world coverage
- [07_ROOM_CAPACITY_SOLVER.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/07_ROOM_CAPACITY_SOLVER.md) — M4/M5 deterministic room-count, stair-feasibility, and multi-wing wing-assignment solver
- [08_OBJECT_DIMENSION_REGISTRY.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/08_OBJECT_DIMENSION_REGISTRY.md) — M5 canonical object dimensions (12 categories) vs 131 audited UE5 static meshes
- [09_FURNITURE_CAPACITY.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/09_FURNITURE_CAPACITY.md) — M5 room-type object requirements & 2D Minkowski door-sweep / walkability validation
- [10_PG001_CORRECTED_LAYOUT.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/10_PG001_CORRECTED_LAYOUT.md) — M6 `PG_001` v1 defect proof, Detached v2 & Attached Row v2 dimensioned repair plans
- [11_VALIDATION_RESULTS.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/11_VALIDATION_RESULTS.md) — Complete Phase 2 automated test results (`9/9` pass) & cross-milestone verification statistics
- [12_CONTINUATION_STATE.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/12_CONTINUATION_STATE.md) — Approval gate, complete file manifest, reproducibility commands, and Phase 3 roadmap

### Machine-Readable Outputs & Visuals
- Corrected compiler output (`corrected_compiled/mohali_82a_amity/`): `corrected_buildings.json`, `corrected_manifest.json`, `polygon_extrusion_meshes.json`, `conflict_resolution_registry.json`
- Capacity & archetype registries: `usable_area_registry.csv`, `usable_area_summary.json`, `archetype_size_matrix.json`, `room_capacity_registry.json`, `object_dimension_registry.json`, `furniture_capacity_registry.json`, `pg_001_repair_design.json`
- Visualizations (`visualizations/`): `01_before_after_geographical_map.png` through `07_pg001_before_after_site_and_floorplans.png`
