# 01 · Geographical analysis

Source data: OpenStreetMap API v0.6, bbox 76.797–76.842 E / 30.728–30.762 N, downloaded 2026-11-25. The raw chunks and their `.source.json` checksums are in `data/osm_raw/`. Totals: 12,251 nodes, 1,609 ways and 71 relations, of which 1,996 features are tagged (`data/sukhna_features.json`). Licence: © OpenStreetMap contributors, ODbL 1.0.

Frame: the shared Tricity frame (EPSG:32643, origin Amity 30.641744 N 76.738906 E). Local metres use x = East and y = North. Unreal = (x·100, −y·100) cm. All coordinates below were computed by `tricity.geo.WorldFrame`.

## 1. Lake boundary (VERIFIED, OSM)

| Property | Value |
|---|---|
| Feature | relation/8421510 `natural=water water=lake`, wikidata Q7333197 |
| Members | 1 outer way (604092100, 217 nodes, closed), 4 inner ways (islets incl. `way/360445772` "Shoe island", 6,752 m²) |
| Water area (outer minus nothing) | 1,368,000 m² (1.368 km²) |
| Perimeter | 8.46 km |
| WGS84 bbox | lat 30.73613–30.74790, lon 76.80993–76.83300 |
| Local bbox | x 6621–8837 m, y 10587–11880 m (2,217 × 1,293 m) |
| Outline file | `data/sukhna_lake_outline.json` (ring in WGS84 and local m) |

Published areas differ: 3 km² (Wikipedia, Chandigarh Tourism) and 565 acres for the wetland (Tribune 2025). See `00_MASTER_PLAN.md` §2. The OSM ring is the build reference.

## 2. Shoreline character (mixed)

* **South-west to south edge: engineered dam/bund (VERIFIED in part).** The promenade `way/1024118089` (pedestrian, paved, 2,494.8 m) runs an average of 16 m from the water from local (6664, 11620) to (8547, 10916). Wikipedia states that vehicles are barred from the dam-top promenade.
* **Dam structure (VERIFIED, OSM):** `way/1284688290 waterway=dam`, 260 m long, 2,671 m², near 30.73918 N 76.83047 E, at the east end beside the Garden of Silence (`way/360443301`, 9,731 m²). A Commons photo from 22 Dec 2021 describes a walking way "near the spillway regulator" at the Sukhna Choe dam, so this is the **regulator end**.
* **North and east edges: natural/forested.** The Sukhna Wildlife Sanctuary (`way/677724717`, 23.3 km²) borders the lake to the north-east. Shoreline material and slope there are **UNVERIFIED**.
* Embankment height, slope, retaining-wall material and railing type are all **UNVERIFIED**. A site survey is required (`06_`).

## 3. Main public complex (south-west corner)

All VERIFIED as OSM features. Footprint sizes come from minimum-area rectangles (`data/key_features.json`). Yaw is measured in the local frame, counter-clockwise from East.

| Feature | OSM | Centroid (lat, lon) | Local (x, y) m | Size |
|---|---|---|---|---|
| Commercial building, nearest to the "Mermaid" node (INFERRED Chef Lakeview / Mermaid building) | way/156936967 `building=commercial` | 30.7453185, 76.8100261 | 6631.2, 11588.5 | 832 m², 34.1 × 31.5 m, yaw 37.6° |
| Food court | way/1284688264 `amenity=food_court` | 30.7451787, 76.8102871 | 6656.4, 11573.4 | 259 m², 21.5 × 12.1 m |
| Small commercial building | way/1284688268 | 30.7450531, 76.8100345 | 6632.5, 11559.1 | 130 m², 18.8 × 6.9 m |
| "Marmeid Restaurant" (sic) | node/5850303488 `amenity=restaurant` | 30.745318, 76.8102542 | 6653.0, 11588.8 | point |
| Tourist information office | node/11918221159 | 30.7450423, 76.8100387 | — | point |
| Toilets | node/11897122930 | 30.7451752, 76.8100067 | 6629.6, 11572.6 | point |
| Drinking water | node/11897108275 | 30.7452102, 76.8101033 | — | point |
| SBI ATM | node/7104038219 | 30.7452345, 76.8101156 | 6639.9, 11579.3 | point |
| Boating (`amenity=boat_rental`) | node/3653659880 | 30.7447336, 76.8107144 | 6698.1, 11524.7 | point |
| Lake Boating Pier (platform lines) | way/469356928, way/604092099 | 30.74464, 76.81094 / 30.74497, 76.81074 | — | 85.1 m and 135.3 m |
| Pier area | way/469357606 `man_made=pier` | 30.7467479, 76.8103664 | 6661.2, 11747.5 | 233 m², 32.7 × 13.9 m |
| Small pier | way/1149685741 | 30.7470508, 76.8118372 | 6801.5, 11783.3 | 34 m², 10.6 × 3.2 m |
| Viewpoint | node/5839948187 | 30.7446553, 76.8104866 | 6676.5, 11515.7 | point |
| Watch tower (observation) | way/360812794 | 30.7452841, 76.8118383 | 6804.8, 11587.5 | 13.2 × 13.2 m |
| Bicycle parking | way/129720796 | 30.7440578, 76.8102159 | 6651.6, 11449.1 | 856 m², 56.5 × 17.2 m |
| Park | way/129720810 `leisure=park` | 30.7459523, 76.8081151 | 6447.1, 11655.8 | 11,086 m², 369.7 × 107.2 m |
| Broadleaved wood | way/604087742 | 30.7445369, 76.8103507 | 6663.7, 11502.4 | 1,417 m² |
| Lake Club (building) | way/156936968 | 30.7459788, 76.8098311 | 6611.3, 11661.4 | 1,443 m², 74.1 × 25.4 m |
| Lake Club Tennis Courts | way/156936966 (`check_date` 2025-02-07) | 30.7479139, 76.8115884 | 6776.1, 11878.6 | 9,546 m². 14 tennis pitches, 2 badminton, 1 swimming pool (374 m²). |
| Ticket shop | node/11897129643 | 30.7485602, 76.8099247 | — | point |
| Fitness station | node/11897115898 | 30.7490875, 76.8104258 | — | point |
| Bird Park (`tourism=zoo`) | way/1284450692 | 30.7506209, 76.811655 | 6777.6, 12178.8 | 55,342 m² |
| Woods cafe | node/11897107938 | 30.7511308, 76.8123752 | 6845.7, 12236.4 | point |

## 4. Parking (VERIFIED as OSM areas. Bay layouts UNVERIFIED.)

| OSM | Tags | Centroid | Area | Rectangle | Relation to lake |
|---|---|---|---|---|---|
| way/1155242709 | `amenity=parking` | 30.7461804, 76.8090187 | 3,114 m² | 177.6 × 18.3 m (linear) | Beside the Lake Club / complex approach |
| way/156936976 | `parking=surface` | 30.747769, 76.8107445 | 1,697 m² | 45.9 × 37.0 m | Beside the tennis courts |
| way/1284450713 | `amenity=parking` | 30.7487243, 76.8103795 | 2,362 m² | 74.6 × 40.3 m | North, near the Bird Park / ticket shop |
| way/1454849328 | `amenity=parking` | 30.740576, 76.8130244 | 582 m² | 57.7 × 10.1 m | South shore |
| way/1454849327 | `amenity=parking` | 30.7379572, 76.815267 | 816 m² | 57.8 × 14.1 m | South shore, about 60 m from the "Observation Tower" (`way/360812792`, 30.7387216 N 76.8155243 E) |
| way/1454849326 | `amenity=parking` | 30.7363896, 76.8179491 | 429 m² | 41.3 × 10.4 m | South shore |
| way/1454849325, 1436337572, 360443303 | `amenity=parking` | 30.7359–30.7395, 76.8245–76.8314 | 985 / 2,019 / 2,089 m² | — | East end, Garden of Silence |

There is no OSM `parking=*` separation of car and two-wheeler bays. Separate two-wheeler parking is **UNVERIFIED** (`09_`).

## 5. Road connections (VERIFIED names, OSM)

| Road | OSM (sample way) | Class | Notes |
|---|---|---|---|
| Sarovar Path | way/129584353 | secondary, `oneway=yes`, asphalt | Main approach along the south-west |
| Uttar Marg | way/1024118134 | secondary, asphalt | North-west approach (Capitol Complex side) |
| Vigyan Path | way/129584349 | secondary, oneway | |
| Himalaya Marg | way/129720591 | secondary | |
| Sukhna Path | way/129581122 and others | named path, asphalt, about 3.6 km total in the bbox | South (Sectors 6/7), towards the lake |
| Gurudwara Road | way/1213994982 | residential | |
| Stair n°1/2/3 | ways 1284688284, 1202222948, 1284688285 | steps, 40–50 m | Embankment stairs near the east end |

Public transport: OSM relations 16476602 / 16476619, "Bus 239: ISBT-43 ⇄ Sukhna Lake". The stop location has not been extracted yet.

## 6. Terrain

* **Elevation: UNVERIFIED.** The compiler has no DEM (`elevation_m = 0`), and no elevation source was read in this session. The plan is to acquire SRTM 1″ or ALOS AW3D30 (licences to be checked), sample it into the 128 m tile grid, and record it in the tile manifests.
* The lake lies at the foot of the Shivalik hills (Wikipedia). Expect rising terrain to the north-east. Magnitudes are unknown.
* **Bathymetry: UNVERIFIED.** Only average 2.4 m and maximum 4.9 m are published (Wikipedia). `05_` describes the approximation.

## 7. Integration with the world compiler

1. Add region `chandigarh_sukhna` to `config/tricity_regions.json`. Proposed bbox: the one used here (76.797–76.842 E, 30.728–30.762 N), about 4.3 × 3.8 km. Tile size 128 m. The tile ids follow automatically from the shared grid (the lake spans tiles x 51–69, y 82–92).
2. Reuse `extract_map.py` (OSM + Overture), `compile_region.py`, Roads V2 (`road_geometry.py`) and `validate_world.py`.
3. New compiler layers: lake water mesh (from relation 8421510), shoreline strip, promenade (from `way/1024118089` with its actual width once surveyed), pier decks, parking areas, park/wood land use.
4. Exclusion zone (like `amity_campus`) around the hero complex, so the hand-built complex is never overwritten by regeneration.
