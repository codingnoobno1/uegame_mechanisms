# 13 — Compatibility with a future C++ GeoWorld plugin

M3.7 keeps all generation logic in the Python WorldCompiler, independent of UI and of any map: the Unreal builder only **bakes** versioned data. Every stage has a data contract a future GeoWorld module can consume unchanged.

| Future module | M3.7 producer today | Contract (file / schema) | Versioned by |
|---|---|---|---|
| GeoWorldCore | `tricity.geo.WorldFrame`, `config/tricity_regions.json` | local metres ENU, Unreal = (x, −y, z)·100 | config SHA (recorded in validation) |
| GeoWorldGIS | OSM snapshot + `OsmRoads` chains (aliases), building registry, OSM parks/water | `osm_corridor_arterials_landuse.json`, `building_chunks_256m/*.json` | snapshot date, file SHA |
| GeoWorldTerrain | `m37_world.py stage_terrain` | `terrain_manifest.json` (tricity-terrain-manifest-v1: grid, landscape import block, layers applied, stats, output SHA), `heightmap_u16.r16`, `weightmap_*.r8`, `analysis_rasters.npz` | `landscape_profile` id/version/SHA |
| GeoWorldRoads | `tricity/road_v4/compile_v4.py` | segments registry, `manifest.json`, `chunks/*.json`, `lanes.json` (tricity-lanes-v1), `interfaces.json` (tricity-road-interface-v1), `roadside.json`, `footprint.json` | factory version, profile/marking registry, content SHA |
| GeoWorldJunctions | not implemented (M3.8) | `sector_interfaces.json` (tricity-sector-connection-interface-v1) records where junctions must attach | — |
| GeoWorldBuildings | `m37_buildings.py` | `buildings_index.json` (stable IDs, grammar, chunk), `chunks/B_i_j.json` mesh buffers (v, t, uv0–2) | `building_profile` id/version/SHA |
| GeoWorldVegetation | `m37_vegetation.py` | `vegetation_index.json` (cells, per-archetype SHA), `cells/C_i_j.json` (archetype → mesh|variant → [x, y, z, yaw, sx, sy, sz]), `hedge.json` | `vegetation_profile` (per-archetype SHA) |
| GeoWorldCompiler | `build_configs_m37.json` + stage scripts | config → segments + profiles + workdir | config file |
| GeoWorldRuntime | EXP01 `ATricitySectorAnchor`/streaming subsystem (C++, tracked) | interface records name the anchor fields (EntranceLocation, footprint, data layer) | — |
| GeoWorldEditor | `build_m37_ue.py`, `capture_m37_ue.py`, `probe_*` | consumes only the files above | script in git |

Rules followed: deterministic seeds (splitmix64 hashes of seed + archetype + world cell; never Python `hash()`), world-anchored noise (independent of crop), stable IDs (OSM way IDs, lane IDs `LN_<road>_<window>_<cw>_K<k>`, building registry IDs, cell IDs `C_i_j`/`B_i_j`), content hashes per output, profile versions with changelogs, region ownership (cells/chunks), and an incremental test (15). The C++ module would replace the Python stages one by one behind the same files; no Unreal asset is the source of truth for geometry.

No C++ was changed in M3.7. Engine facts relied on (VERIFIED in `UE_5.3/Engine/Source`): `FSpatialHashRuntimeGrid` defaults `CellSize 12800`, `LoadingRange 25600`, `HLODLayer nullptr`; `ULandscapeInfo`/`ALandscape::Import` signature used by `UTricityTerrainEditorLibrary`.
