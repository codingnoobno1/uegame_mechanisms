# 08 · M5 Object Dimension Registry & Existing UE5 Asset Audit

**Audit Scripts:** `scripts/ue_phase2_audit.py` (read-only UE 5.3.2 GeometryScript bounds) + `scripts/m5_m6_furniture_pg001.py`  
**Machine-Readable Sources:** [object_dimension_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/object_dimension_registry.json), `raw/ue_furniture_audit.json` (`131` UE5 static meshes audited)

*(Read-only audit only — zero furniture meshes were created or modified.)*

---

## 1. Existing UE5 Asset Pack Audit Findings (`131` Meshes Audited)

Mapping `45` canonical objects across all **12 required categories** to existing project static meshes (`FreeFurniturePack`, `Tricity_UT/Buildings/PG/Kit`, `StarterContent`, `Watermills`, `TMBackyardPack2`, `ModularBuildingSet`) produced:
- **`28` `READY_NATIVE_SCALE`** (primarily `Tricity_UT/Buildings/PG/Kit` fixtures, kitchen equipment, electrical items, plus `SM_Military_Bed_2`, `SM_Old_Chair`, `SM_Modern_Office_chair`, `SM_Classic_Cupboard`, `SM_Bed_Table`, `SM_Toilet`).
- **`5` `UNIFORM_SCALE_REQUIRED`** (e.g., `SM_Planter01` at `17 × 17 × 15 cm` native desktop scale needing `2.2–3.6×` for a floor planter; `SM_Old_Table` `1.58 × 0.89 m` needing `0.66×` for a student study desk).
- **`23` `OVERSIZED_OR_PROPORTION_MISMATCH_REPLACE_RECOMMENDED`** — critical pack scaling defects discovered directly from UE5 vertex bounds:

| Existing UE5 Asset | Measured Native Size `X × Y × Z` (m) | Realistic Target Size (m) | Measured Defect / Action for Phase 3 |
|---|---:|---:|---|
| `FreeFurniturePack/SM_Modern_Sofa_1` | **`3.81 × 3.01 × 0.84`** | `2.00 × 0.85 × 0.85` | Massive L-sectional (`3.8 m` wide!); squashing distorts seat proportions — replace for PG/small homes |
| `FreeFurniturePack/SM_Modern_Bed_1` | **`2.34 × 2.99 × 1.14`** | `1.60 × 2.00 × 0.55` | `2.99 m` long (nearly 10 ft!) — severely oversized |
| `FreeFurniturePack/SM_Modern_Bed_2` | **`2.32 × 2.35 × 1.13`** | `1.60 × 2.00 × 0.55` | Oversized super-king (`2.35 m` wide) |
| `FreeFurniturePack/SM_Modern_Cupboard` | **`2.82 × 0.76 × 2.57`** | `1.45 × 0.60 × 2.10` | `2.82 m` wide × `2.57 m` tall 4-door wall system (won't fit PG rooms!) |
| `FreeFurniturePack/SM_Classic_Leather_Sofa` | **`2.92 × 1.20 × 0.99`** | `2.00 × 0.85 × 0.85` | `1.20 m` deep luxury club sofa |
| `FreeFurniturePack/SM_Classic_table` | **`1.07 × 2.57 × 0.80`** | `1.65 × 0.85 × 0.75` | `2.57 m` 10-seater banquet table |
| `FreeFurniturePack/SM_Bathtub` | **`1.77 × 1.00 × 1.06`** | `1.70 × 0.75 × 0.58` | **`1.06 m` tall** (waist-high! Standard tub rim is `0.55–0.58 m`) |
| `Watermills/SM_Bucket` | **`0.91 × 0.95 × 0.86`** | `0.32 × 0.32 × 0.32` | Giant `~1 m` medieval vat with center pivot (`Z = +43 cm`)! |
| `Tricity_UT/SM_PG_DoorLeaf_pvc_075x210` | **`0.61 × 0.095 × 2.01`** | **`0.80 × 0.05 × 2.02`** | **CRITICAL FAIL:** `0.61 m` clear opening physically blocks Manny/Quinn (`0.68 m` capsule)! |
| `Tricity_UT/SM_PG_DoorLeaf_wood_090x210` | **`0.76 × 0.095 × 2.01`** | **`0.85 × 0.05 × 2.02`** | **MARGINAL:** fails UE5 capsule sweep at `±5 cm` lateral approach! |

---

## 2. Canonical Object Dimension Standard (All 12 Required Categories)

Every dimension below is calibrated to Indian urban standards AND M2 UE5 Manny (`180.5 cm`) & Quinn (`180.2 cm`) ergonomics (`comfort reach 0.88–1.98 m`, `max overhead 2.16–2.19 m`, `capsule D = 0.68 m`):

| # | Category | Canonical Object | Size `W × D × H` (m) | Required Front / Side Clear (m) | Mount Height `Z` (m) | Best Audited Existing Asset |
|---:|---|---|---:|---:|---:|---|
| **1** | **Beds** | Single PG Bed | `0.95 × 1.95 × 0.55` | `0.75 / 0.75` | `0.00` | `SM_Military_Bed_2` (`0.87×1.97×0.86` — **READY**) |
| | | Queen / King Bed | `1.60 × 2.00` / `1.85 × 2.05` | `0.75 / 0.75` | `0.00` | Needs realistic Indian bed mesh (pack beds `2.35–2.99 m`) |
| **2** | **Sofas** | 2-Seat / 3-Seat / Armchair | `1.50×0.85` / `2.00×0.85` / `0.80×0.80` | `0.90 / 0.15` | `0.00` | All pack sofas oversized (`2.14–3.81 m`); new modular sofa recommended |
| **3** | **Tables** | Study Desk / Office Desk | `1.05×0.60×0.75` / `1.40×0.70×0.75` | `0.90` / `1.00` | `0.00` | `SM_Old_Table` (scale `0.66×`), `SM_Modern_Table` (scale `0.73×`) |
| | | Dining 6-Seat / Coffee / Bedside | `1.65×0.85` / `0.90×0.55` / `0.45×0.45` | `0.90` / `0.45` / `0.50` | `0.00` | `SM_Bed_Table` (**READY**), `SM_Coffee_Table` (`0.94×0.94`) |
| | | Reception Counter | `1.65 × 0.65 × 1.05` | `1.10 / 0.90` | `0.00` | `SM_PG_ReceptionCounter` (`1.86×1.48×1.04` L-counter — **READY**) |
| **4** | **Chairs** | Study/Dining / Office Swivel | `0.48×0.48×0.88` / `0.62×0.62×1.00` | `0.45` / `0.55` | `0.00` | `SM_Old_Chair` (**READY**), `SM_Modern_Office_chair` (**READY**) |
| **5** | **Cupboards** | Single Almirah / Double Wardrobe / Shoe Rack | `0.90×0.55×1.95` / `1.45×0.60×2.10` / `0.80×0.30×0.80` | `0.85` / `0.90` / `0.70` | `0.00` | `SM_Classic_Cupboard` (**READY** double), `SM_PG_ShoeRack` (**READY**) |
| **6** | **Vases** | Tabletop Vase / Floor Planter | `0.18×0.18×0.32` / `0.38×0.38×0.55` | `0.00` / `0.20` | `0.75` / `0.00` | `SM_Planter01` (`0.17×0.17×0.15` — tabletop ok, floor needs `2.2×`) |
| **7** | **Bathroom Fixtures** | WC / Washbasin / Shower / Geyser / Bucket | `0.42×0.68` / `0.50×0.42` / `0.90×0.90` / `0.35×0.36` / `0.32×0.32` | `0.65–0.75` front | `0.0` / `1.85` (geyser) | `SM_Toilet`, `SM_PG_WashBasin`, `SM_PG_ShowerSet`, `SM_PG_Geyser` (**READY**); replace `SM_Bucket` |
| **8** | **Kitchen Equipment** | Counter (`0.60 m` deep), Stove, LPG, Fridge, RO, Microwave, Washer | Stove `0.70×0.44`, Fridge `0.62×0.68×1.65`, RO `0.36×0.28×0.50`, Washer `0.60×0.60×0.85` | `0.90–1.05` work aisle | Counter `0.85`, RO `1.35` | All 6 `SM_PG_*` kitchen/utility kit meshes (**READY native scale!**) |
| **9** | **Doors** | Bath / Room / Main *(rough → clear)* | `0.90→0.80` / `0.95–1.00→0.85–0.86` / `1.10→0.96` × `2.10` | `90°` sweep clear | `0.00` | `SM_PG_DoorLeaf_glazed_100x210` (**READY** `0.86 m` clear); widen `075` bath & `090` room leaves! |
| **10** | **Windows** | Std `1.20×1.35` / Wide `1.50×1.35` / Bath Vent `0.60×0.45` | Depth `0.13–0.19 m` | `0.15` curtain clear | Sill `0.90` / `1.05` kit / `2.00` bath | `SM_PG_Window_Alu`, `SM_PG_Ventilator` (**READY**) |
| **11** | **Ceiling Fans** | 1200 mm (48 in) Indian Fan | `Ø 1.20 × 0.38 m` drop | `0.30 m` clear to walls | Blade `2.57 m` *(under `2.95 m` ceil.)* | `SM_PG_CeilingFan` (`+34–38 cm` above Manny max reach `2.19 m` — **SAFE**) |
| **12** | **Electrical Utilities** | Switchboard / Tube Light / Split AC / Exhaust / Meter DB / Fire Ext. | Switch `0.24×0.13`, Tube `1.22`, AC `0.90×0.22×0.30`, DB `0.50×0.90` | `0.80` service clear | Switch **`1.20`**, AC `2.35`, Tube `2.65`, DB `1.45`, Fire `1.05` | All 6 `SM_PG_*` electrical fixtures (**READY native scale!**) |
