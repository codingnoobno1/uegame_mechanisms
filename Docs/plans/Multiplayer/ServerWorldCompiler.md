# Tricity Phase 3E — Server World Compiler (E9)

**Compiler Script:** [`WorldCompiler/tricity/server_world_compiler.py`](file:///D:/uegame/amityhorror/WorldCompiler/tricity/server_world_compiler.py)  
**Compile Report:** [`WorldCompiler/WorldData/ServerCompiled/server_world_compile_report.json`](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/ServerCompiled/server_world_compile_report.json)

## 1. Shared Geographical & Elevation Contract (Zero Client/Server Divergence)
- **CRS:** `EPSG:32643` (UTM Zone 43N)
- **Origin:** Amity University Punjab (Mohali Sector 82A)
- **Unreal Axes:** `X = East`, `Y = South`, `Z = Up`, `100 UU = 1.0 m`
- **Vertical Datum:** `299.593 m` EGM2008 shared baseline
- **Terrain Collision Parity:** Server manifests reference and SHA-256 hash the **exact same `heightmap_u16.r16`** used by the client world. No simplified divergent collision terrain is substituted.

## 2. Actual Compiled Regions & Visual-Asset Stripping Measurements
| Region | Grounded Building Collisions | Graded 3D Road Collision Meshes | Client Compiled Data | Stripped Visual Data | Server Collision Package |
|---|---:|---:|---:|---:|---:|
| `mohali_82a_amity` (`Compiled_v2`) | **1,370** | **211** | `52.01 MB` | `19.82 MB` | **`21.31 MB`** |
| `chandigarh_sukhna_realism` | **257** | **655** | `80.07 MB` | `29.43 MB` | **`38.44 MB`** |

## 3. Excluded Client-Only Categories vs. Retained Gameplay Data
- **Excluded on Server:** PBR textures, facade atlases, landscape weightmaps, 10-zone vegetation realism foliage tiles, street dressing/benches/props, lighting/sky atmosphere, environmental audio, visual effects.
- **Retained on Server:** Exact `heightmap_u16.r16` terrain collision, graded `roads_v2_3d` collision meshes & `ue53_collision_policy`, building foundation footprints (`server_building_collision.json`), interactive doors/locks (`server_interactive_and_spawns.json`), validated character & vehicle spawn coordinates, region bounds, stable `FTricityGeoId` identifiers, and the `6,101`-node / `13,522`-edge navigation graph (with `corridor_amity_to_sukhna_connected: false`).
