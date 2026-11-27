# 17 — Asset manifest

Machine-readable: `M37_GENERATION_MANIFEST.json` (inputs + SHA, outputs + SHA, local-only list, reproduction, rollback), `m37/data/M37_ASSET_AUDIT.json` (140 audited meshes), `m37/profiles/vegetation_profile_m37_v1.json` (`asset_library`, verified paths), `m37/data/M37_<CONFIG>_BUILD_REPORT.json` (what each map contains).

## Created by M3.7 (all under `/Game/Tricity_UT/Experiments/M37/`, local-only — `Content/` is git-ignored, every item is regenerable by `build_m37_ue.py`)
| Folder | Assets |
|---|---|
| `/` | `LV_PurvMarg_CalibrationSlice`, `LV_PurvMarg_ProductionCorridor`, `BP_M37GameMode`, `_Lookdev/LV_M37_AssetLookdev` (audit scratch map) |
| `Textures/` | `T_M37_AsphaltClean_D/_N/_ORM` (4096², derived from Epic AutomotiveBridgeScene `T_Asphalt_Cracked_*`) |
| `Materials/` | masters `M_M37_RoadSurface` (+`_V2` for turf sampler types), `M_RoadV4_Paint` (M3.7 copy), `M_M37_Landscape_V2`, `M_M37_Facade`, `M_M37_SimpleSurface`, `M_M37_LampEmissive`; MIs `MI_M37_Asphalt_{ChdAged,New,Highway,Residential,DustyEdges}`, `MI_M37_{Gutter,Kerb,Kerb_BW,Footpath,MedianTurf,Paint_White}`, `MI_M37_Landscape_V2`, `MI_M37_Facade_<grammar>` ×6, `MI_M37_{Roof,CompoundWall,HedgeCore,LampHead,Grass_Dry}` |
| `Landscape/Layers/` | 7 layer infos (GrassGreen, GrassDry, Soil, CompactDirt, Gravel, RoadsideDust, Rock) |
| `Meshes/<segment>/` | `SM_V4Vis_*` / `SM_V4Col_*` per V4 chunk (W0 12, W1 16, W2 22 chunks) |
| `Meshes/Buildings_<config>/` | `SM_M37Bld_B_i_j` (slice 46, corridor 118) |
| `Meshes/Legacy_<config>/` | clipped legacy v3 visual/collision chunk copies (slice 6+6, corridor 27+27) |

## Reused (read only, never modified)
| Source | Use | Licence / status |
|---|---|---|
| PN OpenWorldFoliage (15 grass + 4 flower meshes, `MI_OpenWorldFoliage`) | grass archetypes | UE marketplace, in project |
| STF LandscapePro (grass groups, clover, grass bushes, bush01, weath/nettle groups, green trees 01/02) | ground cover, shrubs, hedge shell, trees | UE marketplace, in project |
| Epic AutomotiveBridgeScene (`SM_Weeds_05`, asphalt scan) | weeds, clean asphalt source | Epic sample content |
| Quixel Megascans (2K grass/soil surfaces, gravel, rock, concrete pavement) | landscape layers, gutter, median turf | Megascans/Fab UE licence |
| TricityAssetExchange EXP01 sets (kerb, painted kerb, footpath, plaster, brick, cement, parapet concrete) | road edges, facades, roofs, compound walls | project-owned |
| SukhnaLakeRealism kit (twin-arm lamp, drain grate) | furniture | project (placeholder quality) |
| Legacy v3 corridor chunks/props | kept junctions | project-generated |

Asset reuse statistics: 43 library meshes referenced by the vegetation profile (40 placed after the oak was rejected), 7 Megascans landscape sets, 9 exchange material sets, 2 furniture meshes; **new authored source assets: 0** (only derived textures, generated meshes and materials).

## Requested (not available — `D:\uegame\TricityAssetExchange\requests\m37_production_corridor_requests.json`)
Neem, arjun, jamun, peepal/banyan, amaltas/gulmohar, royal palm trees; trimmed hedge kit; bougainvillea/tecoma/hibiscus; doob grass; genuine clean asphalt scan; Chandigarh streetlight with photometry; user's own Purv Marg photos.
