# Sector 82A Southern Pilot — Versioned Geographical Handoff Report (`v1.2.0`)

- **From:** Geographical & Terrain Compiler (Antigravity)
- **To:** Phase 3A Architectural & Rendering Engine (Claude)
- **Interface Contract:** `tricity-geo-render-interface-v1` — **Version `1.2.0`** (MINOR additive extension to `v1.1.0` adding Milestone 1.3 grounding fields; zero breaking changes)
- **Compiler:** [`compile_sector82a_v2.py`](file:///D:/uegame/amityhorror/WorldCompiler/compile_sector82a_v2.py) (`2.1.0-stab-sector82a`)
- **Published Handoff Directory:** `WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/`
- **Regional Terrain & 3D Roads Directory:** `WorldCompiler/WorldData/Compiled_v2/mohali_82a_amity/`
- **Generated (UTC):** `2026-11-25T16:39:36Z`
- **Status:** **READY FOR CLAUDE PHASE 3A TERRAIN INTEGRATION (ALL 68 UNIT TESTS & 18/18 WORLD CHECKS PASS)**

---

## 1. Executive Summary

`WorldData/Compiled_v2/` is now published and verified for `mohali_82a_amity` (`2,016 × 2,016 m`, 4 snapped macro-tiles) and the **Southern Sector 82A Phase 3A Pilot** (`window_enu = [50, -550, 300, -300]`, primary owner `MT_p000_m001`), plus full coverage for Claude's SW Construction Satellite (`43` buildings in `MT_m001_m001`) and surrounding Context Massing (`1,095` buildings across all 4 macro-tiles).

Claude can now lift all Phase 3A architectural actors, stoops/entrances, and front boundary walls off `Z = 0` onto verified Copernicus GLO-30 bare-earth + road-graded UE `uint16` elevations without modifying any building polygon XY or architectural mesh proportions.

**Strict Isolation Verified:** ZERO files under `WorldCompiler/ows_arch/`, `WorldCompiler/design/OpenWorldStreaming/`, `Content/Tricity_UT/OWS_Phase3A/`, `WorldData/Compiled/mohali_82a_amity/`, `Tricity_Master`, `Tricity_VehicleLab`, `Tricity_EnvironmentLab`, or `amityhorror.uproject` were modified.

---

## 2. Common Coordinate & Vertical Datum Reference

| Parameter | Canonical Value |
|---|---|
| Horizontal CRS | `EPSG:32643` (WGS 84 / UTM Zone 43N) |
| Amity Origin (WGS 84) | `30.641744° N, 76.738906° E` |
| Vertical Datum | **`EPSG:3855` — EGM2008 orthometric height** |
| Common Elevation Reference `H0` | **`299.593 m` EGM2008** (`Z_local = 0.0 m`) |
| UE 5.3.2 Landscape Grid | `1009 × 1009` vertices (`8 × 8` components × `2×2` sections × `63×63` quads), `quad_spacing = 2.0 m` (`2,016 × 2,016 m`) |
| UE 5.3.2 Landscape `ZScale` | `200.0` → exact `uint16` step = **`1.5625 cm`**, range `[-512.0, +511.9844] m` |
| Shared Reprojection Halo | `128 m` (`64 px`) outside region bounds |
| ENU → Unreal (cm) Formula | **`UE = (x_enu × 100.0, -y_enu × 100.0, z_local × 100.0)`** |

All building, entrance, apron, boundary-wall, and road elevations in this handoff are sampled **after** Pass 2A road grading, Pass 2B building pad grading, and **exact `uint16` heightfield quantization** (`TerrainElevationProvider.quantized_height_m`), matching UE 5.3.2 `ALandscape` collision height to `< 1 mm`.

---

## 3. Published Versioned Artifacts & SHA-256 Checksums

### 3.1 Pilot Handoff Package (`WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/`)

| File | Schema | Purpose | SHA-256 |
|---|---|---|---|
| [handoff_manifest.json](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/handoff_manifest.json) | `tricity-geo-handoff-manifest-v1` (`1.2.0`) | Master index, datum, QA metrics, source & output checksums | *(master index)* |
| [terrain_height_samples.json](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/terrain_height_samples.json) | `tricity-terrain-height-samples-v2` | Pilot `2 m` binary grid metadata + inline `4 m` JSON height grid + `osm_way_799125182` road/terrain profile | `6a20ca0692d87d5675bcee6aaa9ef68488f8dae7e6c3a1730aef0eec95934887` |
| `pilot_elevation_grid.f32` | Float32 LE (`140 × 140` @ `2 m`) | Validated quantized pilot terrain grid covering `[36..314] × [-564..-286] m` | `24d072be6bbb52a930b423d9d30d64c9b964b09ad47d4b36590be33b77efcb57` |
| [pilot_building_elevations.json](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/pilot_building_elevations.json) | `tricity-building-elevations-v2` | **63/63** pilot buildings: foundations, `terrain_z_median_m`, polygons, vertex samples, grading/confidence, entrances & **15/15** front boundary walls | `27ab4265e0db524b40e9efcae9862d4c38b3e3f417963b794596ae5a7e7ee2ad` |
| [construction_building_elevations.json](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/construction_building_elevations.json) | `tricity-building-elevations-v2` | **43/43** SW Construction Satellite buildings (`MT_m001_m001`) + full M1.3 fields | `942e8cd3fe60753e28887fcd8d8b5abdda923402d04603f4566a256d74c8e515` |
| [context_building_elevations.json](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/context_building_elevations.json) | `tricity-building-elevations-v2` | **1,095/1,095** Context Massing buildings across all 4 macro-tiles + full M1.3 fields | `a4eb91627944a226e04cbe9001833ce718cc86a98fcf9b1b253d368b6acb9e46` |
| [road_grading_and_collision.json](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/road_grading_and_collision.json) | `tricity-road-grading-collision-v2` | Stabilized grading parameters, beveled kerb spec, UE 5.3 collision & LWC policy, verified grade/clearance metrics | `90991d5d17a116be84dbd2d10561eb7e8706eeca57c312fa244a782bfee1dc80` |
| [tile_ownership_and_checksums.json](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/tile_ownership_and_checksums.json) | `tricity-tile-ownership-handoff-v2` | 4 macro-tile (`MT_*`) ownership records, `0`-step `u16` border parity proof, `128 m` sub-tiles, source SHA-256 table | `33d3963e0b5e3246ed15dd7377536fc598a7dace3750dd1fc805e20e3e8ad8f3` |

### 3.2 Regional Stabilized Dataset (`WorldCompiler/WorldData/Compiled_v2/mohali_82a_amity/`)

- [`terrain_manifest.json`](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/mohali_82a_amity/terrain_manifest.json) + `heightmap_u16.r16` + `heightmap_u16.png` + `elevation_grid.f32` + `layers/{base_dem,hydro_carve,infra_grading}.r16`
- Uniform 4-layer weightmaps (`weightmaps/{Grass,Soil,UrbanGround,RockShore}.r8` — **1 unique Landscape shader permutation**)
- Exact `505 × 505` per-macro-tile slices under `macro_tiles/{MT_m001_m001,MT_p000_m001,MT_m001_p000,MT_p000_p000}/`
- Stabilized 3D road mesh tiles under `roads_v2_3d/` (`211` sub-tiles) + `lanes_3d.json` + `waterbody_registry.json`
- Full regional [`building_foundations_all.json`](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/mohali_82a_amity/building_foundations_all.json) (`1,370/1,370` M1 buildings, SHA-256 `693d6f04fc0d5786e740123a6418217e8b6ba8ece12f33dac89b0ff64b70e417`)

### 3.3 Immutable Read-Only Source Checksums

| Source File | SHA-256 |
|---|---|
| `WorldData/Raw/dem/Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif` | `1f682577320595c6942e045dc4b46e697cbf49874236bc0c62da744f0b9b6142` |
| `WorldData/Raw/mohali_82a_amity/osm_merged.json` | `39483265cea573e2f26be54cb925277d53acfa6e462d4484f32a6200d9d6eed8` |
| `design/ArchitectureCapacity/corrected_compiled/mohali_82a_amity/corrected_buildings.json` | `4287efa3fc3f82520979a5b6f02db3b8e625348d448875305ba2e4ff346b9eb8` |
| `design/TricityMasterArchitecture/global_tile_registry.json` | `82674e4fbf716fa6946da5066e396d97d850304883aeed608b20668a9f95d295` |
| `design/TricityMasterArchitecture/building_spatial_eligibility.json` | `3092411b4ec6dafef229861890c5ab89b9e345c13d34669991adc15b04ddc80d` |
| `design/OpenWorldStreaming/phase3a/pilot_spec.json` *(READ-ONLY)* | `1ac9cb909082ccad66030f01eb0f912fee0b6508b8798b2cf0187cd221b752e3` |
| `design/OpenWorldStreaming/phase3a/construction_spec.json` *(READ-ONLY)* | `3c8775e0bb4da64f9b76c2f9f95fa1b1e73a65e821e6bdd45e6edc58e98536ae` |
| `design/OpenWorldStreaming/phase3a/context_spec.json` *(READ-ONLY)* | `9ef95311afb2665320c77a827fd64c052f66c077ca0e67e8ad94b3a667552842` |

---

## 4. Measured Offline QA Metrics

| QA Gate | Measured Result | Target | Status |
|---|---|---|---|
| Regional terrain `Z_local` range (`2,016 × 2,016 m`) | `[-10.7768, +6.0408] m` (`288.816 .. 305.634 m` EGM2008) | Real Copernicus DEM | PASS |
| Southern Pilot `Z_local` range (`[36..314] × [-564..-286]`) | `[+0.5938, +1.7188] m` (`300.187 .. 301.312 m` EGM2008) | Smooth urban basin | PASS |
| Internal `MT_*` macro-tile `u16` seam max step (all 4 borders) | **`0` steps (`0.0000 cm`)** | `0` steps | PASS |
| Buried asphalt vertices across entire `2,016 × 2,016 m` region | **`0`** | `0` | PASS |
| Minimum asphalt-to-terrain clearance (region / pilot) | **`+6.24 cm`** / **`+6.25 cm`** | `>= +5.0 cm` | PASS |
| Arterial / Pilot window max longitudinal road grade | **`6.00%`** / **`2.39%`** | `<= 6.5%` / `<= 5.0%` | PASS |
| Abrupt longitudinal grade kinks (`> 5%`) | **`0`** | `0` | PASS |
| Landscape unique shader permutations (`Grass/Soil/UrbanGround/RockShore`) | **`1`** (`bEnableEditLayers = False`) | `1` | PASS |
| Pilot buildings (`63/63`) — buried floors / floating plinths | **`0` / `0`** (`z_floor ∈ [0.991, 1.883] m`, mean Δh `0.099 m`) | `0` / `0` | PASS |
| Construction satellite (`43/43`) — buried floors / floating plinths | **`0` / `0`** (`z_floor ∈ [-1.639, +0.111] m`) | `0` / `0` | PASS |
| Context massing (`1,095/1,095`) — buried floors / floating plinths | **`0` / `0`** (`z_floor ∈ [-5.303, +6.142] m`) | `0` / `0` | PASS |
| All M1 buildings (`1,370/1,370`) — buried floors / floating plinths | **`0` / `0`** (`z_floor ∈ [-5.303, +6.142] m`) | `0` / `0` | PASS |
| Pilot front boundary walls grounded (`boundary_wall_elevation`) | **`15 / 15`** | `15 / 15` | PASS |
| Pilot structural party-wall clusters harmonized (`<= 0.35 m`, `>= 20 m²`) | **`2` clusters** (`ovt_1cbb0185` shed cleanly excluded) | Documented rule | PASS |

### Enterable Hero Buildings (`3 / 3` Verified)

| Building ID | Role | `z_floor_m` (`z_floor_cm`) | `z_plinth_bottom_m` | `z_apron_ground_m` | Entrance Rise (`steps`) | Nearest Road Edge Z |
|---|---|---|---|---|---|---|
| `ovt_749b7532-0bc9-4dd2-90f8-f2857340efa7` | `fully_enterable` (Attached PG) | **`1.367 m`** (`136.75 cm`) | `0.180 m` | `1.028 m` | `+0.339 m` (`3 × 11.3 cm`) | `1.095 m` (`osm_way_799125155`) |
| `ovt_97c9e83d-2d47-410e-8e93-4700c92f8fde` | `fully_enterable` (Residential House) | **`1.274 m`** (`127.43 cm`) | `0.175 m` | `1.025 m` | `+0.249 m` (`2 × 12.5 cm`) | `1.002 m` (`osm_way_799125182`) |
| `ovt_499b775d-7959-4a68-b266-73e1458c3fac` | `selectively_enterable_ground_floor` (Shop) | **`1.203 m`** (`120.30 cm`) | `0.090 m` | `0.917 m` | `+0.286 m` (`2 × 14.3 cm`) | `0.986 m` (`osm_way_799125182`) |

---

## 5. Claude Integration Recipe (Zero Geometry Mutation)

Claude's existing Phase 3A builder (`WorldCompiler/ows_arch/`) can lift every building and boundary wall off `Z = 0` directly from `Compiled_v2/sector82a_pilot_south/` without modifying XY footprints:

```python
import json
from pathlib import Path

handoff = Path(r"D:\uegame\amityhorror\WorldCompiler\WorldData\Compiled_v2\sector82a_pilot_south")
pilot_elev = {
    b["building_id"]: b
    for b in json.loads((handoff / "pilot_building_elevations.json").read_text())["buildings"]
}

rec = pilot_elev[building_id]
# 1. Lift finished ground floor (Z=0 local mesh origin) to exact post-u16 elevation:
z_floor_cm = rec["unreal_transform_cm"]["z_floor_cm"]
# 2. Extend foundation plinth skirt downward to guaranteed >= 85 cm terrain embed:
z_plinth_bottom_cm = rec["unreal_transform_cm"]["z_plinth_bottom_cm"]
plinth_skirt_height_cm = rec["unreal_transform_cm"]["plinth_height_cm"]
# 3. Ground entrance stoop / ramp between entrance threshold and apron (1.5 m outward):
z_apron_cm = rec["entrance_apron"]["z_apron_ground_m"] * 100.0
step_rise_cm = rec["entrance_apron"]["entrance_step_rise_m"] * 100.0
# 4. Ground fictional front boundary wall (for the 15 pilot plots that have one):
bw = rec["boundary_wall_elevation"]
if bw is not None:
    z_wall_base_cm = bw["z_wall_base_m"] * 100.0
    z_wall_footing_cm = bw["z_wall_footing_bottom_m"] * 100.0
```

For arbitrary `(x_enu, y_enu)` runtime/editor queries (e.g., props, lamp posts, courtyards, steps), use:
```python
from tricity.terrain_provider import TerrainElevationProvider
prov = TerrainElevationProvider.from_dir(Path(r"D:\uegame\amityhorror\WorldCompiler\WorldData\Compiled_v2\mohali_82a_amity"))
z_m = prov.quantized_height_m(x_enu, y_enu)  # exact UE ALandscape uint16 surface
```

---

## 6. Reused Sukhna Stabilization Runtime Rules (Mandatory in UE 5.3.2)

When loading the `Compiled_v2/mohali_82a_amity/` Landscape and 3D roads into an integration test map:
1. **Landscape LWC GPU Culling Fix:** Keep `landscape.SupportGPUCulling=0` and `landscape.EnableGPUCulling=0` (already persisted in `Config/DefaultEngine.ini` and C++).
2. **Single-Permutation 4-Layer Landscape:** Import `heightmap_u16.r16` (`1009 × 1009`, `ZScale = 200.0`) with `bEnableEditLayers = False` and the 4 uniform weightmap layers (`Grass`, `Soil`, `UrbanGround`, `RockShore`) so shader compilation emits **1 unique MIC combination** with zero runtime streaming voids.
3. **UE 5.3.2 Chaos `ComplexAsSimple` Cook Rule:** For colliding road layers (`asphalt`, `bridge_deck`, `kerb`, `pavement`), set `CTF_USE_COMPLEX_AS_SIMPLE` + `double_sided_geometry = True` AND toggle `StaticMeshEditorSubsystem.enable_section_collision(sm, False, 0, 0)` → `True` (calling `True` alone early-outs on GeometryScript meshes!).
4. **Non-Colliding Visual Layers:** Set both `NO_COLLISION` and `enable_section_collision(sm, False, 0, 0)` on `marking`, `visual_skirt`, and `footpath` meshes.
5. **Drivable Beveled Kerbs:** All kerbed arterials use Sukhna's proven `+7.0 cm` over `35.0 cm` (`11.31°`) mountable bevel with `2.5 m` end-tapers and spatial-index overlap suppression.

---

## 7. TMA Interface Reconciliation Closures (`v1.0.0 → v1.1.0`)

All open geographical items from Claude's `INTERFACE_RECONCILIATION.md` are formally closed in [`rendering_interface_schema.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/rendering_interface_schema.json):
- **R1 (Vertical Datum):** Unified on `299.593 m` EGM2008 (`EPSG:3855`) everywhere in `Compiled_v2` and `rendering_interface_schema.json`.
- **R2 (Yaw Convention):** `rotation_yaw_enu_deg` confirmed as frontage-axis convention (`long_axis + 90°`).
- **R3 (`wing_count`):** `wing_count_m1` populated across all 1,370 buildings from M1 `wing_decomposition` (`1,130` single-wing, `240` multi-wing).
- **R4 (`party_wall` & `ovt_1cbb0185`):** Structural harmonization rule codified (`dist <= 0.35 m` AND both footprints `>= 20 m²`); confirmed `ovt_1cbb0185-c394-48f1-a7b6-d0abf0ee1088` is NOT falsely harmonized with detached `10.5 m²` shed `ovt_807b26fb-0cbe-4d8a-a62d-c9e5e8540b55`.
- **R7 (Template-less Exact Extrusions):** Formally permitted in `rendering_interface_schema.json` `v1.1.0` (`representation = "exact_polygon_extrusion"`, `template_id = null` when `eligible_templates_exact` is empty).
