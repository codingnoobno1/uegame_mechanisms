# 04 — Grass and ground cover (M3.7C, highest visual priority)

Code `m37/m37_vegetation.py`; profile `m37/profiles/vegetation_profile_m37_v1.json` (`VEG_CHD_V2_AVENUE_ROADSIDE` v1.0.0). Heights are **artistic targets**, not surveyed.

## Placement method
- **World-anchored jittered grid**: per archetype a grid of cell size `1/√density` on world coordinates; one candidate per cell, position/mesh/yaw/scale from a splitmix64 hash of (seed, archetype, cell i, cell j). The same world point always yields the same instance whatever the crop (slice and corridor agree where they overlap) and an edit to one archetype touches only that archetype (demonstrated, 15/19).
- **Clumping**: acceptance modulated by world-anchored value noise per archetype (wavelength 3–40 m, strength 0.35–1.0).
- **Zones from the real envelope** (0.5 m rasters, then exact tests): `median` (V4 median soil), `verge` (0–3 m from paving, not park), `park` (OSM leisure=park/garden, landuse=grass — Chandigarh green belts), `roadside` (3–40 m), `far` (40–100 m). Distances are measured from the actual paved envelope (V4 + kept legacy roads), so bands follow curves, width changes, junction mouths and window ends.
- **Mandatory exclusion (exact)**: every candidate is tested with an STR-tree `dwithin(clearance)` against the actual paved triangles: asphalt, gutters, kerbs (incl. median kerbs), footpaths, legacy paving/medians/footpaths, bridge decks; plus building footprints (+0.4 m), water, kept legacy prop foundations (0.6 m). Median planting also keeps clear of the hedge band. Parking/paved plazas are covered when they exist as paving in the data (none in these crops).
- **Colour**: grass archetypes pick the green or dry material per instance from the landscape GrassDry/GrassGreen weights at that point (+dither), so grass colour follows the ground's coherent dry patches and the seasonal `dryness` parameter.

## Archetypes (v1)
| ID | Zones / band | Meshes (existing assets) | Density /m² | Height target | Cull | Shadow |
|---|---|---|---|---|---|---|
| GR_MAINTAINED (maintained roadside + short lawn) | verge, park, median, 0–40 m | PN grass_02_01_*, 02_02_01/03 (flattened Z 0.18–0.34) | 2.6 | 5–15 cm | 70 m | off |
| GR_ROADSIDE (unmaintained) | roadside 2–40 m | PN grass_01_01/01_02/02_02 | 1.7 | 10–35 cm | 80 m | off |
| GR_TALL (occasional tall) | roadside/far 4–70 m | PN grass_01_03/02_03, STF GrassGroup03 | 0.10 | 30–60 cm | 120 m | off |
| GR_DRY_TUSSOCK (mid tier) | roadside/far 10–100 m | STF grass_bush01–04 | 0.018 | 45–65 cm | 220 m | on |
| GC_SPARSE_SOIL (sparse over soil) | on Soil/CompactDirt/Dust weight > 0.3 | STF GrassGroup01/02 | 0.35 | 15–30 cm | 60 m | off |
| GC_BROADLEAF_WEEDS | verge/roadside/median | STF PlantGroup01, LargePlant, AB Weeds_05 | 0.10 | 10–45 cm | 45 m | off |
| GC_LOW_CLOVER (low ground cover) | verge/park/median | STF clover01–03 | 0.25 | 1–4 cm | 35 m | off |
| GC_WILDFLOWERS | roadside/park | PN flower_04/06 | 0.03 | 20–40 cm | 50 m | off |
Variation: height (Z scale range), density (clump noise), rotation (0–360°), colour (green/dry per instance), clumping, dryness, coverage (on-layer rules). Seasonal dry grass is a parameter, not a separate asset set.

## Tiering
Near tier = all grass/ground cover within the 0–40 m road band, culled at 35–120 m from the camera; mid tier = sparse large tussocks/shrubs to 100 m from the road, culled at 220–300 m; beyond that the landscape material carries the grass read (green/dry patches + macro variation). No individual grass actors: one HISM component per (cell 64 m × mesh × colour) on one actor per cell.

## Evaluation of techniques
| Technique | Verdict |
|---|---|
| Landscape Grass Types | **rejected for M3.7**: density comes from weightmaps at landscape resolution (1 m here, 4 m in the master world), which cannot honour exact kerb/footpath/gutter edges; placement isn't reproducible offline for validation |
| Foliage instances (Foliage mode) | hand/brush placement, not reproducible from data |
| **HISM from offline data (used)** | exact exclusion, deterministic, validated offline, cell ownership for streaming |
| PCG | available in 5.3 but would move placement logic into editor graphs; the offline generator is what a future GeoWorld C++ module would consume — revisit for runtime/WP generation |
| Nanite foliage | not used (masked foliage, Android path, cost unmeasured) |

## Results
| | Slice (250 m window, 0.36 km² crop) | Corridor (2 windows + junction, 1.57 km² crop) |
|---|---|---|
| grass + ground-cover instances | 155,001 | 739,252 |
| instances on asphalt / gutter / paved footpath / kerbs | **0** | see 15 |
| instances inside their clearance | 0 | see 15 |
| min distance to paving | ≥ archetype clearance (0.10–0.15 m for grass) | same |
Overdraw/shadow/draw-call cost: 14_PERFORMANCE_REPORT (measured in the editor where possible; the in-game measurement needs a game session).
