# 04 · Current world-streaming audit (read-only baseline)

**Method:** no editor was launched. Another session's `UnrealEditor-Cmd` cook (PID 43252, Sukhna Lake, started 15:36) was running with ~810 MB of free RAM on this 16 GB PC. Instead:
- Map packages were decoded offline: name table + tagged properties of `Tricity_Master.umap`, plus the name tables of all 3,416 external-actor packages.
- Config `.ini` files were read.
- Installed engine headers were read.
- The C++ source was read.
- The existing PG run data in `Saved/TricityCaptures/PGFactory/` was reviewed.

Script for a later read-only editor dump: none was written. Every item that needs it is marked **UNVERIFIED** below.

## A. Measured facts (VERIFIED)

| Item | Value | Evidence |
|---|---|---|
| Project folder is a git repo? | **No** (`git status`: not a git repository) | shell |
| `Tricity_Master` World Partition | yes; `WorldPartitionRuntimeSpatialHash`, OFPA | umap names |
| Runtime grids | one: **MainGrid, CellSize 25,600 uu (256 m), LoadingRange 76,800 uu (768 m)**, bBlockOnSlowStreaming 0, Priority 0, grid HLODLayer = null | tagged-property decode |
| Default HLOD layer | `/Game/Tricity_UT/MasterWorld/Tricity_Master_HLOD0_Instancing` (`HLODBuilderInstancingSettings`) | umap + uasset names |
| External actors | 3,416: 1,939 StaticMeshActor, 1,400 Actor+SplineComponent (lanes), **49 WorldPartitionHLOD**, 20 TextRender, 1 each of DirectionalLight, SkyLight, SkyAtmosphere, VolumetricCloud, ExponentialHeightFog, PlayerStart, WorldDataLayers, MiniMap | name-table scan |
| HLOD actors | **all 49 are template HLODs** referencing `/Engine/Maps/Templates/OpenWorld` `LandscapeStreamingProxy_*` (MainGrid L0 cells); timestamp 00:59 = map creation; no Tricity HLOD exists | name-table scan (agrees with TerrainSystem/01 F1) |
| Building meshes in master | engine Cube scaled OBBs, greybox MIs (807 Residential, 301 Minor, 141 Unknown refs) | name tables + Phase 1 |
| Landscape in master | 0 live landscape actors (Phase 1); flat ground slab | Phase 1 |
| Lights in master | 1 directional + 1 sky light (no local lights) | scan |
| Renderer | DX12 SM6, Lumen GI + reflections, VSM, mesh distance fields on | DefaultEngine.ini |
| Texture pool | Windows 3,584; Medium 3,072; High 3,584; Cinematic 4,608; Android_Low 512 (MB) | DefaultDeviceProfiles.ini |
| PG maps | `Tricity_PGLab`, `PG001_Interior`, `Tricity_PGScale_010/050/100` are **not** WP (no external actors); PGScale maps use `TricityPropInstancer` | names |
| Interior streaming | `ATricityBuildingInterior` ticks every **0.2 s**, measures distance from the **first player controller's camera**, loads `ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr` below LoadRadius, requests unload above UnloadRadius (builder sets 25/35 m). No concurrency budget, no state persistence, unique instance name per load, **not multiplayer-aware** | `source/amityhorror/TricityBuildingInterior.cpp` |
| Interior furniture | HISM via `ATricityPropInstancer`, collision on/off per batch (`bCollision`) | same |
| Hardware | i7-14700F 20C/28T; RTX 4060 8,188 MiB; 16,219 MB RAM; D: = SATA SSD (Crucial BX500), **15 GB free**; C: NVMe, 23 GB free | nvidia-smi, CIM |

**Discrepancy:** `TerrainSystem/13_WORLD_PARTITION_STREAMING.md` says MainGrid is "128 m cells, 384 m loading range". The saved map holds **256 m / 768 m**, so the document is wrong about the current state. Its 128/384 values match its own proposal.

## B. PG_001 distance test audit

| Question | Finding | Status |
|---|---|---|
| Did 200/500/1,000 m captures use different zoom? | **Yes in the contact sheet, no in the raw captures.** `distance_editor/views.json` and `run_03/spec_hero.json` give FOV 60 for all distance views. `distance_contact_sheet.png` (both copies, sha256 `1a2b7f11…`) labels its tiles "**zoomed x3 / x6 / x10**" for 200/500/1,000 m: digital magnifications of FOV-60 frames. The blur at 500/1,000 m is upscale interpolation, not texture blur. At 1 km, a 10 m wide PG covers ≈ 10 / (2·1000·tan 30°) × 1920 ≈ **17 px**. | VERIFIED |
| Actual LOD per distance | LOD0 ≤ 57 m, LOD1 107–207 m, LOD2 507 m, LOD3 1,007 m (engine LOD rule, hero run_03) | VERIFIED (prior run) |
| Detailed geometry resident at distance? | Hero mesh stays loaded (LOD switch only; non-WP map, no streaming). Triangles 367k at 1 km are dominated by the scene (car, scooters, figures, ground), and the PG itself is 708 tris | VERIFIED |
| Do sections keep rendering? | Draw calls fall 443 → 130; LOD3 has 7 + 4 sections | VERIFIED |
| Interior furniture / collision at distance | Interior unloaded at ≥ 50 m (actors 99 → 39, HISM instances 84 → 0), so its collision unloads with the level | VERIFIED |
| Exterior shadows too dark | Only in the **editor SceneCapture series** (fixed exposure bias 1.5, capture pipeline without eye adaptation). In-game run_03 at the same transforms shows normal shadows | VERIFIED by comparison; exact capture-pipeline cause INFERRED |
| Black patterns / speckling on distant terrain | Present in the editor series (50–1,000 m), **absent in in-game run_03**. Ground = one **4 × 4 km** mesh `SM_PG_LabGround` (ground slab top −0.02 m, asphalt 0.00 m, 400 marking boxes 4 mm high). Candidates: mesh distance-field / AO artefacts on a huge thin mesh in the capture path, or capture shadow aliasing | root cause **UNVERIFIED** (experiments below) |
| Overlap / depth precision | Coplanar faces are separated by 2 cm (ground vs asphalt) and 4 mm (markings vs asphalt); a z-fighting contribution at grazing angles is possible | INFERRED |
| Lighting-rebuild warnings | Visible in run_03 screenshots; fixed in run_04 by making lights Movable (PGFactory/11) | VERIFIED |
| Frame pacing ~46 fps | Coincides with Edge GPU activity (prior analysis) | INFERRED (prior) |
| HISM per-instance LOD at 1 km in scale maps | probe reads plain SM components only | UNVERIFIED |

## C. Inferred problems
1. Running `Tricity_Master` at distance > 768 m from cells would show **template landscape HLODs** (hills) over a flat world (TerrainSystem F1). This was not observed in-game by this audit.
2. There is no HLOD for any Tricity content. Beyond 768 m the city disappears except always-loaded actors.
3. The 256 m cells hold up to 73 buildings per cell (median 22 non-empty) by Phase 2 footprints, which is coarse for dense blocks (09).
4. Interior streaming keyed to the camera of player 0 will break with split-screen, dedicated servers and remote players.
5. With 15 GB free on D:, an HLOD build plus a cook risks running out of disk.

## D. Unknowns (need a read-only editor dump when no other Unreal process is running)
- RoadsV2 mesh LOD/Nanite settings and collision complexity.
- Navmesh presence in the master.
- Ticking Blueprints in the master.
- `bIsSpatiallyLoaded` per class (Phase 1 dump says the first sampled desc is spatially loaded).
- Cross-cell hard references.
- Actual runtime cell count, from `wp.Runtime.ToggleDrawRuntimeHash2D` in `-game`.

## E. Recommended experiments (none run in this phase)
1. Re-capture the distance series **in-game** with fixed manual exposure and a `-NoVSync` harness mode. Use no digital zoom; produce optional magnified crops as separately labelled files.
2. Isolate the speckle by toggling each in the capture path: `r.DistanceFieldAO 0`, `ShowFlag.DistanceFieldAO 0`, then `r.Shadow.Virtual.Enable 0`. Swap `SM_PG_LabGround` for a tiled 256 m ground.
3. Run `wp.Runtime.HLOD 0/1` in a `-game` session of `Tricity_Master` beyond 768 m from origin to confirm or refute the template-HLOD hills.
4. Run the read-only editor dump of the unknowns in section D.
