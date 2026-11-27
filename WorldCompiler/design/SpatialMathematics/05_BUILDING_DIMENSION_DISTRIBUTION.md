# 05 · Building Dimension Distribution

**Machine-Readable Sources:** [building_dimension_registry.csv](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/building_dimension_registry.csv), [building_shape_metrics.csv](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/building_shape_metrics.csv)  
**Visualizations:** [04_area_categories.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/04_area_categories.png), [05_width_depth_categories.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/05_width_depth_categories.png), [07_heights_confidence.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/07_heights_confidence.png), [14_distribution_charts.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/14_distribution_charts.png), [15_frontage_depth_scatter.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/15_frontage_depth_scatter.png), [16_percentile_cdfs.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/16_percentile_cdfs.png)

---

## 1. Footprint Area Distribution Across All 11 Reporting Categories (`n = 1,370`)

Canonical calculations are in SI (`m²`); secondary imperial units (`ft²`, `yd²`) use exact conversion constants (`1 ft² = 0.09290304 m²`, `1 yd² = 0.83612736 m²`).

| Area Category (m²) | Count | Share (%) | Total Area (m²) | Total Area (ft²) | Total Area (yd²) | Mean (m²) | Median (m²) | Min–Max (m²) | Avg Frontage (m) | Avg Depth (m) | Avg Aspect | Avg Rect. | Known Heights | Quadrant Dist. (NE / NW / SE / SW) | In Amity Zone |
|---|---:|---:|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---:|---|---:|
| **`< 25`** | `279` | `20.36%` | `4,595.3` | `49,463` | `5,496` | `16.5` | `16.1` | `10.1–24.6` | `4.32` | `4.01` | `1.48` | `0.987` | `0` | `102 / 65 / 53 / 59` | `16` |
| **`25–50`** | `247` | `18.03%` | `9,050.8` | `97,422` | `10,825` | `36.6` | `36.5` | `25.0–50.0` | `6.58` | `6.16` | `1.83` | `0.994` | `0` | `101 / 62 / 38 / 46` | `9` |
| **`50–75`** | `131` | `9.56%` | `8,132.2` | `87,534` | `9,726` | `62.1` | `62.1` | `50.6–74.8` | `8.37` | `8.73` | `2.11` | `0.987` | `0` | `65 / 22 / 22 / 22` | `7` |
| **`75–100`** | `93` | `6.79%` | `8,082.6` | `87,000` | `9,667` | `86.9` | `86.4` | `75.0–100.0` | `9.25` | `10.39` | `1.59` | `0.966` | `0` | `44 / 14 / 19 / 16` | `6` |
| **`100–125`** | `66` | `4.82%` | `7,511.0` | `80,848` | `8,983` | `113.8` | `114.1` | `100.3–124.4` | `10.38` | `12.11` | `1.59` | `0.964` | `0` | `36 / 15 / 5 / 10` | `9` |
| **`125–150`** | `93` | `6.79%` | `12,895.5` | `138,806` | `15,423` | `138.7` | `139.2` | `125.1–150.0` | `11.21` | `13.64` | `1.65` | `0.967` | `0` | `31 / 39 / 9 / 14` | `19` |
| **`150–200`** | `108` | `7.88%` | `18,878.2` | `203,203` | `22,578` | `174.8` | `174.5` | `150.2–200.0` | `12.00` | `16.28` | `1.78` | `0.962` | `0` | `26 / 24 / 16 / 42` | `12` |
| **`200–300`** | `154` | `11.24%` | `37,583.0` | `404,540` | `44,949` | `244.0` | `240.1` | `200.3–298.1` | `14.97` | `18.36` | `1.68` | `0.952` | `0` | `56 / 36 / 36 / 26` | `15` |
| **`300–500`** | `146` | `10.66%` | `54,412.4` | `585,690` | `65,077` | `372.7` | `352.2` | `300.1–496.3` | `19.80` | `21.77` | `1.65` | `0.935` | `0` | `76 / 41 / 19 / 10` | `5` |
| **`500–1000`** | `38` | `2.77%` | `25,881.7` | `278,588` | `30,954` | `681.1` | `665.1` | `502.6–967.1` | `31.14` | `28.53` | `1.96` | `0.889` | `0` | `17 / 12 / 4 / 5` | `1` |
| **`> 1000`** | `15` | `1.09%` | `37,810.9` | `406,993` | `45,221` | `2,520.7` | `1,644.2` | `1,067.8–10,636.0` | `51.82` | `70.20` | `2.18` | `0.783` | `0` | `6 / 4 / 0 / 5` | `2` |
| **Total / All** | **`1,370`** | **`100.0%`** | **`224,833.5`** | **`2,420,087`** | **`268,899`** | **`164.1`** | **`81.7`** | **`10.1–10,636.0`** | **`10.93`** | **`12.20`** | **`1.73`** | **`0.964`** | **`0`** | **`560 / 334 / 221 / 255`** | **`101`** |

### Structural Insight: A Strongly Bimodal Urban Population
The area histogram (`14_distribution_charts.png`) is **not bell-shaped — it is strongly bimodal**:
1. **Small-structure peak (`< 50 m²`):** **`526` footprints (`38.4%` of count, but only `6.1%` of total built area)** — sheds, kiosks, cabins, porches, and detached outbuildings, heavily contributed by Google Open Buildings.
2. **Trough (`100–125 m²`):** Only **`66` footprints (`4.8%`)** — notably right where `PG_001`'s exact `112 m²` footprint sits!
3. **Full-building urban peak (`150–500 m²`):** **`408` footprints (`29.8%` of count, `49.3%` of total built area = `110,873.6 m²`)** — dominated by Mohali residential kothis, multi-unit blocks, and mid-size commercial footprints (`200–300 m²`: `154`, `300–500 m²`: `146`).
4. **Heavy upper tail (`> 500 m²`):** Just **`53` footprints (`3.9%` of count)** account for **`63,692.6 m²` (`28.3%` of total building area)** and have the lowest rectangularity (`0.889` in `500–1000 m²`, dropping to `0.783` above `1000 m²`).

---

## 2. Population Percentiles (`n = 1,370` Footprints)

| Metric | Min | P01 | P05 | P10 | P25 | P50 (Median) | P75 | P90 | P95 | P99 | Max | Mean |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **Footprint Area (m²)** | `10.07` | `10.45` | `12.91` | `15.98` | `30.52` | **`81.72`** | `203.76` | `341.61` | `463.51` | `1,077.18` | `10,636.01` | `164.11` |
| **Footprint Area (ft²)** | `108.4` | `112.5` | `138.9` | `172.0` | `328.5` | **`879.7`** | `2,193.2` | `3,677.0` | `4,989.2` | `11,594.7` | `114,485.1` | `1,766.5` |
| **Footprint Area (yd²)** | `12.0` | `12.5` | `15.4` | `19.1` | `36.5` | **`97.7`** | `243.7` | `408.6` | `554.4` | `1,288.3` | `12,720.6` | `196.3` |
| **Frontage Width (m)** | `2.14` | `2.90` | `3.41` | `3.86` | `5.35` | **`9.12`** | `13.76` | `19.08` | `24.41` | `52.70` | `106.68` | `10.93` |
| **Building Depth (m)** | `2.26` | `2.65` | `3.11` | `3.53` | `5.24` | **`9.85`** | `16.85` | `21.83` | `26.29` | `45.04` | `282.74` | `12.20` |
| **MRR Length (m)** | `3.24` | `3.51` | `4.17` | `4.73` | `6.94` | **`11.79`** | `18.14` | `23.43` | `28.53` | `59.42` | `282.74` | `14.12` |
| **MRR Width (m)** | `2.14` | `2.58` | `3.05` | `3.43` | `4.46` | **`7.13`** | `11.57` | `16.41` | `19.29` | `33.24` | `65.23` | `9.01` |
| **Perimeter (m)** | `12.78` | `13.20` | `14.88` | `16.58` | `23.51` | **`39.75`** | `62.87` | `83.24` | `100.38` | `203.00` | `1,004.73` | `48.20` |
| **Aspect Ratio** | `1.00` | `1.01` | `1.04` | `1.08` | `1.21` | **`1.49`** | `1.88` | `2.46` | `3.19` | `5.26` | `9.45` | `1.73` |
| **Rectangularity** | `0.47` | `0.68` | `0.80` | `0.86` | `0.99` | **`1.00`** | `1.00` | `1.00` | `1.00` | `1.00` | `1.00` | `0.96` |
| **Compactness ($4\pi A/P^2$)** | `0.13` | `0.33` | `0.48` | `0.56` | `0.67` | **`0.73`** | `0.76` | `0.78` | `0.78` | `0.79` | `0.79` | `0.70` |

---

## 3. Frontage, Depth, and Height Distributions

### Frontage & Depth Bin Counts (`n = 1,370`)

| Dimension Bin (m) | `< 4` | `4–6` | `6–8` | `8–10` | `10–12` | `12–15` | `15–20` | `20–30` | `30–50` | `> 50` |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **Frontage Count** | `161` | **`247`** | `164` | **`221`** | `168` | `121` | `166` | `86` | `19` | `17` |
| **Depth Count** | `216` | `202` | `165` | `110` | `107` | `129` | **`237`** | `159` | `35` | `10` |

- **Most common frontage ranges:** **`4–6 m`** (`247` buildings, `18.0%` — small structures & narrow urban plots), followed closely by **`8–10 m`** (`221` buildings, `16.1%` — classic 8–10 m Mohali sector plots!), `10–12 m` (`168`), `15–20 m` (`166`), and `6–8 m` (`164`).
- **Most common depth ranges:** **`15–20 m`** (`237` buildings, `17.3%` — planned sector plot depth!), followed by `< 4 m` (`216`) and `4–6 m` (`202` — small outbuildings), and `20–30 m` (`159`).
- **Archetype sizing implication (for Phase 2 planning only):** When excluding tiny `< 50 m²` outbuildings, the dominant urban building envelope clusters around **`8–12 m` frontage × `15–20 m` depth** (`120–240 m²`) and **`15–20 m` frontage × `18–25 m` depth** (`250–450 m²`).

### Height Availability & Unreal Box Height Distribution
- **Verified source heights:** **`0 / 1,370`** (`0` in OSM, `0` in Overture).
- **Generated Unreal box heights (`n = 1,250`, 100% seeded compiler guesses from `LEVEL_RANGE × 3.2 m`):**
  - `3.2 m` (1 floor): **`626`** boxes (`50.08%`) — includes all `minor` (`< 30 m²`) plus ~1/3 of `residential`/`unknown`
  - `6.4 m` (2 floors): **`317`** boxes (`25.36%`)
  - `9.6 m` (3 floors): **`307`** boxes (`24.56%`)
  - Zero boxes above `9.6 m` exist in `Tricity_Master` because no footprint received a `pg` or `institutional` tag (`LEVEL_RANGE` capped `residential` and `unknown` at 3 levels, and the single `commercial` OSM building seeded to level 1 = `3.2 m`).

### Spatial Distribution by Quadrant
- **NE quadrant (`x ≥ 0, y ≥ 0`):** `560` footprints (`40.9%`) — densest developed residential/commercial sector grid.
- **NW quadrant (`x < 0, y ≥ 0`):** `334` footprints (`24.4%`) — includes all 20 OSM row buildings and dense Sector 82A infill.
- **SW quadrant (`x < 0, y < 0`):** `255` footprints (`18.6%`) — Sector 83A / southwestern blocks and construction zone.
- **SE quadrant (`x ≥ 0, y < 0`):** `221` footprints (`16.1%`) — sparse south of the primary highway corridor.
