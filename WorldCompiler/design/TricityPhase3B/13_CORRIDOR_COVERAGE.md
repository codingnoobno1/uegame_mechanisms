# 13 — Amity to Sukhna Corridor Coverage & Landmark Verification (Offline Only)

- **Authoritative Registry:** [`corridor_coverage_registry.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/corridor_coverage_registry.json)
- **Planner Script:** [`WorldCompiler/tricity/corridor_planner.py`](file:///D:/uegame/amityhorror/WorldCompiler/tricity/corridor_planner.py)
- **Raw ODbL OSM Acquisition:** `WorldCompiler/WorldData/Raw/corridor_amity_sukhna/osm_corridor_arterials_landuse.json` (+ `.source.json` provenance)
- **Scope Boundary Status:** **OFFLINE DATA & ROUTE VERIFICATION ONLY** — full corridor Unreal generation is explicitly deferred until the Phase 3B approval gate (`19_NEXT_APPROVAL_GATE.md`).

## 1. Live Route Recalculation (`17.311 km` Real Dijkstra Shortest Path)

Using freshly fetched OpenStreetMap ODbL arterials (`maps.mail.ru` Overpass mirror) and `100%` Copernicus GLO-30 COG DEM coverage (`Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif`):

| Metric | Verified Value | Previous Estimate |
|---|---|---|
| **Recalculated Drivable Route Length** | **`17.311 km`** (`244` graph nodes) | `17.4 km` |
| **Named Arterials Traversed** | `Airport Rd` → `Purv Marg` → `Tribune Chowk` → `Purv Marg` → `Chandi Path` → `Vigyan Path` → `Sarovar Path` | — |
| **Copernicus DEM Range (EGM2008)** | **`296.55 m .. 364.71 m`** (`68.16 m` climb from Mohali basin to Shivalik foothills) | — |
| **Local Z Range (`H0 = 299.593 m`)** | **`-3.04 m .. +65.11 m`** | — |
| **Direct Route Macro-Tiles (`1,008 m`)** | `22` total (`8` existing 82A/Sukhna + **`14` direct new tiles**) | `14` new |
| **Buffered Corridor (`450 m` lateral buffer)** | **`30` new macro-tiles** (covers roadside sectors, roundabouts, visual flanks) | — |
| **Extracted OSM Corridor Features** | `2,382` arterial/collector ways (`181` trunk, `68` primary, `962` secondary, `850` tertiary, `321` links), `42` waterways/water, `844` parks, `49` gardens, `21` construction sites, `14` commercial, `12` industrial | — |

### 1.1 Direct New Macro-Tiles Required Along Route (`14` Tiles)
`MT_m001_p001`, `MT_m001_p002`, `MT_m001_p003`, `MT_p000_p001`, `MT_p000_p003`, `MT_p001_p004`, `MT_p002_p004`, `MT_p002_p005`, `MT_p003_p005`, `MT_p003_p006`, `MT_p004_p006`, `MT_p005_p007`, `MT_p006_p008`, `MT_p007_p008`.

### 1.2 Additional Lateral Buffer Tiles (`+16` → `30` Total Buffered New Tiles)
`MT_m001_p004`, `MT_m002_p002`, `MT_m002_p003`, `MT_p000_p002`, `MT_p000_p004`, `MT_p001_p003`, `MT_p001_p005`, `MT_p002_p006`, `MT_p003_p004`, `MT_p003_p007`, `MT_p004_p005`, `MT_p004_p007`, `MT_p005_p006`, `MT_p005_p008`, `MT_p006_p007`, `MT_p007_p007`.

## 2. Milestone 14 Corridor Landmarks (`9 / 9` Resolved with Honest Confidence Tags)

| Landmark | Verified WGS84 `(Lat, Lon)` | Local ENU `(X, Y, Z)` m | EGM2008 m | Macro-Tile | Confidence | Caveat / Action Before Placement |
|---|---|---|---|---|---|---|
| **Amity University Punjab** | `30.641744, 76.738906` | `(0.0, 0.0, +0.59)` | `300.19` | `MT_p000_p000` | `HIGH_OFFICIAL_COMPLIANCE_DOCUMENT` | None (canonical origin) |
| **Plaksha University** | `30.631651, 76.726070` | `(-1213.1, -1137.7, -1.95)` | `297.64` | `MT_m002_m002` | `HIGH_VERIFIED_OSM_NODE` | None |
| **ISB Mohali** | `30.669872, 76.726792` | `(-1209.0, +3099.9, +5.29)` | `304.89` | `MT_m002_p003` | `HIGH_VERIFIED_OSM_ROAD_ANCHOR` | None |
| **CP67 Mall** | `30.678105, 76.723102` | `(-1576.5, +4007.1, +9.28)` | `308.88` | `MT_m002_p003` | `HIGH_VERIFIED_OSM_POLYGON` | None |
| **Nexus Elante Mall** | `30.705328, 76.801145` | `(+5852.1, +7142.0, +45.35)` | `344.95` | `MT_p005_p007` | `HIGH_VERIFIED_OSM_POLYGON` | None |
| **Sukhna Lake** | `30.741978, 76.817675` | `(+7369.5, +11230.1, +52.91)` | `352.50` | `MT_p007_p011` | `HIGH_VERIFIED_OSM_AND_DEM_SYNTHETIC_BATHYMETRY` | Compiled in `chandigarh_sukhna_stab` |
| **Mohali Citi Centre (MCC 1–5)** | `30.634256, 76.765075` | `(+2521.1, -790.9, +0.72)` | `300.31` | `MT_p002_m001` | `MEDIUM_EC_FILING_MULTI_PHASE_COMPLEX` | Multi-phase Aerocity Block E/F frontage; individual MCC footprints need digitization during Aerocity tile extraction |
| **Marbella Grand** | `30.654900, 76.732900` | `(-598.1, +1449.4, +2.70)` | `302.29` | `MT_m001_p001` | `MEDIUM_NEEDS_EXACT_PARCEL_PIN_SURVEY` | **Pin discrepancy:** OSM node `11892007743` cites *"Near Marbella Grand"* inside 82A (`30.647088, 76.743985`) vs Mapcarta `30.6549, 76.7329` (`460 m` north of 82A). Verify GHS-3 parcel polygon before skyline placement |
| **JLPL Falcon View** | `30.660000, 76.739100` | `(-12.7, +2023.9, +5.01)` | `304.61` | `MT_m001_p002` | `MEDIUM_NEEDS_USER_AND_POLYGON_CONFIRMATION` | Confirm intended complex is JLPL Falcon View (Sector 66A, `~2.0 km` N of Amity) and verify gate/tower footprint before placement |

## 3. Regional Visual Transition Along Corridor

Driving from Amity University to Sukhna Lake transitions smoothly through all four regional visual profiles (`07_REGIONAL_VISUAL_PROFILES.md`):
1. **`mohali_sector82a` (`km 0–4`):** Developing residential plots, warm cream/beige plaster, active red-brick/RCC construction sites, sandy construction dirt shoulders.
2. **`mohali_aerocity_itcity` (`km 4–8`):** Wide PR-7 / Purv Marg arterial concrete/asphalt, modern commercial glazing & clean medians.
3. **`chandigarh_urban_sectors` (`km 8–15`):** Iconic Le Corbusier planned sector geometry, black-and-white striped kerbs, dense green avenue tree canopies, Tribune Chowk & Elante commercial transition.
4. **`sukhna_shivalik_foothills` (`km 15–17.3`):** Shivalik forest humus, Sukhna Lake rounded cobble bund, lakeside calm water reflections, dense northern foliage.
