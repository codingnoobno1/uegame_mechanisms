# M2 Road Lab Implementation Report (Track A)

**Project:** Tricity (`D:/uegame/amityhorror`)  
**Engine:** Unreal Engine **5.3.2-29314046+++UE5+Release-5.3** (Locked — zero UE 5.4+ dependencies)  
**Test Hardware:** Intel Core i7-14700F · **NVIDIA GeForce RTX 4060** (Driver `610.88`, D3D12 SM6) · 15.8 GB RAM · `1920×1080` Windowed GPU `-game`  
**Scope Isolation:** 100% isolated under `/Game/Tricity_UT/RoadLab/` — **`Tricity_Master`, existing `SportsCar_Pawn`, M1 `Compiled_v3_pilot/`, legacy road generators, and Claude's OWS files remain 100% untouched.**

---

## 1. Isolated Offline & Unreal Engine 5.3.2 Build Architecture

### 1.1 Offline Datasets Consumed (Zero Mutation of M1 Pilot Outputs)
| Variant | Offline Source Directory | Visual Chunks | Collision Chunks | Roadside HISM Actors / Instances | River Water Meshes |
|---|---|---:|---:|---:|---:|
| **`252 m` (Canonical M1 Pilot — READ-ONLY)** | `WorldCompiler/WorldData/Compiled_v3_pilot/mohali_82a_amity/` | `60` | `60` | `59` / `5,693` | `28` |
| **`128 m` (Isolated Benchmark Variant)** | `WorldCompiler/WorldData/Compiled_v3_roadlab_128m/mohali_82a_amity/` | `211` | `209` | `201` / `5,693` | `28` |
| **`256 m` (Isolated Benchmark Variant)** | `WorldCompiler/WorldData/Compiled_v3_roadlab_256m/mohali_82a_amity/` | `60` | `60` | `59` / `5,693` | `28` |
| **Shared V3-Graded Landscape & Hydrology** | `WorldCompiler/WorldData/Compiled_v3_roadlab_terrain/` | `8×8` components (`2,016 × 2,016 m`, `1,009×1,009` @ `2.0 m`, `4` single-perm layers, `18,784` asphalt-ceiling clamped px, `360` bridge-protected px) | — | — | `28` tiled SLW river meshes (`NO_COLLISION`) |

### 1.2 Strict 4-Stream UE 5.3.2 Separation Implemented in [`setup_road_lab_ue.py`](file:///d:/uegame/amityhorror/WorldCompiler/setup_road_lab_ue.py)
1. **Visual Road Stream (`SM_RL{CHUNK}_Vis_<cid>`):**
   - Multi-material StaticMesh (`MI_Env_Asphalt`, `MI_Env_RoadMarking`, `MI_Env_Kerb`, `MI_Env_Pavement`, `MI_Env_Footpath`, `MI_Env_Soil` — all read-only existing UE 5.3.2 assets), `NoCollision`, `MainGrid`.
   - **Real 3-level StaticMesh LODs built per chunk** (`LOD0`: all layers = `218,581` tris; `LOD1` @ screen `0.42`: strips `marking` & `visual_skirt` = `93,856` tris **`-57.1%`**; `LOD2` @ screen `0.18`: core carriageway + bridges = `43,910` tris **`-79.9%`**).
2. **Collision Road Stream (`SM_RL{CHUNK}_Col_<cid>`):**
   - Invisible (`ActorHiddenInGame=true`, `Visibility=false`, `CastShadow=false`), merged drivable (`asphalt`, `bridge_deck`, `kerb`, `pavement`) + barrier (`bridge_parapet`, `bridge_pier`, `retaining_wall`) = `86,380` collision tris total.
   - Configured with `CTF_USE_COMPLEX_AS_SIMPLE`, `double_sided_geometry=True`, and UE 5.3.2's mandatory `StaticMeshEditorSubsystem.enable_section_collision(sm, False -> True)` Chaos TriMesh cook toggle.
3. **Roadside Asset Stream (`RL{CHUNK}_Props_<cid>`):**
   - Decoupled per-chunk HISM container actors (`5,693` verified UE 5.3.2 instances: `SM_Realism_TwinArmLamp` with `BlockAll` pole collision, `SM_green-tree01/02` with `NO_COLLISION`; **UE 5.4+ `Scene_RoadsideConstruction` strictly excluded**).
4. **Navigation Stream (`navigation/*.json`):**
   - Consumed purely as data (`lanes_3d.json`, `junctions_v3.json`, `roundabouts_v3.json`, `parking_slots.json`) by [`run_roadlab_benchmarks.py`](file:///d:/uegame/amityhorror/WorldCompiler/run_roadlab_benchmarks.py) — **zero `USplineComponent` actors spawned in Unreal.**

### 1.3 Shader & Static Editor Collision Audit (Verified in [`roadlab_ue_build_report.json`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/data/roadlab_ue_build_report.json))
- **Isolated 4-Layer Single-Permutation Landscape Material (`M_RoadLabLandscape_4L`):** Compiled cleanly on D3D12 SM6 (`VS = 131`, `PS = 237`, `TexSamples = 3`, live `MPC_TricityEnvironment` wetness integration).
- **Live UE 5.3.2 Physics Raycast Audit (Before World Partition Conversion):**

| Variant | Asphalt Traces Hit | Landscape Poke-Throughs | Max Asphalt Z Err | Bridge Deck Hits | Max Bridge Z Err | Ground Traces Hit | Build Time |
|---|---:|---:|---:|---:|---:|---:|---:|
| **`252 m`** | **`300 / 300`** | **`0`** | **`0.0000 m`** | **`40 / 40`** | **`0.0000 m`** | **`120 / 120`** | `185.1 s` |
| **`128 m`** | **`300 / 300`** | **`0`** | **`0.0000 m`** | **`40 / 40`** | **`0.0000 m`** | **`120 / 120`** | `333.9 s` |
| **`256 m`** | **`300 / 300`** | **`0`** | **`0.0001 m`** | **`40 / 40`** | **`0.0000 m`** | **`120 / 120`** | `192.8 s` |

---

## 2. World Partition Conversion & Real Issues Caught Live by RoadLab

All three source maps were converted via [`convert_roadlab_wp.ps1`](file:///d:/uegame/amityhorror/WorldCompiler/convert_roadlab_wp.ps1) using UE 5.3.2's `WorldPartitionConvertCommandlet` (`-ConversionSuffix`) into:
- `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_Src_WP`
- `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_128m_Src_WP`
- `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_256m_Src_WP`

### Three Genuine UE 5.3.2 Engine Findings Caught in RoadLab (Before Scaling to 360 Tiles!)
1. **Finding #1 — Default `LandscapeGridSize=4` Edge Unloading Bug (Caught in R1, Fixed & Verified Live in R2!):**
   - UE 5.3.2 `WorldPartitionConvertCommandlet -GenerateIni` defaulted to `LandscapeGridSize=4` (`1,008 × 1,008 m` single proxy). When vehicles drove or teleported **`> 756 m` from `(0, 0)`** (`S12` at `(-308, -980)` and `S13` at `(+856, +190)`), World Partition unloaded the Landscape completely (leaving blue sky outside road edges while `CollisionGrid` road chunks stayed solid).
   - **Fix Verified Live in R2:** Setting **`LandscapeGridSize=1`** splits the `8 × 8` Landscape into `64` aligned `252 m × 252 m` `ALandscapeStreamingProxy` actors — immediately restoring solid Landscape to the horizon across the full `2,016 × 2,016 m` perimeter ([`b4_hs_macrotile_252m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/B4_HighSpeed_165kph_MacroTile_b4_hs_macrotile_252m.png), [`b5_far_cold_252m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/B5_FarColdTeleport_b5_far_cold_252m.png)).
2. **Finding #2 — `CollisionGrid` INI `DebugColor` Serialization Warning (Actionable Before M3):**
   - `MapCheck` logged `Actor RL*_Col_* has an invalid runtime grid CollisionGrid` because PowerShell formatted `0.0`/`1.0` without decimals in `DebugColor=(R=100000,...)`, causing `WorldPartitionConvertCommandlet` to fall back collision actors onto `MainGrid`. All road collision chunks still streamed cleanly (`100%` hit rate), but M3 must fix the INI float format (`1.000000`) and assert `0` `MapCheck` grid errors so `CollisionGrid` runs at dedicated `Priority=1, bBlockOnSlowStreaming=True`.
3. **Finding #3 — Road Chunk Visual LOD Screen-Size Calibration:**
   - Live `SuiteA_Views_LOD_252m` (`lod_mesh_prefix="SM_RL252_Vis"`) verified real engine LOD switching (`LOD0 -> LOD1` chunk count rose `3 -> 4 -> 9` as camera distance increased from `38.9 m -> 232.0 m -> 540.9 m`), while `0` chunks reached `LOD2` at `540.9 m` because a `252 m` chunk's bounding sphere radius is `R ≈ 180 m` (`screen_size = 0.833` at `541 m`, above `0.42`/`0.18`).
   - **M3 Tuning Action:** Raise `252 m` visual road chunk LOD screen thresholds from `[1.0, 0.42, 0.18]` to **`[1.0, 1.15, 0.55]`** so distant `252 m` chunks step cleanly through `LOD0 -> LOD1 -> LOD2` inside the `756 m` draw radius!

---

## 3. Automated Validation Visual Evidence (Real 1920×1080 UE 5.3.2 Captures)

- Straight RC08 Commercial Avenue (`93 km/h`): [`S02_StraightHighway_Dry_s02_straight_dry_95kph.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/S02_StraightHighway_Dry_s02_straight_dry_95kph.png)
- Aerial Roundabout `RB_017` (Golden Hour, LHT Clockwise): [`view_04_roundabout_rb017_aerial.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/view_04_roundabout_rb017_aerial.png)
- Twin Bridges Over Carved River Water: [`view_03_bridge_overview_water.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/view_03_bridge_overview_water.png)
- Active Monsoon Rain & Wet Asphalt Sheen: [`S11_WetRoad_Monsoon_Traction_s11_wet_monsoon_95kph.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/S11_WetRoad_Monsoon_Traction_s11_wet_monsoon_95kph.png)
- Sector 82A Aerial LOD Far Overview (`541 m`): [`view_02_lod_far_520m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/view_02_lod_far_520m.png)
- High-Speed Macro-Tile Crossing (`161 km/h`, Post-Fix `LandscapeGridSize=1`): [`B4_HighSpeed_165kph_MacroTile_b4_hs_macrotile_252m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/B4_HighSpeed_165kph_MacroTile_b4_hs_macrotile_252m.png)
