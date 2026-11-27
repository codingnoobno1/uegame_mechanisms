# 03 — Geographical Road Hierarchy & Registry

## Verified starting point
- One coordinate contract (VERIFIED `config/tricity_regions.json`): EPSG:32643, world origin Amity 82A, X east, Y south, Z up, 1 m = 100 uu. Every compiled stream already uses it (corridor chunks, nav graph, EXP01).
- Stable identifiers today: OSM way ids, `edge_id` (nav graph int), lane ids `<edge_id>:<d><i>` (solver), chunk ids `C252_pXXXX_pYYYY`. Edge ids are **positional integers** (not stable across recompiles) — INFERRED risk.

## Proposed hierarchy (data, not levels)
`World → Region (Chandigarh / Mohali / Panchkula / future) → Corridor (named, e.g. COR_PURV_MARG) → Segment (homogeneous profile, chainage range) → Junction (node with legs) → Lane (directional, connectivity) → SectorConnection (contract, doc 09)`

| Entity | Stable id rule | Key fields |
|---|---|---|
| Corridor | `COR_<region>_<name>` | ordered segment list, class family, display names |
| Segment | `SEG_<corridor>_<chainage_start_m>` + content hash of source geometry | centreline (EPSG:32643 polyline + Z), profile_id, chainage range, variation seed, source OSM ways |
| Junction | `JN_<osm_node_id>` | type (roundabout/signal/priority/merge), legs (segment end + bearing), control, islands |
| Lane | `LN_<segment>_<dir><index>` | width, turn permissions, successor/predecessor lanes, speed |
| SectorConnection | `SC_<sector>_<junction>` | doc 09 |

Supported road kinds: regional highway, urban arterial (V2), sector-dividing (V3), collector (V5), local (V6), market (V4), service lane, parking access, roundabout, bridge/flyover, underpass, mountain road (future). Mapping to the existing RC01–RC16 classes is 1:n (class = default profile family; segment may override).

## Decisions proposed
1. Registry lives as versioned JSON next to compiled data (`WorldData/Registry/roads_v4/…`), generated from OSM + overrides; Unreal reads it, never edits it.
2. Segment ids keyed by corridor + chainage + geometry hash so a recompile of unrelated roads does not renumber.
3. Lane graph exported per segment (solver already produces `lanes_3d`) and versioned with the segment.
4. No per-segment coordinate origins (prevents seams); chunk origins remain derived from the global grid.

## Dependencies
OSM extraction (existing), classifier v3, solver v3 nav stream, GPS subsystem (consumer), sector grammar registry (doc 09).

## Unresolved / risks
- Edge-id stability: GPS and arrival zones reference nav data — migration must keep the M3.6 nav graph readable (doc 15).
- Segment splitting rules at profile changes vs OSM way breaks.
- Z source: road reference DEM from GLO-30 (a surface model with 2–8 m building/tree bumps, observed in EXP01) — needs bare-earth correction or survey points for flyovers/underpasses.
