# 11 · Phase 2 Validation Results & Quantitative Closure

**Automated Test Suite:** [test_phase2_capacity.py](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/tests/test_phase2_capacity.py) (`9/9` PASS)  
**Phase 1 Regression Suite:** [test_spatial_mathematics.py](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/tests/test_spatial_mathematics.py) (`16/16` PASS)  
**Live UE 5.3.2 Audits:** [ue_human_validation.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/raw/ue_human_validation.json) & [ue_furniture_audit.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/raw/ue_furniture_audit.json)

---

## 1. Automated Verification Test Suite Scorecard

Every Phase 2 mathematical calculation, geometric invariant, UE5 live measurement, and non-mutation guard is verified by automated unit tests executed with `WorldCompiler/.venv/Scripts/python.exe`:

| Test ID | Milestone | Verified Invariant & Quantitative Assertion | Status |
|---|---|---|---|
| `test_01_exact_extrusion_concave_hole_multipolygon` | **M1** | Synthetic concave L-shape (`200 m²`, wall `432 m²`, vol `1,200 m³`), courtyard-hole polygon (`670 m²`, 1 hole, wall `452.6 m²`), and 2-part MultiPolygon with hole (`280 m²`) achieve `area_closure_error < 1e-6 m²`. | **PASS** |
| `test_02_multiwing_decomposition_synthetic_and_real` | **M1** | Synthetic L-shape decomposes into `2` exact wings (`IoU = 1.0000`); all `158` irregular Sector 82A buildings achieve mean wing-union **`IoU = 0.9690`** (`> 0.95`). | **PASS** |
| `test_03_m1_corrected_world_integrity_and_zero_overlaps` | **M1** | All `1,370` stable IDs preserved (`0` deletions); `0.001 m` quantization max drift **`0.0428 m²`** (`< 0.08 m²`); geometry outside source **`0.1043 m²`** (`< 0.5 m²`); max CDT closure error **`0.000000 m²`**; independent `STRtree` pairwise re-check confirms **`0` overlapping pairs (`> 0.01 m²`)**; `2` OBB-only road conflicts eliminated; `19/19` boundary crossings kept whole with centroid in `[-1000, 1000]`. | **PASS** |
| `test_04_m2_manny_quinn_standard_and_ue5_sweeps` | **M2** | Both `SKM_Manny` (`180.54 cm`) and `SKM_Quinn` (`180.17 cm`) have `0.0 cm` sole gap, `> 1.0 cm` head clearance inside `182 cm` capsule, `> 195 cm` overhead comfort reach; UE5 sweeps confirm `60 cm` blocks, `80 cm` passes `±5 cm`, `85 cm` passes `±8 cm`, `180 cm` height blocks, `185 cm` height passes. | **PASS** |
| `test_05_m3_usable_area_conservation_and_non_flat_deduction` | **M3** | All `1,370` buildings checked: `height_verified == False` (`0` verified heights); exact conservation `ext_wall + interior_gross == gross` (`±0.02 m²`) and `cols + corr + util + int_walls + usable == interior_gross` (`±0.05 m²`); all `297` stair-infeasible buildings have blank multi-floor totals; efficiency range **`64.56%–90.87%`** (`26.31 pp` spread — proves non-flat geometric deduction). | **PASS** |
| `test_06_m4_archetype_matrix_complete_no_stretching` | **M4** | All `11` required archetype families present; `stretching_allowed == False`; `unreal_meshes_generated == False`; **`1,048 / 1,370` (`76.5%`)** footprints matched (`> 900`). | **PASS** |
| `test_07_m5_furniture_categories_and_room_walkability` | **M5** | All `12` required object categories populated (`45` items, `131` UE5 meshes audited); **`10 / 10`** canonical room templates pass with `0` collisions, `0` wall clips, `0` door-width failures, and `player_access_r34_pass == True`. | **PASS** |
| `test_08_m6_pg001_repair_design` | **M6** | `pg_001_assets_modified == False`; `PG_001 v1` front-room and bath failures reproduced (`0.61 m` bath door); Detached v2 achieves `0.00 m` gate overshoot, `0` gate-track conflicts, `0.80 m` bath / `0.85 m` room doors; Attached Row v2 achieves `0.00 m` lateral overhang and fits **`293`** clear candidate-build lots (`> 250`). | **PASS** |
| `test_09_production_compiled_data_untouched` | **Guard** | `isolated_output == True`, `production_files_modified == False`, and production `WorldData/Compiled/mohali_82a_amity/manifest.json` retains exact Phase 1 SHA-256 `5c860fdc68dac5076b97c3bbba90af47f0a71dfdd58415cd5127130f63014817`. | **PASS** |

---

## 2. M1 Before-vs-After Geographical Correction Closure

| Phase 1 Problem / Metric | Before (Phase 1 `Tricity_Master`) | After (M1 Isolated Candidate) | Net Change / Resolution |
|---|---|---|---|
| Total source footprints preserved | `1,370` | **`1,370`** | `0` blind deletions; 100% stable IDs kept |
| Stored vertex quantization precision | `0.01 m` (max drift `1.212 m²`) | **`0.001 m` (max drift `0.0428 m²`)** | **`-96.5%`** max drift |
| Buildings with `IoU < 0.90` vs source | `158` (box extrusion error) | **`0`** extrusion errors (`4` tiny overlap-split sheds vs raw) | **`-100%`** shape extrusion distortion |
| Geometry outside source footprint | `28,255.59 m²` | **`0.1043 m²`** | **`-99.9996%`** phantom extrusion |
| CDT extrusion roof-vs-footprint error | N/A (OBB cube proxy) | **`0.000000 m²`** max across `1,370` | Exact closed manifold prisms (`24,288` tris total; `21,556` candidate-build) |
| Source building overlaps (`> 0.01 m²`) | `74` pairs (`117.52 m²`) | **`0` pairs (`0.0000 m²`)** | Resolved via `75` symmetric party-wall splits |
| Generated UE building overlaps | `144` pairs (`1,778.17 m²`) | **`0` pairs (`0.0000 m²`)** | **`-100%`** overlap elimination |
| Road conflicts audited (polygon test) | `102` UE box overlaps (`134` raw source) | `2` OBB-only **eliminated**; `134` root-cause attributed (`100%` on estimated road widths) | `1,150` clean + `47` width-review + `53` quarantined + `19` suppressed + `101` landmark-excluded |
| Region-boundary crossings (`±1,000 m`) | `19` clipped/ambiguous | **`19` preserved whole** | Deterministic centroid-ownership rule |
| Mean multi-wing IoU (`158` irregulars) | `0.731` (single OBB) | **`0.9690`** (rectilinear wing union) | **`+0.238`** fidelity gain |

---

## 3. M2 Live Unreal Engine 5.3.2 Physics & Camera Validation

Executed inside UE `5.3.2-29314046+++UE5+Release-5.3` using transient level actors (zero saved assets):

### 3.1 Live `capsule_trace_single` Door Width & Height Sweeps (`canonical_r34_h182`)

| Clear Door Width | `0 cm` Center | `±2 cm` Offset | `±5 cm` Offset | `±8 cm` Offset | Architectural Classification |
|---|---|---|---|---|---|
| `60 cm` (`PG_001 v1` bath = `61 cm`) | **BLOCK** | **BLOCK** | **BLOCK** | **BLOCK** | **IMPASSABLE** |
| `65 cm` | **BLOCK** | **BLOCK** | **BLOCK** | **BLOCK** | **IMPASSABLE** |
| `70 cm` | PASS | **BLOCK** | **BLOCK** | **BLOCK** | Unusable (zero margin) |
| `75 cm` (`PG_001 v1` room = `76 cm`) | PASS | PASS | **BLOCK** | **BLOCK** | Marginal (snags in play) |
| **`80 cm`** | **PASS** | **PASS** | **PASS** | BLOCK | **Canonical Bathroom Minimum** |
| **`85 cm`** | **PASS** | **PASS** | **PASS** | **PASS** | **Canonical Bedroom / Room Standard** |
| **`90–100 cm`** (`96 cm` main) | **PASS** | **PASS** | **PASS** | **PASS** | **Canonical Main Entry / Accessible** |

- **Clear Door Height Sweep (`canonical_r34_h182`):** `175 cm` = BLOCK, `180 cm` = BLOCK, `182 cm` = BLOCK, **`185–210 cm` = PASS** → Standard doors locked to **`2.02–2.10 m`** clear height (`+20–28 cm` margin).

### 3.2 Live `sphere_trace_single` Third-Person Camera Boom Compression (`probe r = 12 cm`)

| Room Depth (Center Player) | Legacy `208.1 cm` Boom | **Canonical Indoor `160 cm` Boom** | Canonical Outdoor `240 cm` Boom |
|---|---|---|---|
| `200 cm` (small bath) | `88 cm` (`42.3%` ratio) | `88 cm` (`55.0%` ratio) | `88 cm` (`36.7%`) |
| `290 cm` (`PG_001` width) | `133 cm` (`63.9%` ratio) | **`133 cm` (`83.1%` ratio)** | `133 cm` (`55.4%`) |
| `360 cm` (bedroom) | `168 cm` (`80.7%` compressed) | **`160 cm` (`100.0%` — UNCOMPRESSED)** | `168 cm` (`70.0%`) |
| `400 cm` (PG length) | `188 cm` (`90.3%` compressed) | **`160 cm` (`100.0%` — UNCOMPRESSED)** | `188 cm` (`78.3%`) |
| `450–500 cm` (living/mess) | `208.1 cm` (`100%`) | **`160 cm` (`100.0%` — UNCOMPRESSED)** | `213–238 cm` (`88.7–99.2%`) |

---

## 4. M3 Usable Area Conservation & M4 Archetype Coverage

- **Exact Geometric Area Conservation (`n = 1,370` ground floor):**
  - Gross Footprint: **`224,718.6 m²`** (`2,418,850.9 sq ft` / `268,761.2 sq yd`)
  - External Walls (`0.23 m` masonry / `0.15 m` micro-kiosk inset): `13,597.5 m²` (`6.05%`)
  - Interior Gross: `211,121.1 m²` (`13,597.5 + 211,121.1 = 224,718.6 m²` — **exact closure**)
  - Interior Deductions: Columns `1,342.9 m²` + Corridors `13,970.8 m²` + Utilities `3,553.5 m²` + Internal Partitions `6,472.9 m²` = `25,340.1 m²`
  - **Net Usable Area (`G_only`):** **`185,781.0 m²`** (`1,999,730 sq ft`, aggregate efficiency `82.67%`; individual building range **`64.56%–90.87%`**, median `81.31%`)
- **Stair-Core Minkowski Feasibility:** **`1,073`** multi-storey feasible (`≥ 18.0 m²` interior + inscribed `2.4 × 4.2 m` / compact `1.9 × 3.2 m` shaft), **`297`** strictly single-storey only.
- **Strictly Hypothetical Multi-Floor Scenarios (`0` verified heights):** `G+1` **`330,331.7 m²`** (`75.19%`), `G+2` **`492,254.2 m²`** (`74.70%`), `G+3` **`654,176.5 m²`** (`74.45%`).
- **M4 Unstretched Archetype Match Rate:** **`1,048 / 1,370` (`76.5%`)** matched across `11` families (`22` discrete variants, `0` stretched meshes); remaining `322` (`23.5%`) flagged as micro sheds (`< 15 m²`) or bespoke institutional footprints.

---

## 5. M5 Furniture Audit & 10/10 Canonical Room Walkability Validation

- **UE5 Project Asset Audit:** `131` static meshes inspected across `9` packs and mapped to `45` canonical objects in `12` categories:
  - **`28`** `READY_NATIVE_SCALE` | **`5`** `UNIFORM_SCALE_REQUIRED` | **`23`** `OVERSIZED_OR_PROPORTION_MISMATCH_REPLACE_RECOMMENDED`
- **2D Minkowski Walkability & Door-Sweep Scorecard (`10 / 10` PASS):**

| Room Template | Clear Dims (m) | Area (m²) | Furniture % | Walkable `r = 0.34 m` (m²) | Comfort `r = 0.38 m` (m²) | Collisions / Clips | `r = 0.34` Access | `r = 0.38` Comfort | Verdict |
|---|---|---:|---:|---:|---:|:---:|:---:|:---:|:---:|
| `PG_Single_Bedroom_11.7m2` | `2.93 × 4.00` | `11.72` | `30.3%` | `3.285` | `2.895` | `0 / 0` | PASS | PASS | **PASS** |
| `PG_Double_Bedroom_13.7m2` | `2.93 × 4.67` | `13.68` | `45.5%` | `1.310` | `0.885` | `0 / 0` | PASS | PASS | **PASS** |
| `PG_Attached_Double_Bedroom_15.5m2` | `3.45 × 4.50` | `15.53` | `40.6%` | `2.781` | `2.372` | `0 / 0` | PASS | PASS | **PASS** |
| `Residential_Queen_Bedroom_14.4m2` | `3.60 × 4.00` | `14.40` | `37.1%` | `2.492` | `1.752` | `0 / 0` | PASS | Tight* | **PASS** |
| `Bathroom_Common_6.6m2` | `2.93 × 2.25` | `6.59` | `9.1%` | `2.488` | `2.189` | `0 / 0` | PASS | PASS | **PASS** |
| `Bathroom_Attached_3.6m2` | `1.60 × 2.25` | `3.60` | `16.6%` | `0.605` | `0.440` | `0 / 0` | PASS | PASS | **PASS** |
| `Kitchen_PG_13.7m2` | `2.93 × 4.67` | `13.68` | `35.4%` | `3.971` | `3.559` | `0 / 0` | PASS | PASS | **PASS** |
| `Living_Room_18.9m2` | `4.20 × 4.50` | `18.90` | `22.9%` | `5.613` | `4.761` | `0 / 0` | PASS | PASS | **PASS** |
| `Dining_Mess_20.7m2` | `4.47 × 4.64` | `20.74` | `17.9%` | `6.539` | `5.252` | `0 / 0` | PASS | PASS | **PASS** |
| `Owner_Office_11.7m2` | `2.93 × 4.00` | `11.72` | `19.8%` | `2.106` | `1.158` | `0 / 0` | PASS | PASS | **PASS** |

*\*Note: `Residential_Queen_Bedroom_14.4m2` passes canonical `r = 0.34 m` Manny/Quinn clearance to every target (`0.72–0.75 m` bed-side aisles); `r = 0.38 m` (`0.76 m`) flags a 2 cm comfort pinch on the far bed side.*

---

## 6. Production Non-Mutation Verification

| Protected Asset / Directory | Verification Method | Status |
|---|---|---|
| `WorldData/Compiled/mohali_82a_amity/manifest.json` | SHA-256 verified against Phase 1 hash `5c860fdc68dac5076b97c3bbba90af47f0a71dfdd58415cd5127130f63014817` | **UNMODIFIED** |
| `WorldData/Raw/` | Read-only reads only | **UNMODIFIED** |
| `Content/Maps/Tricity_Master` & `__ExternalActors__` | Zero Unreal save calls; UE5 script ran exclusively on transient world | **UNMODIFIED** |
| `Content/Tricity_UT/Buildings/PG/` (`PG_001`) | Read-only static-mesh bounds audit only | **UNMODIFIED** |
| `Content/Characters/Mannequins/` & `BP_ThirdPersonCharacter` | Read-only skeleton/capsule inspection only | **UNMODIFIED** |
| Terrain, RoadV2 meshes, vehicles, multiplayer worktrees | Untouched | **UNMODIFIED** |
