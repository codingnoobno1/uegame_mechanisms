# 02 — Landscape Engine V2 (M3.7B)

Code: `WorldCompiler/m37/m37_world.py` (`stage_terrain`, `weights`). Profile: `m37/profiles/landscape_profile_m37_v1.json` (`LS_CHD_URBAN_PLAIN` v1.0.0). Unreal import: `UTricityTerrainEditorLibrary::ImportLandscapeFromManifest` (existing C++, unchanged).

## Inspection of what existed (VERIFIED)
| Item | Finding |
|---|---|
| DEM source | `Compiled_v3_corridor/corridor_82a_sukhna/terrain`: 3277 × 4285 vertices, 4 m spacing, uint16 (h − 32768)/64 m, origin elev 299.593 m; derived from Copernicus GLO-30 N30_E076 |
| Landscape actors used before | M3.6 pilot: 4 m crop, 63-quad components, 1 section, material `MI_RoadLabLandscape_4L` (4 layers, Grass/Soil/UrbanGround/RockShore), road grading = bury under footprint + 10 m blend |
| Vertical scale | Z scale 200 cm → 1/64 m (15.6 mm) per height unit |
| Collision | landscape collision mip 0 (full resolution) |
| WP | M3.6/M3.7 maps are non-World-Partition levels (Template_Default) — see 12_STREAMING_AND_LOD |

## Layer stack (each layer separate, ordered, individually switchable)
| Layer | What | Values (v1) | Confidence |
|---|---|---|---|
| L0 regional DEM | bicubic resample of the 4 m corridor DEM to 1 m | — | A (data) |
| L0b DSM relief filter | 30 m Gaussian low-pass | changes p95 1.65 m, max 5.0 m (slice) | INFERRED (GLO-30 is a DSM; no DTM/LiDAR available) |
| L1 micro relief | world-anchored value noise | ±3.5 cm, 7 m wavelength, faded to 0 within 3–8 m of paving | artistic (below DEM accuracy) |
| L2 road grading | see 06_ROAD_TERRAIN_BLENDING | bury 0.30 m under paving, ≥ 6 cm clearance within 1.6 m, verge 3 m @ 2 % fall, falloff 6–30 m by cut/fill (1:2.5) | engineering default C |
| L3 drainage swale | mechanism only, **disabled** | depth 0.12 m @ 4.5 m from footpath | not surveyed |
| L4 construction overrides | polygon list (empty) | set_z / offset | — |
| L5 water | OSM `natural=water` lowered 0.8 m | none in the corridor crops | A (OSM) |
| L6 manual corrections | polygon list (empty) | set_z / offset | — |

Gutters, kerbs and drainage channels come only from the road profile (V4 sweep), never from the DEM.

## Grid
1.0 m spacing, components of 126 quads (2 × 2 sections of 63). Slice: 631 × 631 vertices (25 components). Corridor: 1387 × 1135 vertices (11 × 9 = 99 components). 1 m resolves the footpath outer face and verge fall; the source DEM has no information below ~30 m, so the extra resolution only carries grading, not relief.

## Material weights (procedural, deterministic, world-anchored noise)
7 paint layers: GrassGreen, GrassDry, Soil, CompactDirt, Gravel, RoadsideDust, Rock (Megascans surfaces already in the project; paths in the profile). Rules: under paving → Soil (hidden); verge 0–3 m → 70/20/10 green/dry/dust; OSM parks/gardens (Chandigarh green belts) → mostly green; open ground → dry/green/soil mix; coherent patch noise (22 m, 3 octaves) drives green↔dry and bare-soil patches, drier with distance from the maintained edge; seasonal `dryness` 0.35 (also read by the grass colour); roadside dust strip 0–1.2 m from every paved edge; gravel shoulders along kept legacy roads; compacted aprons around buildings (4 m); rock only above 28° slope (none on this plain). Weights normalised to 255 per vertex.

## Outputs
`WorldData/M37/<config>/terrain/`: `heightmap_u16.r16`, `weightmap_<Layer>.r8`, `terrain_manifest.json` (profile hash, layers applied, stats, output hashes), `analysis_rasters.npz` (0.5 m rasters reused by vegetation/validation).

| Stat | Slice | Corridor |
|---|---|---|
| vertices | 398,161 | 1,574,245 |
| max cut / fill after DSM filter | 1.18 / 0.63 m | 1.37 / 1.19 m |
| paved fraction of crop | 5.9 % | 6.1 % |
| generation time | ~11 s | ~45 s |

## Landscape material
`/Game/Tricity_UT/Experiments/M37/Materials/M_M37_Landscape_V2` (+ `MI_M37_Landscape_V2`, layer infos in `/M37/Landscape/Layers`): per layer near (2–4 m) / far (14–25 m) tiling blended by pixel depth 15–75 m, normal + roughness, world-space macro tone variation (two noise octaves), far normal flattening, `SeasonDryness` parameter warming the green grass layer, MPC wetness darkening/roughness and dust tint. Shared-wrap samplers (SM5 PC). RVT: **not used** — not measured, so not justified yet (see 14).
