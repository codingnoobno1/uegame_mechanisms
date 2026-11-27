# 09 — Environmental Asset Improvement & Defect Attribution

- **Authoritative Mapping Registry:** [`material_asset_mapping.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/material_asset_mapping.json)
- **Full Pack Audit:** [`02_ASSET_LIBRARY_AUDIT.md`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/02_ASSET_LIBRARY_AUDIT.md) (`42` packs, `13,606` `.uasset` files, `75.73 GB`)
- **Non-Mutation Boundary:** Claude's `OWS_Phase3A` architectural meshes and shared `1024 × 1024` `OWS_FacadeAtlas.png` are **never modified**.

## 1. Strategy Classification (`A / B / C`)

Every environmental asset family is assigned to one of three evidence-driven strategies so geometry work is spent only where geometry — not shading or placement — is the actual defect:

- **Strategy A — Production-Ready Reuse (`3` families):** Geometry and silhouette hold up at gameplay distances (`5–50 m`); reuse existing UE 5.3.2 assets with HISM instancing and optional shared material instances.
- **Strategy B — Improved Material on Existing Geometry (`11` families):** Mesh geometry and collision are already validated (e.g., `Compiled_v2` roads, kerbs, pavements, bund, boundary walls, shutters, roofs, lake water); defects were caused by flat greybox materials, repetitive albedo tiling, missing DirectX normals, or flat non-metallic metal shaders.
- **Strategy C — Improved Geometry + Material (`2` families):** Geometry or placement itself caused visual/physical defects (e.g., Sukhna visitor parking markings previously painted over grass without an asphalt apron; circular entrance planters needing soil depth and non-Nanite saplings).

## 2. Asset-by-Asset Defect Attribution & Remediation Matrix

| Asset Category | Existing Mesh Source | Strategy | Root Defect Cause | Target Phase 3B Material / Fix |
|---|---|---|---|---|
| **Arterial & Local Roads** | `Compiled_v2/roads_v2_3d/asphalt` | **B** (Material) | `flat_tiling_albedo` | `MI_Tricity_road_asphalt_weathered_grey` / `patched_urban` (`M_Tricity_Road` + macro variation + live `MPC.RoadWetness`) |
| **Chandigarh Kerbs** | `Compiled_v2/roads_v2_3d/kerb` | **B** (Material) | `generic_grey_kerb_material` | `MI_Tricity_pave_kerb_chandigarh_bw` (beveled `11.31°` mountable geometry kept intact) |
| **Pavements & Plazas** | `Compiled_v2/roads_v2_3d/pavement` | **B** (Material) | `repetitive_tiling_low_micro_relief` | `MI_Tricity_pave_concrete_slabs` (`2 m` physical slab joints + DirectX relief) |
| **Sukhna Cobble Bund** | `LM10_Promenade_CobbleBund` | **B** (Material) | `generic_cliff_rock_vs_rounded_cobble` | `MI_Tricity_pave_sukhna_cobblestone` |
| **Boundary Walls** | Plot perimeter walls (`15` verified in pilot) | **B** (Material) | `flat_solid_plaster` | `MI_Tricity_ext_plaster_weathered_beige` / `MI_Tricity_brick_punjabi_red` |
| **Residential Iron Gates** | Plot gate panels | **B** (Material) | `non_metallic_flat_shader` | `MI_Tricity_mat_metal_painted_gate` (`Metallic 0.72` edge wear + `M_Tricity_Metal`) |
| **Shop Rolling Shutters** | Commercial ground-floor shutters | **B** (Material) | `missing_corrugated_normal_and_metallic` | `MI_Tricity_mat_metal_corrugated_shutter` (`Metallic 0.78` corrugated ribs) |
| **Construction RCC & Brick** | SW Construction Satellite / M1 plots | **B** (Material) | `missing_formwork_and_indian_brick_scale` | `MI_Tricity_brick_rcc_raw_concrete` + `MI_Tricity_brick_punjabi_red` (replaces UE 5.4 incompatible `Scene_RoadsideConstruction`) |
| **Flat Concrete Roofs** | Roof cap prisms | **B** (Material) | `flat_grey_roof_color` | `MI_Tricity_roof_waterproofed_concrete` (terrace screed weathering) |
| **Boulevard Median Hedges** | `STF SM_bush01` + `SM_grass_bush02` | **B** (Material) | `sparse_width_and_missing_blossoms` | `MI_Tricity_veg_organic_hedge_foliage` + `SM_FlowerGroup01` |
| **Lake Water Surface** | `water_meshes/wb_sukhna_lake` | **B** (Material) | `add_secondary_wind_ripple_normal` | `M_Tricity_Water` (`SingleLayerWater` dual-panned `T_water_lake_ripple_normal_N`) + opaque Android fallback |
| **Visitor Parking Aprons** | `LM04_ParkingMarkings` apron | **C** (Geo + Mat) | `markings_previously_on_grass` | Dedicated graded asphalt apron slab + `MI_Tricity_road_asphalt_weathered_grey` |
| **Circular Planters** | `LM01_MainEntrancePlaza` planters | **C** (Geo + Mat) | `planter_soil_depth_and_nanite_sapling` | Recessed planter curb + soil fill + `MI_Tricity_pave_sukhna_cobblestone` + lean `STF` foliage |
| **Streetlights & Poles** | `SM_Realism_TwinArmLamp` / `SM_Lamp_Post_A` | **A** (Reuse) | `already_clean_emissive_and_low_dc` | Keep verified mesh + `MI_Tricity_Metal` HISM material |
| **Park Benches & Bins** | `TMSportsEquipmentPack2 SM_Bench01a` | **A** (Reuse) | `adequate_at_gameplay_distance` | Reuse verified pack mesh + HISM-flagged metal material |
| **Avenue Tree Bark** | `STF SM_green-tree01/02` trunks | **A** (Reuse) | `verify_in_MaterialLab_before_override` | Keep lean `STF` meshes (`NO_COLLISION` per M13 stability audit) + optional `MI_Tricity_veg_tree_bark_indian` |

## 3. Blocked / Replacement Pack Findings Enforced Here

1. **`Scene_RoadsideConstruction` (`458` `.uasset` files, `4.57 GB`):** Binary package version **`UE5_v1012` (UE 5.4+)** — cannot load in UE 5.3.2 (`<= 1009`). Replaced cleanly by low-draw-call procedural RCC/brick/rebar geometry textured with `MI_Tricity_brick_rcc_raw_concrete`, `MI_Tricity_brick_punjabi_red`, and `MI_Tricity_terr_construction_dirt`.
2. **`EuropeanBeech` (`82` assets `> 15 MB`):** Heavy Nanite temperate broadleaf meshes excluded from regional Chandigarh/Mohali streetscapes in favor of lightweight `STF` (`Pack03-LandscapePro`) and `Indian_Props` / regional HISM trees with zero complex tire-climbing collision.
