# 24 — Claude & Antigravity Ownership & Interface Handoff (R25)

**Machine-Readable Contract:** [`road_building_dependency_graph.json`](road_building_dependency_graph.json)  
**Cross-Reference:** Claude Phase 4A (`EvolvableOpenWorld/28_ANTIGRAVITY_HANDOFF.md`, `TricityMasterArchitecture/rendering_interface_schema.json v1.2.0`)

---

## 1. Strict Domain Ownership Boundary (Zero Duplicate Work)

| Domain | Single Authoritative Owner | Protected Production Paths |
|---|---|---|
| **Roads, Highways, Cross-Sections, 3D Profiles, Bridges, Kerbs, Markings** | **Antigravity** | `WorldCompiler/tricity/road_*`, `Compiled_v2/`, `Content/Tricity_UT/Roads/` |
| **Terrain Interfaces, DEM, Pass 2A Corridor Grading, Seam Parity** | **Antigravity** | `WorldCompiler/tricity/terrain_*`, `WorldData/Raw/dem/` |
| **Junctions, Roundabouts, Traffic Signals, IRC:67 Sector Boards** | **Antigravity** | `WorldCompiler/design/RoadArchitecture/`, future `Plugins/TricityTraffic/` |
| **Roadside Infrastructure, Streetlights, Vegetation Placement (`NO_COLLISION`)** | **Antigravity** | Per-`252 m`-cell HISM registries & `MPC_TricityEnvironment` |
| **Road Streaming Coordination, Traffic & Ped/Cycle Networks, Upgrade Graph** | **Antigravity** | `road_streaming_policy.json`, `road_upgrade_manifest.json` |
| **Building Exteriors, Interiors (`/INT`), Footprints, SCO Architectural Families** | **Claude** | `Content/Tricity_UT/OWS_Phase3A/`, `WorldCompiler/ows_arch/`, `design/EvolvableOpenWorld/`, `design/ArchitectureCapacity/` |
| **Landmark Buildings, Building LODs, Room Capacity & Interior Upgrades** | **Claude** | `ATricityBuildingInterior`, building exterior/interior registries |

---

## 2. Eleven Shared Cross-Agent Interfaces

1. **Global Coordinates (`WorldFrame`):** UTM 43N (`EPSG:32643`), origin `30.641744°N, 76.738906°E`, EGM2008 `H0 = 299.593 m`, `1,008 m` `MT_*` lattice.
2. **Road-to-Building Access & Driveways:** Antigravity reads Claude's `PLOT_<building_id>` door/driveway anchor points (`E_door_*`, `E_driveway_*`) to carve `RA_Kerb_Dropped_Ramp` openings and suppress trees/poles within `±3.5 m`.
3. **Building Frontage & Setbacks:** Antigravity publishes exact road carriageway & kerb edge polygons (`road_grading_and_collision.json v1.3.0`); Claude places facades strictly outside setback lines.
4. **Parking Lots & Bays:** Antigravity owns street-edge parking aprons & slot coordinates; Claude aligns SCO/commercial lot boundaries cleanly to apron elevations.
5. **Collision Parity:** Both agents share the `252 m` `CollisionGrid` & server `ServerCompiled/` SHA-256 parity contract (road collision stays active independently of visual LOD; foliage stays `NO_COLLISION`).
6. **Multi-Modal Navigation:** Antigravity compiles `lanes_3d`, `ped_graph`, `cycle_graph`, and `crossings`; Claude registers building entry/exit portal coordinates so pedestrians seamlessly enter shops & PGs.
7. **Neighbourhood HLOD:** Shared `252 m` HLOD L1 (`R3/RLOD2`) and `1,008 m` HLOD L2 (`R2/RLOD3`) grouping rules—built independently per domain without forcing cross-domain rebuilds on minor edits.
8. **World Partition Streaming Grids:** Joint agreement on `CollisionGrid (252 m)` + `TerrainGrid (252 m)` + `FoliageGrid (252 m)` + `MainGrid (128 m vs 256 m benchmarked together)`.
9. **Shared PBR Material Library:** Both agents consume `/Game/Tricity_UT/SharedEnvironment/` (Phase 3B 22 sets + `MPC_TricityEnvironment`) once imported.
10. **Shared Manual-Edit Lock & Change Ledger:** Both adopt `WorldCompiler/ChangeTracking/change_registry.jsonl` + `locked_manual` so neither agent overwrites manual polish.
11. **Release Manifests & Cooked Chunks:** Shared `PrimaryAssetLabel` chunking (`Region × ContentKind`, e.g., `PAK_Mohali82A_Roads` independent of `PAK_Mohali82A_Buildings`).

---

## 3. Direct Action Plan Addressing Claude's Open Requests (From Phase 4A Handoff)

- **Claude Request #2 (HIGHEST PRIORITY — Unblocks Southern Pilot Conflict Test):** Phase 4B Milestone M1 replaces blanket `6.0 m` narrow-lane estimates with calibrated `RC11` (`4.2 m`) widths and replaces `+1.0 m` junction fans with exact chamfered curb fillets—resolving the **`6` `road_width_review` + `3` quarantined Southern Pilot buildings (including `ovt_e42b9650`, `0.553 m` overlap)** and re-exporting `road_grading_and_collision.json v1.3.0`.
- **Claude Request #1 (`N30_E077` DEM & R0/R1 Terrain Proxy):** Antigravity will acquire Copernicus GLO-30 `N30_E077` for eastern Shivalik foothills/Morni Hills and own R0/R1 regional terrain proxies with `RLOD4` highway silhouettes baked directly into the `2,016 m` proxy texture.
- **Claude Request #6 (Multi-Grid WP Setup):** Antigravity & Claude jointly benchmark `252 m` `TerrainGrid`/`CollisionGrid`/`FoliageGrid` paired with `128 m` vs `256 m` `MainGrid` in the Road Lab / Two-Tile Pilot before scaling to the 30-tile corridor.
- **Execution Lock Protocol:** Strict adherence to `D:/uegame/UNREAL_EXCLUSIVE.lock` via `WorldCompiler/ows_arch/unreal_lock.ps1` whenever Unreal runs.
