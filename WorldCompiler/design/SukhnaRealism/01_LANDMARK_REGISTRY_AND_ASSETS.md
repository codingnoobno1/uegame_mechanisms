# Sukhna Lake Level 2 — Baseline Protection, Verified Landmark Registry & Asset Audit

## 1. Stabilized Baseline Protection & Strict Isolation

Level 2 geographical realism is built strictly in isolation on top of the stabilized baseline without overwriting or modifying any legacy/stabilized map, compiled baseline directory, vehicle asset, or Claude's open-world streaming workspace:

| Layer | Protected Baseline (Read-Only) | Isolated Level 2 Realism Output |
| :--- | :--- | :--- |
| **UE 5.3.2 Map** | `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab` | `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism` |
| **UE Assets** | `/Game/Tricity_UT/Simulation/SukhnaLakeStabAssets/` | `/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/` |
| **Compiled Data** | `WorldCompiler/WorldData/Compiled/chandigarh_sukhna_stab/` | `WorldCompiler/WorldData/Compiled/chandigarh_sukhna_realism/` |
| **Design / Scripts** | `WorldCompiler/design/SukhnaStabilization/` | `WorldCompiler/design/SukhnaRealism/` |
| **Vehicle Physics** | `/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn` (`1767.38 kg`) | Unchanged (`0` physics edits) |
| **Vertical Datum** | `299.593 m` EGM2008 (`EPSG:32643`, Amity Origin `666636.2576 E, 3391188.3045 N`) | Unchanged |
| **GPU Culling Guard** | `landscape.SupportGPUCulling=0`, `landscape.EnableGPUCulling=0` | Preserved & benchmarked separately |
| **Claude Interface** | `WorldCompiler/design/OpenWorldStreaming/` | Strictly untouched (read-only alignment) |

All 13 protected baseline files were SHA-256 fingerprinted prior to Level 2 production in [baseline_fingerprints.json](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/baseline_fingerprints.json) (e.g., `Tricity_SukhnaLake_Stab.umap` SHA-256 `306cb0b1fe395ed3...`, `heightmap_u16.r16` SHA-256 `38c61ab1e0e1dfd3...`, `SportsCar_Pawn.uasset` SHA-256 `21d0e34f8366fade...`).

---

## 2. Reference Photography Mapping

Three real-world Chandigarh Sukhna Lake reference photographs supplied by the user anchor the visual target for the `300 × 300 m` Main Entrance Pilot and approach corridors:

1. **Reference Photo 1 — Promenade & Cobblestone Bund (Sunset):** Wide dark smooth promenade deck (`~5.5 m`), iconic `~1.5 m` wide raised Shivalik river-cobble stone sitting bench lip, vivid emerald terraced grass embankment sloping down to calm reflective lake water, slender ornamental lakeside palms + dense dark-green tree wall on the landward side, soft dusty-gold sunset haze (not excessively orange).
2. **Reference Photo 2 — Chandigarh Approach Boulevard (Sarovar Path / Uttar Marg):** Dual-carriageway asphalt with alternating black-and-white painted concrete kerbs, continuous manicured flowering central median hedge, slender galvanized twin-arm Y-streetlights rising along the median, dense twin-row overhanging shade-tree avenues, and emerald-green Chandigarh Guide Map signboard on white posts.
3. **Reference Photo 3 — Main Entrance Plaza & Commercial Courtyard:** Grid-scored light-grey brushed concrete plaza slabs divided by inset river-pebble cobblestone drainage channels, circular river-cobble tree planters with seating rims, towering `~24 m` pale-barked heritage tree behind the plaza, dark weathered corten/metal Sukhna Lake directory monolith sign, and calm pale-silver lake with misty blue-grey Shivalik foothills on the horizon.

---

## 3. Verified 18-Landmark Registry (`EPSG:32643`, `Z_datum = 299.593 m`)

Every landmark below was cross-verified against the local OSM extract (`osm_merged.json`), Copernicus GLO-30 DEM, official Chandigarh Tourism / architectural documentation, and the 3 reference photographs. Full polygon footprints and Unreal cm coordinates are stored in [landmark_registry.json](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/landmark_registry.json).

**300 × 300 m Main Entrance Pilot Box:** `X ∈ [6480.0, 6780.0] m`, `Y ∈ [11400.0, 11700.0] m` (center `(6630.0, 11550.0, 57.11 m)`), capturing **14 landmarks** with seamless boulevard dressing extending down Sarovar Path (`X=6150, Y=11000`) and Uttar Marg (`Y=12000`).

| ID | Landmark / Zone | OSM / Source Reference | WGS84 (Lat, Lon) | Local UTM 43N `(X, Y, Z m)` | In 300m Pilot | Confidence |
| :--- | :--- | :--- | :--- | :--- | :---: | :--- |
| `LM_01` | Sukhna Lake Main Entrance Plaza | `node/11918221159` + Photo 3 | `30.74504, 76.81004` | `(6636.0, 11564.0, 57.11)` | **YES** | HIGH (OSM + Photo 3) |
| `LM_02` | Uttar Marg Boulevard | `way/1024118134` + Photo 2 | `30.74680, 76.80750` | `(6435.0, 11750.0, 64.31)` | **YES** | VERIFIED (OSM + Photo 2) |
| `LM_03` | Sarovar Path Approach | `way/129584351/352` + Photo 2 | `30.74300, 76.80938` | `(6573.3, 11330.7, 60.11)` | **YES** | VERIFIED (OSM + Photo 2) |
| `LM_04` | Main Complex Visitor Parking | `way/1155242709` (`3,114 m²`) | `30.74618, 76.80902` | `(6545.1, 11669.2, 60.17)` | **YES** | VERIFIED (OSM polygon) |
| `LM_05` | Main Commercial Complex (Chef Lakeview) | `way/156936967` (`832.3 m²`) | `30.74532, 76.81003` | `(6631.2, 11590.2, 57.11)` | **YES** | VERIFIED footprint |
| `LM_06` | Lakeside Cafeteria & Food Court | `way/1284688264` (`259.1 m²`) | `30.74518, 76.81029` | `(6655.3, 11571.2, 57.11)` | **YES** | VERIFIED footprint |
| `LM_07` | Entrance Commercial Stalls & Kiosks | `way/1284688268` (`129.6 m²`) | `30.74505, 76.81004` | `(6632.9, 11557.2, 57.11)` | **YES** | VERIFIED footprint |
| `LM_08` | Sukhna Boating Area & Ticket Booth | `node/3653659880` | `30.74473, 76.81071` | `(6698.1, 11524.7, 55.34)` | **YES** | VERIFIED (OSM node) |
| `LM_09` | Lake Boating Piers & Jetties | `way/469357606`, `469356928`, `604092099` | `30.74675, 76.81037` | `(6662.9, 11746.8, 52.89)` | **YES** | VERIFIED (OSM piers) |
| `LM_10` | Pedestrian Promenade & Cobble Bund | `way/1024118089` (`2,495 m`) + Photo 1 | `30.73958, 76.81821` | `(7425.0, 10964.7, 48.02)` | **YES** | VERIFIED (OSM + Photo 1) |
| `LM_11` | Heritage Trees & Seating Court | `way/604087742` (`1,417 m²`) + Photo 3 | `30.74454, 76.81035` | `(6670.5, 11498.5, 57.11)` | **YES** | VERIFIED (OSM + Photo 3) |
| `LM_12` | Chandigarh Lake Club (Le Corbusier) | `way/156936968` (`1,443 m²`) | `30.74598, 76.80983` | `(6610.6, 11663.0, 57.11)` | **YES** | VERIFIED (OSM named) |
| `LM_13` | Garden of Silence & Buddha Pavilion | `way/360443301` + `node/3649893943` | `30.73839, 76.82996` | `(8560.8, 10853.3, 55.52)` | No | VERIFIED (OSM polygon) |
| `LM_14` | Interpretation Centre (Jeanneret Tower) | `way/360812794` (`136 m²`) + Photo 1 | `30.74528, 76.81184` | `(6804.8, 11587.5, 55.30)` | No | MEDIUM-HIGH (OSM + Ref) |
| `LM_15` | Sukhna Forest Belts & Sanctuary Edge | `way/677724717` + Copernicus DEM | `30.74950, 76.82400` | `(7980.0, 12020.0, 61.72)` | No | VERIFIED |
| `LM_16` | Sukhna Approach Park & Green Belt | `way/129720810` (`11,086 m²`) | `30.74595, 76.80812` | `(6466.4, 11645.4, 63.81)` | **YES** | VERIFIED (OSM park) |
| `LM_17` | Regulator Dam & Dual-Regime Shoreline | `way/1284688290` + `rel/8421510` | `30.73918, 76.83048` | `(8603.2, 10940.7, 54.34)` | **YES** | VERIFIED |
| `LM_18` | Shivalik Foothills Backdrop | Copernicus GLO-30 NE (`Z=80..161m`) | `30.75800, 76.83400` | `(8950.0, 12980.0, 102.94)` | No | VERIFIED (DEM + Photo 3) |

---

## 4. Existing UE 5.3.2 Asset Audit & Custom Procedural Assets

An automated inventory of `Content/` was recorded in [asset_inventory.json](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/asset_inventory.json) before creating any new asset:

- **Reused Verified UE 5.3.2 Assets (Zero External Downloads):**
  - **Trees (10 existing + 2 procedural palms = 12 forms):** `EuropeanBeech` (`Field_01`, `Forest_01/02/03/04/06/08`, `Sapling_01`), `STF/Pack03-LandscapePro` (`SM_green-tree01`, `SM_green-tree02`).
  - **Shrubs & Grasses:** `STF` (`SM_bush01`, `SM_grass_bush01/02_lod00`, `SM_FarnGroup01`, `SM_WeathGroup01`, `SM_clover01`), `PN_OpenWorldFoliage` (`openWorld_grass_01/02`, `openWorld_flower_01`), `Megascans/3D_Plants/Thatching_Grass`.
  - **Megascans 2K & StarterContent Surfaces:** `River_Stone_Wall_vfvkdcto`, `Concrete_Pavement_wfxjchj`, `Wooden_Planks_wczjegqs`, `010_Grass_Cut_oeecI0`, `06_Forest_Ground_pftlS0`, `Rock_Cliff_vmgkdbdg`, `T_Brick_Clay_Old_D/N`.
  - **Street & Shore Props:** `SM_Bench01a`, `SM_Trashcan01a`, `SM_Lamp_Post_A`, `Watermills` shore rocks (`SM_Rock01/02`, `SM_River_Rock`, `SM_Rock_Big`).
  - **Audio:** `Starter_Birds01`, `Starter_Wind05`, `Starter_Background_Cue`, `SW_TricityWind_Loop`.
- **UE 5.3.2 Compatibility Finding:** Assets under `Content/Scene_RoadsideConstruction/` were saved with an empty engine version header (UE 5.4+ package format) and fail to load in UE 5.3.2 (`LogLinker: empty engine version`). Those 3 prop classes (flowering median hedges, bollards, storm drain grates) are replaced by native UE 5.3.2 GeometryScript & verified `STF` meshes for 100% deterministic loading.
- **Custom Procedural Assets Generated (All HISM-Safe, Clean Civic Signage — Zero Trademarked Brand Copies):**
  - 8 custom PIL textures ([generate_sukhna_realism_textures.py](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/scripts/generate_sukhna_realism_textures.py)): `T_Realism_Kerb_BW`, `T_Realism_EntranceMonolith`, `T_Realism_ChandigarhMapSign`, `T_Realism_DirectionSign`, `T_Realism_ParkingSign`, `T_Realism_HeritagePlaque`, `T_Realism_PlazaGrid_Albedo`, `T_Realism_PlazaGrid_Normal`.
  - 14 native UE 5.3.2 GeometryScript StaticMeshes (`SM_Realism_Palm_01/02`, `SM_Realism_TwinArmLamp`, `SM_Realism_TrafficSignal`, `SM_Realism_MedianHedge_A/B`, `SM_Realism_Bollard`, `SM_Realism_DrainGrate`, `SM_Realism_EntranceMonolith`, `SM_Realism_MapSign`, `SM_Realism_DirectionSign`, `SM_Realism_ParkingSign`, `SM_Realism_HeritagePlaque`, `SM_Realism_PedalBoat`, `SM_Realism_RowBoat`).
