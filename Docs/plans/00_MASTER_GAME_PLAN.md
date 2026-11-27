# 00 — Tricity Master Game Plan (Phase 3C)

- **Project:** `D:/uegame/amityhorror` — Unreal Engine `5.3.2` (Installed Launcher Build; DX12 SM6 Desktop + Vulkan/ES3.1 Android)
- **Target Hardware:** Intel Core i7-14700F, NVIDIA RTX 4060 (`8 GB VRAM`), future Android ARM64 devices
- **Cross-Agent Ownership:**
  - **Claude (`Phase 3A`):** Procedural architecture, PGs, residential/shops, interiors, building LOD0–3 & HLOD, facade atlases, WP grids (`WorldCompiler/ows_arch/`, `Content/Tricity_UT/OWS_Phase3A/`).
  - **Antigravity (`Phase 3B`):** Geographical infrastructure, terrain/roads (`Compiled_v2` `v1.2.0`), shared PBR materials (`AssetPipeline/`), vegetation, free-roam stability, Amity–Sukhna corridor (`17.311 km`).
  - **Antigravity (`Phase 3C`):** Modular open-world gameplay core, rendering orchestration, UI reengineering, full-screen geographical map & navigation, compilable inventory & equipment, native audio architecture, in-game phone, Go communication backend, and Flutter companion app.

## 1. Existing Codebase Audit (Reused vs Reengineered)

| Existing Implementation | Location | Decision | Rationale |
|---|---|---|---|
| `UAmityGraphicsSettingsSubsystem` | `Source/amityhorror/AmityGraphicsSettings.*` | **Evolve & Wrap** (`TricityRendering`) | Already enforces `ECVF_SetByCode`, `landscape.EnableGPUCulling=0`, JSON persistence; expand from 5 → 7 profiles (add `AndroidLow/Med`, `WindowsCinematic`) + full 19 UE 5.3 settings + hysteresis adaptive scaling |
| `UTricityEnvironmentSubsystem` | `Source/amityhorror/TricityEnvironmentSubsystem.*` | **Reuse Intact** | Proven 6 Chandigarh weather presets, `MPC_TricityEnvironment`, decoupled dry/wet Chaos traction, Niagara rain, platform profiles |
| `UAmityMinimapSubsystem` | `Source/amityhorror/AmityMinimap.*` | **Upgrade via Shared Data** (`TricityMap`) | Zero-GPU pure Slate 2D vector canvas (`no SceneCapture2D`) — unify with Full-Screen Map & A* `UTricityNavigationSubsystem` so opening/closing map never duplicates data |
| `UAmityStartMenu` | `Source/amityhorror/AmityStartMenu.*` | **Reengineer** (`TricityUI`) | `2,141`-line monolithic Slate menu (`Amity Horror` themed, `UTickableWorldSubsystem` ticking every frame, no CommonUI focus routing, no Continue/Load/FreeRoam/Online/Credits/LoadingScreen) → replace with layered `UTricityUIManagerSubsystem` |
| `UTricityVehicleEnterExitSubsystem` | `Source/amityhorror/TricityVehicleEnterExit.*` | **Preserve & Extend** | Reliable RHD Indian exit order (`E` key), Enhanced Input context switching; fix water-volume exit check (`M13`) & coordinate with existing `Plugins/TricityVehicleInteraction` |
| `Plugins/TricityVehicleInteraction` | `Plugins/TricityVehicleInteraction/` | **Reuse Intact** | Already compiled for Win64 + Android ARM64; animated GTA-style entry/exit, Motion Warping, Hand IK, RHD/LHD seat profiles |
| `UTricityTouchControlsSubsystem` | `Source/amityhorror/TricityTouchControls.*` | **Integrate into `TricityUI`** | Reuse Android virtual thumbstick + synthetic key routing inside `TricityUI` touch layer |
| `ATricityBuildingInterior` / `ATricityPropInstancer` | `Source/amityhorror/TricityBuildingInterior.*` | **Reuse Intact (Claude Interface)** | Proximity `ULevelStreamingDynamic` interior residency + HISM prop batching |
| `UAmityPerfBenchmarkSubsystem` & `UTricityDriveTestSubsystem` | `Source/amityhorror/*Benchmark/DriveTest.*` | **Reuse Intact** | Proven 1080p `-game` telemetry, gameplay vs screenshot hitch separation, DXGI VRAM reporting |
| `LiftCabin` / `LiftDoor` / `LiftCallPanel` | `Source/amityhorror/Lift*.*` | **Preserve Legacy** | Original Amity campus horror lift gameplay untouched |

## 2. Subsystem Maturity Matrix (Honest Classification)

| Subsystem | Location | Maturity State | Notes / Evidence |
|---|---|---|---|
| **Phase 3B Terrain & Grounding (`Compiled_v2` v1.2.0)** | `WorldCompiler/WorldData/Compiled_v2/` | **Unit-tested** (`68/68` + `18/18` checks) | `1,370` footprints grounded; UE 2-tile pilot ready on lock release |
| **Phase 3B PBR Asset Pipeline** | `WorldCompiler/AssetPipeline/` | **Unit-tested** (`22/22` QA PASS) | `MaterialLab` build script ready on lock release |
| **Phase 3C Plans & Repo Audits** | `docs/plans/` (`89` docs) | **Complete** | Zero circular dependencies; real UE 5.3 compatibility verified |
| **Milestone C4 UI Art & Asset Kit** | `Content/Tricity_UT/UI/{Concepts,Assets}/` | **Generated & Visually Verified** | `16` widescreen artworks + `50+` transparent PNG UI icons/markers/logo |
| **Milestone C6 Offline Map Tiles & A* Graph** | `Content/Tricity_UT/UI/MapTiles/` | **Unit-tested** | Real OSM/Overture/Compiled_v2 tiles + A* vehicle/walk router verified |
| **Milestone C1–C9, C11 Modular C++ Plugins (8)** | `Staging/Phase3C_Plugins/` | **Source implemented + Native C++ domain unit-tested** | Staged safely outside `Plugins/` while `claude-ows` holds `UNREAL_EXCLUSIVE.lock`; pure C++17 domain tests compiled & executed via LLVM/Clang; UBT UE compile queued on lock release |
| **Milestone C12 Flutter Companion App** | `Apps/TricityCompanion/` | **Compiled & Unit/Widget-tested** | Verified live via installed `flutter analyze` & `flutter test` |
| **Milestone C13–C14 Go Communication Gateway** | `Servers/TricityGateway/` | **Source implemented** (OpenAPI/SQL/Compose validated) | Complete Go 1.22+ source & test suite; `go` toolchain not installed on workstation (`go test ./...` ready once Go installed) |
| **Milestone C15 Future World Activities** | `docs/plans/{Vehicles,Lake,Boats,Forest,PG,Residents,Shops,Missions}/` | **Planned** | Clean interfaces & boundaries defined; not over-built prematurely |
| **Milestone C19 `Tricity_GameplayLab`** | `WorldCompiler/tricity/install_and_compile_phase3c_plugins.py` | **Planned / Script Ready** | Deferred until exclusive Unreal lock release |
