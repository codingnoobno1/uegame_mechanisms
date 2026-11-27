# 10 — Tribune Chowk and corridor geography

Source: OSM Overpass snapshot 2026-11-25 (ODbL) in `WorldData/Raw/corridor_amity_sukhna/osm_corridor_arterials_landuse.json`; world frame EPSG:32643, origin Amity 82A (local metres, x east, y north). Analysis reproducible with the chain/junction code in `tricity/road_v4/compile_v4.py` (`OsmRoads`).

## Tribune Chowk (VERIFIED in OSM)
- 8 ways tagged `junction=roundabout`, `highway=trunk`, `ref=NH5` (129450481, 1215033747, 1215089855, 1215094082, 1215094083, 1216226535, 1216226536, 1216226545), ring centred ≈ (4790, 6970) local m, radius ≈ 45 m.
- Purv Marg NE-bound (A) enters at (4745, 6966); SW-bound (B) leaves at (4776, 6931). Slip roads (`trunk_link`) at aliased A-chainage 3304.1 (A) and 3286.8 (B).
- The SW-bound approach between the chowk and (4599, 6812) is named **`Parv Marg`** in OSM (ways 129450337, 1215040820; same `ref=NH5`, `lanes=2`, `oneway=yes`) — a spelling variant handled by `osm_name_aliases`.
- History/current state (e.g. flyover proposals or works at Tribune Chowk) is **UNVERIFIED**: not in the data snapshot, no licence-clean recent imagery. The game keeps the OSM roundabout.

**Decision**: a correct roundabout needs the M3.8 junction model (kerb returns, splitter islands, circulatory markings, lane connectivity). M3.7 does **not** invent one; the existing traversable legacy v3 junction is kept and the V4 window ends 25 m before the slip roads with a validated V3→V4 seam.

## Junctions along the M3.7 corridor (aliased A-chainage; A chain head at (2564, 5309))
| A-s (m) | Side | Node (local m) | Other way | Treatment |
|---|---|---|---|---|
| 2217.8 | B | (3845, 6243) | tertiary (left-in/left-out side road) | legacy; W1 starts 25 m after |
| 2243 – 2596 | — | — | — | **V4 window W1 (`PURV_M37_S`, 353 m)** |
| 2621.2 | A | (4153, 6506) | trunk_link | legacy junction J_PM_SECTOR_CROSSING |
| 2648 / 2657 | A, B | (4175, 6523) / (4189, 6517) | tertiary crossing road | 〃 |
| 2703 / 2712 | A, B | (4219, 6555) / (4233, 6550) | tertiary crossing road | 〃 |
| 2742.9 | B | (4258, 6569) | trunk_link | 〃 |
| 2775 – 3262 | — | — | — | **V4 window W2 (`PURV_M37_N`, 487 m)** |
| 3286.8 / 3304.1 | B / A | (4698, 6887) / (4702, 6912) | trunk_link | legacy (Tribune Chowk approach) |
| 3361.8 / 3374.2 | B / A | (4776, 6931) / (4745, 6966) | Tribune Chowk roundabout | legacy |
Total V4 per carriageway: 840 m inside a ≈1,020 m corridor (A-s 2243 → 3262) with one kept legacy junction in the middle and Tribune Chowk at the north end. Calibration slice W0 (`PURV_M37_SLICE`): A-s 2790–3040 (overlaps the M3.6 pilot window for before/after).

Lane directions: A = NE-bound, B = SW-bound, left-hand traffic (`lht_side_violations 0`); 2 lanes per direction in OSM for every way in both windows (`lanes=2`). Junction-free windows: 0 OSM junction nodes inside (compiler report). Alignment to OSM: max shift 0.036 m.

## Current world snapshot
The kept junctions are the legacy road_solver_v3 geometry (traversable; v3 defects remain: world-aligned asphalt with ghost dashes, 3.0/4.5 m dashes). Their visual/collision chunks are copied into the M3.7 map clipped by the V4 footprints (0 duplicate roadway triangles left inside V4).
