# EXP-01 — Sector Streaming, Visual Illusion, Reusable Assets (plan v1, 2026-11-27)

Status: **PLAN ONLY.** Nothing has been built in Unreal yet. Labels: VERIFIED = checked in our files today,
INFERRED = reasoned from our data, UNVERIFIED = not checked.

## Phase 0 — audit (done, quick)
- VERIFIED existing pieces to reuse:
  - `MaterialLibrary_India` (253 assets: masters M_IN_Surface/Glass/Road/RoadMarking/Terrain + instances)
  - `ModularBuildingSet` (316), `Scene_RoadsideConstruction` (458), Megascans (1074)
  - `Tricity_UT/RoadLab` road chunks (916), PG master building + interior streaming
    (`TricityBuildingInterior`), arcade car + `TricityM35GameMode`
  - compiled corridor roads (3055) and oriented building boxes (3372)
- VERIFIED: `Tricity_UT/Chandigarh/Sectors` folder exists but is empty.
- Asset exchange + contract created: `D:\uegame\TricityAssetExchange\` (see `EXP01_ASSET_CONTRACT.md`).
- NOT TOUCHED: Tricity_Master, LV_Tricity_FreeRoam_Arcade, M35 maps.
- MISSING: the "Chandigarh market reference image" from the brief was not attached. Needed before Phase 1 step 13.

## Site choice
- **Tribune Chowk roundabout** on our 82A–Sukhna route.
  - VERIFIED: it is in the compiled data, about 63 m from the route waypoints, at ENU (4749, 6990).
  - VERIFIED: about 119 compiled building footprints lie within 600 m of it.
- Highway: about 1.5 km of Purv Marg through the chowk, with the same coordinates, terrain heights and Unreal axes as the free-roam map (X = E×100, Y = −N×100).
  - VERIFIED: Purv Marg is the route's main named road.
- Sector: 400 × 400 m beside the road. Its exact side is picked from the footprints during Phase 1.
- INFERRED: the real buildings there are not a Chandigarh market. So the sector is a **fictional test market** placed on real road geometry, and we won't claim it is accurate to life.

## Phase 1 — minimum ground (map `LV_EXP01_SectorStreaming`)
- Roundabout, sector entrance, service road, market parking, internal road, residential blocks, green belt.
- Market frontage: 10–20 reusable modules (ground shop bay with shutter, office window bay, corner bay,
  parapet, stair core, roof). Built by Python in the PG-factory style, not modelled per shop.
- Collision: road and kerb meshes use real collision; dividers and buildings use simple boxes. A build
  check fails if any placed mesh has no collision.

## Phase 2 — shared libraries
- One master facade material `M_EXP_Facade`, in a shared folder (not inside the map). Parameters: tint, roughness, UV
  scale, atlas cell, signage index, weathering amount. Brick / plaster / concrete / shutter / glass /
  office window / parapet / signboard / pavement / kerb = material instances.
- Importer `exp01_import_assets.py`: validates a manifest against the schema, imports, makes MIs and
  facade cards, writes `imported_log`. Six variant IDs supported, two built (coaching, electronics).
- Temporary flat-colour materials until Antigravity delivers.

## Phase 3 — three visual stages (same footprint/height/rhythm in all)
| Stage | Distance (configurable) | What |
|---|---|---|
| A far | 800–2000 m | textured box shells + skyline cards + tree silhouettes (HLOD) |
| B mid | 250–800 m | simple 3D blocks with facade atlas, rooflines, depth |
| C near | 0–250 m | full modules, separate signboards, recesses, props, collision |

Fixed shells, not camera-facing billboards, by the road.

## Phase 4 — predictive streaming
- Uses World Partition and a Runtime Data Layer for each stage of the sector. The highway and its collision always stay loaded.
- New `UTricitySectorStreamingSubsystem`. Inputs: car position, speed and heading, plus distance to the entrance.
  - preload distance = speed × (measured load time + safety margin)
  - "loaded" (in memory) is kept separate from "activated" (visible, with collision on).
  - Hysteresis and a cooldown stop the sector flickering in and out.
  - Readiness check: the car can't cross the entrance trigger until Stage C collision is ready. If it isn't ready, the experiment logs a failure; it does not teleport the car.
- No OpenLevel, no loading screen. U-turn and re-entry must work.

## Phase 5 — benchmark (needs the Unreal lock; automated)
- Speeds: 30, 60, 100 and 120 km/h.
- Cases: pass by without entering, enter, exit, and approach from both directions.
- Captures at 2000, 800, 400, 250 and 100 m, plus inside the market.
- Three configurations compared: full geometry, simplified geometry with HLOD, and hybrid.
- Metrics: average FPS, 1% low, spikes, RAM, VRAM, draw calls, triangles, texture memory, and stream latency.
- Target is the RTX 4060. Nanite is off by default for the test buildings, so there is an Android-safe fallback path.
- Automated runs only while you're away from the PC. Earlier runs showed that live input on the PC skews the FPS numbers.

## Phase 6 — deliverables
- Map, material library, sector registry, streaming subsystem, importer and config.
- Each sector instance is defined by: coordinates, footprint, variant, entrance, seed and distances.
- Second test location (Mohali, Airport Road side) reuses the same frontage, with no copied textures.
- Docs, file list, benchmark numbers, screenshots and video, failures and limits.
- Note on how this scales to Sector 1, 17, 35, 34, Rose Garden, PU, PGI and 82A.
- Stops there: no world-wide population.

## Order / effort (rough)
| Phase | Work | Needs the Unreal lock |
|---|---|---|
| 1 | map, road and modules | yes |
| 2 | materials and importer | partly |
| 3 | visual stages | yes |
| 4 | C++ subsystem, compile | yes |
| 5 | benchmark | yes |
| 6 | docs | no |

## Open questions for the user
1. Send the Chandigarh market reference image.
2. Is Tribune Chowk / Purv Marg OK as the site, and is a fictional market on real road geometry fine?
3. Should Antigravity get a copy of the contract now, by you or via a shared note?

## Phase 1 result (2026-11-27, run `amityhorror_build/EXP01/run_20261127_121841`)
- Map: `/Game/Tricity_UT/GameplayLabs/EXP01/LV_EXP01_SectorStreaming` (World Partition, 165 actor packages; `_Src` = non-WP source).
- Kit: 15 reusable modules `/Game/Tricity_UT/Shared/SectorKit/Modules/SM_SK_*` (non-Nanite). Sector meshes: `/Game/Tricity_UT/Chandigarh/Sectors/EXP01_TribuneMarket`.
- Built: 1.76 km² cropped landscape; 46 reused Purv Marg/Tribune Chowk road chunks; 104 market bays (coaching row: brick, big signs; electronics row: plaster, band signs);
  168 plotted houses; 116 trees; 26 lamps; parking with bay lines; 50 m entrance ramp over the real kerb (6% max grade); 758 simple collision boxes; 211 context buildings.
- VERIFIED (line traces in editor): road 27/27, entrance 51/51, market bays 104/104, houses 168/168, starts 2/2. Captures: `captures/*.png` (12 views).
- Found and fixed: plane anchored to the real pavement height (GLO-30 is a surface model, 2-8 m bumps); sun turned so the highway frontage is lit.
- Known limits: sector meshes cull at 600 m (Phase 3 adds far stages); "highway_*" capture cameras sit beside, not on, the road; facades use existing library materials (Antigravity textures pending);
  no drive test yet (needs the user or an input-free harness run); reference market image still not provided.
