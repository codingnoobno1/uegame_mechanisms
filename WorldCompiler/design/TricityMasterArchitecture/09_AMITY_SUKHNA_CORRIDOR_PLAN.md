# 09 · Continuous Mohali-to-Chandigarh Corridor Connectivity Plan

**Machine-Readable Registries:** [geographical_coverage_map.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/geographical_coverage_map.json) & [road_boundary_connections.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/road_boundary_connections.json)  
**Corridor & Landmarks Map:** [02_amity_sukhna_corridor_and_landmarks.png](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/visualizations/02_amity_sukhna_corridor_and_landmarks.png)

---

## 1. Real Geographical Gap Analysis (Amity Sector 82A → Sukhna Lake)

| Dimension | Verified Measurement |
|---|---|
| **Start Point (Amity Origin)** | `30.641744° N, 76.738906° E` → ENU `(0.0, 0.0, 0.0) m` (`299.593 m` EGM2008) |
| **Destination (Sukhna Lake Complex / Sarovar Path)** | `30.742500° N, 76.810500° E` → ENU `(6,681, 11,277, +55.5) m` (lake centroid `(7,369.5, 11,230.0) m`) |
| **Geodesic Straight-Line Distance** | **`13.43 km`** (`NE`, bearing `~33°`) |
| **Real Road-Network Route 1 (Fastest — OSRM Verified)** | **`17.38 km`** (`detour = 1.294×`, `~19.8 min` free-flow): **`Airport Rd → Purv Marg → Chandi Path → Vigyan Path`** |
| **Real Road-Network Route 2 (Central Chandigarh — OSRM Verified)** | **`19.54 km`** (`detour = 1.455×`, `~21.5 min` free-flow): **`Airport Rd → Himalaya Marg → Uttar Marg → Sarovar Path`** |
| **Terrain Elevation Gain Along Route** | **`-3.04 m` to `+66.76 m`** local (`+69.8 m` climb from Mohali plains to Chandigarh Sector 1 / Lakefront) |
| **Copernicus DEM Availability** | **`100%` ALREADY ON DISK** (`Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif` covers every single tile with `0` nodata) |
| **OSM / Overture Raw Data Availability** | **Currently Missing** across the **`~8.6 km`** intermediate gap (`331` uncompiled tiles out of `360` total Tricity tiles) |

---

## 2. Exact Ordered Macro-Tile Sequences Connecting Amity to Sukhna

### Route 1 — Eastern Industrial / Elante Arterial Spine (`17.38 km`, `24` Tile Transitions, `19` Distinct Tiles)
- **Corridor:** `Airport Rd` (Sector 82A → 66A → 66 → Bestech Square) → `Purv Marg` (past Chandigarh Airport edge & **Nexus Elante Mall** `MT_p005_p007`) → `Chandi Path` → `Vigyan Path` (into Sukhna Complex `MT_p006_p011`).
- **Already Compiled (Needs Snapping):** `MT_p000_m001`, `MT_p000_p000` (82A) and `MT_p006_p009`, `MT_p007_p009`, `MT_p007_p010`, `MT_p006_p010`, `MT_p006_p011` (Sukhna).
- **Exact Missing Backbone Tiles on Route 1 (`12` tiles!):**
  `MT_p000_p001`, `MT_m001_p001`, `MT_m001_p002`, `MT_m001_p003`, `MT_p000_p003`, `MT_p001_p004`, `MT_p002_p004`, `MT_p002_p005`, `MT_p003_p005`, `MT_p003_p006`, `MT_p004_p006`, `MT_p005_p007`, `MT_p006_p008`, `MT_p007_p008` (`14` uncompiled hops = **`14.2 km²`** minimum strip to unlock the first continuous drivable Amity-to-Sukhna highway!).

### Route 2 — Central Chandigarh Civic Spine (`19.54 km`, `25` Tile Transitions)
- **Corridor:** `Airport Rd` (past **Marbella Grand**, **JLPL Falcon View**, **IISER/ISB Mohali**, **CP67 Mall**, **PCA Stadium**) → `Himalaya Marg` (through **Chandigarh Sectors 34, 22, 17, Rose Garden**) → `Uttar Marg` (**Sector 1 / Rock Garden**) → `Sarovar Path` (**Sukhna Lake**).
- **Intermediate Water, Forest & Urban Features:** Patiala Ki Rao / Sukhna Choe seasonal drainage channels, Chandigarh Sector green belts (Leisure Valley / Rose Garden / Sector 34/22/17 parks), Sukhna Wildlife Sanctuary eastern forest backdrop, and Chandigarh's orthogonal Le Corbusier sector grid (`800 × 1,200 m` superblocks with iconic roundabouts at every sector corner!).

---

## 3. Three-Tier Geographical Coverage Architecture (Never Build 20 × 20 km at Full Detail!)

Across the `360` planned Tricity macro-tiles (`365.78 km²`), geographical data compilation is strictly stratified into three coverage tiers (**rendering/streaming policy for each tier is owned by Claude**):

| Coverage Tier | Tile Count | Area (km²) | Geographical Data Compiled | Target Zones |
|---|---:|---:|---|---|
| **Coverage A — Continuous Geographical Backbone** | **`208`** | **`211.34`** | Snapped Copernicus bare-earth DEM + Major arterial highways (`trunk`, `primary`, `secondary`) + Major waterbodies/rivers + Essential terrain/road collision + Major landmark anchors | Outer Mohali, Airport perimeter, Shivalik foothills, outer Chandigarh & Panchkula backbone |
| **Coverage B — Standard Developed Urban Region** | **`143`** | **`145.30`** | All Coverage A layers + M1 corrected building footprints + Secondary/residential roads + Parks & OSM land-use classifications + Street infrastructure anchors | Mohali Sectors 66–83A / IT City / Aerocity (MCC/Falcon), Central Chandigarh (Sectors 34/22/17/1/Elante), Sukhna perimeter (`20` tiles), Panchkula Sectors 5/10/20 |
| **Coverage C — Detailed Gameplay Region** | **`9`** | **`9.14`** | All Coverage B layers + Strict exact-containment building eligibility, enterable hero zones, detailed local interaction anchors, promenade/campus detailing | **Sector 82A Amity (`4` tiles: `MT_m001_m001..MT_p000_p000`)** + **Sukhna Lakefront Core (`5` tiles: `MT_p006_p010..MT_p008_p011`)** |

**Phased Corridor Execution:** Build **Route 1's `14` missing tiles at Coverage A first** (instant continuous `17.38 km` Amity→Sukhna drive!) → then add Route 2's central Chandigarh strip (`~18` tiles) at Coverage A → then promote high-traffic sectors along both routes to Coverage B incrementally using `sync_tricity_master.py`.

![Amity to Sukhna Road Connectivity and Landmarks](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/visualizations/02_amity_sukhna_corridor_and_landmarks.png)
