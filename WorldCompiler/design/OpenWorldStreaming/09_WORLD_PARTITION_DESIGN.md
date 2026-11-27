# 09 · World Partition design (PROPOSED experiments)

## 1. Current (VERIFIED)
- One `MainGrid`: **256 m cells, 768 m loading range**, no block-on-slow-streaming, no grid HLOD layer.
- Default HLOD layer `..._HLOD0_Instancing`; 49 stale template HLOD actors.

## 2. Logical planning cells vs runtime cells
- **Logical planning cells (100 m)** are for authoring and budgeting only. They use half-open centroid ownership (`floor((p+1000)/100)`), so all 1,370 buildings are owned exactly once (V08).
- **Runtime cells** are what the engine streams; WP assigns actors by its own bounds/location rules (`wp.Runtime.RuntimeSpatialHashPlaceSmallActorsUsingLocation` exists in 5.3).

| Grid | Cells (in 2,048 m square) | Non-empty | Max buildings / cell | Median (non-empty) | Max massing tris / cell |
|---|---:|---:|---:|---:|---:|
| 100 m planning | 400 | 233 | 26 | 5 | 788 |
| 128 m runtime (experiment A) | 256 | 165 | 35 | 7 | 868 |
| **256 m runtime (current)** | 64 | 53 | **73** | 22 | 1,664 |

Massing triangles are exact-polygon extrusions only. Real kits will be roughly 10–1,000× heavier per building at LOD0. That is why cell size matters once facades exist.

## 3. Experiments to benchmark (none approved)
| ID | MainGrid | Other grids | Purpose |
|---|---|---|---|
| A | 128 m / 384 m | — | finer cells for dense rows |
| B | 256 m / 768 m (current) | — | baseline |
| C | 128 m / 384 m | **TerrainGrid 256 m / 768 m** for landscape proxies and collision-critical ground; `bBlockOnSlowStreaming` only on TerrainGrid | collision-first, as GTA ensures COL near the player |
| D | C + HLOD L0 256 m / 1,024 m + L1 1,024 m / 4,096 m + skyline layer (not spatially loaded) | — | full hierarchy (10) |

**Future extension** (Mohali, Chandigarh, Panchkula): the grids stay global. TMA's macro-tile lattice (252 m / 1,008 m) is an offline compilation unit, not a WP grid. Runtime cell sizes are owned here and should be powers of two of 128 m for HLOD alignment (`wp.Runtime.RuntimeSpatialHashUseAlignedGridLevels`).

## 4. Lifecycles by content type (PROPOSED)
| Content | Strategy |
|---|---|
| Terrain + ground collision | TerrainGrid (larger range); never unloaded while the player is within range; no HLOD collision |
| Roads (meshes) | MainGrid; HLOD L0 asphalt only; kerbs/markings excluded from HLOD |
| Lane splines (1,400 data actors) | move to a non-rendering data layer or a single per-sector data asset (UNVERIFIED cost today) |
| Static building exteriors | MainGrid + HLOD L0/L1 |
| Enterable interiors | not in WP cells; on demand via InteriorStreamingSubsystem (13) |
| Street infrastructure (poles, signs) | MainGrid, small cull distances, excluded from HLOD |
| Vegetation | HISM per cell; Instancing HLOD for large trees only |
| Traffic, pedestrians, vehicles, physics | pooled, significance-managed around the player; never in HLOD |
| Navigation | navmesh per cell or invoker-based (UNVERIFIED current state) |
| Audio | ambient zones by block character; no per-building actors |
| Interactives / gameplay state | server-authoritative save subsystem; WP unload never deletes state |

**Rules:**
- No giant always-loaded Blueprint.
- Audit cross-cell hard references with the WP editor reports before Phase 3.
- Actors carry TMA ownership tags (`compiler_ownership_schema.json`) so streaming and HLOD passes preserve ownership.

`registries/streaming_cell_plan.json` has per-cell counts for all grids. `registries/runtime_streaming_profile.json` maps TMA Coverage A/B/C to grid and HLOD (draft).
