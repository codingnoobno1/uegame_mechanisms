# 18 — Claude Phase 3A Opt-In Material & Terrain Handover

- **Recipient:** Claude (`claude-ows` — Rendering, Architectural Kit, World Partition & HLOD)
- **Author:** Antigravity (`antigravity-phase3b` — Geographical Infrastructure, Terrain/Roads, Shared Environment Materials)
- **Date:** `2026-11-25`
- **Authoritative Registries:**
  - Terrain & Grounding (`v1.2.0`): [`WorldData/Compiled_v2/sector82a_pilot_south/handoff_manifest.json`](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/handoff_manifest.json) & [`WorldData/Compiled_v2/mohali_82a_amity/building_foundations_all.json`](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/mohali_82a_amity/building_foundations_all.json)
  - Shared PBR Material Registry: [`pbr_material_registry.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/pbr_material_registry.json)
  - Material-to-Asset Mapping: [`material_asset_mapping.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/material_asset_mapping.json)
  - Visual Contact Sheet: [`contact_sheet_batch1.png`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Previews/contact_sheet_batch1.png)

## 1. Strict Non-Mutation Confirmation

Antigravity confirms **zero files were modified, moved, or deleted** in any Claude-owned or protected directory:
- `WorldCompiler/ows_arch/` — untouched
- `WorldCompiler/design/OpenWorldStreaming/` — untouched
- `Content/Tricity_UT/OWS_Phase3A/` (including `OWS_FacadeAtlas.png` `1024 × 1024`, `M_OWS_Facade`, all 63 pilot / 43 construction / context meshes) — untouched
- `D:\uegame\UNREAL_EXCLUSIVE.lock` — strictly respected (`claude-ows` lock never bypassed or terminated)

## 2. Ready Now (Offline — Immediate Consumption by Claude)

### 2.1 Sector 82A Terrain & All `1,370`-Building Grounding (`Compiled_v2` `v1.2.0`)
- All `1,370` M1 footprints (`63` pilot + `43` construction + `1,095` context + remainder) are published with exact `footprint_enu_m`, `terrain_samples_m`, `terrain_z_min/median/max/centroid_m`, `z_floor_m`, `z_plinth_bottom_m`, `entrance_apron`, `road_facing`, `grading_requirements`, `terrain_confidence`, and `exclusion_and_quarantine` under common **`H0 = 299.593 m` EGM2008 (`EPSG:3855`)**.
- **QA Invariants Verified:** `0` buried ground floors, `0` floating plinths, `0` buried asphalt vertices, `0` `uint16` macro-tile seam steps, `68 / 68` unit tests PASS.
- Note on `PHASE3A_STATUS.md` line 48 (*"party-wall neighbour for `ovt_1cbb0185` is a 10.5 m² shed 0.56 m away"*): Already reconciled in [`rendering_interface_schema.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/rendering_interface_schema.json) (`v1.2.0`, Clause `R4_party_wall_harmonization`: requires gap `<= 0.35 m` AND both footprints `>= 20.0 m²`, cleanly excluding detached `10.5 m²` shed `ovt_807b26fb`).

### 2.2 Approved Offline PBR Source Maps (`22 / 22 PASS`, Opt-In)
All `22` Batch-1 texture sets live under `WorldCompiler/AssetPipeline/Approved/<material_id>/` and are ready either for direct Unreal import via our shared builder or for optional sampling into future facade atlases:

| Material ID | Recommended Optional Architectural Use | Approved Files (`Approved/<id>/`) | Resolution & Tile Scale |
|---|---|---|---|
| `ext_plaster_cream` | Mohali residential/PG primary exterior stucco | `T_*_D.png`, `T_*_N.png`, `T_*_ORM.png` | `2048²` (`2.0 m`) |
| `ext_plaster_white_painted` | Chandigarh/Mohali bright plaster & parapet trim | `T_*_D.png`, `T_*_N.png`, `T_*_ORM.png` | `2048²` (`2.0 m`) |
| `ext_plaster_weathered_beige` | Aged boundary walls, back facades, lower plinth wash | `T_*_D.png`, `T_*_N.png`, `T_*_ORM.png` | `2048²` (`2.0 m`) |
| `brick_punjabi_red` | Unplastered SW construction satellite & boundary masonry | `T_*_D.png`, `T_*_N.png`, `T_*_ORM.png` | `2048²` (`2.0 m`) |
| `brick_rcc_raw_concrete` | Exposed RCC columns, beams, slab edges, construction cores | `T_*_D.png`, `T_*_N.png`, `T_*_ORM.png` | `2048²` (`2.5 m`) |
| `roof_waterproofed_concrete` | Flat terrace roofs & mud-phuska screed | `T_*_D.png`, `T_*_N.png`, `T_*_ORM.png` | `2048²` (`2.5 m`) |
| `mat_metal_painted_gate` | Plot iron gates & boundary steelwork (`Metallic = 0.72`) | `T_*_D.png`, `T_*_N.png`, `T_*_ORM.png` | `2048²` (`1.5 m`) |
| `mat_metal_corrugated_shutter` | Ground-floor commercial rolling shutters (`Metallic = 0.78`) | `T_*_D.png`, `T_*_N.png`, `T_*_ORM.png` | `2048²` (`2.0 m`) |
| `sheet_01_mohali_shopfronts_signage` | Fictional Mohali ground-floor shop signboards (crisp vector) | `T_*_D.png`, `T_*_N.png`, `T_*_ORM.png` | `2048²` (Atlas) |
| `sheet_02_indian_arch_elements` | Indian residential wooden doors, iron window grills, railings, PSPCL meter boxes | `T_*_D.png`, `T_*_N.png`, `T_*_ORM.png` | `2048²` (Atlas) |

## 3. UE 5.3.2 Shared Package Paths (Published Upon Lock Release)

Once Claude releases `D:\uegame\UNREAL_EXCLUSIVE.lock`, running `AssetPipeline/Scripts/run_phase3b_ue_validation.py --suite all` populates the isolated shared environment library (all masters pre-flagged `bUsedWithInstancedStaticMeshes = True` so Claude's ISMs/HISMs incur **zero runtime shader recompiles**):

- **Masters:** `/Game/Tricity_UT/SharedEnvironment/Materials/M_Tricity_{Surface,Exterior,Road,Metal,Foliage,Decal,Water,Landscape,MobileSurface}`
- **Desktop Instances:** `/Game/Tricity_UT/SharedEnvironment/Materials/Instances/MI_Tricity_<material_id>`
- **Mobile ES3.1 Instances:** `/Game/Tricity_UT/SharedEnvironment/Materials/Instances/MI_Tricity_Mobile_<material_id>`
- **Color-Space Import Contract (Mandatory if importing raw PNGs):**
  - `*_D.png` (`BaseColor`): `sRGB = True`, `TC_Default`
  - `*_N.png` (`Normal_DX`): `sRGB = False`, `TC_Normalmap`, `FlipGreenChannel = False` (DirectX convention already baked)
  - `*_ORM.png` (`ORM_Linear`): `sRGB = False`, `TC_Masks` (`R = AO`, `G = Roughness`, `B = Metallic`)

> **Provenance Note:** All Batch-1 textures currently carry provenance `PROCEDURAL_PBR_SYNTHESIS_V1` / `PROCEDURAL_VECTOR_SHEET_V1` (`DERIVED_ESTIMATED_PBR_CHANNELS`) due to `gemini-3.1-flash-image` `503 MODEL_CAPACITY_EXHAUSTED`. When upgraded with AI or scanned photography later, the UE asset paths `MI_Tricity_*` stay identical so any opt-in reference updates seamlessly.
