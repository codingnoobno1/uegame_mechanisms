# 10 · `PG_001` Mathematical Repair Design (M6)

**Machine-Readable Specification:** [pg_001_repair_design.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/pg_001_repair_design.json)  
**Solver Script:** [m5_m6_furniture_pg001.py](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/scripts/m5_m6_furniture_pg001.py)  
**Dimensioned Visual Plans:** [07_pg001_before_after_site_and_floorplans.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/07_pg001_before_after_site_and_floorplans.png)  
**Production Asset Status:** **`pg_001_assets_modified = false`** — Zero Unreal meshes, materials, or Blueprints in `Content/Tricity_UT/Buildings/PG/` were modified in Phase 2.

---

## 1. Objective & Design Baseline

Milestone M6 recalculates `PG_001` strictly from:
1. Its three measured Phase 1 physical envelopes (kept strictly distinct):
   - **Structural wall-line footprint:** `8.00 × 14.00 m` (`112.00 m²` / `1,205.56 sq ft` / `133.95 sq yd`)
   - **Exterior architectural overhang envelope (`v1`):** `8.90 × 15.61 m` (`138.93 m²` — side chajjas + front balcony projection)
   - **Nominal plot / site envelope:** `10.00 × 20.00 m` (`200.00 m²` / `2,152.78 sq ft` / `239.20 sq yd` ≈ 8 Marla Mohali plot), corrupted in `v1` by a `-3.60 m` left sliding-gate track overshoot and a `-1.34 m` front street-pole protrusion
2. The canonical **M2 UE5 Manny & Quinn human-scale baseline** ([04_HUMAN_SCALE_STANDARD.md](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/04_HUMAN_SCALE_STANDARD.md)):
   - Player capsule: `r = 0.34 m` (`D = 0.68 m`), `H = 1.82 m` (`half_height = 0.91 m`)
   - Live UE5 physics-verified clear openings: **`≥ 0.80 m`** bathrooms (`±5 cm` approach), **`≥ 0.85 m`** bedrooms & balconies (`±8 cm` approach), **`≥ 0.96 m`** main entry (all offsets), clear height **`≥ 2.02–2.10 m`**
   - Continuous corridor passing width: **`≥ 1.40 m`** (`> 2 × 0.68 = 1.36 m`)
3. Hard rule: **Reduce room/bed count when required rather than shrinking furniture below human scale or compressing the player capsule.**

---

## 2. Mathematical Proof of `PG_001 v1` Defects

Running the exact M2 UE5 physics sweeps and M5 2D Minkowski walkability solver directly against `PG_001 v1`'s measured coordinates proves six objective defects:

| # | Defect | Measured `PG_001 v1` Value | Canonical Requirement | Quantitative Proof |
|---|---|---|---|---|
| **D1** | **Impassable bathroom doors** | `SM_PG_DoorLeaf_pvc_075x210` (`0.61 m` clear opening after jambs) | `≥ 0.80 m` clear (`> 0.68 m` capsule `D`) | **IMPASSABLE:** Live UE5 `capsule_trace_single` blocks at `0 cm` offset for every capsule (`r = 34 cm` & legacy `r = 35 cm`). `PG001_v1_EXISTING_CommonBath_Audit`: `overall_pass = false`. |
| **D2** | **Marginal bedroom & balcony doors** | `0.76 m` clear opening | `≥ 0.85 m` clear | Fails UE5 physics sweep at `±5 cm` lateral approach offset (player snags on jamb when entering slightly off-center). |
| **D3** | **Front bedroom collisions & wall clip** | `2.905 × 4.00 m` (`11.62 m²`) stuffed with 2 beds + native `1.24 m` cupboard + desk + chair | `0` collisions, `0` wall clips, all targets reachable at `r = 0.34 m` | **3 geometry violations + 1 blocked target:** `v1_bed_1` overlaps `v1_cupboard_native` by **`0.0261 m²`**; `v1_cupboard_native` clips **`0.0248 m²`** outside rear wall (`y1 = 4.02 > 4.00`); `v1_study_table` overlaps `v1_study_chair` by **`0.0336 m²`**; `desk_access` is **unreachable** at both `r = 0.34 m` and `r = 0.38 m` (`overall_pass = false`). |
| **D4** | **Sliding-gate plot overshoot** | `3.60 m` gate at `x = 0.45..4.05 m` slides **left** to `x = -3.60 m` | `0.00 m` outside `[0.0, 10.0]` plot | Protrudes **`3.60 m` into the neighboring plot**, triggering **`73` site-level conflicts** when tested across Sector 82A plots. |
| **D5** | **Street infrastructure baked into plot asset** | `SM_PG_ElectricPole` at `(9.30, -1.20, 0.00)` (overhang `y = -1.34 m`) + service-drop cable + verge apron inside `SM_PG001_Site` | Strict separation of property vs municipal ROW | Causes plot placement to inject duplicate utility poles into road verges and corrupts plot bounding boxes. |
| **D6** | **Lateral exterior overhang blocks attached row lots** | `8.90 × 15.61 m` (`+0.45 m` left/right side projections) | `0.00 m` lateral projection for attached row lots | Cannot be placed onto Sector 82A's dense zero-setback row footprints (including 20 OSM `9.1 × 16.0 m` footprints) without clipping neighboring walls. |

---

## 3. Site Asset Repair: Street Infrastructure Separation & Zero-Overshoot Gate

Both site defects (**D4** and **D5**) are resolved cleanly at the plot-asset boundary before touching interior architecture:

### 3.1 Strict Property vs. Municipal Street Infrastructure Separation
The property asset (`PG_001_Site_v2`) is bounded strictly inside **`x ∈ [0.00, 10.00] m`, `y ∈ [0.00, 20.00] m`** (`overshoot_m = 0.00 m`). All external municipal/verge elements are extracted to dedicated world layers:

| Extracted Asset | Legacy `v1` Position (Plot Local) | New World Layer Owner |
|---|---|---|
| `SM_PG_ElectricPole` (`9 m` RCC pole) | `(9.30, -1.20, 0.00) m` (bounds to `y = -1.34 m`) | `StreetInfrastructure_CorridorLayer` |
| Overhead service-drop cable | Pole top to facade fin (`y < 0`) | `StreetInfrastructure_CorridorLayer` |
| Verge driveway apron & kerb drop | Road verge (`y < 0`) | `RoadV2_VergeLayer` |

### 3.2 Zero-Overshoot Rightward Sliding Gate Geometry
Instead of sliding left across `x = 0` into the neighboring plot, the front boundary wall (`x = 0.00..10.00 m`, `y = 0.00 m`, `0.23 m` thick) is reorganized:
- **Pedestrian wicket gate (`1.10 m` clear):** `x = 0.45 .. 1.55 m` (swings inward inside front setback; never crosses `y = 0` into the street).
- **Intermediate RCC pillar:** `x = 1.55 .. 1.95 m` (`0.40 m`).
- **Vehicular sliding gate (`3.40 m` clear):** `x = 1.95 .. 5.35 m`, sliding **rightward** along an interior ground rail immediately behind the solid front boundary wall (`x = 5.65 .. 9.77 m`, clear solid run **`4.12 m`**).
- **Open gate envelope math:**
  $$\text{max\_x\_open} = 5.35 + 3.40 + 0.35\text{ (tail)} = 9.10\text{ m} \le 9.77\text{ m (inner wall face)}$$
  - Minimum X open: `1.95 m` (`≥ 0.00 m`)
  - Maximum X open: `9.10 m` (`≤ 10.00 m`)
  - **Boundary overshoot:** **`0.00 m`** (down from `-3.60 m`)
  - **Gate-track neighbor conflicts across Sector 82A:** **`0`** (down from `73`)

---

## 4. Proposal A — `PG_001_Detached_v2` (Detached `10 × 20 m` Plot / `8 × 14 m` Building)

Proposal A preserves the detached Mohali `8 × 14 m` (`112.0 m²`, `56.0%` ground coverage) building mass inside a `10 × 20 m` (`200.0 m²`) plot (`5.0 m` front setback, `1.0 m` left/right/rear setbacks; tightened exterior overhang envelope `8.70 × 15.20 m`, strictly inside the plot).

### 4.1 Structural & Circulation Refinements
- **Storeys:** `G + 2 + Terrace` (`3.10 m` floor-to-floor, `2.95 m` clear ceiling height — passes M2 ceiling-fan clearance `≥ 2.45 m` and `160 cm` indoor camera boom without roof clip).
- **Corridor width:** Tuned from `1.50 m` to **`1.45 m`** (`> 2 × 0.68 = 1.36 m` two-person passing width), returning `+2.5 cm` per side so every residential bay widens from `2.905 m` to **`2.93 m`** clear.
- **Corrected Door Schedule (all live UE5 capsule-sweep verified):**

| Opening Type | Rough Opening | Frame Jamb | Clear Width | Clear Height | UE5 `r = 34 cm` Sweep Verdict |
|---|---|---|---|---|---|
| Main Entrance | `1.10 m` | `70 mm` | **`0.96 m`** | `2.10 m` | `PASS_ALL_OFFSETS` |
| Bedrooms & Balconies | `0.95 m` | `50 mm` | **`0.85 m`** | `2.05 m` | `PASS_UP_TO_8CM_OFFSET` |
| Common & Attached Bathrooms | `0.90 m` | `50 mm` | **`0.80 m`** | `2.02 m` | `PASS_UP_TO_5CM_OFFSET` |

### 4.2 Dimensioned Ground Floor Room Schedule (`PG_001_Detached_v2`)

| Room | Building Coords `[x0, y0, x1, y1]` (m) | Clear Dims (m) | Clear Area (m²) | Clear Area (sq ft) | Notes |
|---|---|---|---|---|---|
| Owner Office | `[0.23, 0.23, 3.16, 4.23]` | `2.93 × 4.00` | `11.72` | `126.15` | Verified M5 `Owner_Office_11.7m2` PASS |
| Reception & Waiting | `[3.275, 0.23, 7.77, 4.23]` | `4.495 × 4.00` | `17.98` | `193.54` | `0.96 m` main entry; clear reception desk + sofa |
| Staircase Core (Dog-Leg) | `[0.23, 4.345, 3.16, 8.985]` | `2.93 × 4.64` | `13.60` | `146.39` | `1.20 m` flights, `1.20 m` landing, `172 mm` risers |
| Mess / Dining (12 seats) | `[3.275, 4.345, 7.77, 8.985]` | `4.495 × 4.64` | `20.86` | `224.54` | Verified M5 `Dining_Mess_20.7m2` PASS |
| Kitchen | `[0.23, 9.10, 3.16, 13.77]` | `2.93 × 4.67` | `13.68` | `147.25` | Verified M5 `Kitchen_PG_13.7m2` PASS |
| Utility / Wash Passage | `[3.275, 9.10, 4.725, 13.77]` | `1.45 × 4.67` | `6.77` | `72.87` | Washing machine + rear utility exit |
| Room G01 (Warden Single) | `[4.84, 9.10, 7.77, 11.45]`* | `2.93 × 2.35`* | `6.89`* | `74.16`* | *Forms `10.2 m²` L-shaped suite wrapping the `1.60 × 2.25 m` bath* |
| GF Attached Bath | `[6.17, 11.52, 7.77, 13.77]` | `1.60 × 2.25` | `3.60` | `38.75` | **`0.80 m` clear door**; verified M5 `Bathroom_Attached_3.6m2` PASS |

### 4.3 Dimensioned Upper Floor Room Schedule (`F1` & `F2` Typical — Recommended Option A1)

| Room | Building Coords `[x0, y0, x1, y1]` (m) | Clear Dims (m) | Clear Area (m²) | Clear Area (sq ft) | Beds (A1) | M5 Walkability Proof |
|---|---|---|---|---|---|---|
| Room 01 (Front Single Deluxe) | `[0.23, 0.23, 3.16, 4.23]` | `2.93 × 4.00` | `11.72` | `126.15` | **1** | `PG_Single_Bedroom_11.7m2` PASS (`3.285 m²` walkable) |
| Room 02 (Front Single Deluxe) | `[4.84, 0.23, 7.77, 4.23]` | `2.93 × 4.00` | `11.72` | `126.15` | **1** | `PG_Single_Bedroom_11.7m2` PASS (`3.285 m²` walkable) |
| Central Corridor | `[3.275, 0.23, 4.725, 13.77]` | `1.45 × 13.54` | `19.63` | `211.30` | `0` | `1.45 m` clear (`> 1.36 m` 2-person passing) |
| Staircase Core | `[0.23, 4.345, 3.16, 8.985]` | `2.93 × 4.64` | `13.60` | `146.39` | `0` | Full `2.93 × 4.64 m` dog-leg shaft |
| Common Bath A (`0.80 m` door) | `[4.84, 4.345, 7.77, 6.60]` | `2.93 × 2.255` | `6.61` | `71.15` | `0` | `Bathroom_Common_6.6m2` PASS (`2.488 m²` walkable) |
| Common Bath B (`0.80 m` door) | `[4.84, 6.715, 7.77, 8.985]` | `2.93 × 2.270` | `6.65` | `71.58` | `0` | `Bathroom_Common_6.6m2` PASS (`2.488 m²` walkable) |
| Room 03 (Rear Double) | `[0.23, 9.10, 3.16, 13.77]` | `2.93 × 4.67` | `13.68` | `147.25` | **2** | `PG_Double_Bedroom_13.7m2` PASS (`1.310 m²` walkable) |
| Room 04 (Rear Double) | `[4.84, 9.10, 7.77, 13.77]` | `2.93 × 4.67` | `13.68` | `147.25` | **2** | `PG_Double_Bedroom_13.7m2` PASS (`1.310 m²` walkable) |
| **Upper Floor Total (per floor)** | — | — | **`97.29`** | **`1,047.22`** | **6** | **All rooms 100% PASS** |

### 4.4 Bed-Count Decision: Recommended Option A1 (13 Beds) vs. Stress-Test Option A2 (17 Beds)
Per M6 requirements (*"Reduce room count if required rather than compressing furniture or player dimensions"*), we explicitly evaluated both options on the `2.93 × 4.00 m` (`11.72 m²`) front bedrooms:

| Metric | `PG_001 v1` (Broken) | **Option A1 — Recommended (Single Fronts)** | Option A2 — Max-Density Stress Test (End-to-End Front Doubles) |
|---|---|---|---|
| **Total Beds (`G + F1 + F2`)** | `17` (cramped/invalid) | **`13` beds** (`1 GF + 4 Front Singles + 8 Rear Doubles`) | `17` beds (`1 GF + 8 Front Doubles + 8 Rear Doubles`) |
| **Front Room Furniture Coverage** | `42.2%` | **`30.3%`** (`3.55 m²` furniture / `8.17 m²` free) | `43.0%` (`5.04 m²` furniture / `6.68 m²` free) |
| **Navigable Floor (`r = 0.34 m`)** | `1.074 m²` (`FAIL`) | **`3.285 m²` (`PASS`)** | `1.820 m²` (`PASS`) |
| **Comfort Navigable (`r = 0.38 m`)** | `0.614 m²` (`FAIL`) | **`2.895 m²` (`PASS`)** | `1.371 m²` (`PASS`) |
| **Collisions / Wall Clips** | `2` collisions, `1` wall clip | **`0` / `0`** | `0` / `0` |
| **Study Desks per Bed (Front)** | `0.5` (`desk` unreachable) | **`1.0` full desk + bedside table + planter** | `0.5` (only 1 shared desk fits) |
| **Door Sweep Clear** | `0.76 m` (`FAIL` width) | **`0.85 m` (`0.0000 m²` block — PERFECT)** | `0.85 m` (`0.0024 m²` corner brush near almirah; `0.05 m` head-to-foot bed gap) |
| **Recommendation** | Reject | **PRIMARY RECOMMENDED DETACHED LAYOUT** | Geometrically legal fallback only if gameplay strictly demands 17 beds |

---

## 5. Proposal B — `PG_001_Attached_Row_v2` (Attached Zero-Setback Row `9.0 × 16.0 m`)

Phase 1 revealed that a large share of Mohali Sector 82A footprints — including `20` OSM-mapped `9.1 × 16.0 m` terraced plots — are **attached zero-side-setback row buildings** that cannot legally accept a detached `8.90 m`-overhang house with side windows. Proposal B provides a dedicated attached PG design built strictly to party-wall architecture:

- **Building wall-line footprint:** **`9.00 × 16.00 m`** (`144.00 m²` / `1,550.00 sq ft` / `172.22 sq yd`)
- **Lateral exterior overhang:** **`0.00 m`** (solid `230 mm` masonry party walls along `x = 0` and `x = 9.00 m`; **zero side windows, zero side chajjas**)
- **Balcony geometry:** **`1.20 m` deep RECESSED front balcony** (`8.54 × 1.20 m = 10.25 m²`) tucked entirely *inside* the `9.0 × 16.0 m` footprint (`0.00 m` street projection)
- **Daylight & ventilation:** Front and rear facades illuminate all 4 bedrooms; an internal **`1.65 × 3.80 m` (`6.27 m²`) Open-To-Sky (OTS) lightwell** at `[7.12, 6.45, 8.77, 10.25]` ventilates `Bath A`, `Bath B`, and the central hallway without side windows
- **Circulation & bay width:** **`1.41 m`** central corridor (`> 1.36 m` passing width) yielding generous **`3.45 m` clear bedroom bays** (`+52 cm` wider than detached `PG_001`!)
- **Door clear openings:** Identical verified M2 standard (`0.96 m` main, `0.85 m` rooms/balcony, `0.80 m` bathrooms)

### 5.1 Dimensioned Typical Upper Floor Schedule (`F1` & `F2` — `PG_001_Attached_Row_v2`)

| Room | Building Coords `[x0, y0, x1, y1]` (m) | Clear Dims (m) | Clear Area (m²) | Clear Area (sq ft) | Beds | Notes |
|---|---|---|---|---|---|---|
| Front Recessed Balcony | `[0.23, 0.00, 8.77, 1.20]` | `8.54 × 1.20` | `10.25` | `110.33` | `0` | Zero overhang outside `9 × 16 m` |
| Room 01 (Front Double) | `[0.23, 1.43, 3.68, 5.93]` | `3.45 × 4.50` | `15.53` | `167.16` | **2** | Verified M5 `PG_Attached_Double_Bedroom_15.5m2` PASS (`2.781 m²` walkable) |
| Room 02 (Front Double) | `[5.32, 1.43, 8.77, 5.93]` | `3.45 × 4.50` | `15.53` | `167.16` | **2** | Verified M5 `PG_Attached_Double_Bedroom_15.5m2` PASS (`2.781 m²` walkable) |
| Central Corridor | `[3.795, 1.43, 5.205, 15.77]` | `1.41 × 14.34` | `20.22` | `217.65` | `0` | Continuous `1.41 m` two-person aisle |
| Staircase Core | `[0.23, 6.045, 3.68, 10.685]` | `3.45 × 4.64` | `16.01` | `172.33` | `0` | Full dog-leg stair + generous lobby |
| Bath A (`0.80 m` clear door) | `[5.32, 6.045, 7.005, 8.30]` | `1.685 × 2.255` | `3.80` | `40.90` | `0` | Exceeds validated `1.60 × 2.25 m` bath; vents into OTS |
| Bath B (`0.80 m` clear door) | `[5.32, 8.415, 7.005, 10.685]` | `1.685 × 2.270` | `3.82` | `41.12` | `0` | Exceeds validated `1.60 × 2.25 m` bath; vents into OTS |
| OTS Lightwell (Open-To-Sky) | `[7.12, 6.45, 8.77, 10.25]` | `1.65 × 3.80` | `6.27` | `67.49` | `0` | Unroofed vertical shaft (party-wall ventilation) |
| Room 03 (Rear Double) | `[0.23, 10.80, 3.68, 15.77]` | `3.45 × 4.97` | `17.15` | `184.60` | **2** | Rear facade windows; spacious double (`2` beds + `2` desks + `2` almirahs) |
| Room 04 (Rear Double) | `[5.32, 10.80, 8.77, 15.77]` | `3.45 × 4.97` | `17.15` | `184.60` | **2** | Rear facade windows; spacious double |
| **Upper Floor Total (per floor)** | — | — | **`125.73`** (`119.46` enclosed + `6.27` OTS) | **`1,353.34`** | **8** | **Total G+2 Capacity: `18` comfortable beds** (`2 GF + 8 F1 + 8 F2`) |

---

## 6. Comparative Evaluation: Detached vs. Attached PG Compatibility in Sector 82A

Tested directly against all `1,370` M1 corrected footprints in `mohali_82a_amity` (no stretching allowed):

| Criterion | `PG_001 v1` (Current) | **Proposal A: `PG_001_Detached_v2`** | **Proposal B: `PG_001_Attached_Row_v2`** |
|---|---|---|---|
| **Site Mode** | Detached (`10 × 20 m` w/ `-3.60 m` overshoot) | Detached (`10 × 20 m`, **`0.00 m` overshoot**) | Attached Row (`9 × 16 m`, **`0.00 m` side overhang**) |
| **Structural Wall Footprint** | `8.0 × 14.0 m` (`112.0 m²`) | `8.0 × 14.0 m` (`112.0 m²`) | `9.0 × 16.0 m` (`144.0 m²`) |
| **Exterior Envelope** | `8.90 × 15.61 m` | `8.70 × 15.20 m` (inside setbacks) | **`9.00 × 16.00 m`** (zero lateral projection) |
| **Bathroom Clear Door** | `0.61 m` (**FAIL**) | **`0.80 m` (PASS)** | **`0.80 m` (PASS)** |
| **Bedroom Clear Door** | `0.76 m` (**FAIL**) | **`0.85 m` (PASS)** | **`0.85 m` (PASS)** |
| **Validated Comfortable Beds** | `0` valid (front rooms fail) | **`13` beds** (17 max stress-test) | **`18` beds** (all 4 upper rooms `3.45 m` wide) |
| **Gate-Track Neighbor Conflicts** | `73` | **`0`** | **`0`** (inline street facade / recessed entry) |
| **Footprint Fit (Frontage-Aligned)** | `420` (shell only, site fails) | **`420`** | **`315`** |
| **Footprint Fit (Any Rotation)** | `483` (shell only) | **`483`** | **`369`** |
| **Clear Candidate-Build Lot Matches** | `214` (`287 - 73` gate conflicts) | **`287`** (`10 × 20 m` detached clear lots) | **`293`** (`9 × 16 m` attached clear lots) |
| **Combined PG Union Compatibility** | — | **`483` distinct corrected footprints** (any rotation; `369` of those also accept the higher-yield `9 × 16 m` Attached Row v2) |

### Visual Comparison
![PG_001 Before and After Site and Floorplans](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/07_pg001_before_after_site_and_floorplans.png)

---

## 7. Non-Mutation & Phase 3 Execution Readiness

- Existing `Content/Tricity_UT/Buildings/PG/` meshes, `SM_PG001_Site`, and `Tricity_Master` remain **100% unmodified**.
- Upon user approval in Phase 3, rebuilding `PG_001` requires:
  1. Updating `SM_PG_DoorLeaf_pvc_075x210` → `SM_PG_DoorLeaf_pvc_085x205` (`0.80 m` clear in `0.90 m` rough opening) and room doors to `0.85 m` clear (`0.95 m` rough opening).
  2. Splitting `SM_PG_ElectricPole` and verge apron out of `SM_PG001_Site` and reversing the sliding gate to the rightward `[1.95..5.35 → 9.10 m]` rail.
  3. Implementing `PG_001_Detached_v2` (Option A1 13-bed default) and authoring `PG_001_Attached_Row_v2` (`9 × 16 m` zero-setback row kit) to unlock Sector 82A's `293` clear attached-row lots.
