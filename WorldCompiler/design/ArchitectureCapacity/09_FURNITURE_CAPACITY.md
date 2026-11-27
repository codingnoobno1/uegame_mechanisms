# 09 · M5 Furniture Capacity & 2D Player-Access Clearance Validation

**Validation Engine:** `scripts/m5_m6_furniture_pg001.py` (`validate_room_layout`)  
**Machine-Readable Output:** [furniture_capacity_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/furniture_capacity_registry.json)  
**Visual Floor Plans:** [06_furniture_clearance_room_plans.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/06_furniture_clearance_room_plans.png)

---

## 1. Exact Geometric Clearance Validation Method

Every canonical room layout is verified in exact 2D `Shapely` geometry (NOT by rough furniture area percentages):
1. **Wall Containment Check:** Every furniture polygon must sit strictly inside `[0, W] × [0, D]` (`outside_m2 == 0.0`).
2. **Furniture Collision Check:** All floor-blocking object pairs must satisfy `overlap_m2 == 0.0`.
3. **Door Width & `90°` Sweep Arc Check:**
   - Bath clear opening `≥ 0.80 m`; room clear opening `≥ 0.85 m`; main `≥ 0.96 m` (from M2 UE5 capsule sweeps).
   - Quarter-circle sweep `Point(hinge).buffer(clear_w) ∩ quadrant ∩ room` must intersect `≤ 0.005 m²` of blocking furniture.
4. **Minkowski Player Walkability Check (Connected Component BFS):**
   - Computes free floor polygon $F = \text{Room} \setminus \bigcup \text{Furniture}$.
   - Erodes $F$ by canonical Manny/Quinn capsule radius **`r = 0.34 m`** (`68 cm` full clearance) AND comfort aisle radius **`r = 0.38 m`** (`76 cm` aisle).
   - Verifies that the doorway entry point and **every functional target** (each bed side, study chair/desk, wardrobe front, WC, washbasin, shower zone, stove, sink, fridge, sofa, balcony door) lie inside the **SAME single connected navigable component**!

*(During Phase 2 tuning, this solver genuinely caught and fixed two real ergonomic pinch points before freezing the templates: a `0.40 m` bed-foot-to-chair pinch in the `3.60 × 4.00 m` Queen bedroom and a `0.57 m` sofa-to-coffee-table pinch in the `4.20 × 4.50 m` living room!)*

---

## 2. Validated Room-Type Object Requirements & Clearance Results (`10 / 10` PASS)

| Validated Room Template | Clear Dims (m) | Area (m²) | Furniture Count & Key Program | Furn. Coverage (%) | Navigable `r=0.34m` Area (m²) | Collisions / Wall Clips | Door Width & Sweep | `r=0.34m` Access | `r=0.38m` Comfort | Verdict |
|---|---:|---:|---|---:|---:|:---:|:---:|:---:|:---:|:---:|
| **`PG_Single_Bedroom_11.7m2`** | `2.93 × 4.00` | `11.72` | 1 bed, bedside table, desk, chair, single almirah, planter (+ fan, AC, tube, 2 switches) | `30.4%` | **`3.29`** | `0 / 0` | `0.85 m` ×2 PASS | **PASS** | **PASS** | **PASS** |
| **`PG_Double_Bedroom_13.7m2`** | `2.93 × 4.67` | `13.68` | 2 beds, 2 study desks, 2 chairs, double almirah (+ fan, AC, tube, 3 switches) | `46.2%` | **`1.31`** | `0 / 0` | `0.85 m` PASS | **PASS** | **PASS** | **PASS** |
| **`PG_Attached_Double_Bedroom_15.5m2`** | `3.45 × 4.50` | `15.53` | 2 beds, 2 desks, 2 chairs, `1.45 m` wardrobe (+ fan, AC, tube, 3 switches) | `41.1%` | **`2.78`** | `0 / 0` | `0.85 m` PASS | **PASS** | **PASS** | **PASS** |
| **`Residential_Queen_Bedroom_14.4m2`** | `3.60 × 4.00` | `14.40` | Queen bed, 2 nightstands, double wardrobe, desk, chair (+ fan, AC, tube) | `37.6%` | **`2.49`** | `0 / 0` | `0.85 m` PASS | **PASS** | *(left side 75 cm)* | **PASS** |
| **`Bathroom_Common_6.6m2`** | `2.93 × 2.25` | `6.59` | WC, washbasin+mirror, shower zone, bucket (+ geyser, exhaust, vent, light) | `9.1%` | **`2.49`** | `0 / 0` | **`0.80 m`** PASS | **PASS** | **PASS** | **PASS** |
| **`Bathroom_Attached_3.6m2`** | `1.60 × 2.25` | `3.60` | WC, washbasin+mirror, shower zone, bucket (+ geyser, exhaust, vent) | `16.8%` | **`0.61`** | `0 / 0` | **`0.80 m`** PASS | **PASS** | **PASS** | **PASS** |
| **`Kitchen_PG_13.7m2`** | `2.93 × 4.67` | `13.68` | L-counter (`0.60 m` deep), stove, sink, LPG, fridge, RO, microwave, prep rack | `35.1%` | **`3.97`** | `0 / 0` | `0.85 m` PASS | **PASS** | **PASS** | **PASS** |
| **`Living_Room_18.9m2`** | `4.20 × 4.50` | `18.90` | 3-seat sofa, 2-seat sofa, coffee table (`0.79 m` aisle!), TV console, corner planter | `23.1%` | **`5.61`** | `0 / 0` | `0.96 m` PASS | **PASS** | **PASS** | **PASS** |
| **`Dining_Mess_20.7m2`** | `4.47 × 4.64` | `20.74` | 2 × 6-seat dining tables (`12` seats), serving counter (`0.95 m` aisles!) | `17.9%` | **`6.54`** | `0 / 0` | `1.50 m` arch PASS | **PASS** | **PASS** | **PASS** |
| **`Owner_Office_11.7m2`** | `2.93 × 4.00` | `11.72` | `1.40 m` office desk, swivel chair, 2 visitor chairs, file almirah | `20.0%` | **`2.11`** | `0 / 0` | `0.85 m` PASS | **PASS** | **PASS** | **PASS** |

---

## 3. Scaling Rules: Object Requirements by Usable Room Area

| Room Type | Minimum Validated Area | Typical Furniture Coverage | Quantitative Object Scaling Rule (for Phase 3 Instancing) |
|---|---:|---:|---|
| **PG Single Bedroom** | `10.5 m²` (`min W 2.8 m`) | `28–34%` | 1 bed, 1 desk + chair, 1 single almirah, 1 fan, 1 tube light, 2 switchboards |
| **PG Double Bedroom** | `13.5 m²` (`min W 2.93 m`, ideal `3.4 m`) | `40–47%` | 2 beds, 2 desks + 2 chairs, 1 double wardrobe (`1.45 m`), 1 fan, 1 AC, 1 tube, 3 switchboards |
| **Bathroom (Attached / Common)** | `3.5 m²` (`min W 1.55 m`) | `9–18%` | 1 WC, 1 washbasin+mirror, 1 shower set, 1 geyser (`Z ≥ 1.85 m`), 1 bucket, 1 exhaust, 1 ventilator, **`≥ 0.80 m` clear door** |
| **Kitchen (Residential / PG Mess)** | `6.0 m²` / `12.0 m²` | `30–38%` | `0.60 m` deep counter (`≥ 1.05 m` clear work aisle), 1 stove, 1–2 LPG, 1 fridge, 1 RO (`Z = 1.35 m`), 1 microwave, 1 exhaust |
| **Living / Reception** | `14.0 m²` | `20–28%` | 1 seat per `2.5–3.0 m²` (`3+2` sofa set + coffee table `≥ 0.76 m` clear + TV console + 1–2 planters/vases) |
| **Dining / Mess Hall** | `1.6 m² / seat` | `16–22%` | 1 × 6-seat table per `~10 m²` (`≥ 0.90 m` chair pull-back aisle on all seated sides) |
| **Office Open Floor** | `6.5 m² / desk` | `25–35%` | 1 × `1.40 × 0.70 m` desk + swivel chair per `6.5 m²` net floor area (`≥ 1.20 m` primary aisle) |
