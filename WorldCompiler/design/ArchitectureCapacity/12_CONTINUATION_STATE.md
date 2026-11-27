# 12 · Phase 2 Continuation State & Phase 3 Approval Gate

**Project:** `D:/uegame/amityhorror` (UE 5.3.2, region `mohali_82a_amity`)  
**Phase 1 Status:** COMPLETED & APPROVED (`WorldCompiler/design/SpatialMathematics/`, `16/16` tests passing)  
**Phase 2 Status:** **COMPLETED (`M1–M6`, `9/9` tests passing) — STOPPED FOR USER APPROVAL BEFORE GENERATING OR REPLACING ANY UNREAL MESHES OR BLUEPRINTS.**

---

## 1. Complete Phase 2 Deliverable Manifest

All Phase 2 artifacts are isolated under `WorldCompiler/design/ArchitectureCapacity/`:

### 1.1 Markdown Engineering Reports (`13 / 13`)
1. [00_MASTER_PLAN.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/00_MASTER_PLAN.md)
2. [01_GEOGRAPHICAL_CORRECTION.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/01_GEOGRAPHICAL_CORRECTION.md)
3. [02_POLYGON_EXTRUSION_DESIGN.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/02_POLYGON_EXTRUSION_DESIGN.md)
4. [03_CONFLICT_RESOLUTION.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/03_CONFLICT_RESOLUTION.md)
5. [04_HUMAN_SCALE_STANDARD.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/04_HUMAN_SCALE_STANDARD.md)
6. [05_USABLE_AREA_MATHEMATICS.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/05_USABLE_AREA_MATHEMATICS.md)
7. [06_ARCHETYPE_SIZE_MATRIX.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/06_ARCHETYPE_SIZE_MATRIX.md)
8. [07_ROOM_CAPACITY_SOLVER.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/07_ROOM_CAPACITY_SOLVER.md)
9. [08_OBJECT_DIMENSION_REGISTRY.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/08_OBJECT_DIMENSION_REGISTRY.md)
10. [09_FURNITURE_CAPACITY.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/09_FURNITURE_CAPACITY.md)
11. [10_PG001_CORRECTED_LAYOUT.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/10_PG001_CORRECTED_LAYOUT.md)
12. [11_VALIDATION_RESULTS.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/11_VALIDATION_RESULTS.md)
13. [12_CONTINUATION_STATE.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/12_CONTINUATION_STATE.md)

### 1.2 Isolated M1 Corrected Compiler Output (`corrected_compiled/mohali_82a_amity/`)
- [corrected_buildings.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/corrected_compiled/mohali_82a_amity/corrected_buildings.json) — `1,370` buildings with stable IDs, untouched raw polygons, `0.001 m` corrected footprints, holes, wings, and road/build dispositions (`SHA-256: 4287efa3...346b9eb8`)
- [corrected_manifest.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/corrected_compiled/mohali_82a_amity/corrected_manifest.json) — Summary KPIs and before-vs-after error metrics
- [polygon_extrusion_meshes.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/corrected_compiled/mohali_82a_amity/polygon_extrusion_meshes.json) — Closed CDT prism triangle-mesh specifications (`24,288` tris all / `21,556` candidate-build; `0.000000 m²` closure error)
- [conflict_resolution_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/corrected_compiled/mohali_82a_amity/conflict_resolution_registry.json) — Root-cause attribution for all `136` road conflicts, `75` overlap splits, and `19` region-boundary crossings

### 1.3 Capacity, Archetype, Object, Furniture & `PG_001` Registries
- [usable_area_registry.csv](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/usable_area_registry.csv) — Per-building geometric deductions across all `1,370` footprints
- [usable_area_summary.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/usable_area_summary.json) — Aggregate ground-only & hypothetical `G+1/G+2/G+3` area breakdowns
- [archetype_size_matrix.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/archetype_size_matrix.json) — `11` archetype families, `22` unstretched variants, Sector 82A fit counts
- [room_capacity_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/room_capacity_registry.json) — Per-building feasible archetypes, room counts, and multi-wing schedules
- [object_dimension_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/object_dimension_registry.json) — `12` categories, `45` canonical items cross-referenced to `131` UE5 static meshes
- [furniture_capacity_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/furniture_capacity_registry.json) — `10/10` passing room-template walkability & door-sweep geometries
- [pg_001_repair_design.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/pg_001_repair_design.json) — `PG_001 v1` defect audit, street-separation spec, Detached v2 & Attached Row v2 plans
- Raw UE5 audits: [ue_furniture_audit.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/raw/ue_furniture_audit.json), [ue_human_validation.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/raw/ue_human_validation.json)

### 1.4 Visualizations (`7 / 7`)
1. [01_before_after_geographical_map.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/01_before_after_geographical_map.png)
2. [02_corrected_footprints_multiwing_preview.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/02_corrected_footprints_multiwing_preview.png)
3. [03_conflict_resolution_before_after.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/03_conflict_resolution_before_after.png)
4. [04_usable_area_efficiency_charts.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/04_usable_area_efficiency_charts.png)
5. [05_human_scale_manny_quinn_validation.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/05_human_scale_manny_quinn_validation.png)
6. [06_furniture_clearance_room_plans.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/06_furniture_clearance_room_plans.png)
7. [07_pg001_before_after_site_and_floorplans.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/07_pg001_before_after_site_and_floorplans.png)

### 1.5 Reproducible Scripts & Automated Tests
- [ue_phase2_audit.py](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/scripts/ue_phase2_audit.py) — Headless UE 5.3.2 mesh & Manny/Quinn live physics audit (transient world)
- [m1_geometry_engine.py](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/scripts/m1_geometry_engine.py) — M1 spatial correction, CDT extrusion, wing decomposition & conflict attribution
- [m3_m4_capacity_engine.py](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/scripts/m3_m4_capacity_engine.py) — M3 exact geometric area subtraction & M4 archetype solver
- [m5_m6_furniture_pg001.py](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/scripts/m5_m6_furniture_pg001.py) — M5 furniture/room walkability validator & M6 `PG_001` repair solver
- [make_phase2_visuals.py](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/scripts/make_phase2_visuals.py) — Generates all 7 publication figures
- [test_phase2_capacity.py](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/tests/test_phase2_capacity.py) — `9`-test Phase 2 verification suite

---

## 2. Exact Reproducibility Commands

Run from `d:\uegame\amityhorror\WorldCompiler`:

```powershell
# 1. Re-run Phase 2 mathematical engines (reads raw/ue_*.json, writes isolated outputs)
.\.venv\Scripts\python.exe design\ArchitectureCapacity\scripts\m1_geometry_engine.py
.\.venv\Scripts\python.exe design\ArchitectureCapacity\scripts\m3_m4_capacity_engine.py
.\.venv\Scripts\python.exe design\ArchitectureCapacity\scripts\m5_m6_furniture_pg001.py
.\.venv\Scripts\python.exe design\ArchitectureCapacity\scripts\make_phase2_visuals.py

# 2. Run both Phase 1 (16 tests) and Phase 2 (9 tests) automated suites
.\.venv\Scripts\python.exe -m unittest discover -s design\SpatialMathematics\tests -v
.\.venv\Scripts\python.exe -m unittest discover -s design\ArchitectureCapacity\tests -v
```

*(To refresh the read-only UE5 audits, run `UnrealEditor-Cmd.exe D:\uegame\amityhorror\amityhorror.uproject -ExecutePythonScript=D:\uegame\amityhorror\WorldCompiler\design\ArchitectureCapacity\scripts\ue_phase2_audit.py -unattended -nop4 -nosplash`.)*

---

## 3. Decisions Required at Approval Gate (Before Phase 3 Execution)

No production Unreal assets, maps, or compiler data will be generated or replaced until you approve the following Phase 3 decisions:

1. **M1 Compiler Promotion & Polygon Extrusion Mesh Generation:**
   - Approve integrating `0.001 m` precision, symmetric overlap splitting, polygon road-conflict attribution, and exact CDT polygon extrusion into `WorldCompiler` (replacing the 1,197 candidate-build OBB boxes on an isolated test level first before touching `Tricity_Master`).
   - Confirm how to handle the `53` `quarantined_pending_alignment_survey` and `19` `suppressed_severe_road_conflict` footprints (keep quarantined until aerial/survey verification vs. apply road-width recalibration).
2. **M2 Character Standard Rollout (`SKM_Manny` / `SKM_Quinn`):**
   - Approve creating an isolated test Blueprint (`BP_TricityHumanStandard_Manny` / `Quinn` with `r = 34 cm`, `H = 182 cm`, `160 cm` indoor / `240 cm` outdoor boom, `Z = 145 cm` pivot) in a dedicated test level while leaving production `BP_ThirdPersonCharacter` untouched until playtested.
3. **M6 `PG_001` Rebuild Scope:**
   - Confirm **`PG_001_Detached_v2` Option A1 (`13` comfortable beds)** vs Option A2 (`17` max-density beds) for rebuilding the detached PG asset.
   - Approve creating the companion **`PG_001_Attached_Row_v2` (`9 × 16 m`, `18` beds, OTS shaft, zero side overhang)** kit to cover Sector 82A's `293` clear attached-row lots.
   - Approve separating `SM_PG_ElectricPole` and verge apron from `SM_PG001_Site` into `StreetInfrastructure_CorridorLayer` / `RoadV2_VergeLayer`.
4. **M5 Furniture Mesh Remediation (`23` Flagged Assets):**
   - Approve authoring/importing properly scaled replacements for the `23` oversized/mismatched assets (e.g., `SM_Modern_Sofa_1`, `SM_Modern_Bed_1/2`, `SM_Modern_Cupboard`, `SM_Bathtub`, `SM_Bucket`, `SM_PG_DoorLeaf_pvc_075x210`) and applying standardized scale wrappers to the `5` uniform-scale assets.
5. **Phase 3 Rollout Strategy (Strict Safety Order):**
   - **Step 3A:** Isolated test level (`L_ArchitectureCapacity_Test`) — verify `BP_TricityHumanStandard_Manny/Quinn`, `PG_001_Detached_v2`, `PG_001_Attached_Row_v2`, and canonical room/furniture kits in PIE.
   - **Step 3B:** Isolated `mohali_82a_amity` corrected-massing preview level — spawn CDT exact polygon extrusions (`1,197` candidate-build footprints, `21,556` triangles) and visually verify zero overlaps and zero phantom geometry.
   - **Step 3C:** Only after explicit sign-off on 3A & 3B, promote validated architecture into `Tricity_Master` without disrupting terrain, roads, vehicles, or multiplayer worktrees.
