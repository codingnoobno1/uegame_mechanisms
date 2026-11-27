# Shared Gameplay & World Integration Contracts (Track D)

**Project:** Tricity (`D:/uegame/amityhorror`)  
**Engine Target:** Unreal Engine **5.3.2** (Locked)  
**Machine-Readable Contract Artifacts:**
- [`contracts/road_vehicle_traction_streaming_contract_v1.json`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/contracts/road_vehicle_traction_streaming_contract_v1.json)
- [`contracts/world_building_parking_portal_contract_v1.json`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/contracts/world_building_parking_portal_contract_v1.json)
- [`contracts/character_interaction_inventory_mission_contract_v1.json`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/contracts/character_interaction_inventory_mission_contract_v1.json)
- **Canonical Upstream Road Grading & Collision Contract (`v1.3.0` for Claude):** [`WorldCompiler/WorldData/Compiled_v3_pilot/sector82a_pilot_south/road_grading_and_collision.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_pilot/sector82a_pilot_south/road_grading_and_collision.json) (`SHA-256: 339b703e5d2e843a9100cee906d7ae7c650ab02f19e5fb5208026129b6bae902`)

---

## 1. End-to-End 9-Domain Interface Architecture

| # | Domain | Producer / Authority | Consumer(s) | Exact Contract Artifact / C++ Interface |
|---:|---|---|---|---|
| 1 | **Road Solver V3** | `WorldCompiler/tricity/road_solver_v3.py` (`v3.0.0`) | UE RoadLab Importer, Claude Building Pipeline, AI/Nav, Streaming | 4 decoupled streams (`roads_v3_visual`, `roads_v3_collision`, `navigation`, `roadside_anchors`) + `road_grading_and_collision.json v1.3.0` (`97/97` portals, `6` bridges, `415` junctions, `3` LHT roundabouts) |
| 2 | **Chaos Vehicle Movement** | `ChaosVehiclesPlugin` + `AWheeledVehiclePawn` / `ATricityVehicleBase` | `UTricityEnvironmentSubsystem`, `UTricityVehicleInteractionComponent`, Predictive Streaming | `UChaosWheeledVehicleMovementComponent` (`GetForwardSpeed()`, `GetWheelState(i)`), `UTricityVehicleDefinition` (8 categories, RHD default); `SportsCar_Pawn` preserved untouched |
| 3 | **Road Surface Traction** | `UTricityEnvironmentSubsystem` (`Source/amityhorror/TricityEnvironmentSubsystem.h`) | All `AWheeledVehiclePawn` instances + Landscape/Road materials | Strict visual/physics separation: `MPC_TricityEnvironment` drives visual sheen/puddles while `SetSurfaceTractionMode(Dry/Damp/Wet/StandingWater)` adjusts wheel friction via cached `FTricityWheelBaseline` (`bLinkTractionToWeather=false` by default) + 10 `UPhysicalMaterial` assets |
| 4 | **Predictive Collision Streaming** | UE 5.3.2 World Partition (`CollisionGrid` Priority `1`, `bBlockOnSlowStreaming=true` + `MainGrid` Priority `0`) | Vehicles (`ITricityStreamingVehicleTelemetry`), Spawners, Teleport Systems | Lookahead formula $D_{\text{lookahead}} = v \cdot T_{\text{prep}} + D_{\text{safety}}$; cold-start waits for `UWorldPartitionSubsystem::IsStreamingCompleted()`; progressive speed governor if cell ahead is unactivated within braking distance + `40 m`; `landscape.SupportGPUCulling 0` |
| 5 | **Building Entrance Contracts** | Claude OWS / PG Factory (`ATricityBuildingInterior`) | Character Interaction, AI Pedestrians, Missions | `45 m` load / `60 m` unload hysteresis; entrance portals `ENT_<building_id>_<idx>` linked to `navigation/ped_graph.json`, `<= 0.18 m` max threshold step, `>= 1.2 m` clear width, `>= 0.40 m` plinth below DEM, `ITricityInteractable` doors |
| 6 | **Parking & Driveway Portals** | Road Solver V3 (`navigation/parking_slots.json` — `2,278` slots) + Claude Plot Layouts | Traffic/Vehicle Spawners, Vehicle Exit Validation, Missions | `PK_<road_id>_<side>_<seq>` bays enforcing **`>= 0.95 m` right-side (`+Y`) RHD driver door clearance**; driveway portals `DRV_<plot>_<idx>` (`3.5–6.0 m` curb cut, `<= 10%` apron slope, suppresses kerb lip & roadside anchors within `3.5 m`) |
| 7 | **Character Interaction** | `TricityCore` (`ITricityInteractable`) + `TricityVehicleInteraction` | `ATricityMultiplayerCharacter`, Vehicles, Pickups, Doors, Missions | Unified `ITricityInteractable` (`GetInteractionPrompt`, `CanInteract`, `ExecuteInteraction`) + `UTricityVehicleInteractionComponent` / `OccupantComponent` 13-state FSM + `FTricityVehicleHandIKState` + `UTricityVehicleSeatProfile` (RHD) |
| 8 | **Inventory & Equipment** | `TricityInventory` (`UTricityInventoryComponent`) + `TricityWeapons` (`UTricityEquipmentManagerComponent`) | Character AnimBP, HUD (`TricityUI`), Pickups (`ATricityWorldPickup`), Missions | Private `FTricityInventoryFastArray` (`COND_OwnerOnly`) + public `FTricityVisibleEquipmentSummary` (`COND_None`); fictional weapon stats strictly decoupled from visual mesh bundles via `TSoftObjectPtr` in `UTricityWeaponDefinition`; PlayerState save/restore bridge |
| 9 | **Mission Systems** | Proposed `TricityMissions` plugin (consuming `UTricityEventBusSubsystem`) | World Anchors, Vehicles, Inventory, Combat, HUD | Server-authoritative objective progression subscribing to 9 typed event topics (`Tricity.Event.{World,Vehicle,Inventory,Combat,Interaction}.*`) referencing stable IDs (`StableRoadId`, `BuildingId`, `SlotId`, `ItemId`) — zero coupling to raw level geometry |

---

## 2. Explicit `v1.3.0` Handoff to Claude (Preserving All 3 Unresolved Southern Pilot Conflicts)

Per **Safeguard #8**, **zero verified building footprints were relocated or deleted** (`buildings_relocated_count = 0` across all `1,370` verified footprints). Road Solver V3 resolved `6 / 9` of Claude's Southern Pilot conflicts (`5` to exact `0.000 m²` overlap, including `ovt_e42b9650`, reducing total pilot overlap by `82.3%` from `39.775 m²` to `7.039 m²`) solely via road-side calibration and curb-fillet junctions, while transparently preserving the **3 remaining unresolved conflicts** in `road_grading_and_collision.json v1.3.0`:

| Building ID (Unmoved) | Adjacent Road ID | Legacy Overlap (`v1.2.0`) | **V3 Overlap (`v1.3.0`)** | V3 Status | Recommended Handling by Claude |
|---|---|---:|---:|---|---|
| `ovt_d2aa663b-5f63-49db-8493-30d99291d267` | `osm_way_799125182` | `9.193 m²` | **`0.564 m²`** (`-93.9%`) | `minor_edge_graze_review` | Retain verified footprint; optional `0.15 m` localized porch/stoop facade setback or accept as minor graze |
| `ovt_4ab7161b-7616-4bda-977b-878e1ed9667c` | `osm_way_799125158` | `7.013 m²` | **`2.324 m²`** (`-66.9%`) | `residual_positional_misalignment_quarantined` | Genuine OSM-road vs ML-footprint misalignment (`< 1.65 m` from centerline); keep quarantined as neutral massing pending manual survey |
| `ovt_fcfa2509-b471-4fad-8dcf-f8678d372e2e` | `osm_way_799125164` | `3.887 m²` | **`3.887 m²`** (`0.0%`) | `residual_positional_misalignment_quarantined` | Genuine OSM-road vs ML-footprint misalignment; keep quarantined transparently without narrowing `RC11` below `4.2 m` IRC:86 legal width |

---

## 3. Contract Invariants & Change Governance

1. **Backward Compatibility:** `road_grading_and_collision.json v1.3.0` retains every `v1.2.0` field consumed by Claude's Southern Pilot scripts (`pilot_window_road_tiles_128m`, `reference_street_profile_samples`, `ue53_collision_policy`, `grading_parameters`, `kerb_and_cross_section_spec`).
2. **Versioned Layer Invalidation:** Any future change to Road Solver V3 geometry updates `road_upgrade_manifest.json` (`15` independently versioned layers) and appends an immutable audit record to `WorldCompiler/ChangeTracking/change_registry.jsonl`.
3. **Chunk Granularity Independence:** Because `UTricityVehicleInteractionComponent`, `UTricityEnvironmentSubsystem`, `ATricityBuildingInterior`, and `ITricityStreamingVehicleTelemetry` operate strictly in world/ENU coordinates and query `UWorldPartitionSubsystem::IsStreamingCompleted()`, switching the runtime World Partition chunk size (`128 m` vs `252 m` vs `256 m` per Track A benchmark results) requires **zero gameplay or contract C++ changes**.
