# 06 — Unreal Engine 5.3.2 Master Material Architecture (Milestone 9)

- **Isolated Target Root:** `/Game/Tricity_UT/SharedEnvironment/Materials/`
- **UE Builder Script:** [`build_ue_materials_and_lab.py`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Scripts/build_ue_materials_and_lab.py)
- **Registry:** [`pbr_material_registry.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/pbr_material_registry.json)

## 1. Nine Master Materials (Zero Static-Switch Explosion)

Every master uses dynamic scalar/vector/texture parameters — **zero uncontrolled static-switch permutations** — and preserves Antigravity's verified 4-layer single-permutation Landscape shader (`M_SukhnaLandscape_Realism`, `1` unique combo, `PS=239`, `1.753 s` compile):

| Master Material | Domain / Shading | Key Exposed Parameters | Live MPC Link |
|---|---|---|---|
| `M_Tricity_Surface` | Surface / DefaultLit | `BaseColorTex`, `NormalTex`, `ORMTex`, `BaseColorTint`, `UVTiling`, `NormalStrength`, `RoughnessScale`, `MetallicScale`, `DirtColor`, `DirtAmount`, `MacroVariation`, `WetnessOverride`, `WetnessResponse` | `MPC_TricityEnvironment::RoadWetness` |
| `M_Tricity_Exterior` | Surface / DefaultLit | Same parameterized exterior plaster/brick/RCC graph tuned for facade macro breakup & monsoon damp weathering (available to Claude without touching Claude's meshes) | `RoadWetness` |
| `M_Tricity_Road` | Surface / DefaultLit | Arterial/local asphalt, kerbs & pavements with dynamic rain darkening & wet specular roughness transition | `RoadWetness` |
| `M_Tricity_Landscape` | Surface / DefaultLit | **Preserved 4-layer single-permutation Landscape master** (`Grass`, `Soil`, `UrbanGround`, `RockShore`) — anti-tiling distance UV blend, world-aligned macro breakup, shoreline wetness collar, `bEnableEditLayers = False` | `RoadWetness` |
| `M_Tricity_Metal` | Surface / DefaultLit | Painted gates, galvanized steel & corrugated shutters (`MetallicScale`, `RoughnessScale`, `DirtAmount`) | `RoadWetness` |
| `M_Tricity_Foliage` | Surface / Two-Sided | Dense hedge & foliage cards with normal strength & roughness control | `RoadWetness` |
| `M_Tricity_Decal` | DeferredDecal / Translucent | Weathered wall patina, puddles & markings (`DecalOpacity`, `BaseColorTint`) | None |
| `M_Tricity_Water` | Surface / SingleLayerWater | Dual-panned wind-driven capillary normal maps (`RippleNormalA/B`, `WaterTint`, `WaterRoughness`) | None |
| `M_Tricity_MobileSurface` | Surface / DefaultLit (ES3.1) | **Deliberately lean mobile shader:** 1 BaseColor texture fetch + scalar `Roughness` & `Metallic` — zero macro/wetness/detail texture fetches | None |

## 2. Production Rollout Policy

- Existing production materials (`Tricity_Master`, `Tricity_SukhnaLake_Stab`, `Tricity_SukhnaLake_Realism`, `OWS_Phase3A`) are **NOT replaced** until `Tricity_MaterialLab` 5-lighting & multi-distance A/B comparisons pass after Claude releases `UNREAL_EXCLUSIVE.lock`.
