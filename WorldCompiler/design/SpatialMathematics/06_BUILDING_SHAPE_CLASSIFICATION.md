# 06 · Building Shape Metrics and Preliminary Architectural Capacity Classification

**Machine-Readable Sources:** [building_shape_metrics.csv](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/building_shape_metrics.csv), [building_capacity_candidates.json](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/building_capacity_candidates.json)  
**Visualizations:** [06_aspect_ratios.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/06_aspect_ratios.png), [09_residential_pg_candidates.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/09_residential_pg_candidates.png), [10_commercial_sco_candidates.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/10_commercial_sco_candidates.png)

---

## 1. Mathematical Shape Metrics (`n = 1,370` Footprints)

Every footprint was evaluated using exact projected geometry (verified against `Shapely` in `test_03`):

- **Footprint Area:** $A = \frac{1}{2}\left|\sum_{i=0}^{n-1}(x_i y_{i+1} - x_{i+1} y_i)\right|$ (with hole/multipolygon support; `0` holes and `0` multipolygons exist in this dataset).
- **Aspect Ratio:** $\text{AR} = L_{\text{MRR}} / W_{\text{MRR}} \ge 1.0$.
- **Rectangularity:** $R = A / A_{\text{MRR}} \in (0, 1]$ (`1.0` = perfect rectangle; irregularity $= 1 - R$).
- **Compactness (Polsby–Popper):** $C = 4\pi A / P^2 \in (0, 1]$ (`0.7854` = square, `0.737` = 8×14 rectangle, lower = elongated or jagged).
- **Convexity:** $A / A_{\text{ConvexHull}} \in (0, 1]$ (separates notched/L-shaped concavities from skewed trapezoids).
- **Footprint Fidelity (built boxes):** $\text{IoU} = \text{Area}(P \cap B) / \text{Area}(P \cup B)$ (detailed in Report `04`).

### Geometric Shape Taxonomy (`n = 1,370`)

| Dimension | Classification | Criterion | Count | Share (%) | Notes |
|---|---|---|---:|---:|---|
| **Plan Form** | **Rectangular** | `R ≥ 0.90` | `1,198` | `87.45%` | `835` Google · `343` Microsoft · `20` OSM |
| | **L-shaped / Notched** | `R < 0.90`, `vertices ≥ 6`, `convexity < 0.95`, `R ≥ 0.55` | `151` | `11.02%` | `82` Google · `69` Microsoft (major source of OBB error) |
| | **Irregular** | `R < 0.80` (non-L or severe concavity `R < 0.55`) | `15` | `1.09%` | `13` Google · `2` Microsoft |
| | **Near-Rectangular** | `0.80 ≤ R < 0.90` (non-notched / skewed) | `6` | `0.44%` | `5` Google · `1` Microsoft |
| **Proportions** | **Square** | `AR ≤ 1.25` | `404` | `29.49%` | Near-equilateral plans |
| | **Standard** | `1.25 < AR ≤ 2.00` | `710` | `51.82%` | Dominant urban proportion |
| | **Elongated** | `2.00 < AR ≤ 3.00` | `162` | `11.82%` | Deep row / SCO / strip proportions |
| | **Very Elongated** | `AR > 3.00` | `94` | `6.86%` | Max `AR = 9.45` (row merges or narrow blocks) |
| **Orientation Flags** | **Narrow frontage** | `frontage < 6.0 m` | `408` | `29.78%` | Tight urban frontage / minor structures |
| | **Deep plan** | `depth / frontage ≥ 2.0` | `122` | `8.91%` | Narrow-frontage deep lots |
| **Size Band** | Tiny `< 25` / Small `25–100` / Medium `100–300` / Large `300–1000` / Very Large `> 1000 m²` | Area thresholds | `279 / 471 / 421 / 184 / 15` | `20.4 / 34.4 / 30.7 / 13.4 / 1.1%` | Large commercial/institutional footprints concentrate above `300 m²` |

---

## 2. Preliminary Architectural Capacity Classification (Inferred Possibilities Only)

> [!IMPORTANT]
> **Strict Evidentiary Boundary:** Geometry alone **cannot** determine a building's real-world residential, PG, SCO, commercial, or institutional occupancy. Across all `1,370` footprints:
> - **Verified non-generic use tags:** **`1` building only** (`osm_way_540614417`, *"Labat Asia Private Limited"*, `OSM building=office`, `145.8 m²`, `9.1 × 16.0 m`).
> - **Generic / unverified tags:** `19` OSM buildings tagged `building=yes`, and `1,350` ML footprints with **no real use tag** (the compiler's `class` field is an estimated size heuristic, not ground truth).
> - All counts below represent **geometrically plausible candidate footprints** for future archetype planning. Buildings can match **multiple** candidate categories (`235` match 0 categories — mostly `< 9 m²` or edge-case proportions; `636` match 1; `242` match 2; `211` match 3; `43` match 4; `3` match 5).

### Candidate Category Summary

| Candidate Architectural Possibility | Total Suitable Footprints | Outside Amity Zone | Median Frontage (m) [IQR] | Median Depth (m) [IQR] | Median Area (m²) [IQR] | Median Rect. | Near Arterial Road | Median Dist. Carriageway (m) | Known Heights | Confidence | Geometric Screening Rule |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|---|
| **Small shop** | `279` | `261` | `4.52` `[3.7–5.8]` | `3.82` `[3.1–5.2]` | `18.7` `[13.8–27.1]` | `0.996` | `18` | `4.1` | `0` | Low | `9 ≤ A < 40`, `F ≥ 2.5`, `d ≤ 10 m`, `R ≥ 0.75` |
| **Independent small house** | `274` | `258` | `8.46` `[6.9–10.0]` | `7.78` `[5.8–10.2]` | `63.5` `[50.6–80.1]` | `0.995` | `20` | `7.3` | `0` | Low | `40 ≤ A < 100`, `F ≥ 5.0`, `R ≥ 0.70` |
| **Standard residential house** | `321` | `275` | `10.68` `[9.1–13.0]` | `15.98` `[12.7–18.4]` | `163.5` `[134.8–202.9]` | `0.994` | `23` | `6.1` | `0` | Low | `100 ≤ A < 250`, `F ≥ 7.0`, `D ≥ 9.0`, `R ≥ 0.70` |
| **Narrow PG** | `29` | `28` | `6.80` `[6.2–7.4]` | `13.53` `[12.9–14.8]` | `88.4` `[80.2–100.7]` | `0.996` | `2` | `7.3` | `0` | Low | `60 ≤ A < 150`, `5 ≤ F < 8`, `D ≥ 12`, `R ≥ 0.80` |
| **Standard PG** | `218` | `180` | `10.22` `[9.2–12.0]` | `16.29` `[14.9–18.4]` | `168.8` `[145.6–198.4]` | `0.996` | `19` | `5.8` | `0` | Low | `100 ≤ A < 250`, `8 ≤ F < 15`, `12 ≤ D < 25`, `R ≥ 0.80` |
| **Large PG** | `176` | `170` | `16.83` `[14.6–19.6]` | `20.92` `[18.6–24.1]` | `335.4` `[292.6–395.5]` | `0.985` | `14` | `7.6` | `0` | Low | `250 ≤ A < 600`, `F ≥ 12`, `D ≥ 15`, `R ≥ 0.75` |
| **SCO candidate** | `80` | `62` | `9.13` `[8.7–9.5]` | `16.03` `[15.1–17.8]` | `145.8` `[139.6–164.6]` | `0.996` | `12` | `5.2` | `0` | Low (`12` Low-Med) | `80 ≤ A < 300`, `5.5 ≤ F < 10`, `14 ≤ D < 30`, `R ≥ 0.85`, `d ≤ 15 m` |
| **Office candidate** | `183` | `178` | `19.39` `[16.7–23.6]` | `21.82` `[18.8–26.4]` | `384.2` `[334.4–493.2]` | `0.955` | `12` | `8.5` | `0` | Low (`12` Low-Med) | `300 ≤ A < 2000`, `F ≥ 12`, `R ≥ 0.70` |
| **Apartment candidate** | `162` | `156` | `19.98` `[17.6–24.3]` | `21.29` `[18.5–25.7]` | `386.1` `[335.9–485.0]` | `0.933` | `11` | `8.2` | `0` | Low | `300 ≤ A < 1500`, `F ≥ 15`, `D ≥ 12`, `R ≥ 0.60` |
| **Institutional candidate** | `21` | `13` | `31.36` `[20.0–52.5]` | `46.86` `[23.4–79.7]` | `1,457.3` `[612.8–1,869.0]` | `0.836` | `1` | `9.9` | `0` | Low | `A ≥ 1000` or (`in_amity_zone` & `A ≥ 300`) |
| **Warehouse candidate** | `31` | `29` | `25.68` `[21.3–35.0]` | `30.09` `[24.7–36.7]` | `715.1` `[570.9–907.8]` | `0.980` | `1` | `11.1` | `0` | Low | `A ≥ 500`, `R ≥ 0.85`, `AR ≤ 4.0` |
| **Irregular (custom architecture)** | `166` | `153` | `15.08` `[10.1–21.9]` | `17.69` `[11.9–24.4]` | `214.2` `[124.2–373.9]` | `0.818` | `18` | `6.8` | `0` | **High (geometric)** | `R < 0.80` or `L_or_notched` / `irregular` |

### Deduplicated Multi-Category Unions
- **Any PG candidate (`narrow_pg ∪ standard_pg ∪ large_pg`):** **`423`** footprints (**`378`** outside the Amity exclusion zone). *(Because the three area/frontage bands are disjoint, `29 + 218 + 176 = 423` exactly.)*
- **Any SCO or Office candidate (`sco_candidate ∪ office_candidate`):** **`263`** footprints (**`240`** outside the Amity exclusion zone; `80 + 183 = 263`, disjoint by area `< 300` vs `≥ 300 m²`). Note that the 20 OSM row buildings (`9.1 × 16.0 m = 145.8 m²`) fall squarely inside `sco_candidate` (as well as `standard_pg` and `standard_residential_house`), illustrating why external tags or field verification are essential before assigning building use.

### Constraints Affecting All Candidate Categories
- **Shape constraints:** `166` footprints (`12.1%`) cannot be served by single-box modular facades without custom L/U/notched wings or polygon extrusion.
- **Road access constraints:** Only `108` footprints in the entire region front arterial roads (`106` `tertiary`, `2` `tertiary_link`), meaning the majority of commercial/SCO candidates sit on internal sector streets unless verified against master-plan market blocks.
- **Height constraints:** Zero verified height or bylaw FAR data exist in the dataset (`known_height = 0` across every category).
