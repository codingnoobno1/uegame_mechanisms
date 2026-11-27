# 06 · Mountain and forest streaming (W5) — Shivalik foothills

Registry: `contracts/terrain_proxy_registry.json` · figures: `fig02_world_tiles_representations.png`, `fig05_mountain_transition.png`.

## 1. Facts
- Elevation source: **Copernicus GLO-30 DSM** tile `N30_E076` (on disk, `WorldData/Raw/dem`, SHA in tile registry). It is a 30 m
  *surface* model resampled/interpolated by the compilers — **not** new high-resolution topography. Every terrain record keeps
  `dem_confidence` and `elevation_is_interpolated_glo30 = true` (VERIFIED in registry generation).
- On the lattice, the north-east tiles rise to **+300 m local** (~600 m EGM2008) around ENU (14–15 km, 13–15 km) (VERIFIED from tile registry).
- The main Shivalik ridge north of Chandigarh and the **Morni hills** (east of 77° E) are **outside the 360-tile lattice**; Morni is outside
  the only DEM tile on disk → requires GLO-30 `N30_E077` (and possibly `N31_*`) — **input missing, UNVERIFIED**.

## 2. Representation chain (same DEM in every band)
```
R0 skyline silhouette   ring beyond the lattice, 250 m sampling, 1 mesh per 8 km sector, atmosphere/fog does the depth
  → R1 regional proxy   per 2,016 m regional tile, 63 m sampling, canopy colour baked into vertex colour / low-res texture
  → local landscape     Compiled landscape + landscape streaming proxies / landscape HLOD (LandscapeHLODBuilder exists in 5.3 [ENG])
  → detailed terrain    full landscape components + foliage (FoliageGrid)
  → gameplay terrain    collision Activated (TerrainGrid) before the player can reach it
```
| Separate thing | Representation | Residency |
|---|---|---|
| distant silhouette | R0 mesh | always (client) |
| regional proxy | R1 mesh | when the regional tile's TerrainGrid cells are not loaded |
| actual terrain | landscape | TerrainGrid |
| terrain collision | landscape collision (part of landscape) | TerrainGrid; server: see doc 16 |
| canopy proxy | R1 vertex-coloured canopy + HLOD of trees (Instancing) | R1/R2 |
| detailed vegetation | foliage instances | FoliageGrid (small range) |
| trails | spline/road actors | TerrainGrid |
| rocks | HISM | FoliageGrid |
| ambience | region audio (always) + point sources | AudioRegion |
| wildlife/gameplay | population manager (doc 15) | Activated cells only |

## 3. Preventing the listed artefacts
| Artefact | Prevention |
|---|---|
| mountains change shape | all bands sample the **same DEM** with the same datum (H0 = 299.593 m EGM2008); proxies are decimated by error-bounded simplification (max vertical error ≤ 2 m at R1, ≤ 10 m at R0) so ridgelines are preserved |
| double terrain / z-fight | R1 proxies sit **0.5 m below** the landscape (skirted) and are hidden per regional tile once its TerrainGrid cells are visible; never both visible at the same spot for more than one frame |
| gaps | proxies carry vertical skirts (≥ 10 m) along tile edges; shared-halo seam rule from the terrain contract |
| floating vegetation | canopy proxies are baked from the same DEM; detailed foliage only on loaded landscape |
| horizon discontinuity | R0 ring overlaps the lattice by one regional tile; fog/atmosphere start distance > R1 range |
| missing collision | movement gating: no entry into a cell whose collision is not Activated (doc 14 fallbacks) |
| wrong heights at transitions | R1 heights = landscape heights at the same sample points (both from the compiled grid) |

## 4. Decisions needed from Antigravity (terrain owner)
1. Acquire GLO-30 `N30_E077` (+ `N31_E076/E077` if visible ridgelines need them) — licence: Copernicus DEM is free to use with attribution (to be confirmed by Antigravity).
2. Add `shivalik_foothills` as a **terrain-only region** in `region_registry.json`.
3. Confirm whether R1 proxies are produced by the terrain compiler (preferred) or by the HLOD pipeline.
