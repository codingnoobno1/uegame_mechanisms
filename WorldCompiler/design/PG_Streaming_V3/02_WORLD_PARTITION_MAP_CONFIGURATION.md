# 02 · World Partition map configuration

Existing grids (VERIFIED, `Content/Tricity_UT/RoadLab/Maps/*.ini`, Antigravity-owned):
| Map variant | Grids |
|---|---|
| RoadLab 128 m | `MainGrid` 12800 / range 76800, `CollisionGrid` 12800 / 76800, block on slow streaming |
| RoadLab 252 m | both 25200 / 75600 |
| RoadLab 256 m | both 25600 / 76800 |
`TerrainGrid`, `FoliageGrid` and a building grid exist only as proposals (EvolvableOpenWorld docs 04–06), not in any map.
`Tricity_Master` has an Instancing HLOD layer (`Tricity_Master_HLOD0_Instancing`) — production map, not modified.

Decision for `LV_PremiumPG_StreamingLab` (isolated, our lab): **reuse the RoadLab 128 m grid pair unchanged** (same names, sizes,
ranges, origin 0,0), converted with the engine's `WorldPartitionConvertCommandlet` + per-map ini (`convert_variants.ps1` pattern).
WorldFrame: the lab uses the same ENU→Unreal mapping as every OWS map (x = E·100, y = −N·100, origin = WorldFrame origin), so the
PG sits at its real coordinates. No new coordinate system, no new grid names. A future `BuildingGrid` is configurable via the ini only.
Persistent-world ownership (roads, traffic, weather, sun) stays with the world; the interior level never contains a sun, sky, fog or
post-process that is global.
