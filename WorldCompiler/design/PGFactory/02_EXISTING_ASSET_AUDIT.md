# 02 · Existing asset audit (done first, as required)

**Method.**
- **Main project:** the inventory is the asset registry of the main Unreal project: 10,370 assets (2,183 static meshes, 2,179 materials and instances, 3,834 textures). It was read headless by `WorldCompiler/asset_audit.py` into `design/SukhnaLake/data/asset_inventory.csv`.
- **Search:** `design/PGFactory/pg_asset_discovery.py` searched it by PG category.
- **Result:** `manifests/existing_asset_candidates.json` holds every match with its Unreal path, triangle count, LODs and material slots.
- **Excluded:** the UE 5.4 `Scene_RoadsideConstruction` pack, which does not load in 5.3.

## 1. Packs requested by name

| Pack | Status (VERIFIED by searching C:, D:, F: and the launcher vault cache) |
|---|---|
| Twinmotion Materials | **not on this PC** |
| Vista Modern House Environment | **not on this PC** |
| Realistic Rendering | **not on this PC** |
| Soul: City | **not on this PC** |
| Megascans | in project: `/Game/Megascans`, `/Megascans_2K`, `/Megascans_4K` (many 8K textures) |
| Other local projects (not imported) | `D:\uegame\vehicle-ref-research\City-Sample` (City Sample), `…\Free-City` (VehicleVarietyPack), `F:\pro1\pro\MyProject7` (PlantsPack). The engine's `TP_AEC_ArchvisBP` template has no materials. |

## 2. Used in PG_001 (existing assets; real paths; marketplace assets referenced, never moved or edited)

| Purpose | Asset | Triangles / LODs | Count |
|---|---|---|---|
| Single steel bed (PG room) | `/Game/FreeFurniturePack/Meshes/SM_Military_Bed_2` | 10,765 / 1 | 18 |
| Steel bunk bed (variant option) | `/Game/FreeFurniturePack/Meshes/SM_Military_Bed` | 16,639 / 1 | 0 |
| Cupboard | `/Game/FreeFurniturePack/Meshes/SM_Classic_Cupboard` | 2,946 / 1 | 9 |
| Study table / chair | `/Game/FreeFurniturePack/Meshes/SM_Old_Table`, `SM_Old_Chair` | 2,068 / 1652 | 13 / 15 |
| Mess dining table / chairs | `/Game/FreeFurniturePack/Meshes/SM_Classic_table`, `SM_Classic_chair` | 2,918 / 2,394 | 2 / 12 |
| Office desk / chair | `SM_Modern_Table`, `SM_Modern_Office_chair` (same folder) | 3,412 / 9,100 | 1 / 1 |
| Reception sofa / coffee table | `SM_Modern_Sofa_1`, `SM_Coffee_Table` | 4,191 / 1,256 | 1 / 1 |
| WC | `/Game/FreeFurniturePack/Meshes/SM_Toilet` | 4,629 / 1 | 5 |
| Bathing bucket | `/Game/Watermills/Meshes/SM_Bucket` | 772 / 6 | 5 |
| Planters | `/Game/TMBackyardPack2/Backyard/meshes/Planter01/SM_Planter01` | 3,584 / 5 | 2 (site) + 1 |
| Scale figures | `/Game/Characters/Mannequins/Meshes/SKM_Manny`, `SKM_Quinn` + `/Game/Characters/Mannequins/Animations/Manny/MM_Idle` | — | 8 |
| Parked car | `/Game/Vehicles/SportsCar/SKM_SportsCar` | — | 1 |

All placements are scaled to real-world sizes from the asset bounds (bed length 1.95 m, cupboard 1.9 m high, chair 0.9 m, and so on). The table is in `manifests/pg_001_mesh_manifest.json` → `existing_asset_furniture`.

**Interior triangle cost** (VERIFIED from the inventory): the reused furniture has a single LOD and totals about 340k triangles when an interior is loaded. That is acceptable on Windows because interiors load only within 45 m (09). Android needs lighter beds and chairs; see 08 §5.

## 3. Found but not used (and why)

| Category | Candidates | Reason |
|---|---|---|
| Windows / doors | EnvironmentPack1 castle and dungeon doors, StarterContent `SM_Door`/`SM_GlassWindow`, ModularBuildingSet store fronts | Not Indian residential (castle, sci-fi, US storefront). Generated an aluminium sliding window, MS grill, timber chaukhat, flush door, PVC bath door, glazed balcony door and MS safety door instead. |
| Railings | AutomotiveBridgeScene `SM_RailTopSection`, StarterBundle `SM_Railing_*` | Bridge and sci-fi style. Generated an Indian MS lattice railing. |
| Stairs | `SM_Stairs_A1`, EnvironmentPack1 `SM_L_Hallway_Stairs` | Wrong geometry for a 1.2 m dog-leg with 172 mm risers. Generated parametrically. |
| AC unit | `/Game/ModularBuildingSet/Meshes/Building_Deco/deco_windows_airconditioning` (94 triangles) | Window AC; kept in `EXISTING` for variants. Indian split-AC outdoor units were generated. |
| Electrical | `ModularBuildingSet …/deco_building_electrical_wire_a/b`, `_beam_a/b` | Wall-wire decals for a US-style facade. Generated a street pole, service drop and meter box. |
| Gas tank | `TMBackyardPack2 …/SM_GasTank01` (22k triangles, propane tank) | Not an Indian LPG cylinder. Generated a 14.2 kg cylinder. |
| Lighting | StarterContent `SM_Lamp_Wall`/`SM_Lamp_Ceiling`, StarterBundle `SM_Light_*` | Sci-fi and hotel style. Generated LED battens and a gate-pillar lamp. |

## 4. Not in the project, so generated (all in `Kit/`, see 05)

Ceiling fan, water tank (1000 L), solar water heater, split-AC indoor and outdoor units, geyser, wall-hung wash basin, shower set, exhaust fan, gas stove, LPG cylinder, fridge, RO purifier, microwave, washing machine, shoe rack, notice board, fire extinguisher, curtain, reception counter, wall shelf, cat ladder, meter box, street pole, signboard, sliding gate, wicket gate, gate pillar, scooter and motorcycle placeholders, PVC down pipe, parking canopy, and all structural pieces.

## 5. Materials and textures in the project (for the PBR pass, details in 06)

| Pack | Typical texture size (VERIFIED from the registry) | Useful for |
|---|---|---|
| Megascans | 8192² (370), 2048² (218) | concrete pavement, marble and ceramic tiles, wood floors, stone facade |
| TMBackyardPack2 | 4096² (212) | metals (blackened, stainless, aluminium), glass, plastics, fabrics, rubber |
| AutomotiveBridgeScene | 4096², 2048² | concrete walls, smooth concrete, paint, rusted metal |
| StarterContent | 2048² | brick, concrete, marble, wood, metals, glass |
| ModularBuildingSet | 2048² | brick walls, concrete trim, black metal trim |

The 8K Megascans textures must be capped (`MaxTextureSize` 2048 on Windows, 1024/512 on Android) before PG use. The terrain agent already flagged this rule in `TerrainSystem/14_WINDOWS_ANDROID_PERFORMANCE.md`.
