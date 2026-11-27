# 01 — Claude Phase 3A Terrain Handoff (`Compiled_v2` `v1.2.0`)

- **Authoritative Regional Dataset:** `WorldCompiler/WorldData/Compiled_v2/mohali_82a_amity/`
- **Authoritative Southern Pilot Handoff:** `WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/`
- **Master Interface Contract:** [`rendering_interface_schema.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/rendering_interface_schema.json) & [`16_CLAUDE_PHASE3A_GEO_HANDOFF_REPORT.md`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/16_CLAUDE_PHASE3A_GEO_HANDOFF_REPORT.md)
- **Compiler:** [`compile_sector82a_v2.py`](file:///D:/uegame/amityhorror/WorldCompiler/compile_sector82a_v2.py) (`2.1.0-stab-sector82a`)
- **Automated Verification:** `64/64` + `4/4` = **`68/68` unit tests PASS** (`test_sector82a_v2_handoff.py`), `18/18` `validate_world.py --region mohali_82a_amity` PASS.

## 1. Verified Coordinate & Vertical Datum Contract (Milestone 1.1)

| Parameter | Verified Value |
|---|---|
| Horizontal CRS | `EPSG:32643` (WGS 84 / UTM Zone 43N) |
| Amity Origin | `30.641744° N, 76.738906° E` (`E0 = 666636.2576 m`, `N0 = 3391188.3045 m`) |
| Unreal Axes | `X = East`, `Y = South`, `Z = Up`, `100 uu / m` (`UE = (x_enu*100, -y_enu*100, z_local*100)`) |
| Common Vertical Datum | **`EPSG:3855` EGM2008**, **`H0 = 299.593 m`** (`Z_local = 0.0 m`) |
| UE 5.3.2 Landscape Grid | `1009 × 1009` vertices (`8 × 8` components × `2×2` × `63×63` quads), `2.0 m` spacing (`2,016 × 2,016 m`), `128 m` shared halo |
| UE 5.3.2 `ZScale` | `200.0` (`1.5625 cm` exact `uint16` quantization step) |

## 2. Terrain Compilation & DSM Roof-Bias Correction (Milestone 1.2)

- Source DEM: `WorldData/Raw/dem/Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif` (`30 m` GLO-30 COG, SHA-256 verified).
- Rooftop DSM artifacts suppressed over all M1 building footprints (`suppress_dsm_surface_artifacts`, `smooth_sigma = 4.0 m`) and urban road reference filtered (`build_road_ref_dem`) without flattening real basin slopes.
- Preserved: natural regional slope (`[-10.7768, +6.0408] m` local = `288.816 .. 305.634 m` EGM2008), pilot basin slope (`[+0.5938, +1.7188] m`), NW waterway (`osm_way_323889771`), Amity University Punjab protected core (`r = 230 m`), and all quarantined/excluded dispositions.
- Internal macro-tile `uint16` border steps across `MT_m001_m001`, `MT_p000_m001`, `MT_m001_p000`, `MT_p000_p000`: **`0` steps (`0.0000 cm`)**.

## 3. Complete Milestone 1.3 Grounding Interface (`1,370` Footprints)

Every record across `building_foundations_all.json` (`1,370`), `pilot_building_elevations.json` (`63`), `construction_building_elevations.json` (`43`), and `context_building_elevations.json` (`1,095`) includes:
1. `building_id` (stable Overture/OSM ID)
2. `footprint_enu_m` (exact M1/spec polygon in metres)
3. `terrain_samples_m` (per-vertex + centroid `quantized_height_m` samples)
4. `foundation`: `terrain_z_min_m`, **`terrain_z_median_m`**, `terrain_z_max_m`, `terrain_z_centroid_m`, `z_floor_m`, `z_floor_egm2008_m`, `z_plinth_bottom_m`, `plinth_height_m` (**`0` buried floors, `0` floating plinths across all 1,370 footprints!**)
5. `wall_entrance_edge` & `entrance_apron` (`1.5 m` outward ground Z, step rise, stoop steps, ramp recommendation)
6. `road_facing` (`road_accessible`, `road_facing_bearing_deg`, `z_road_edge_m`, `z_kerb_top_m`, `driveway_grade_pct`, `osm_way_799125182` profile included)
7. `grading_requirements` (`requirement`, `pad_graded_offline`, `terrain_slope_deg`, `cut_fill_max_m`, `retaining_wall_recommended`)
8. `terrain_confidence` (`level`, `score`, `dsm_roof_bias_corrected`, `dem_source`)
9. Tile ownership (`owner_region`, `owner_macro_tile`, `owner_subtile_128m`)
10. `exclusion_and_quarantine` (`build_disposition`, `excluded`, `quarantined`, `road_conflict`, `amity_campus_protected`, `override_applied`)

**Zero Mutation Guarantee:** Claude's `WorldCompiler/ows_arch/`, `WorldCompiler/design/OpenWorldStreaming/`, and `Content/Tricity_UT/OWS_Phase3A/` remain byte-for-byte untouched.
