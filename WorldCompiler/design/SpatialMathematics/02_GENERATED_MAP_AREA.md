# 02 · Generated Map Area Analysis

**Machine-Readable Source:** [world_area_summary.json](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/world_area_summary.json)  
**Visualizations:** [12_unclassified_unavailable_land.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/12_unclassified_unavailable_land.png), [17_coverage_bar.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/17_coverage_bar.png)

---

## 1. Map, Tile Grid, and Unreal World Extents

Because `Tricity_Master` contains regional content (`mohali_82a_amity`), a padded ground slab, extending lane splines, and 19 Tricity-wide landmark markers up to 14.8 km away, five distinct spatial bounding envelopes must be distinguished:

| Extent Definition | Local X East (m) | Local Y North (m) | Local Z Up (m) | Width × Length (m) | Area (m²) |
|---|---:|---:|---:|---:|---:|
| **1. Configured Region (`mohali_82a_amity`)** | `-1,000.00` to `+1,000.00` | `-1,000.00` to `+1,000.00` | `0.00` (flat) | `2,000.00 × 2,000.00` | **`4,000,000.0`** |
| **2. Compiled Tile Grid (`16 × 16 = 256` tiles)** | `-1,024.00` to `+1,024.00` | `-1,024.00` to `+1,024.00` | `0.00` | `2,048.00 × 2,048.00` | **`4,194,304.0`** |
| **3. `TRC_Ground` Slab in Unreal** | `-1,050.00` to `+1,050.00` | `-1,050.00` to `+1,050.00` | `-1.00` to `0.00` | `2,100.00 × 2,100.00` | **`4,410,000.0`** |
| **4. Generated UE Buildings (`1,250` boxes)** | `-1,004.32` to `+1,009.80` | `-946.81` to `+1,013.39` | `0.00` to `+9.60` | `2,014.12 × 1,960.20` | `3,948,079.0` (bbox) |
| **5. Generated UE Road Meshes (`625` actors)** | `-1,080.16` to `+1,055.11` | `-1,034.89` to `+1,070.12` | `+0.02` to `+0.18` | `2,135.28 × 2,105.01` | `4,494,769.0` (bbox) |
| **6. All Regional Content excl. Remote Markers (`3,319` actors)** | `-2,072.14` to `+1,390.56` | `-1,927.41` to `+1,353.07` | `-1.00` to `+9.60` | `3,462.70 × 3,280.48` | *(unclipped lanes & landuse)* |
| **7. Remote Tricity Markers & Labels (`39` actors)** | `-1,492.11` to `+13,514.61` | `-540.94` to `+13,358.60` | `0.00` to `+71.00` | `15,006.72 × 13,899.54` | *(reference pins only)* |

*(Note: Unreal world coordinates use $X_{\text{UE}} = +100\,x$, $Y_{\text{UE}} = -100\,y$, $Z_{\text{UE}} = +100\,z$. For the 1,250 built buildings, Unreal world X spans `[-100,431.96, +100,979.70] uu`, world Y spans `[-101,339.42, +94,680.89] uu`, and world Z spans `[0.00, +960.00] uu`. All-actor bounds including `WorldPartitionMiniMap` span `±1,638,400 uu = ±16.384 km`.)*

### Canonical Area of the Configured Map & Tile Grid in All Reporting Units

| Scope | m² | km² | Hectares (ha) | ft² | yd² |
|---|---:|---:|---:|---:|---:|
| **Configured Region (`2,000 × 2,000 m`)** | `4,000,000.00` | `4.000000` | `400.0000` | `43,055,641.67` | `4,783,960.19` |
| **Tile Grid (`256` tiles × `128 × 128 m`)** | `4,194,304.00` | `4.194304` | `419.4304` | `45,147,114.23` | `5,016,346.03` |
| **Ground Slab (`2,100 × 2,100 m`)** | `4,410,000.00` | `4.410000` | `441.0000` | `47,468,844.94` | `5,274,316.10` |

- **Tile inventory:** `256` region tiles (`ix ∈ [-8, 7]`, `iy ∈ [-8, 7]`, each `128 × 128 m` = `16,384 m²` = `1.6384 ha` = `176,355.91 ft²` = `19,595.10 yd²`). Of these, `211` tiles contain `roads_v2` mesh layers (`625` static mesh actors in `Tricity_Master`).

### Terrain Elevation Baseline (Informational)
- **`Tricity_Master` currently has `0` Landscape actors.** Every building foundation sits at `Z = 0.00 m`; road layers sit at `Z = +0.02 m` (footpath), `+0.03 m` (asphalt), `+0.05 m` (markings), `+0.15 m` (pavement), `+0.18 m` (kerb).
- **Available Copernicus GLO-30 DSM** (`WorldData/Raw/dem/Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif`, sampled on a 10 m grid = 40,000 points across the 2 × 2 km region, EGM2008 datum):
  - Min `290.94 m`, P05 `295.35 m`, Median `300.63 m`, Mean `300.20 m`, P95 `303.40 m`, Max `305.73 m`; origin value `299.80 m`; P05–P95 relief **`8.05 m`** (total relief `14.79 m`, gently sloping alluvial plain with minor DSM building-height bias).

---

## 2. Land Coverage Breakdown (Polygon Unions, Zero Double-Counting)

All surface geometries are dissolved via `shapely.ops.unary_union` and clipped to the exact `4,000,000 m²` configured region square (`[-1000, +1000]²`). To guarantee strict additivity (sum of exclusive classes + unclassified = **`4,000,000.000 m²`** exact), overlaps are resolved in physical precedence order:

`buildings > carriageway > kerb > pavement > footpath > road_medians > parking > sports > parks_green > water > construction_sites > scrub_open_land`

| Surface Class | Raw Clipped Union (m²) | Exclusive Area (m²) | % of Region | Exclusive (ha) | Exclusive (ft²) | Exclusive (yd²) |
|---|---:|---:|---:|---:|---:|---:|
| **Buildings (all 1,370 source polygons)** | `223,863.42` | `223,863.42` | `5.60%` | `22.3863` | `2,409,645.8` | `267,738.4` |
| **Roads — Carriageway (asphalt)** | `452,627.13` | `451,233.22` | `11.28%` | `45.1233` | `4,857,034.0` | `539,670.4` |
| **Roads — Kerb (horizontal top surface)** | `9,659.32` | `9,642.69` | `0.24%` | `0.9643` | `103,793.0` | `11,532.6` |
| **Pavements (arterial sidewalks)** | `67,000.69` | `65,187.84` | `1.63%` | `6.5188` | `701,676.1` | `77,964.0` |
| **Footpaths (OSM `highway=footway`)** | `17,209.15` | `15,905.48` | `0.40%` | `1.5905` | `171,205.2` | `19,022.8` |
| **Road Medians** | `0.00` | `0.00` | `0.00%` | `0.0000` | `0.0` | `0.0` |
| **Parking (`amenity=parking`, 1 polygon)** | `1,231.96` | `1,231.96` | `0.03%` | `0.1232` | `13,260.7` | `1,473.4` |
| **Sports Pitches (`leisure=pitch`, 4 polygons)** | `2,533.80` | `2,196.04` | `0.05%` | `0.2196` | `23,638.0` | `2,626.4` |
| **Parks & Grass (`24` park + `6` grass polygons)** | `136,486.75` | `121,071.11` | `3.03%` | `12.1071` | `1,303,198.5` | `144,799.8` |
| **Water Bodies (areal polygons)** | `0.00` | `0.00` | `0.00%` | `0.0000` | `0.0` | `0.0` |
| **Construction Sites (`4` polygons)** | `53,290.54` | `49,481.08` | `1.24%` | `4.9481` | `532,610.0` | `59,178.9` |
| **Open Land / Scrub (`natural=scrub`, `4` polygons)** | `118,245.45` | `117,831.32` | `2.95%` | `11.7831` | `1,268,325.8` | `140,925.1` |
| **Subtotal Classified Land** | — | **`1,057,644.17`** | **`26.44%`** | **`105.7644`** | **`11,384,387.1`** | **`1,264,931.9`** |
| **Unclassified Land (NOT available construction land)** | — | **`2,942,355.83`** | **`73.56%`** | **`294.2356`** | **`31,671,254.6`** | **`3,519,028.3`** |
| **Closure Total** | — | **`4,000,000.00`** | **`100.00%`** | **`400.0000`** | **`43,055,641.7`** | **`4,783,960.2`** |

### Key Analytical Aggregates & Special Layers
- **Total Road Surface Union (`carriageway ∪ kerb ∪ pavement`):** **`527,500.76 m²`** (`52.75 ha`, `13.19%` of region). Adding `footpath` raises total paved circulation surface to **`541,969.24 m²`** (`13.55%`). Road markings cover `8,355.60 m²` *on top of* the carriageway (not double-counted).
- **Road Medians:** **`0.00 m²`** explicitly modeled — dual carriageways exist in OSM as parallel one-way ways, leaving thin unclassified strips between opposing lanes rather than classified median polygons.
- **Water Bodies:** **`0.00 m²`** areal water polygons exist in `landuse.json`; **1 linear river** (`osm_way_323889771`, `waterway=river`, `2,815.94 m` length inside the region) carries **no width tag** in OSM and therefore cannot be converted to a verified water area without external survey or imagery.
- **Total Classified Open Space (`parks_green + sports + scrub_open_land`, exclusive):** **`241,098.47 m²`** (`24.11 ha`, `6.03%`, `2,595,162.4 ft²`, `288,351.4 yd²`).
- **Generated Unreal Building Boxes (clipped union):** `231,355.82 m²` (vs `204,904.15 m²` clipped union of the 1,250 represented source footprints — a `+26,451.67 m²` net spatial expansion from OBB rectangularization).

---

## 3. Exclusion Zone, Zoning Overlays, and Unclassified Land

### Exclusion Zone (`amity_campus`, circular `r = 230 m` around origin)
- Analytic area: $\pi \times 230^2 =$ **`166,190.25 m²`** (`16.62 ha` = `41.07 acres`, `4.15%` of region; 1024-gon area `166,190.19 m²`).
- Composition inside the exclusion zone (already accounted for in the regional partition above — **never double-counted**):
  - Buildings (suppressed from Unreal greybox, `101` footprints): `19,241.50 m²`
  - Carriageway + kerb + pavement + footpath (kept in Unreal): `36,991.98 m²`
  - Parks/grass + sports: `15,685.69 m²`
  - Unclassified land inside exclusion zone: `94,271.02 m²`

### Unresolved / Non-Surface Overlays
1. **`landuse=residential` zoning polygons (`2` OSM ways: `osm_way_646437425`, `osm_way_646437426`):** Cover **`2,408,598.13 m²`** (`60.21%` of the region) as coarse sector-wide zoning envelopes that wrap roads, parks, houses, and empty plots alike. They are **zoning metadata, not ground cover**, and are intentionally excluded from the surface-cover partition.
2. **Unclassified Land (`2,942,355.83 m²` / `73.56%`):** Includes unmapped private yards, setbacks, alleys, vacant plots, agricultural/peri-urban margins, unmodeled medians, and unmapped structures. **Unclassified land must NOT be treated as available construction land** because ownership, cadastral boundaries, setbacks, and road rights-of-way are unknown.

---

## 4. Reported Pairwise Layer Overlaps & Triangle-Sum Discrepancy

Significant pairwise polygon overlaps discovered before precedence clipping:

| Overlapping Pair | Overlap Area (m²) | Primary Cause |
|---|---:|---|
| `footpath & parks_green` | `14,816.16` | Park walking trails digitized directly across park polygons (physically expected) |
| `buildings & construction_sites` | `3,809.46` | Buildings built inside polygons still tagged `landuse=construction` in OSM |
| `buildings & carriageway` | `1,393.91` | Real road-vs-building geometric conflicts (detailed in Report `11`) |
| `carriageway & pavement` | `1,217.28` | Arterial pavements meeting oblique/short junctions despite 4 m setback |
| `carriageway & footpath` | `1,152.76` | Unclipped footpaths crossing carriageways at `Z = +2 cm` |
| `kerb & pavement` | `554.11` | Inner/outer offset overlaps on tight spline bends |
| `buildings & parks_green` / `sports` | `718.94` | Structures/pavilions inside park or pitch polygons (`381.19` + `337.75 m²`) |
| `pavement & scrub_open_land` / `parks_green` | `517.54` | Arterial sidewalks overlapping adjacent landuse margins |

**Manifest Triangle-Sum vs Clipped Polygon-Union Discrepancy (Asphalt):**
- `manifest.json` reports `roads_v2.area_m2.asphalt = 456,503.8 m²` (recomputed unclipped triangle sum `456,505.61 m²`).
- Clipped `unary_union` inside `[-1000, +1000]²` is **`452,627.13 m²`** — a **`3,878.48 m²`** (`0.85%`) reduction caused by (a) triangles whose centroids lie inside `[-1000, +1000]` extending slightly past the region boundary, and (b) minor triangle overlaps at closely spaced junctions.
