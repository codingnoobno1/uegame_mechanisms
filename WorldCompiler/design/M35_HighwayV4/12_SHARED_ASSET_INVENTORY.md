# 12 — Shared Asset Inventory (roads & roadside)

## Verified available
| Source | Assets relevant to roads |
|---|---|
| Tricity_UT/Environment/Materials | `M_TricitySurface_Weather` + MI_Env_Asphalt / Kerb / Pavement / Footpath / RoadMarking / Grass / Soil (weather, puddles, anti-tiling) |
| SukhnaLakeRealismAssets | Kerb_BW material, parking line, bollard, twin-arm lamp, direction sign, drain grate, palms, median hedges (low-poly), entrance monolith |
| Megascans | 7 white + 2 yellow road-line decals, Road_Marking_Line, Asphalt_Patch, Concrete_Curb ×4, Concrete_Pavement ×2, traffic cone, metal barricade, delineator post, stop/slow sign |
| STF / PN_OpenWorldFoliage / EuropeanBeech | green trees (non-Nanite, LODs), bushes, grass; beech = Nanite 0.5–1 M tris (rejected in EXP01) |
| AutomotiveBridgeScene | road blockers, large signs |
| TricityAssetExchange (157 validated, imported as MIs in EXP01) | M06 street edge (footpath worn, Chandigarh painted kerb, divider concrete, roadside dirt, utility pole base, drain cover, parking-lines decal); M05 weathering decals ×10; S04 Chandigarh vegetation silhouettes ×12; S03 residential components (gates/railings/jaali/tanks); S05 distant illusions ×8; M01 surfaces (brick, concrete, plaster, pavement tiles, kerb concrete); M04 signboards ×31 |

## Verified gaps (generate/procure only these, after approval)
Indian road-marking paint material (wear, retro-reflection) · arrow/zebra/bus-stop symbol decals in IRC style · 3D broadleaf avenue trees (neem/peepal/gulmohar/amaltas) at game LOD budgets · bus shelter · traffic signal heads/masts in Indian style · Chandigarh direction-board family · crash barrier (W-beam/Jersey) · utility poles/transformers · kerb meshes with real heights (15–25 cm) · median noses/splitter islands · asphalt variants (fresh highway, aged Chandigarh) — prompts already drafted in `RoadArchitecture/10_ROAD_MATERIAL_PIPELINE.md`.

## Rules
No regeneration of existing assets; licences recorded per asset (Fab/Megascans licence, Exchange `source.license`); every new asset goes through the EXP01 contract (`EXP01_ASSET_CONTRACT.md`) and importer.
