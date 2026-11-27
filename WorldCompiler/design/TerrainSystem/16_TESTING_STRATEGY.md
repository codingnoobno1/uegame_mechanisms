# 16 · Automated Testing & Verification Strategy

Every stage of the Terrain, Hydrology, Road 3D, Building Foundation, and Vegetation migration must pass deterministic offline tests AND automated Unreal Engine runtime verification before touching `/Game/Tricity_UT/MasterWorld/Tricity_Master`.

---

## 1. Layer 1 — Offline Unit & Pipeline Tests (`WorldCompiler/tests/`)

Extend the existing `38`-test `unittest` suite (`test_geo.py`, `test_pipeline.py`, `test_roads_v2.py`) — which must continue passing on **both** system Python 3.13 / `.venv` and UE's embedded Python 3.9.7 (for pure-Python runtime modules) — with three new test suites:

### `tests/test_terrain.py`
| Test Case | Verification Criterion |
|---|---|
| `test_north_south_orientation` | Place an asymmetric synthetic hill at local ENU `(+50 m East, +80 m North)` (`Unreal X=+5000, Y=-8000`); confirm heightmap pixel `(col, row)` places North at `row < H/2` and `TerrainElevationProvider.height_m(+50, +80)` recovers the peak within `< 1 mm`. |
| `test_16bit_quantization_roundtrip` | Verify `uint16` encoding/decoding at `ZScale = 200.0` across `[-400 m, +400 m]` yields error `<= 0.00782 m` (`0.782 cm`) and neutral `z = 0.0` maps to exact `32768`. |
| `test_valid_ue_resolutions` | Assert every generated Landscape dimension satisfies `W = N_comp * NumSubsections * SubsectionQuads + 1` (`253`, `2017`, `4033`, etc.); reject invalid sizes like `2000` or `2048`. |
| `test_nodata_inpainting_and_guard` | Inject synthetic `NaN` / `-9999` voids into a test GeoTIFF; verify harmonic inpainting repairs small voids smoothly (`0` remaining NaNs) and aborts if void fraction `> 1%`. |
| `test_dsm_bare_earth_suppression` | Inject a synthetic `+12 m` rooftop spike over a flat building footprint; verify bare-earth filter removes `>= 85%` of the rooftop artifact while preserving an adjacent natural `15°` hillside untouched! |
| `test_amity_plateau_protection` | Verify all vertices inside `amity_campus` (`r <= 230 m`) equal `Z = 0.000 m ± 0.001 m` regardless of underlying DEM slope. |
| `test_determinism_sha256` | Compile twice from identical inputs; assert bit-identical `.r16`, `.png`, `.r8` weightmaps, and `terrain_manifest.json` `content_sha256`, with `0` dirty components on rebuild. |
| `test_weightmap_4layer_cap_and_sum` | Assert every pixel across all `126 × 126 m` components has `<= 4` non-zero weight channels and channel sum `== 255` (`±1`). |

### `tests/test_roads_buildings_3d.py`
| Test Case | Verification Criterion |
|---|---|
| `test_straight_run_subdivision` | Confirm zero road/kerb edges exceed `4.0 m` longitudinal span even on perfectly straight ways (eliminating the `165.6 m` span bug). |
| `test_region_clip_no_spillover` | Assert zero road triangles bin outside region bounds (eliminating `T_m0009_m0006` outlier!). |
| `test_junction_continuity_3d` | Assert every incident trimmed road corner matches its junction fan vertex in 3D `(x, y, z)` to `< 0.001 m` (`1 mm`). |
| `test_grade_and_curvature_limits` | Assert arterial grade `<= 8.0%`, residential `<= 12.0%`, vertical curvature `|dg/ds| <= 0.015 m⁻¹`. |
| `test_terrain_under_asphalt_clearance` | Sample `1,000+` random asphalt triangle centroids; assert `z_landscape_quantized(x, y) <= z_asphalt(x, y) - 0.015 m` (zero terrain poke-through!). |
| `test_building_plinth_grounding` | Verify `z_plinth_bottom_m <= terrain_z_min_m - 0.30 m` and `z_floor_m >= terrain_z_min_m` on every built building (zero floating corners!). |
| `test_bridge_water_clearance` | Verify bridge deck soffit sits `>= 2.0 m` above `z_water` and bridge terrain grading is disabled beneath the span. |

### `tests/test_hydrology_vegetation.py`
| Test Case | Verification Criterion |
|---|---|
| `test_multipolygon_relation_assembly` | Parse Sukhna Lake `relation/8421510` outer + 4 inner islet rings; verify exact area (`~1.368 km²`) and zero islet self-intersections. |
| `test_river_monotonic_downhill` | Assert `z_water[i+1] <= z_water[i]` for every segment of `osm_way_323889771`. |
| `test_provenance_tagging` | Assert synthetic riverbed depth / default widths carry `provenance: "SYNTHETIC_ESTIMATE"` while OSM geometry carries `VERIFIED_OSM`. |
| `test_zero_exclusion_violations` | Assert **`0`** vegetation instances fall inside any building (`+1.5 m`), carriageway (`+1.0 m`), parking lot, water polygon, or `amity_campus` (`r = 230 m`)! |
| `test_slope_and_surface_filters` | Assert `0` trees placed on slopes `> 25°` or on `UrbanGround`/`Rock`/`RiverbedSediment` layers, and `0` grass assets with collision enabled. |

---

## 2. Layer 2 — Offline Integrity Validator (`validate_world.py` Upgrades)

Upgrade `WorldCompiler/validate_world.py` (`18` existing checks → `28+` checks) so CI / build scripts exit `1` on any defect:
- Replace global `zmin_mark > zmax_asphalt` with **local per-vertex clearance check** (`0.015 m <= z_mark - z_asphalt <= 0.030 m`).
- Validate `terrain_manifest.json`, `waterbody_registry.json`, `vegetation_registry.json`, `landscape_material_registry.json`, and `terrain_override_registry.json` against their JSON Schemas in `design/TerrainSystem/schemas/`.
- Verify every compiled tile's vegetation HISM instances obey exclusion masks and reference valid existing Unreal asset paths.

---

## 3. Layer 3 — Unreal Headless & Runtime Verification (`Tricity_TerrainLab`)

Before migrating `Tricity_Master`, all six automated Unreal verification tests MUST pass inside `/Game/Tricity_UT/Simulation/Tricity_TerrainLab`:

| Suite | Tool / Subsystem | Pass Criteria |
|---|---|---|
| **T-COL-01: Road & Landscape Collision Trace Audit** | Upgraded `collision_self_test` (`UnrealEditor-Cmd`) | `200/200` downward traces on asphalt centroids hit `RoadMesh` first (NEVER `Landscape` above road!) within `±1.5 cm` of expected 3D `z`; `200/200` off-road traces hit `ALandscape` within `±2.0 cm` of `TerrainElevationProvider.quantized_height_m`. |
| **T-COL-02: Water & Bridge Collision Audit** | Headless trace + overlap probe | Traces on bridge deck hit `BridgeDeck` at `z >= z_water + 2.0 m` (`0` fall-through); traces on river outside bridge pass through `NoCollision` water mesh and hit carved `Landscape` riverbed at `z < z_water - 0.5 m`; overlap query triggers `ATricityWaterVolume`. |
| **T-MAT-01: Shader Compilation Gate** | `MaterialEditingLibrary.get_statistics` (pattern from `build_environment_lab.py`) | `M_TricityLandscape_Master`, `M_TricityWater_SLW`, `M_TricityWater_Mobile`, and `M_TricityFoliage_Master` all compile with `PS instructions > 0`, `0` shader errors, and Mobile ES3.1 texture samplers `<= 12`. |
| **T-DRV-01: Chaos Vehicle 3D Traversal** | Existing `UTricityDriveTestSubsystem` (`source/amityhorror/TricityDriveTest.{h,cpp}`) | Automated `SportsCar_Pawn` drives real 3D Sector 82A lane route + bridge crossing + graded slope + off-road park verge: `0` fall-throughs, `0` sudden Z-impulses (`|Δv_z| < 3 m/s`), `0` terrain-snag crashes, smooth suspension settling, clean `BackSpace` terrain-snapped reset, water depth `> 0.55 m` cleanly triggers hydro-stall/recovery. |
| **T-ENV-01: 6-Preset Weather Visual Matrix** | `env_run_suite.py` + `capture_views.py` | Captures deterministic screenshots across all 6 presets (`ClearSummerDay` → `GoldenHourEvening`) verifying wet soil darkening, slope-gated flat puddles, monsoon greenness, water ripples, and `AndroidLow` fallback. |
| **T-PERF-01: Baseline & Multi-Profile Benchmark** | `AmityPerfBenchmark` + Unreal Insights | Records measured baseline metrics (avg/p95/p99 ms, draw calls, VRAM, texture pool) across `Windows_Medium`, `Windows_High`, and `Android_Low` profiles. |

---

## 4. Layer 4 — Non-Destructive Regression Guards

Every automated lab build and future master migration MUST run a regression verification script checking:
- `Tricity_VehicleLab.umap` SHA-256 unchanged and existing drive scenarios still pass.
- `Tricity_EnvironmentLab.umap` SHA-256 unchanged.
- Original Amity Horror maps (`1stfloorclass`, `amityhorror1`, `hostlefloors`, `baseland`, lift C++, start menu) untouched (0 modified files outside `/Game/Tricity_UT/` and `WorldCompiler/`).
- `Plugins/TricityVehicleInteraction` and Antigravity networking/animation files untouched.
