# 08 · Sukhna Lake Hero Landmark Terrain & Override Design (Phase 5)

This document defines how the `TerrainCompiler` and `HydrologyCompiler` support **Sukhna Lake** (Chandigarh, ~`13.43 km` NE of Amity University Punjab) as a future hero landmark combining real Copernicus GLO-30 foothills topography with manually authored terrain overrides (`terrain_override_registry.json` + Edit Layer 4 `TRC_Manual_Overrides`), aligned cleanly with `WorldCompiler/design/SukhnaLake/`.

---

## 1. Verified Geographical Envelope & OSM Features

All coordinates use the single shared Tricity `WorldFrame` (`EPSG:32643`, Amity origin `30.641744° N, 76.738906° E`):

| Element | OSM Reference (Verified) | Local ENU Coordinates / Dimensions | Provenance Status |
|---|---|---|---|
| **Lake Polygon** | `relation/8421510` (`natural=water`, `water=lake`, outer `way/604092100`, 217 vertices) | `x ∈ [6621, 8837] m`, `y ∈ [10587, 11880] m` (`2,217 × 1,293 m`, `1.368 km²`, perimeter `8.46 km`) | `VERIFIED_OSM` |
| **Compiler Tile Span** | `128 m` shared Tricity grid | `ix ∈ [51, 69]`, `iy ∈ [82, 92]` (`chandigarh_sukhna` proposed `4.3 × 3.8 km` region) | `VERIFIED_OSM` |
| **Islets (4 inner rings)** | `way/360445772` ("Shoe island", `6,752 m²`), `way/1284688298/299/300` | Shoe island at `(6794.1, 11600.7) m`, beside Watch Tower `way/360812794` (`13.2 × 13.2 m`) | `VERIFIED_OSM` |
| **Engineered Bund / Promenade** | `way/1024118089` (`highway=pedestrian`, `surface=paved`, `2,494.8 m`) | SW complex `(6664, 11620) m` → East end `(8547, 10916) m`, avg `16 m` from water edge | `VERIFIED_OSM` (width/wall profile `UNVERIFIED` pending survey) |
| **Dam & Regulator Spillway** | `way/1284688290` (`waterway=dam`, `260 m`, `2,671 m²`) | East end beside Garden of Silence (`way/360443301`, `9,731 m²`) | `VERIFIED_OSM` |
| **Main Public Complex** | `way/156936967` (`832 m²`), Lake Club `way/156936968` (`1,443 m²`), food court `way/1284688264`, piers `way/469357606` / `1149685741` | Centred near `(6631, 11588) m` on SW shore | `VERIFIED_OSM` |
| **Adjacent Foothills & Forest** | Sukhna Wildlife Sanctuary (`way/677724717`, `23.3 km²`), `7` forest ways, `5` wood ways, `2` wetlands (`way/1284688297`), `3` canals, `2` streams | North & East boundaries rising into Shivalik foothills | `VERIFIED_OSM` |
| **Absolute Elevation (GLO-30)** | `N30_E076` (`dem_survey_N30_E076.json`) | Lake centroid **`352.50 m`** EGM2008 (`+52.91 m` above Amity); `4 × 4 km` Sukhna basin + Shivalik foothills span **`338.40–459.83 m`** (`+38.81 m` to `+160.23 m` rel, **`121.43 m`** relief, max slope `30.18°`) | `VERIFIED_DEM` (promenade-to-water vertical drop still requires site survey) |
| **Bathymetry (Depth)** | Published mean **`2.4 m`**, max **`4.9 m`** (Wikipedia; siltation reduced volume to ~56%) | Synthetic smoothstep bed profile (`bathymetry: synthetic`) | `VERIFIED_PUBLISHED` summary; full depth map **`UNAVAILABLE`** |

---

## 2. Landscape Footprint & Shivalik Foothills Framing

Because Sukhna Lake sits directly beneath the rising Shivalik foothills, its terrain region (`chandigarh_sukhna`) must capture both the lake basin and the immediate northern/eastern hill backdrop:
- **Recommended Landscape Block:** **`4033 × 4033`** vertices (`32 × 32` components of `126 m` = `4,032 × 4,032 m` at `1.00 m/quad`, `ZScale = 200.0` matching global Tricity datum!) spanning `x ∈ [5500, 9532] m`, `y ∈ [9600, 13632] m` (exact snapping aligned to the global `2,016 m` / `4,032 m` Tricity Landscape macro-grid!).
- **Distant Shivalik Mountain Backdrop:** Beyond `chandigarh_sukhna`, adjacent Panchkula/Shivalik `4033 × 4033` tiles (or HLOD0 distant terrain meshes) provide continuous rising silhouettes visible from the Sukhna promenade without artificial skybox cutoffs.

---

## 3. Dual-Regime Shoreline Carving & Synthetic Bathymetry

Sukhna Lake exhibits two sharply contrasting shoreline geometries that `HydrologyCompiler` models separately:

### 3.1 Lake Water Surface & Synthetic Bathymetry (`TRC_Hydro_Carve`)
1. Lock constant lake surface elevation `z_lake_m` from conditioned GLO-30 mean over `relation/8421510` (overridable once surveyed in `terrain_override_registry.json`).
2. Compute Euclidean signed distance $d(x, y) \ge 0$ inward from the outer shore ring (`way/604092100`) and outward from all 4 inner islet rings.
3. Carve lakebed depth:
   $$D(d) = D_{\max} \cdot \text{smoothstep}(0, R_{\text{shelf}}, d), \qquad D_{\max} = 4.9\text{ m}$$
   solving numerically for $R_{\text{shelf}}$ at compile time so the area-weighted mean depth over the `1.368 km²` basin matches **`2.4 m`**, tagged explicitly `provenance: "SYNTHETIC_ESTIMATE"`.
4. **Islets (`way/360445772` Shoe Island, etc.):** Protected from lakebed carving; rise cleanly from lakebed at `1:4` natural bank slopes to `z_lake_m + 1.5 m` (or surveyed height), painted with `WetSoil` → `HealthyGrass` + `RiverbedSediment` margin.

### 3.2 South-West / South Engineered Dam & Promenade Edge
Along shoreline segments within `30 m` of promenade `way/1024118089` and dam `way/1284688290`:
- Terrain grades sharply to a **stepped/vertical concrete-stone bund profile** (`1:1` hidden terrain backing behind a deterministic modular retaining wall & coping mesh, height placeholder `z_promenade = z_lake_m + 2.2 m` marked `UNVERIFIED` pending P1 site survey from `SukhnaLake/06_PROMENADE_AND_LANDSCAPE.md`).
- Embankment stairs (`Stair n°1/2/3`, ways `1284688284`, `1202222948`, `1284688285`) connect parallel footways (`way/544678270`, `way/1284688282`) smoothly down the outer southern earthwork dam face.
- Promenade deck, piers (`way/469357606`, `1149685741`), and Main Public Complex (`way/156936967`, `156936968`) sit on flat `flatten_plateau` pads authored in `terrain_override_registry.json`.

### 3.3 North & East Natural / Sanctuary Siltation Shoreline
Along the northern/eastern perimeter bordering Sukhna Wildlife Sanctuary (`way/677724717`) and wetlands (`way/1284688297`):
- Gentle natural `1:6` to `1:10` shallow siltation shelf (`RiverbedSediment` → `WetSoil` → `Sand`/`DrySoil` → `HealthyGrass`/`DryGrass`).
- Feeds directly into `VegetationCompiler`'s riparian band for reeds, wild grasses, wetland shrubs, and broadleaved sanctuary canopy.

---

## 4. Hero Manual Override Contract (`terrain_override_registry.json`)

To guarantee that iterative WorldCompiler runs NEVER wipe hand-crafted hero landmark work at Sukhna Lake, `terrain_override_registry.json` defines five explicit override regions for `chandigarh_sukhna`:

| Override ID | Operation | Protected Area | Compiler Behavior |
|---|---|---|---|
| `sukhna_main_complex_pad` | `flatten_plateau` | Chef Lakeview / Food Court / Lake Club / Boating Plaza (`x 6550–6750, y 11450–11750`) | Pins terrain to surveyed complex elevation (`z_complex_m`) with `12 m` cosine blend; suppresses procedural buildings/vegetation inside exclusion zone |
| `sukhna_promenade_bund` | `flatten_plateau` (corridor) | `2,494.8 m` dam-top promenade (`way/1024118089`, ±`14 m`) | Enforces level longitudinal dam crest elevation (`z_promenade_m`) impervious to 30 m DSM noise |
| `sukhna_regulator_dam` | `lock_manual_sculpt` | Spillway regulator (`way/1284688290`) & Garden of Silence (`way/360443301`) | Locks Edit Layer 4 (`TRC_Manual_Overrides`) for custom concrete spillway gates, stepped terraces, and Buddha plaza |
| `sukhna_parking_plazas` | `flatten_plateau` | All verified OSM parking lots (`way/1155242709`, `156936976`, `1284450713`, `1454849325–328`) | Flattens surface lots for clean vehicle traversal + paints `UrbanGround` weightmap (`0%` vegetation) |
| `sukhna_water_surface_lock` | `water_elevation_override` | `relation/8421510` | Replaces DEM-derived lake surface with surveyed benchmark once P1 field survey measures promenade-to-water vertical drop |

---

## 5. Cross-Document Alignment With `WorldCompiler/design/SukhnaLake/`

- Water meshes and shaders (`M_SukhnaLake_SLW` on Windows / `MI_SukhnaLake_Mobile` on Android) directly implement `SukhnaLake/05_LAKE_AND_WATER_SYSTEM.md` using the shared `HydrologyCompiler` + `sukhna_compiler.py` pipeline rather than a separate one-off lake builder.
- No boat physics or motorboat wakes are assumed (motorboats are banned on Sukhna Lake; pedal boats/Shikara use spline-guided height sampling against `z_lake_m`).
- All site-survey unknowns (promenade width `8.0 m`, crest height `+2.60 m` above water, wall profile, paving pattern, tree species) remain explicitly flagged `UNVERIFIED` until surveyed.

---

## 6. Implemented Sukhna Lake Hero Map & Imported Water Pack Integration (Verified 2026-11-25)

### 6.1 Imported Water Asset Pack Audit (`/Game/Watermills/`)
Live UE 5.3.2 DX12 SM6 inspection verified **132 water-relevant assets** inside the already-imported `/Game/Watermills/` pack (plus secondary `/Game/STF/Pack03-LandscapePro/.../Water/` and `/Game/TMBackyardPack2/Materials/Water/`). Sukhna Lake integrates `/Game/Watermills/` directly across Windows, Mobile, Sanctuary Siltation, and Shoreline Detailing:

| Created Asset (`/Game/Tricity_UT/Environment/Materials/`) | Base / Source Assets Reused | Blend / Shading | Measured DX12 SM6 Stats | Role in `Tricity_SukhnaLake` |
|---|---|---|---|---|
| `M_SukhnaLake_SLW` / `MI_SukhnaLake_SLW` | `Watermills/Textures/T_Lake_Waves01_Normals`, `T_Lake_Waves02_Normals`, `T_Water_Normal_Subtle`, `T_Pond_Foam` + `MPC_TricityEnvironment` | `MSM_SingleLayerWater` (`Shared:Wrap`, `two_sided=True`) | `VS=142, PS=864, TexSamples=4` | Primary Sukhna Lake surface (`14` macro-meshes, VertexColor baked depth & shore foam) |
| `MI_SukhnaLake_Watermills` | Parent: `Watermills/Materials/MM_Lake_Cheaper` | `BLEND_TRANSLUCENT` | `VS=479, PS=565, TexSamples=17` | Optional translucent Watermills preset (`LakeCentre=(736949, -1123003, 5291)`) |
| `MI_SukhnaLake_Mobile` | Parent: `Watermills/Materials/MM_Water_Opaque` | `BLEND_OPAQUE` | `VS=182, PS=343, TexSamples=9` | Android ES3.1 mobile water fallback (zero translucency overdraw) |
| `MI_SukhnaLake_Siltation` | Parent: `Watermills/Materials/MI_PondScum_Cheaper` | `BLEND_TRANSLUCENT` | `VS=329, PS=581, TexSamples=27` | North/East Wildlife Sanctuary shallow siltation & marsh fringe (`9` macro-meshes) |
| `MI_SukhnaSpillway_Water` | Parent: `Watermills/Materials/MI_Lake_Waterfall_Cheaper` | `BLEND_TRANSLUCENT` | `VS=479, PS=565, TexSamples=17` | Regulator Dam spillway waterfall preset |

Shoreline & pier detailing additionally reuses Watermills' 6-LOD rock meshes (`SM_Rocks_001`, `SM_Rocks_002`, `SM_River_Rock`, `SM_BouldergGround`) and `MM_WoodenBeam` (boating piers), paired with weather-aware `MI_Env_Pavement` / `MI_Env_Kerb` on the promenade deck, bund retaining wall, stairs, and Garden of Silence terrace, and verified local promenade street furniture (`SM_RailTopSection`, `SM_Lamp`, `SM_ConcreteBench`, `SM_Trashcan`, `SM_Waterfountain01`).

### 6.2 Compiled Data & UE 5.3 Map Verification (`/Game/Tricity_UT/Simulation/Tricity_SukhnaLake`)
- **Offline Compiler:** `WorldCompiler/tricity/sukhna_compiler.py` + `WorldCompiler/compile_sukhna_lake.py` → `WorldData/Compiled/chandigarh_sukhna/` (`terrain_content_sha256 = fcce7119f46aabfb...`), validated by `tests/test_sukhna.py` (all **58/58** suite tests pass).
- **Landscape Geometry:** Native `2017 × 2017` `ALandscape` (`SUKHNA_Landscape_Shivalik`, `16×16` components, `2.0 m/quad` = `4,032 × 4,032 m`, `Scale=[200,200,200]`, `5` Edit Layers, `10` LayerInfos, real Copernicus GLO-30 `z ∈ [38.86, 160.81] m`, `121.95 m` Shivalik relief, `0` nodata, max `4` active layers/vertex).
- **Bathymetry & Shoreline Overrides:** `1.360 km²` carved lake basin (`water_surface = +52.91 m`, solved `shelf_radius = 237.37 m`, `achieved_mean_depth = 2.40 m`, `max_depth = 4.90 m`), `4` protected islets (`Shoe Island = +55.482 m`, `+2.572 m` above lake), `2,494.8 m` oriented SW→East promenade crest (`+55.516 m` terrain / `+55.576 m` deck), `7` embankment stairs, `4` piers/jetties, `260 m` Regulator Dam, Garden of Silence terraced plaza (`locked_manual = true`), `17` flattened parking plazas.
- **Populated Level (`Tricity_SukhnaLake.umap`, `45.1 MB`, `957` actors):** `14` lake water + `9` siltation macro-meshes (`NoCollision`), `28` architectural detailing macro-meshes, `280` 3D road macro-meshes, `262` plinth-grounded OSM buildings, `1,001` HISM promenade/shoreline boulder props (`14` macro-actors), and `20,413` HISM Shivalik/Sanctuary/Park vegetation instances (`78` macro-actors, `0` exclusion/water violations, LOD2 clamp avoiding broken 40-tri LOD4 impostors).
- **Automated Collision & Elevation Audit (`ue_sukhna_build_report.json`):**
  - 3D Asphalt: **`200/200` hits** (`0` misses, `0` Landscape poke-throughs, max err `0.0619 m`)
  - Promenade Deck: **`50/50` hits** (`0` misses)
  - Carved Lakebed (through non-blocking water): **`80/80` hits** (`0` misses, deepest hit `48.016 m` = `4.894 m` depth)
  - Shoe Island: **`9/9` hits** above `54.0 m` (`max_z = 55.988 m`)
  - Open Landscape & Shivalik Foothills: **`199/200` hits** (`mean_err = 0.0001 m`, `max_err = 0.0007 m`, Shivalik trace peak `132.46 m`)
- **Live GPU Chaos Vehicle Drive Verification (`Saved/TricityCaptures/SukhnaLakeDrive/sukhna_drive_summary.json` — `3/3 PASS`):**
  - `SK1_sarovar_path_sunny` (`ClearSummerDay`, Dry): `110.81 m`, `33.2 km/h`, `z ∈ [58.06, 62.96] m`, `max_roll = 2.1°`, `gpu_ms_p50 = 6.05 ms`, `draw_calls_avg = 911`
  - `SK2_lakefront_monsoon_rain` (`ActiveMonsoonRain`, Wet): `114.01 m`, `30.0 km/h`, `z ∈ [50.87, 54.32] m`, `avg_fps = 58.2 fps`, `frame_ms_p50/p95 = 16.67 / 16.67 ms`, `gpu_ms_p50 = 7.50 ms`, `draw_calls_avg = 793`
  - `SK3_golden_hour_lake_approach` (`GoldenHourEvening`, Dry): `110.49 m`, `31.2 km/h`, `avg_fps = 58.8 fps` (`p99 = 55.8 fps`), `gpu_ms_p50 = 6.09 ms`, `draw_calls_avg = 889`
- **GPU Beauty Captures (`1600×900`):** `Saved/TricityCaptures/SukhnaLakeViews/01_complex_shivalik_panorama.png` through `06_topdown_sukhna_basin.png`.
