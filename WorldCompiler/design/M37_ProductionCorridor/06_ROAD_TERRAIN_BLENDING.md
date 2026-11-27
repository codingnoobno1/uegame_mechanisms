# 06 — Road ↔ terrain blending (M3.7B, generalised from the M3.6 local fix)

M3.6 fixed terrain poking through the road locally (bury under the V4 footprint, 10 m blend, clamp 10 cm under legacy roads). M3.7 replaces this with one rule set that applies to **every** paved surface in the crop: V4 asphalt, gutter, kerbs, footpath, median soil, and the kept legacy v3 roads/footpaths/medians at junctions.

## Algorithm (`m37_world.py`, layer L2, 0.5 m analysis raster, sampled every 1 m for the landscape)
1. Rasterise every paved triangle (V4 + kept legacy) → lowest surface height `S` per pixel; bridge decks rasterised separately.
2. `d` = distance to the nearest paved pixel, `z_edge` = surface height there (EDT with indices).
3. Target outside paving: `zt = z_edge − 0.06 − 0.02·min(d, 3 m)` (2 % verge fall away from the footpath).
4. Falloff beyond the verge to the (filtered) DEM over `L = clamp(|zt − z|·2.5, 6, 30)` m with a smoothstep — wide where the road is in cut/fill (1:2.5 batter), short where it is at grade.
5. **Hard guarantee**: every vertex within 1.6 m of any paved pixel is clamped to `min(S within 1.6 m) − 0.06`; every vertex under paving to `S − 0.30`. Because a landscape triangle's vertices are ≤ 1.42 m apart on the 1 m grid, any point of the rendered landscape under or next to paving interpolates only clamped vertices, so the terrain cannot rise above the paved surface anywhere, whichever diagonal Unreal uses.
6. Bridges/underpasses: under a deck the terrain keeps its natural height but is clamped `deck − 2.5 m` (none in the M3.7 crops; mechanism tested only by code path).

Configurable in the profile (`L2_road_grading`): bury depth, clearance band, clearance, verge width/fall, falloff min/max/batter.

## Results (VERIFIED, `m37_validate.py`)
Every paved triangle sampled at ≤ 0.25 m; landscape height evaluated with **both** quad diagonals (worst case).
| Surface | Samples (slice) | Terrain within 5 mm of or above the surface | Highest terrain relative to surface |
|---|---|---|---|
| V4 road, gutter, kerbs, footpath, median | 758,798 | **0** | −9.1 cm |
| Kept legacy paving | 1,211,080 | **0** | −5.8 cm |
Corridor figures: see 15_ENGINEERING_VALIDATION.

## Grass never through paving
Separate from terrain: every vegetation instance is tested against the exact paved triangles grown by its archetype clearance (04). Result: 0 grass/ground-cover instances on asphalt, gutters, kerbs, footpaths or legacy paving.

## Limits
- The footpath slab's outer face drops 0.20 m; with the 6 cm clearance + 2 % verge the terrain meets that face, it does not overlap the slab top. Where the DEM is far above the road (cut > ~1 m) the 1:2.5 batter is a plain slope (no retaining wall generated).
- Legacy v3 roads keep their own (flat) shape; the blending adapts the terrain to them, not vice versa.
