# 03 · Building Footprint Analysis

**Machine-Readable Sources:** [building_geometry_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/building_geometry_registry.json), [building_dimension_registry.csv](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/building_dimension_registry.csv)  
**Visualizations:** [01_building_footprints.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/01_building_footprints.png), [08_road_facing_orientation.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/08_road_facing_orientation.png), [08b_orientation_rose.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/08b_orientation_rose.png)

---

## 1. Strict Separation of the Five Spatial Measurements

Every record in `building_geometry_registry.json` explicitly separates five non-interchangeable geometric entities:

| # | Entity | Definition & Availability in `mohali_82a_amity` |
|---|---|---|
| **1** | **Actual Geographical Footprint** | Source polygon ring from OSM or Overture (`n = 1,370`; all single-part simple polygons, `0` holes, `0` multipolygons). Canonical area computed via shoelace formula (`spatial_lib.polygon_area`) and verified to `< 1.3 × 10⁻¹⁰ m²` against `Shapely`. |
| **2** | **Minimum Rotated Bounding Rectangle (MRR / OBB)** | Smallest-area enclosing rotated rectangle of the footprint's convex hull (`spatial_lib.min_rotated_rect`, verified to `< 2.3 × 10⁻⁹ m²` against `Shapely`). Always `Area(MRR) ≥ Area(Footprint)`. |
| **3** | **Generated Unreal Box** | Actual projected ground polygon of the spawned `TRC_Bldg_*` `StaticMeshActor` (`Cube × ActorScale3D`, rotated by `ActorRotation.Yaw`). Present for **`1,250`** buildings (`120` suppressed). Distinct from Unreal's world-axis bounding box (`world_aabb`), which inflates rotated rectangles by median **`2.01×`** (max **`6.08×`**). |
| **4** | **Known Property Plot Boundary** | Surveyed / cadastral legal parcel boundary. **`0 / 1,370` known (`null` across entire dataset).** |
| **5** | **Estimated Property Plot Boundary** | Inferred parcel boundary. **Intentionally left `null` in Phase 1** — not invented from adjacent unclassified land. |

---

## 2. Population Breakdown by Geographic Source

| Geographic Source | Footprint Count | Share | Median Area (m²) | Mean Area (m²) | Built in Unreal | Not Built |
|---|---:|---:|---:|---:|---:|---:|
| **Google Open Buildings** (via Overture `2026-11-18.0`) | `935` | `68.25%` | `61.75` | — | `839` (est. mix) | — |
| **Microsoft ML Buildings** (via Overture `2026-11-18.0`) | `415` | `30.29%` | `163.51` | — | `391` (est. mix) | — |
| **OpenStreetMap** (API v0.6) | `20` | `1.46%` | `145.79` | `145.79` | `20` | `0` |
| **Total** | **`1,370`** | **`100.00%`** | **`81.72`** | **`164.11`** | **`1,250`** | **`120`** |

- **Critical source bias:** Google Open Buildings captures many small sheds, guard rooms, and outbuildings (median `61.75 m²`), whereas Microsoft ML Buildings skews toward larger detached structures and merged blocks (median `163.51 m²`, including the region's largest footprint `10,636.01 m²`).
- **OpenStreetMap coverage:** All 20 OSM footprints sit in two uniform attached rows in the NW quadrant (`9.12 × 16.02 m`, `145.7–145.8 m²`, `4` vertices, `rectangularity 0.997–0.998`). Only **1** (`osm_way_540614417`, *"Labat Asia Private Limited"*) carries a specific use tag (`building=office`); the other 19 are `building=yes`.
- **Suppression reasons for the 120 unbuilt footprints:**
  - `98` inside `amity_campus` exclusion zone only (`r ≤ 230 m`)
  - `19` flagged by compiler centroid carriageway conflict only
  - `3` inside `amity_campus` AND flagged by compiler carriageway conflict (`101` total in Amity zone; `22` total flagged by compiler road check)

---

## 3. Polygon Complexity & Geometry Fidelity

- **Vertex counts across all 1,370 footprints:**
  - `4` vertices (quadrilaterals): **`1,096`** (`80.00%`)
  - `5` vertices: `9` (`0.66%`)
  - `6` vertices (classic L-shapes / single-notch rectangles): **`188`** (`13.72%`)
  - `7–8` vertices (U/T/stepped shapes): `45` (`3.28%` — `2` with 7, `43` with 8)
  - `10–16` vertices (multi-wing complexes): `27` (`1.97%` — `16`×10, `5`×12, `1`×14, `1`×15, `4`×16)
  - `23–32` vertices (large irregular complexes): `5` (`0.36%` — `23`, `28`, `30`, and two `32`-vertex footprints)
- **Area totals & rounding drift:**
  - Sum of shoelace areas (from stored `0.01 m`-rounded footprints): **`224,833.48 m²`** (`2,420,087 ft²` / `268,899 yd²`).
  - Sum of compiled `buildings.json["area_m2"]`: `224,836.8 m²` (difference `-3.32 m²` total; max single-building quantization drift `1.21 m²` on `ovt_1f5b8407`, verified in `test_03`).
  - Clipped polygon union inside `[-1000, +1000]²`: **`223,863.42 m²`** (`970.06 m²` less than raw sum because `19` footprints extend partially across the region boundary and `74` pairs overlap by `117.52 m²`).

---

## 4. Frontage, Depth, Road Access, and Neighbourhood Geometry

### Frontage Extraction Methodology
For each building, the nearest drivable road centreline (`321` OSM road ways) determines the outward vector from the footprint centroid to the nearest point on the road. The MRR axis closest to perpendicular to that vector defines **frontage** (road-facing width) and the orthogonal MRR axis defines **depth**. Confidence reflects angular alignment between the road vector and the chosen MRR face normal:
- **High confidence** (`≤ 20°` off-normal): **`1,268`** (`92.55%`)
- **Medium confidence** (`20–35°`): **`68`** (`4.96%`)
- **Low confidence** (`> 35°`, e.g., corner/diagonal plots): **`34`** (`2.48%`)

*(Note: Frontage is geometrically inferred from road proximity, not surveyed from entrance doors; corner plots can face either road.)*

### Distance & Spatial Context Distributions (`n = 1,370`)

| Proximity Metric | Min | P10 | P25 | Median (P50) | P75 | P90 | Max |
|---|---:|---:|---:|---:|---:|---:|---:|
| **Distance to nearest carriageway surface (m)** | `0.00` | `0.00` | `2.62` | **`6.82`** | `14.36` | `24.42` | `342.02` |
| **Distance to nearest road centreline (m)** | `0.03` | `2.84` | `5.60` | **`9.80`** | `17.40` | `27.10` | `328.34` |
| **Distance to nearest neighbouring building (m)** *(within 50 m; n = 1,363)* | `0.00` | `0.00` | `0.33` | **`2.94`** | `8.04` | `15.00` | `67.98` |

- **Tight urban packing:** `462` footprints (`33.7%`) touch or lie within **`1.0 m`** of a neighbouring footprint (`P25 = 0.33 m`!), confirming that attached row houses, twin plots, and zero-lot-line party walls are widespread in Sector 82A. Only `7` isolated buildings have no neighbour within 50 m.
- **Nearest road classification:** `1,162` (`84.8%`) face `residential` streets, `106` (`7.7%`) face `tertiary` roads, `97` (`7.1%`) face `service` roads, `2` face `tertiary_link`, `2` face `construction`, and `1` faces `unclassified`. (Zero footprints directly front the `primary` highway, which runs along the outer SE/NE corridor with service-road buffers.)
- **Dominant orientation grid:** Sector 82A's planned street grid is rotated ~`32°–35°` off cardinal axes (`08b_orientation_rose.png`), producing four crisp bimodal compass-bearing peaks around `~32°`, `~122°`, `~212°`, and `~302°`.

---

## 5. Extreme & Representative Footprints

| Role | Building ID | Source | Area (m²) | Frontage × Depth (m) | Vertices | Rect. | Built in UE |
|---|---|---|---:|---:|---:|---:|---|
| Largest footprint | `ovt_1f5b8407-c7d4-471b-a71d-05bb7d7cd30a` | Microsoft ML | `10,636.0` | `64.4 × 282.7` | `32` | `0.584` | Yes (`IoU 0.584`) |
| 2nd largest | `ovt_595eee7b-c02e-4034-a90b-3caa59844965` | Google Open | `3,641.3` | `65.2 × 113.9` | `32` | `0.490` | Yes (`IoU 0.490`) |
| 3rd largest | `ovt_99af533e-6f0d-4d46-a6b7-4f94031091f6` | Microsoft ML | `3,557.2` | `52.5 × 93.3` | `28` | `0.727` | Yes (`IoU 0.727`) |
| Largest excluded (Amity) | `ovt_e4d2b97d-3286-49c3-934f-bddfaf67916e` | Google Open | `3,487.3` | `71.0 × 56.3` | `10` | `0.873` | No (Amity zone) |
| Verified OSM office | `osm_way_540614417` (*Labat Asia*) | OpenStreetMap | `145.8` | `9.1 × 16.0` | `4` | `0.997` | Yes (`IoU 0.997`) |
| Smallest footprint | `ovt_5a648531-2703-43a6-bf0f-af5180f7b5f7` | Google Open | `10.07` | `3.54 × 2.85` | `4` | `0.998` | Yes |

*(All `1,370` individual records — including full coordinates, MRR, road bearings, Unreal transforms, and height/plot flags — are stored in `building_geometry_registry.json` and `building_dimension_registry.csv`.)*
