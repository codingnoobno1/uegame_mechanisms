# 05 · M3 Architectural Usable Area Mathematics

**Engine Script:** `scripts/m3_m4_capacity_engine.py`  
**Machine-Readable Registries:** [usable_area_registry.csv](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/usable_area_registry.csv), [usable_area_summary.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/usable_area_summary.json)  
**Visualization:** [04_usable_area_efficiency_charts.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/04_usable_area_efficiency_charts.png)

---

## 1. Exact Geometric Subtraction Model (Zero Flat Percentage Deductions)

Every one of the `1,370` M1 corrected building polygons (`P`) is evaluated individually through **exact geometric subtraction and polygon containment** — never by multiplying gross area by a universal percentage:

$$A_{\text{usable}} = A_{\text{gross}} - A_{\text{ext\_wall}} - A_{\text{col}} - A_{\text{stair}} - A_{\text{corr}} - A_{\text{util}} - A_{\text{int\_wall}}$$

1. **Gross Footprint Area ($A_{\text{gross}}$):** Exact area of `corrected_footprint_mm` (supporting holes/multipolygons). Total across `1,370` buildings: **`224,718.6 m²`** (slightly below Phase 1's `224,833.5 m²` because symmetric party-wall bisection removed the `117.5 m²` double-counted source overlap area).
2. **External Wall Area ($A_{\text{ext\_wall}}$):** Exact geometric inward offset $P \setminus \text{inset}(P, t_{\text{ext}})$ using mitre joins:
   - $t_{\text{ext}} = 0.23\text{ m}$ (standard 9" Indian brick + plaster masonry) for standard structures (`A ≥ 25 m²`, `W ≥ 4.0 m`).
   - $t_{\text{ext}} = 0.115\text{ m}$ (4.5" single-brick / partition wall) for micro kiosks (`A < 25 m²` or `W < 4.0 m`).
   - Because offset acts on actual perimeter & concavities, external wall loss naturally spans **`3.68%`** mean on `> 500 m²` halls up to **`13.59%`** mean on `25–50 m²` compact structures!
3. **Interior Gross Area ($A_{\text{int\_gross}}$):** Exact area of `P_inner = inset(P, t_ext)`.
4. **Structural RCC Column Area ($A_{\text{col}}$):** Actual columns placed on a structural bay grid (`3.8 m` bay / `0.30 × 0.30 m` columns `< 300 m²`; `4.5 m` bay / `0.38 × 0.38 m` columns `≥ 300 m²`; `0` columns on `< 25 m²` load-bearing cabins), clipped strictly inside `P_inner` so perimeter columns embedded in the 230 mm masonry wall deduct only their interior nib protrusion!
5. **Staircase Core Area ($A_{\text{stair}}$) via Exact Minkowski Containment:**
   - Ground-only (`G_only`) scenario: **`0.0 m²`** (no internal stair required).
   - Hypothetical multi-floor (`G+1` to `G+3`) scenarios: tests physical containment (`rect_fits`) inside `P_inner` of real M2-ergonomic cores:
     - `dual_dogleg_plus_lift` (`2 × 2.70 × 4.70 + 3.60 = 28.98 m²`) for `≥ 400 m²`
     - `standard_dogleg_rcc` (`2.60 × 4.64 = 12.06 m²`) for `≥ 100 m²`, `W ≥ 7.0 m`
     - `compact_dogleg_rcc` (`2.35 × 4.30 = 10.11 m²`) or `straight_flight_narrow` (`1.15 × 5.10 = 5.87 m²`) for narrow/small lots
   - Requires `≥ 16.0 m²` habitable area remaining after subtracting the stair core; otherwise marked **`INFEASIBLE_stair_core_does_not_fit`** (single-storey only!).
   - **Result:** **`1,073`** footprints are stair-feasible; **`297`** (`21.7%`) micro/narrow footprints are **mathematically proven single-storey only**!
6. **Corridor / Circulation Area ($A_{\text{corr}}$):** Derived geometrically per decomposed wing (`1.25 m` single-loaded, `1.50 m` double-loaded residential, `1.80 m` public/commercial `≥ 300 m²`, `0.0 m²` on single-bay kiosks).
7. **Utility / Wet Shafts ($A_{\text{util}}$):** Geometric plumbing ducts, electrical risers, and meter bays (`0.40 m²` kiosk → `1.20–2.40 m²` residential → `5.5–12+ m²` large blocks).
8. **Internal Partition Walls ($A_{\text{int\_wall}}$):** Exact required bay subdivision linear length × `0.115 m` (4.5" brick + plaster; `0.75×` on ground floor for open reception/dining/retail vs `1.0×` on upper room floors).

---

## 2. Regional Ground-Floor Conservation Table (`n = 1,370`, `G_only`)

| Architectural Component | Total Area Across 1,370 Buildings (m²) | Share of Gross Footprint |
|---|---:|---:|
| **Gross Corrected Footprint** | **`224,718.6`** | `100.00%` |
| − External Masonry Walls (`inset`) | `−13,597.5` | `6.05%` |
| = **Interior Gross Enclosed Area** | **`211,121.1`** | `93.95%` |
| − Structural RCC Columns (interior protrusion) | `−1,342.9` | `0.60%` |
| − Ground Corridors / Entry Circulation | `−13,970.8` | `6.22%` |
| − Utility Shafts / Risers | `−3,553.5` | `1.58%` |
| − Internal Partition Walls (`0.115 m`) | `−6,472.9` | `2.88%` |
| = **Remaining Net Usable Room Area (`G_only`)** | **`185,781.0`** | **`82.67%`** (`1,999,730 ft²` / `222,192 yd²`) |

### Non-Constant Efficiency Across Size Bands (Proving Geometric Dependence)

| Area Band (m²) | Count | Gross Sum (m²) | Mean Ext. Wall (%) | `G_only` Mean Net Eff. (%) | Stair-Feasible Count | Upper-Floor Mean Net Eff. (%) *(w/ stair + corridor)* |
|---|---:|---:|---:|---:|---:|---:|
| `< 25` *(light `115 mm` wall, no corr.)* | `280` | `4,603.6` | `11.58%` | `85.76%` | **`3`** *(277 single-storey only!)* | `65.00%` |
| `25–50` *(`230 mm` wall kicks in)* | `246` | `9,007.2` | **`13.59%`** | `78.99%` | `226` | **`59.26%`** |
| `50–75` | `131` | `8,121.5` | `11.63%` | `78.60%` | `131` | `61.04%` |
| `75–100` | `94` | `8,175.7` | `10.09%` | `76.92%` | `94` | `62.64%` |
| `100–150` | `157` | `20,144.6` | `8.43%` | `78.17%` | `157` | `64.62%` |
| `150–250` | `201` | `39,577.7` | `6.98%` | `80.20%` | `201` | `70.37%` |
| `250–500` | `208` | `71,412.6` | `5.35%` | `82.76%` | `208` | `75.63%` |
| `> 500` | `53` | `63,675.5` | **`3.68%`** | `85.71%` | `53` | **`79.02%`** |

Individual building `G_only` efficiency spans **`64.56%` to `90.87%`** (`P10 = 75.23%`, `median = 81.31%`, `P90 = 86.99%`), and upper-floor multi-storey efficiency spans **`~59%` on 25–50 m² lots to `~79%` on `> 500 m²` blocks** — confirming why a flat percentage deduction would grossly overstate usable rooms on small/narrow Mohali plots and understate large halls!

---

## 3. Strictly Hypothetical Multi-Floor Usable Area Scenarios

> [!CAUTION]
> **Explicit Uncertainty Notice:** Zero (`0 / 1,370`) buildings in `mohali_82a_amity` carry verified height or floor-count data. The multi-floor totals below are **strictly hypothetical planning envelopes**, computed ONLY on the **`1,073` stair-feasible footprints** (the `297` stair-infeasible micro-structures are excluded from multi-floor stacking rather than blindly multiplied).

| Scenario | Eligible Buildings | Gross Floor Area (m²) | Net Usable Area (m²) | Net Usable (ft²) | Net Usable (yd²) | Effective Net Efficiency | Candidate-Build Only Net Usable (m²) | Evidence Status |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| **`G_only` (1F)** | `1,370` | `224,718.6` | **`185,781.0`** | `1,999,730` | `222,192.3` | `82.67%` | `166,488.1` | Single-floor baseline |
| **`G+1` (2F)** | `1,073` *(297 excl.)* | `439,330.7` | **`330,331.7`** | `3,555,661` | `395,073.4` | `75.19%` | `296,543.1` | **HYPOTHETICAL** |
| **`G+2` (3F)** | `1,073` *(297 excl.)* | `658,995.6` | **`492,254.2`** | `5,298,580` | `588,731.1` | `74.70%` | `441,879.3` | **HYPOTHETICAL** |
| **`G+3` (4F)** | `1,073` *(297 excl.)* | `878,660.7` | **`654,176.5`** | `7,041,498` | `782,388.6` | `74.45%` | `587,215.4` | **HYPOTHETICAL** |
