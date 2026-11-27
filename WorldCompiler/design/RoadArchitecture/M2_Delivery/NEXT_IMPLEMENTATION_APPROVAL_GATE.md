# Milestone M2 & Parallel Gameplay Research — Completion & Next-Phase Approval Gate

**Project:** Tricity (`D:/uegame/amityhorror`)  
**Engine:** Unreal Engine **5.3.2-29314046+++UE5+Release-5.3** (Strictly Locked — zero UE 5.4+ dependencies)  
**Gate Status:** **COMPLETE — STOPPED AT APPROVAL GATE — AWAITING USER AUTHORIZATION**  
**Protected Production Baseline:** `Tricity_Master`, existing `SportsCar_Pawn`, M1 `Compiled_v3_pilot/` (`134/134` deterministic files, `8/8` tests, `17/17` bridges, `415` junctions, `97/97` portals, `1,370` verified footprints with `0` relocated), legacy generators, and Claude's OWS production files remain **100% untouched**.

---

## 1. Deliverable Inventory (All 12 Required Reports + 3 Machine-Readable Contracts)

| # | Track | Required Deliverable | Status | Clickable File |
|---:|---|---|:---:|---|
| 1 | A | Road Lab Implementation Report | **COMPLETE** | [`M2_ROADLAB_IMPLEMENTATION.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/M2_ROADLAB_IMPLEMENTATION.md) |
| 2 | A | Runtime Collision & 15-Scenario Validation Report | **COMPLETE** | [`RUNTIME_COLLISION_VALIDATION.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/RUNTIME_COLLISION_VALIDATION.md) |
| 3 | A | High-Speed Driving & Macro-Tile Streaming Benchmark | **COMPLETE** | [`HIGH_SPEED_DRIVING_BENCHMARK.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/HIGH_SPEED_DRIVING_BENCHMARK.md) |
| 4 | A | Bridge Preservation & Live Driving Validation Report | **COMPLETE** | [`BRIDGE_DRIVING_VALIDATION.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/BRIDGE_DRIVING_VALIDATION.md) |
| 5 | A | World Partition Chunk Comparison (`128 m` vs `252 m` vs `256 m`) | **COMPLETE** | [`WORLD_PARTITION_CHUNK_COMPARISON.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/WORLD_PARTITION_CHUNK_COMPARISON.md) |
| 6 | B | Vehicle Asset Compatibility & Hero Selection Report | **COMPLETE** | [`VEHICLE_ASSET_COMPATIBILITY.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/VEHICLE_ASSET_COMPATIBILITY.md) |
| 7 | B | Reusable Vehicle Animation Framework & Inventory | **COMPLETE** | [`VEHICLE_ANIMATION_INVENTORY.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/VEHICLE_ANIMATION_INVENTORY.md) |
| 8 | C | Weapon & Character Animation Inventory & Architecture | **COMPLETE** | [`WEAPON_ANIMATION_INVENTORY.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/WEAPON_ANIMATION_INVENTORY.md) |
| 9 | B/C | GitHub & Zero-Cost Commercial Asset Research | **COMPLETE** | [`GITHUB_AND_FREE_ASSET_RESEARCH.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/GITHUB_AND_FREE_ASSET_RESEARCH.md) |
| 10 | B/C/D | Consolidated Gameplay Plugin Architecture | **COMPLETE** | [`GAMEPLAY_PLUGIN_ARCHITECTURE.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/GAMEPLAY_PLUGIN_ARCHITECTURE.md) |
| 11 | D | Shared Gameplay & World Integration Contracts | **COMPLETE** | [`SHARED_GAMEPLAY_CONTRACTS.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/SHARED_GAMEPLAY_CONTRACTS.md) |
| 12 | Gate | Next Implementation Approval Gate (This Document) | **COMPLETE** | [`NEXT_IMPLEMENTATION_APPROVAL_GATE.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/NEXT_IMPLEMENTATION_APPROVAL_GATE.md) |
| — | D | Contract JSON 1: Road / Vehicle / Traction / Streaming | **COMPLETE** | [`contracts/road_vehicle_traction_streaming_contract_v1.json`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/contracts/road_vehicle_traction_streaming_contract_v1.json) |
| — | D | Contract JSON 2: World / Building / Parking / Portals | **COMPLETE** | [`contracts/world_building_parking_portal_contract_v1.json`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/contracts/world_building_parking_portal_contract_v1.json) |
| — | D | Contract JSON 3: Character / Inventory / Weapons / Missions | **COMPLETE** | [`contracts/character_interaction_inventory_mission_contract_v1.json`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/contracts/character_interaction_inventory_mission_contract_v1.json) |
| — | A | Raw UE 5.3.2 Build & Telemetry Evidence (`1080p` RTX 4060) | **VERIFIED** | [`data/roadlab_ue_build_report.json`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/data/roadlab_ue_build_report.json) · [`data/roadlab_benchmark_summary.json`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/data/roadlab_benchmark_summary.json) · [`screenshots/`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots) (`39` PNGs) |

---

## 2. Executive Acceptance Gate Checklist (Measured UE 5.3.2 Proof)

| Acceptance Criterion | Measured Evidence | Status |
|---|---|:---:|
| **Remain strictly on UE 5.3.2** | All 3 isolated RoadLab maps built, converted, and benchmarked on UE `5.3.2-29314046`. UE 5.4+ GASP & `Scene_RoadsideConstruction` explicitly rejected. | **PASS** |
| **Preserve all M1 outputs untouched** | `Compiled_v3_pilot/` untouched; `test_road_solver_v3.py` `8/8` PASS; `17/17` bridges, `415` junctions, `97/97` portals, `1,370` footprints (`0` relocated), `road_grading_and_collision.json v1.3.0` preserved. | **PASS** |
| **Isolated `Tricity_RoadLab` environment** | Strictly under `/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_{128,252,256}m_Src_WP`. Zero modifications to `Tricity_Master`, `SportsCar_Pawn`, or Claude's files. | **PASS** |
| **All 15 runtime driving & collision tests validated** | `15 / 15` automated tests passed live on RTX 4060 (`1920×1080`): `0` chassis hits / impulses across `> 3.8 km`, `300/300` asphalt + `40/40` bridge deck raycast hits (`0.0000 m` err), `3.0×` wet monsoon stopping distance (`19.9 m` → `59.6 m`), `100%` 4W bridge crossings (`<= 4.09 m/s²`), beveled kerb mounted at `29.4 km/h` (`0.41 m/s²`), `1,235.7 m` macro-tile run at `161.1 km/h` (`0` falls after R2 fix). | **PASS** |
| **Unbiased `128 m` vs `252 m` vs `256 m` chunk benchmark** | `128 m` **eliminated** (`29.5 FPS` / `405` hitches under `LandscapeGridSize=1`). **`252 m`** won zero-hitch stability (`0` vs `1–2`), lowest draw calls (`-5.2%` to `-9.3%`), and `1:1` Landscape/Macro-Tile lock; **`256 m`** edged FPS (`+1.6%` to `+3.6%`) and WP incomplete frames (`15` vs `87`). Recommended **Hybrid Multi-Grid WP** (`252 m` Road/Collision/Terrain + `256 m` Claude Building Grid). | **PASS** |
| **Track B: Commercial UE 5.3.2 hero vehicle + reusable RHD animation framework** | Selected Epic **`City Sample Vehicles`** (`vehicle02_Car` / `vehicle05_Car`, UE EULA, `$0`, `< 500 MB` single hero migration; RHD cockpit mirror + `UMirrorDataTable` plan). Audited compiled `Plugins/TricityVehicleInteraction` (13-state FSM, FastArray seats/doors, Motion Warping, `UTricityVehicleAnimInstance`) and specified complete 10-stage framework + `CR_TricityVehicleIK`. | **PASS** |
| **Track C: Honest `FPS Weapon Bundle` audit + 10-category animation & plugin architecture** | Verified `FPS Weapon Bundle` is **not** currently in `Content/` (currently `/Engine/BasicShapes/Cube` placeholder); mapped `$0` acquisition via UE 5.3 staging + **Lyra 5.3** (native `SK_Mannequin`), **Animation Starter Pack** (existing `RTG_UE4Manny_UE5Manny`), **Mixamo**, and **Sixze/ALS-Refactored `4.13`** (MIT) into Base AnimBP + Linked Anim Layers (`ALI_TricityCombat`) decoupled from visual mesh packs. | **PASS** |
| **Track D: Shared 9-domain contracts & zero-cost legal compliance** | Authored 3 versioned JSON contracts + `SHARED_GAMEPLAY_CONTRACTS.md` preserving all 3 unresolved Southern Pilot conflicts transparently (`0` relocated). Total budget **`$0`**, `0` unlicensed repos (`LyraALS`, `DanialKama`, `Uncorv`, etc. explicitly rejected). | **PASS** |

---

## 3. Known Technical Findings & Mandatory Preconditions Before Next Phase

RoadLab M2 succeeded in catching **4 real engine/compiler issues before 360-tile world scaling**:

1. **`CollisionGrid` INI Float Bug (`convert_roadlab_wp.ps1`):** Fix `DebugColor` decimal formatting (`1.000000` instead of `100000`) and enforce a `0` `MapCheck` grid-warning gate so `CollisionGrid` actually executes on its dedicated `Priority=1, bBlockOnSlowStreaming=True` grid.
2. **Landscape Proxy Granularity Optimization (`LandscapeGridSize=2`):** R2 proved `LandscapeGridSize=1` (`64` `252 m` proxies) eliminated edge terrain unloading at `96–106 FPS` (`9.0–9.3 ms` GPU vs `3.7 ms` at `LGS=4`). Benchmark `LandscapeGridSize=2` (`504 m` proxies, `< 756 m` loading range) in M3 to recover `~3–4 ms` GPU headroom for buildings and AI traffic.
3. **Visual Road Chunk LOD Screen Thresholds:** Raise `252 m` visual road chunk screen thresholds from `[1.0, 0.42, 0.18]` to **`[1.0, 1.15, 0.55]`** so `LOD1` (`-57%` tris) and `LOD2` (`-80%` tris) engage cleanly inside `756 m`.
4. **Divided-Boulevard Median Cap Strip:** Emit continuous raised median cap collision between split `RC01..RC08` carriageways in `road_solver_v3.py` so high-speed kerb/median departures never depend solely on bare Landscape underneath.

---

## 4. Proposed Next Implementation Phases (Pending Explicit User Approval)

No bulk asset imports, no `Tricity_Master` modifications, and no 360-tile generation have been started. Below are the two clean, independently approvable next milestones:

### Option 1 — Milestone M3: Road Solver V3 Pre-Rollout Hardening + Multi-Tile Sector Corridor Pilot (`4–9` Macro-Tiles)
- **Scope:** Apply the 4 technical fixes above (`CollisionGrid` INI fix + `MapCheck` assertion, `LandscapeGridSize=2` A/B check, visual LOD screen thresholds `[1.0, 1.15, 0.55]`, divided-boulevard median cap mesh) and validate a **multi-tile contiguous corridor** (e.g., Mohali Sector 82A → Airport Road → Chandigarh Sector 17/22 boundary + Sukhna approach) using Hybrid Multi-Grid World Partition (`252 m` Road/Collision/Terrain + `256 m` Building Grid) **before** authorizing full 360-tile production generation.
- **Safety Gate:** Still isolated from `Tricity_Master` until multi-tile corridor streaming + Sukhna bridge driving pass automated `UTricityDriveTestSubsystem` checks.

### Option 2 — Gameplay Milestones G1 + G2 (Parallel Isolated `GameplayLab` — Strictly `$0` Assets)
- **Milestone G1 (Character Locomotion, Weapons & `TricityAnimation` Spine):**
  - Stage `Animation Starter Pack`, `FPS Weapon Bundle` (UE 4.27 → UE 5.3 staging), and Mixamo clips outside `Content/` (`< 1 GB` staging), migrate validated clips/meshes (`~250 MB`) into `Content/Tricity_UT/`.
  - Create additive plugin `Plugins/TricityAnimation` (`UTricityCharacterAnimInstance`, `ALI_TricityLocomotion`, `ALI_TricityCombat`, `CR_TricityWeaponIK`, `MDT_UE5Mannequin`) and replace the placeholder `/Engine/BasicShapes/Cube` weapon mesh in `TricityWeapons` with skeletal `ATricityWeaponBase`.
  - Validate equip, holster, ADS, shoot, reload, crouch, 8-way armed movement, pickup, and 4-dir hit reactions in an isolated `Tricity_GameplayLab` map on Listen Server + 2 PIE Clients.
- **Milestone G2 (Hero Sedan Vehicle Enter/Exit & RHD Cockpit Lab):**
  - Stage Epic `City Sample Vehicles` (`UE 5.3`, `~3.5 GB` temp), migrate **1 hero sedan** (`vehicle02_Car` / `vehicle05_Car`, `< 500 MB`) into `Content/Tricity_UT/Vehicles/HeroSedan/`.
  - Wire `ATricityVehicleBase`, `UTricityVehicleDefinition`, `DA_SeatProfile_HeroSedan_RHD`/`_LHD`, `CR_TricityVehicleIK` (procedural steering + pedal foot IK), and `UTricityVehicleInteractionComponent` / `OccupantComponent` without modifying `SportsCar_Pawn`.
  - Validate all 10 vehicle animation stages (approach → open door → enter → sit → close door → drive → procedural steering → passenger seating → park → exit) in Listen Server + 2 PIE Clients.

---

### Explicit Approval Request

Please confirm which track(s) you authorize to proceed next:
1. **Approve Milestone M3** (4 RoadLab technical fixes + multi-tile Chandigarh/Mohali/Sukhna corridor validation before 360-tile rollout).
2. **Approve Milestone G1** (Isolated `GameplayLab` character/weapon animation spine + `$0` Animation Starter Pack / FPS Weapon Bundle / Mixamo staging).
3. **Approve Milestone G2** (Isolated hero sedan vehicle animation & RHD cockpit integration via Epic `City Sample Vehicles`).
4. **Approve M3 + G1/G2 in parallel** (strictly respecting `UNREAL_EXCLUSIVE.lock` and keeping `Tricity_Master` & `SportsCar_Pawn` protected).
