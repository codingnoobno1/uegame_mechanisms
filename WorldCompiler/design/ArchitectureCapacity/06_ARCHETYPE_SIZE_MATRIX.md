# 06 · M4 Architectural Archetype Size Matrix (All 11 Families)

**Machine-Readable Registry:** [archetype_size_matrix.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/archetype_size_matrix.json)  
**Visualization:** [04_usable_area_efficiency_charts.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/04_usable_area_efficiency_charts.png)

*(Mathematical layouts only — zero Unreal meshes generated, **`stretching_allowed = False`**. Every match requires exact unstretched polygon containment inside the M1 corrected footprint with fill ratio `variant_area / footprint_area ∈ [0.45, 1.00]`.)*

---

## 1. Complete 11-Family Archetype Matrix (`22` Unstretched Variants)

All variants enforce M2 UE5 Manny & Quinn door clearances (`≥ 0.80 m` bath clear, `≥ 0.85 m` room clear, `≥ 0.96 m` main clear) and ergonomic corridors (`≥ 1.25 m` single-loaded, `≥ 1.45 m` double-loaded, `≥ 1.80 m` public):

| # | Archetype Family | Variant ID | Wall-Line Size (m) | Gross / Fl (m²) | Net Usable / Fl (m²) | Eff. (%) | Site / Daylight Mode | Typ. Floors | Key Room Program | Matching Corrected Footprints (Fill ≥ 45%) | Family Union |
|---:|---|---|---:|---:|---:|---:|---|---:|---|---:|---:|
| **1** | **Kiosk** | `KIOSK_S` | `3.5 × 3.2` | `11.2` | `9.36` | `83.6%` | Detached/Attached | `1` | `3.27 × 2.97 m` shop cabin | `156` | **`304`** |
| | | `KIOSK_M` | `4.5 × 5.5` | `24.8` | `19.08` | `77.1%` | Detached/Attached | `1` | Retail bay `4.04 × 3.60`, store, staff WC | `148` | |
| **2** | **Small House** | `HOUSE_S_1BHK` | `6.0 × 9.0` | `54.0` | `33.61` | `62.2%` | Detached/Semi | `2` | Living, kitchen, 2B, 2 baths | `153` | **`313`** |
| | | `HOUSE_M_2BHK` | `7.5 × 11.0` | `82.5` | `52.65` | `63.8%` | Detached/Semi | `2` | Drawing/dining, kitchen, 3B, 2 baths | `199` | |
| **3** | **Narrow PG** | `PG_NARROW_6x14` | `6.0 × 14.0` | `84.0` | `46.16` | `55.0%` | Attached/Tight | `3` | Single-loaded `1.25 m` corr., **9 beds** | `156` | **`240`** |
| | | `PG_NARROW_7x15` | `7.0 × 15.0` | `105.0` | `62.93` | `59.9%` | Attached/Tight | `3` | Single-loaded `1.25 m` corr., **13 beds** | `184` | |
| **4** | **Standard PG** | `PG_STD_8x14_DET` | `8.0 × 14.0` | `112.0` | `63.43` | `56.6%` | **Detached** (`10×20` plot) | `3` | **`PG_001_Detached_v2`**: **13 beds** (2 front singles + 2 rear doubles/fl + GF) | `224` | **`384`** |
| | | `PG_STD_9x16_ATT` | `9.0 × 16.0` | `144.0` | `85.70` | `59.5%` | **Attached** (0 side setback) | `3` | **`PG_001_Attached_Row_v2`**: OTS shaft + recessed balcony, **18 beds** | `200` | |
| | | `PG_STD_11x17` | `11.0 × 17.0` | `187.0` | `124.33` | `66.5%` | Detached | `3` | 6 doubles/upper fl + mess, **24 beds** | `175` | |
| **5** | **Large PG** | `PG_LARGE_15x20` | `15.0 × 20.0` | `300.0` | `212.51` | `70.8%` | Detached | `4` | 8 doubles/upper fl + mess, **50 beds** | `70` | **`81`** |
| | | `PG_LARGE_18x22` | `18.0 × 22.0` | `396.0` | `271.01` | `68.4%` | Detached | `4` | Dual core, 10 doubles/fl, **64 beds** | `27` | |
| **6** | **Attached Row House** | `ROW_6x15` | `6.0 × 15.0` | `90.0` | `53.85` | `59.8%` | **Attached** (0 side setback) | `2` | Front/rear daylight + `1.8×2.1` OTS, 3B | `136` | **`245`** |
| | | `ROW_8x16` | `8.0 × 16.0` | `128.0` | `81.91` | `64.0%` | **Attached** (0 side setback) | `3` | Mohali sector row kothi, OTS, 4B | `173` | |
| **7** | **SCO Unit** | `SCO_6x16` | `6.0 × 16.0` | `96.0` | `65.99` | `68.7%` | **Attached** (Mohali market) | `3` | GF `5.54×11.2` showroom (`3.5 m` FTF) + upper offices | `111` | **`242`** |
| | | `SCO_9x16` | `9.0 × 16.0` | `144.0` | `102.11` | `70.9%` | **Attached** (Matches 20 OSM row!) | `4` | GF `8.54×11.2` showroom + `16`-seat open office/fl | `200` | |
| **8** | **Kothi** | `KOTHI_10MARLA` | `11.0 × 16.0` | `176.0` | `127.14` | `72.2%` | Detached | `2` | Drawing, family lobby, kitchen, 4B + 3 baths | `191` | **`236`** |
| | | `KOTHI_1KANAL` | `15.0 × 20.0` | `300.0` | `228.21` | `76.1%` | Detached | `2` | Formal drawing, double-height lobby, 5B + baths | `70` | |
| **9** | **Office Building** | `OFFICE_MID_16x22` | `16.0 × 22.0` | `352.0` | `264.73` | `75.2%` | Detached | `4` | `32` workstations + conf + 2 cabins + WC bank/fl | `40` | **`45`** |
| | | `OFFICE_LARGE_22x30` | `22.0 × 30.0` | `660.0` | `505.09` | `76.5%` | Detached | `4` | Dual core, `64` desks + 3 meeting + 4 cabins/fl | `8` | |
| **10** | **Apartment Building** | `APT_2FLAT_16x18` | `16.0 × 18.0` | `288.0` | `221.57` | `76.9%` | Detached | `4` | `2 × 2BHK` flats/fl around central lift/stair core | `66` | **`71`** |
| | | `APT_4FLAT_22x26` | `22.0 × 26.0` | `572.0` | `441.53` | `77.2%` | Detached | `4` | Dual core, `4 × 2BHK` flats/fl | `5` | |
| **11** | **Irregular Polygon** | `IRREG_L_WING` | Multi-wing (`2` wings) | Per-bldg | Per-bldg | `65–82%` | Exact Polygon Multi-Wing | Var. | 2 rectangular wings joined at stair/lobby knuckle | `175` | **`257`** |
| | | `IRREG_UT_MULTI` | Multi-wing (`3+` wings) | Per-bldg | Per-bldg | `68–84%` | Exact Polygon Multi-Wing | Var. | 3+ decomposed wings + exact extruded shell | `82` | |

---

## 2. Coverage Summary & Never-Stretch Discipline

- **Total Corrected Footprints Matched by ≥ 1 Unstretched Variant (Fill ≥ 45%):** **`1,048 / 1,370` (`76.50%`)**.
- **Unmatched Footprints (`322` / `23.50%`):** Primarily (a) ultra-small `< 11.2 m²` cabins/sheds, (b) awkward `30–50 m²` footprints between `KIOSK_M` (`24.8 m²`) and `HOUSE_S_1BHK` (`54.0 m²`), (c) ultra-elongated narrow strips (`AR > 3.0`), and (d) macro `> 1,000 m²` complexes (`15` institutional/industrial footprints). Rather than ever stretching a fixed building to fit them, Phase 3 will handle those `322` via **exact polygon extrusion + modular parametric facade bays** (or 1–2 intermediate `4.5 × 8.0 m` / `5.5 × 7.5 m` studio-house templates if desired).
- **Important Alignment Finding:** `PG_STD_9x16_ATT` (`9.0 × 16.0 m`) and `SCO_9x16` (`9.0 × 16.0 m`) directly match all `20` OSM `9.1 × 16.0 m` uniform row units with **`98.8%` fill ratio** and **`0.00 m` side overhang** — proving that detached vs attached layout separation unlocks the exact Mohali urban grid!
