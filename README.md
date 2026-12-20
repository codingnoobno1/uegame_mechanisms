# uegame_mechanisms

Source code for the gameplay and world-building mechanisms of **Amity Horror / Tricity**, an Unreal Engine 5.3 open-world project set in Mohali / Tricity.

This repo holds **code, configs and design docs only**. Content assets (`.uasset` / `.umap`, ~80 GB), cooked builds, captures and generated world data stay out.

```
Unreal/
  Plugins/          30 first-party UE 5.3 plugins (drop into <Project>/Plugins)
  ExternalPlugins/  staged third-party/course plugins kept isolated (e.g. MultiplayerSessions)
  GameMechanisms/   game-module C++ grouped by mechanism
  Config/           project .ini files (secrets redacted; includes EOS & Steam dev templates)
  amityhorror.uproject
WorldCompiler/      offline Python engines: map -> roads -> buildings -> UE world
Docs/               architecture and phase plans
```

## Unreal plugins (`Unreal/Plugins` — 30 first-party plugins)

Each plugin is a complete `.uplugin` + `Source/` and builds on its own inside any UE 5.3 project. *(Epic's three CitySample third-party plugins — `CitySampleMassCrowd`, `RuleProcessor`, `Traffic` — are intentionally excluded for licensing hygiene.)*

| Plugin | What it does |
|---|---|
| GMADAWorldCore / GMADACityPopulation / GMADAEditor | GMADA sector registry, World Partition provider, regional profiles, and editor tools |
| TricityAccountCommerce | Native OIDC sign-in + server-authoritative store/catalog/payment polling client + Go API contract |
| TricityCore | Shared gameplay core: identity, interactables, tags, event bus, save contracts, pure C++17 domain kernel |
| TricityAnimation | Character locomotion, linked combat anim layers, aim offsets, motion warping, hand/foot IK, driving pose |
| TricityAudio | Catalog-driven SFX pack runtime: UI, weather crossfades, doors, horror and layered vehicle RPM/slip audio |
| TricityCityLife | 102 NPC archetypes plus deterministic runtime population/cohort generation, schedules, needs and utility behavior |
| TricityFarField | Distant terrain & skyline proxy presentation |
| TricityHighways | Independent highway corridor streaming, RLOD0–RLOD4 residency, ramps/bridges/junctions |
| TricityInteriorV3 | Physical-first next-gen interior framework (experimental; Mode B portals remain active default) |
| TricityInventory | Data-driven inventory (Primary Data Assets, fragments, FastArraySerializer delta replication) |
| TricityMap | Full-screen map, minimap data service, A* road-graph navigator |
| TricityMassRoads | Mass/ZoneGraph road integration |
| TricityMobility | Stable LHT lane/junction graph, routing and validation shared by traffic, signals and pedestrians |
| TricityNetwork | Authoritative multiplayer: LAN/EOS sessions, networked characters (ADS zoom, aim pitch, recoil, dynamic crosshair HUD) and Chaos vehicles, ReplicationGraph, persistence, automation tests |
| TricityPhone | In-game smartphone apps, 10-state call lifecycle, gateway client, AI NPC fallback |
| TricityRendering | 7-profile graphics orchestration + hysteresis adaptive quality controller |
| TricitySaveLoad | Versioned player/world save & persistence subsystem |
| TricitySignals | Replicated, data-driven vehicle/pedestrian signal plans, demand extension and material-driven signal heads |
| TricityStory | Mission & comic viewer subsystem |
| TricityTaxi | Replicated pickup/dropoff taxi & dispatch mission subsystem |
| TricityTrafficBehavior / TricityTrafficSimulation | Budgeted LHT traffic agents, IDM following, signal compliance, occupancy metrics, spawning and pooling |
| TricityUI | 11-layer UI manager, deterministic focus, main menu, async loading screen |
| TricityVehicleInteraction | Animated vehicle entry/exit, door sync, motion warping, hand IK, RHD/LHD seat profiles |
| TricityVehicleModding | Data-driven Blender vehicle definitions, validation, runtime registry and plug-in feature assembly |
| TricityWeapons | Modular fictional equipment/weapon framework (`ATricityWeaponBase`, `ATricityProjectile` ballistic tracer, hitscan + projectile convergence, ADS/recoil/crosshair specs, server validation) |
| TricityWorldPopulation | Runtime NavMesh NPCs, generated dialogue, ambient car paths and persistent menu-controlled density budgets |
| TricityWorldRuntime | Fail-closed World Partition & Data Layer readiness evaluator, predictive streaming source, residency coordinator |

## External staged plugins (`Unreal/ExternalPlugins`)

- `MultiplayerSessions` (from Stephen Ulibarri's `DruidMech/MultiplayerCourseMenuSystem`): drop-in `OnlineSubsystemSteam` session plugin paired with `Unreal/Config/Steam/DefaultEngine_Steam_DevTemplate.ini`. See `Unreal/ExternalPlugins/README.md` for integration steps and clean-room Blaster/Lyra pattern attribution.

## Game mechanisms (`Unreal/GameMechanisms`)

These files are part of the `amityhorror` game module (`AMITYHORROR_API`). They are grouped here by mechanism for reading and reuse. To build them, put all folders back into one module folder (`Source/amityhorror/`) next to `ModuleBoilerplate/`.

| Mechanism | Files | What it does | Depends on |
|---|---|---|---|
| LiftSystem | `LiftCabin`, `LiftDoor`, `LiftCallPanel`, `LiftInsidePanel` | Working elevator: cabin travel, sliding doors, landing call buttons, inside floor panel | — |
| PortalInterior | `TricityPortal`, `TricityBuildingInterior` | Expanded-interior portals (Mode B, G1 hardened) + proximity-streamed building interiors and instanced props | — |
| SectorStreaming | `TricitySectorStreaming` | Predictive, seamless three-stage sector representation (EXP-01) | — |
| EnvironmentWeather | `TricityEnvironmentSubsystem`, `TricityWeatherTypes` | Time of day / weather subsystem | GameShell `AmityGraphicsSettings` |
| VehicleEnterExit | `TricityVehicleEnterExit` | Minimal E-key enter/exit for Chaos cars | — |
| GameShell | `AmityStartMenu`, `AmityGraphicsSettings`, `AmityMinimap`, `AmityPerfBenchmark`, `TricityPerfUtils`, `TricityTouchControls`, `TricityStartMap`, `TricityDriveTest`, `TricityM35`, `TricityTerrainEditorLibrary` | Start menu, graphics settings, minimap, perf benchmark, Android touch controls, Shipping-safe start-map override, drive-test harness, M35 arrival zones, editor terrain helpers | TricityUI, TricityMap, and the other mechanisms |
| ModuleBoilerplate | `amityhorror.Build.cs`, module `.h/.cpp`, `*.Target.cs` | Module and target rules | — |

## WorldCompiler (Python)

An offline, deterministic pipeline that turns open map data into a streamed UE 5.3 world. See [WorldCompiler/README.md](WorldCompiler/README.md) for commands. The folder tree is unchanged so the imports keep working.

| Engine | Where | What it does |
|---|---|---|
| Core world pipeline | `extract_map.py`, `compile_region.py`, `validate_world.py`, `build_ue_world.py`, `tricity/` | Download OSM/Overture once -> compile buildings, road graph, land use, 128 m tiles -> validate -> World Partition greybox |
| Road factory | `refkit_road_factory.py`, `compile_*_v3.py`, `setup_road_lab*_ue.py`, `m35/`, `m36/`, `m37/` | Parametric road kits, IRC marking/profile registries, corridor compilation, M3.5–M3.7 highway/production corridor |
| PG factory | `pg_factory/` | Procedural G+2 Indian paying-guest buildings |
| OWS architecture | `ows_arch/` | Aperture and interior/exterior compatibility contracts, architecture kits, far-LOD |
| EXP-01 | `exp01/` | Sector-streaming experiment bake/import |
| Environment / labs | `env_*.py`, `setup_*_lab*.py`, `compile_terrain_lab.py`, `compile_sukhna_lake.py`, `mobile_sky_*.py` | Environment audits, terrain / vehicle / gameplay labs, Sukhna Lake |
| Build and test tooling | `build_android.ps1`, `build_windows_sukhna_shipping.ps1`, `run_*.ps1`, `tests/` | Android and Shipping packaging, drive tests, unit tests |

Generated `WorldData/`, bulk JSON/CSV build reports and the `.venv` are not included. Run the pipeline to regenerate them.

## Engine

Unreal Engine 5.3.2.
