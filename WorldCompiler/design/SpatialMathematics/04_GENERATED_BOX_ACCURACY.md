# 04 · Generated Building Box Accuracy

**Machine-Readable Source:** [building_box_accuracy.csv](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/building_box_accuracy.csv)  
**Visualizations:** [02_generated_boxes.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/02_generated_boxes.png), [03_footprint_box_discrepancy.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/03_footprint_box_discrepancy.png)

---

## 1. Methodology: Projected Ground Footprint vs World AABB

For every one of the **`1,250`** generated `TRC_Bldg_*` `StaticMeshActor` instances dumped read-only from `/Game/Tricity_UT/MasterWorld/Tricity_Master`, the actual projected ground footprint was reconstructed directly from its live Unreal transform (`ActorLocation`, `ActorRotation.Yaw`, `ActorScale3D`, and `/Engine/BasicShapes/Cube.Cube` local bounds `±50 uu`) and mapped back to local ENU metres (`spatial_lib.unreal_box_ground_footprint`).

### Why World-Axis Bounding Boxes (`world_aabb`) Must Never Be Used Alone
Because Sector 82A's streets sit at `~32°–35°` to cardinal axes, rotating a building box inflates its axis-aligned `world_aabb` footprint dramatically:
- Median `world_aabb_area / true_box_area` = **`2.006×`** (`P10 = 1.76×`, `P90 = 2.38×`, **max = `6.077×`**!).
- All accuracy metrics below therefore compare the **true rotated projected box polygon** against the **true geographical footprint polygon**.

---

## 2. Pipeline Fidelity Check (Compiler OBB → Unreal Actor)

Comparing every Unreal actor's actual transform against the compiled `buildings.json["obb"]` record:
- Maximum translation error (`dx`, `dy`): **`0.0000 m`**
- Maximum scale error (`length`, `width`, `height`): **`0.0000 m`**
- Maximum rotation error (`yaw`, `pitch`, `roll`): **`0.0000°`**
- Foundation elevation (`foundation_z_m`): **`0.0000 m`** for all `1,250` actors (flat plane).
- Actor scale ranges: `Scale.X` (length) `3.24` to `282.74` (median `11.75`); `Scale.Y` (width) `2.14` to `65.23` (median `7.13`); `Scale.Z` (height) exclusively discrete seeded values `3.2` (`626` actors), `6.4` (`317` actors), and `9.6` (`307` actors).

**Conclusion:** `build_ue_world.py` executes the OBB-to-Unreal transform with **zero implementation bug**. Every footprint-to-box discrepancy reported below comes purely from **approximating non-rectangular geographical polygons with a single Minimum Rotated Bounding Box (Cube)**.

---

## 3. Aggregate Accuracy Metrics (`n = 1,250` Built Boxes)

| Metric | Value | Notes |
|---|---:|---|
| **Total Source Footprint Area (1,250 represented)** | `205,853.84 m²` | Sum of actual geographical polygons |
| **Total Generated Unreal Box Area** | `234,053.73 m²` | **`+28,199.89 m²` (`+13.70%` net over-representation!)** |
| **Total Generated Geometry OUTSIDE Source Footprint** | **`28,255.59 m²`** | Equivalent to **`2.83 ha`** of phantom building mass spilling into courtyards, setbacks, alleys & roads |
| **Total Source Footprint Area UNREPRESENTED by Box** | **`55.70 m²`** | Tiny rounding/quantization sliver (`0.027%` of source area) |
| **Mean / Median IoU** | `0.967` / `0.997` | Skewed: 82.4% of footprints are clean rectangles, while 12.6% are severely distorted |
| **Minimum IoU** | **`0.477`** | Over half the generated box is empty air outside the real building |
| **Area Over-Expansion (`area_pct_diff`)** | Median `+0.19%` · P90 `+16.28%` · P95 `+25.06%` · Max **`+109.59%`** | Mean `+4.06%` |
| **Centroid Position Error** | Median `0.005 m` · P90 `0.852 m` · P95 `1.439 m` · Max **`15.430 m`** | Mean `0.245 m` (non-symmetric L/U shapes shift OBB centre away from polygon centroid) |
| **Orientation Error (long axis vs MRR)** | Median `0.013°` · P95 `0.058°` · Max **`0.233°`** | Sub-degree match (from 0.001° yaw rounding + vertex rounding) |

### Accuracy Classification Tiers (`n = 1,250`)

| Status Tier | IoU Criterion | Building Count | Share of Built | Future Action Needed |
|---|---|---:|---:|---|
| **Accurate** | `IoU ≥ 0.95` | `1,030` | `82.40%` | Rectangular box proxy matches footprint |
| **Acceptable** | `0.90 ≤ IoU < 0.95` | `62` | `4.96%` | Minor corner chamfer / notch; monitor |
| **Inaccurate** | `0.75 ≤ IoU < 0.90` | **`126`** | **`10.08%`** | **Requires shape correction** (multi-wing / extruded polygon) |
| **Severely Inaccurate** | `IoU < 0.75` | **`32`** | **`2.56%`** | **Priority shape correction** (oversized cube distorting block) |
| **Total Requiring Shape Correction** | **`IoU < 0.90`** | **`158`** | **`12.64%`** | **Do not repair during Phase 1** |

- Cumulative IoU thresholds: `< 0.99`: `258`; `< 0.95`: `220`; `< 0.90`: `158`; `< 0.85`: `120`; `< 0.80`: `66`; `< 0.75`: `32`; `< 0.60`: `7`; `< 0.50`: `2`.
- **Oversized rectangular cubes (`box_area > +15%` over source):** **`136`** buildings.

---

## 4. Root Cause: Irregular Polygons Turned Into Oversized Cubes

Cross-tabulating the `158` buildings with `IoU < 0.90` by shape class and vertex count proves the exact failure mechanism:
- **By shape class:** `141` are `L_or_notched`, `11` are `irregular`, and `6` are `near_rectangular`. **Zero** (`0`) clean rectangular buildings fail `IoU < 0.90`.
- **By vertex count:** Only `9` are 4-vertex skewed trapezoids/parallelograms; **`149` (`94.3%`) have `5–32` vertices** (`86` with 6 vertices, `35` with 8 vertices, `9` with 10 vertices, `15` with 12–32 vertices).
- **Consequences of oversized cubes:**
  1. **28,255.59 m²** of phantom building volume fills real courtyards, side setbacks, and parking voids.
  2. **2 buildings** whose true footprints are completely clear of the street (`ovt_63d235ba`, `IoU = 0.791` → `2.70 m²` road encroachment; `ovt_dc78a06b`, `IoU = 0.799` → `1.03 m²` road encroachment) are pushed onto the carriageway solely by OBB inflation.
  3. **Building-to-building overlaps jump from 74 pairs (`117.5 m²`) to 144 pairs (`1,778.2 m²`)** because inflated OBBs collide into adjacent neighbours!

---

## 5. Ten Worst Oversized Boxes Requiring Future Shape Correction

| Rank | Building ID | Source | Vertices | Source Area (m²) | Generated Box Area (m²) | Excess Outside Source (m²) | Area Diff (%) | IoU |
|---:|---|---|---:|---:|---:|---:|---:|---:|
| 1 | `ovt_eebedab6-c60f-48d0-808d-99e8198416ea` | Google/MS | `16` | `728.8` | `1,527.4` | `+798.6` | `+109.6%` | **`0.477`** |
| 2 | `ovt_595eee7b-c02e-4034-a90b-3caa59844965` | Google Open | `32` | `3,641.3` | `7,428.4` | `+3,787.1` | `+104.0%` | **`0.490`** |
| 3 | `ovt_704a889a-055a-4d6e-a8f4-a77d03fa1548` | ML | `12` | `644.0` | `1,242.3` | `+598.3` | `+92.9%` | **`0.518`** |
| 4 | `ovt_f7788427-953c-4995-ad69-fc47213b56d4` | ML | `15` | `967.1` | `1,735.4` | `+768.3` | `+79.4%` | **`0.557`** |
| 5 | `ovt_1f5b8407-c7d4-471b-a71d-05bb7d7cd30a` | Microsoft ML | `32` | `10,636.0` | `18,216.9` | `+7,580.9` | `+71.3%` | **`0.584`** |
| 6 | `ovt_a65d682a-a60f-4bd0-9969-8af489b297b1` | ML | `30` | `1,067.8` | `1,819.2` | `+751.4` | `+70.4%` | **`0.587`** |
| 7 | `ovt_343c72aa-3414-47d3-ad81-ca1e72b28e85` | ML | `14` | `425.0` | `710.5` | `+285.5` | `+67.2%` | **`0.598`** |
| 8 | `ovt_66d34901-e92e-4b5e-b357-6b28c9908154` | ML | `8` | `297.1` | `480.8` | `+183.7` | `+61.8%` | **`0.617`** |
| 9 | `ovt_d6524e15-1c4d-4435-8236-1ce66a969932` | ML | `8` | `122.5` | `191.6` | `+69.1` | `+56.4%` | **`0.640`** |
| 10 | `ovt_0adaaf47-df33-4a23-89d5-9dcb55529cdd` | ML | `8` | `174.0` | `268.9` | `+94.9` | `+54.5%` | **`0.647`** |

*(Just these top 5 complexes alone account for `13,533 m²` — **47.9%** of all box over-expansion across the entire 2 × 2 km map. Full 1,370-building accuracy table with `requires_shape_correction` flag is in `building_box_accuracy.csv`.)*
