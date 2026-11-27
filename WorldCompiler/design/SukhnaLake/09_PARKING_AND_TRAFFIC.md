# 09 · Parking and traffic

## 1. Verified parking areas (OSM)

| OSM | Tags | Centroid (lat, lon) | Local (x, y) m | Area | Rectangle (L × W, yaw) | Location |
|---|---|---|---|---|---|---|
| way/1155242709 | `amenity=parking` | 30.7461804, 76.8090187 | 6533.2, 11682.5 | 3,114 m² | 177.6 × 18.3 m, −53.9° | Linear lot along the approach west of the Lake Club. **Nearest car park to the hero complex.** |
| way/156936976 | `parking=surface` | 30.747769, 76.8107445 | 6695.6, 11861.3 | 1,697 m² | 45.9 × 37.0 m | Next to the Lake Club tennis courts |
| way/1284450713 | `amenity=parking` | 30.7487243, 76.8103795 | 6658.9, 11966.6 | 2,362 m² | 74.6 × 40.3 m | North, Bird Park / ticket shop |
| way/129720796 | `amenity=bicycle_parking` | 30.7440578, 76.8102159 | 6651.6, 11449.1 | 856 m² | 56.5 × 17.2 m | South of the complex. **OSM says bicycle. Two-wheeler (motorbike/scooter) use is UNVERIFIED.** |
| way/1454849328 | `amenity=parking` | 30.740576, 76.8130244 | 6926.8, 11067.5 | 582 m² | 57.7 × 10.1 m | South shore |
| way/1454849327 | `amenity=parking` | 30.7379572, 76.815267 | 7146.2, 10780.6 | 816 m² | 57.8 × 14.1 m | South shore |
| way/1454849326 | `amenity=parking` | 30.7363896, 76.8179491 | 7405.8, 10611.0 | 429 m² | 41.3 × 10.4 m | South shore |
| way/1454849325, way/1436337572, way/360443303 | `amenity=parking` | east end | — | 985 / 2,019 / 2,089 m² | — | Garden of Silence / regulator end |

**UNVERIFIED (survey):** bay markings, bay angles, capacity, entry/exit points, pay-and-park booths, barriers, height bars, two-wheeler zones, accessible bays, lighting, surface material (asphalt vs pavers), kerbs and tree islands.

Capacity estimates for planning only (not facts): the linear lot way/1155242709 is 18.3 m wide. That fits one row of 90° bays (5.0 × 2.5 m) plus a 6 m aisle (11 m), or two rows sharing one aisle (16 m). Along 177 m this gives roughly 70 (one row) to 140 (two rows) cars, before entrances and trees are subtracted.

## 2. Road connections (VERIFIED names)

Sarovar Path (secondary, one-way segments), Uttar Marg (secondary), Vigyan Path (secondary, one-way), Himalaya Marg (secondary), Sukhna Path (asphalt, south), Gurudwara Road (residential). Details are in `01_` §5. The dam-top promenade is **vehicle-free** (Wikipedia).

India drives on the left. The Roads V2 compiler already generates left-hand lanes, kerbs, markings and junctions from these OSM ways. The Sukhna region inherits that automatically once compiled.

## 3. Vehicle movement plan

| Topic | Plan |
|---|---|
| Lanes and junctions | Roads V2 (`road_geometry.py`) for every public road in the region, no hand placement |
| Car-park aisles | New compiler layer: parking areas from OSM polygons, aisle and bay generation by rules, entry/exit snapped to the nearest service road. Generated lanes are tagged `parking`. |
| Traffic AI | Future C++ traffic subsystem on compact lane-graph data (Antigravity audit recommendation), with no per-lane actors |
| Player vehicle | Chaos SportsCar (vehicle lab) for testing. Parking areas must pass the drive-test harness (no contact failures, kerb behaviour). |
| Pedestrian crossings | OSM `highway=crossing` nodes (17 in the bbox) become zebra markings plus a crossing marker for the NPC/traffic yield logic |
| Barriers and gates | 41 `barrier=gate` and 10 `barrier=chain` in the bbox (OSM). Lake-front ones to be surveyed. |
| Two-wheelers | Dominant in Indian traffic (INFERRED). A dedicated two-wheeler zone near the complex is UNVERIFIED. |

## 4. Assets

| Need | Existing | Gap |
|---|---|---|
| Bay and line markings | Bridge Painted Parking Lines (`vclldh3cw`, `vclldhacw`, `vclldhqcw`). Megascans/Bridge white/yellow road lines. Automotive `SM_PaintedStreetLines_*`. | Indian-style yellow-black kerb paint (`12_`) |
| Accessible bay | Bridge `ukppegsew` Painted Handicapped Sign | — |
| Parking and no-parking signs | Bridge `uknkefiqx` Parking Road Sign (0.62 m), `ukpnbdon` No Parking decal | Bilingual Indian signs (`10_`) |
| Barriers | Megascans Metal Barricade ×2, Concrete Barrier, Guardrail Kit. Tokyo barriers/bollards (stylised). | Boom barrier, ticket booth |
| Cones and delineators | Megascans/Bridge traffic cones ×6, delineator posts | — |
| Kerbs | Concrete Curb ×4, Automotive curbs | — |
| Carports / shade | TMBackyard `SM_Carport01/02` | Indian parking shade structures |
| Vehicles | SportsCar only | **Indian vehicle set** (hatchbacks, sedans, autos, scooters, motorbikes). Vehicle Variety Pack is not on disk. Decision needed. |
