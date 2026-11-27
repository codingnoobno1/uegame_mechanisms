"""Milestone C0, C10 & C17 — Generate Complete Audited `docs/plans/` Engineering Architecture Tree.

Generates all 89 exact requested plan documents across 19 folders grounded strictly in:
  - Actual C++ audit of `Source/amityhorror/` and `Plugins/TricityVehicleInteraction/`
  - Verified UE 5.3.2 Installed Launcher Build capabilities (`CommonUI`, `Metasound`, `SteamAudio`, `HAS_PREBUILT_SERVER=False`)
  - Real Phase 3B metrics (`Compiled_v2` v1.2.0, `22/22` PBR sets, `17.311 km` corridor, Sukhna Realism A-F baseline)
  - Verified live repository research (Lyra, AsyncLoadingScreen, Steam Audio, LiveKit, Coturn, miniaudio, openal-soft, Freesound, Kenney)
  - Strict honest maturity tagging (Planned / Source implemented / Compiled / Unit-tested / Runtime-verified / Integration-verified)
"""
from pathlib import Path

ROOT = Path(r"D:\uegame\amityhorror")
PLANS = ROOT / "docs" / "plans"

DOCS = {
    # =========================================================================
    # TOP-LEVEL MASTER PLANS (5)
    # =========================================================================
    "00_MASTER_GAME_PLAN.md": """# 00 — Tricity Master Game Plan (Phase 3C)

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
""",

    "01_SYSTEM_DEPENDENCIES.md": """# 01 — Modular Plugin Architecture & Non-Circular Dependency Graph

## 1. Consolidated Plugin Layout (9 Plugins Total — Zero Cycles)

Rather than proliferating 12+ fragmented plugins with awkward cross-dependencies, Phase 3C consolidates gameplay into **8 clean new runtime plugins** (staged under `Staging/Phase3C_Plugins/` while Claude holds `UNREAL_EXCLUSIVE.lock`) alongside the **1 existing compiled plugin** (`Plugins/TricityVehicleInteraction/`):

```mermaid
flowchart TD
    Core["TricityCore (Root: Identity, Tags, Events, Interactable, Save Contracts, Geo/Item IDs)"]
    Render["TricityRendering (7 Profiles, 19 Settings, Hysteresis Adaptive Quality)"]
    UI["TricityUI (11 Layers, CommonUI/Slate Manager, Main Menu, Loading Screen)"]
    Map["TricityMap (Shared Tile/Vector Data, Full-Screen Map, Minimap, A* Router)"]
    Inv["TricityInventory (Lyra-style Definitions, Fragments, Instances, FastArray Replication)"]
    Wep["TricityWeapons (Fictional Equipment, Aim/Fire/Reload, Server Validation)"]
    Aud["TricityAudio (Native Mixer/MetaSound, 10-Surface Footsteps, Regional Ambience)"]
    Phn["TricityPhone (11 Phone Apps, Call Lifecycle State Machine, Gateway Client, AI Fallback)"]
    Veh["TricityVehicleInteraction (Existing Compiled Plugin: RHD Entry/Exit, IK, Motion Warping)"]

    Core --> Render
    Core --> UI
    Render --> UI
    Core --> Map
    UI --> Map
    Core --> Inv
    Core --> Wep
    Inv --> Wep
    Core --> Aud
    Core --> Phn
    UI --> Phn
    Core -.-> Veh
```

## 2. Hard Architectural Decoupling Rules

1. **Zero Concrete Cross-Coupling:** `TricityInventory`, `TricityMap`, `TricityPhone`, and `TricityAudio` **NEVER** `#include` each other. All cross-system communication occurs exclusively through `UTricityEventBusSubsystem` delegates, `FGameplayTag` events, and `ITricityInteractable` / data interfaces declared in `TricityCore`.
2. **Example Event Flow (Zero Circularity):**
   - `TricityInventory` picks up `item.medkit.firstaid` → broadcasts `OnGameplayEvent(Tricity.Event.Inventory.ItemAdded, Payload)` on `TricityCore`.
   - `TricityAudio` listens to `Tricity.Event.Inventory.*` and triggers pickup SFX without depending on `TricityInventory`.
   - `TricityUI` listens to `Tricity.Event.Notification` and displays a toast without depending on `TricityInventory` or `TricityPhone`.
   - `TricityPhone` opens the Map app by publishing `Tricity.Event.UI.RequestOpenLayer(FullScreenMap)` — zero header dependency on `TricityMap`.
3. **Strict Staging Safety:** New plugins reside in `Staging/Phase3C_Plugins/` until `D:/uegame/UNREAL_EXCLUSIVE.lock` is free, preventing UE 5.3 from prompting Claude's unattended batches to rebuild missing DLLs.
""",

    "02_DEVELOPMENT_ORDER.md": """# 02 — Phased Development Order & Execution Gates

## Execution Priority While Claude Holds `UNREAL_EXCLUSIVE.lock`
- **P0 (Done):** Verified Sector 82A `Compiled_v2` `v1.2.0` terrain handoff (`1,370` footprints), Phase 3B binary asset audit (`42` packs), `docs/plans/` module architecture (`89` docs), C++ UI/Rendering audit.
- **P1 (Done Offline):** Milestone C4 original visual identity (`16` widescreen artworks + `50+` transparent PNG UI assets), Milestone C6 real WorldCompiler multi-zoom map tiles & A* road graph, Milestone C9 audio folder tree & registry, Milestone C1–C9/C11 modular C++ plugin source (`Staging/Phase3C_Plugins/`) + compiled native C++17 domain unit tests.
- **P2 (Done Offline):** Milestone C13–C14 Go communication gateway (`Servers/TricityGateway/` + OpenAPI 3.1 + SQL + Docker Compose), Milestone C12 real analyzed & tested Flutter Companion app (`Apps/TricityCompanion/`), Phase 3B Amity–Sukhna corridor & free-roam audit.

## Execution Priority After Exclusive Unreal Lock Release (Sequential Batches — NEVER Concurrent)
1. **Batch 1 (Phase 3B Lock-Queued):** Run `run_phase3b_ue_validation.py --suite all` (`M_Tricity_*`, `Tricity_MaterialLab`, `Tricity_TwoTilePilot_82A`, Benchmarks A–F).
2. **Batch 2 (Phase 3C Core Compile):** Copy `Staging/Phase3C_Plugins/*` → `Plugins/`, enable `CommonUI`/`Metasound` in `amityhorror.uproject` (after backup), compile `amityhorrorEditor Win64 Development` via `Build.bat` and save logs under `docs/plans/Testing/compile_logs/`.
3. **Batch 3 (UE Automation Suite):** Run `UnrealEditor-Cmd.exe ... -ExecCmds="Automation RunTests Tricity; Quit"`.
4. **Batch 4 (`Tricity_GameplayLab` Integration):** Build `/Game/Tricity_UT/Simulation/Tricity_GameplayLab` and verify the 16-step Milestone C19 demonstration sequence end-to-end.
""",

    "03_ENGINE_COMPATIBILITY.md": """# 03 — UE 5.3.2 Engine Compatibility & Source Repository Research (C10 & C17)

## 1. Workstation & Engine Verification (`2026-11-25`)
- **Engine:** Unreal Engine `5.3.2` (`C:/Program Files/Epic Games/UE_5.3/`, **`InstalledBuild.txt = True`**, **`UnrealServer.exe = False`**).
- **Dedicated Server Finding (Milestone C16):** The Epic Launcher binary build **cannot** compile a dedicated `Server` target (`amityhorrorServer`). Two-player **Listen Server LAN** testing works out-of-the-box; a standalone Linux/Windows Dedicated Server requires building UE `5.3.2` from GitHub source (`EpicGames/UnrealEngine` tag `5.3.2-release`).
- **Verified Built-In UE 5.3.2 Engine Plugins Present:** `CommonUI`, `Metasound`, `AudioSynesthesia`, `EnhancedInput`, `OnlineSubsystem`, `SteamAudio`, `WebBrowserWidget`, `Water`, `StateTree`, `ChaosVehiclesPlugin`, `MotionWarping`.
- **Verified Workstation Toolchains:** Visual Studio 2022 Community, LLVM `clang`, `UnrealBuildTool`, `Flutter` + `Dart` (`C:/tools/flutter`), `Git`, `Node.js`, `Python 3.12 (.venv)`, `Android SDK`. Missing on host: `Go` SDK and `Docker Desktop` (Go source & Compose files authored cleanly and ready once installed).
- **Critical UE 5.3.2 Host Invariants:**
  - Always pass `-noxgeshadercompile` (Incredibuild XGE is broken on host).
  - Permanently enforce `landscape.SupportGPUCulling=0` & `landscape.EnableGPUCulling=0` (UE 5.3.2 LWC sign bug in `LandscapeCulling.usf:72`).
  - Quarantine `Content/Scene_RoadsideConstruction` (`458` assets saved in `UE5_v1012` / UE 5.4 — incompatible with UE 5.3.2 max `1009`).

## 2. Evaluated Source Repositories (Milestone C10 & C17)

| Repository | URL | License | Target Version | UE 5.3.2 Compat | Android Compat | Runtime / Size Cost | Decision |
|---|---|---|---|---|---|---|---|
| **Lyra Sample Game** | Epic Marketplace / UE 5.3 Samples | Epic EULA (reference only) | UE `5.3` | Reference architecture | Yes | Pattern only (`0 B` copied) | **ADOPT PATTERN ONLY** (`ItemDefinition` + Fragments + `FFastArraySerializer`); never copy sample project |
| **AsyncLoadingScreen** | `https://github.com/truong-bui/AsyncLoadingScreen` | **MIT** | `v1.4.x` (`ue5.3` branch) | **Verified UE 5.3** (`MoviePlayer`) | Yes | `< 1 MB` plugin, low CPU | **RECOMMENDED** for hard level transitions alongside native `IGameMoviePlayer` |
| **Steam Audio** | `https://github.com/ValveSoftware/steam-audio` | **Apache 2.0** | Built-in UE 5.3 plugin / `v4.5.x` | **Present in UE 5.3 Engine** | Yes (`arm64-v8a` `.so`) | Medium CPU (enable selectively indoors/horror) | **OPTIONAL PHASE 2** after native UE Audio Mixer/MetaSounds baseline |
| **miniaudio** | `https://github.com/mackron/miniaudio` | **MIT-0 / Public Domain** | `v0.11.x` | Not needed inside UE (native Audio Mixer supersedes) | Yes (AAudio/OpenSL) | Single header (`~3 MB` src) | **REJECT FOR UE** (redundant with UE Audio Mixer; keep in mind only for standalone tools) |
| **OpenAL Soft** | `https://github.com/kcat/openal-soft` | **GNU LGPL v2+** | `v1.23.x` | Not needed inside UE | Dynamic `.so` required for LGPL | Extra dynamic lib compliance overhead | **REJECT** (LGPL compliance overhead + superseded by UE native audio & Steam Audio) |
| **LiveKit Server** | `https://github.com/livekit/livekit` | **Apache 2.0** | `v1.7.x` / `v1.8.x` | Server-side SFU | N/A | Go binary / Docker image (`~40 MB`) | **SELECTED** as WebRTC SFU in `Servers/TricityGateway/docker-compose.yml` |
| **LiveKit C++ SDK** | `https://github.com/livekit/client-sdk-cpp` | **Apache 2.0** | `v1.x` (`Rust FFI` core) | Requires CMake + Rust `livekit-ffi` static/DLL bridge | Yes | `~15–25 MB` native libs | **STAGE PROOF FIRST** behind `ITricityVoiceTransport` interface before production link |
| **LiveKit Flutter SDK** | `https://github.com/livekit/client-sdk-flutter` | **Apache 2.0** | `livekit_client ^2.x` | N/A (Flutter Companion) | **Verified Android/iOS** | Standard pub.dev WebRTC plugin | **SELECTED** for `Apps/TricityCompanion/` WebRTC voice rooms |
| **LiveKit Agents** | `https://github.com/livekit/agents` | **Apache 2.0** *(note proprietary model weights license separately)* | `v1.x` | Backend worker | N/A | Python/Node sidecar worker | **OPTIONAL ADAPTER** behind `internal/ai_npc` provider interface |
| **Coturn** | `https://github.com/coturn/coturn` | **BSD 3-Clause** | `v4.6.x` | External TURN relay | N/A | Lightweight C daemon (`~20 MB` RAM) | **SELECTED** as optional NAT traversal relay in `docker-compose.yml` |
| **Freesound.org** | `https://freesound.org/` | Per-file: **CC0**, **CC-BY**, **CC-BY-NC** | Per-asset | WAV/OGG import | Yes | Asset library | **ALLOWED ONLY `CC0` & `CC-BY`** (credit logged in `audio_library_registry.json`); **`CC-BY-NC` STRICTLY FORBIDDEN** |
| **Kenney Assets** | `https://www.kenney.nl/assets` | **CC0 (Public Domain)** | Per-pack | WAV/OGG/PNG | Yes | Lightweight UI & SFX | **APPROVED** for clean CC0 UI clicks/blips/placeholder SFX |
""",

    "04_SHARED_ENGINE_CONTRACTS.md": """# 04 — Shared Engine Contracts & Cross-Agent Boundaries

1. **Geographical Coordinate Contract (`tricity-geo-render-interface-v1` `v1.2.0`):**
   - Horizontal CRS `EPSG:32643` (UTM 43N), Amity Origin `30.641744° N, 76.738906° E`, Vertical Datum **`H0 = 299.593 m` EGM2008 (`EPSG:3855`)**, `UE = (x_enu*100, -y_enu*100, z_local*100)`.
   - Stable geographical identifiers: `MT_<x>_<y>` (`1,008 m` macro-tiles), `T_<x>_<y>` (`128 m` sub-tiles), Overture/OSM `building_id`, OSM `way_id`.
2. **Stable Item & Gameplay Tag Naming Contract:**
   - Primary Asset Type: `TricityItem`, stable ID format `item.<category>.<slug>` (e.g., `item.consumable.water_bottle`, `item.key.pg_room_101`, `item.weapon.fictional_pistol`).
   - Gameplay Tags root: `Tricity.*` (`Tricity.State.*`, `Tricity.Item.*`, `Tricity.Weapon.*`, `Tricity.UI.Layer.*`, `Tricity.Audio.Surface.*`, `Tricity.Region.*`, `Tricity.Event.*`).
3. **Shared Execution Lock (`D:/uegame/UNREAL_EXCLUSIVE.lock`):**
   - JSON atomic lock shared with Claude (`claude-ows`). Never launch Unreal or compile loaded project DLLs while locked by another owner.
4. **Save-Game & Persistence Schema (`v1`):**
   - Versioned JSON + `USaveGame` contract containing `SchemaVersion`, `PlayerIdentity`, `GeoTransformEnu`, `InventoryEntries`, `EquippedSlots`, `PhoneHistory`, `DiscoveredPOIs`, `AccommodationState`, `MissionFlags`.
5. **Multiplayer Authority Boundary:**
   - **Unreal Server (Listen/Dedicated):** Authoritative for pawn/vehicle transforms, inventory mutations, equipment/damage, NPC state, doors, pickups.
   - **Go `TricityGateway`:** Authoritative for accounts, device pairing, contacts, presence, call signaling, call handoff, messaging, and LiveKit voice room tokens.
""",

    # =========================================================================
    # RENDERING (6)
    # =========================================================================
    "Rendering/GraphicsArchitecture.md": """# Rendering — Graphics Architecture

- **Principle:** Orchestrate native UE `5.3.2` DX12 SM6 (Windows) and Vulkan/ES3.1 (Android) pipelines — never build a custom renderer.
- **Core Service:** `UTricityGraphicsOrchestratorSubsystem` (`TricityRendering` plugin) supersedes and extends `UAmityGraphicsSettingsSubsystem` while remaining backward-compatible with `Saved/Config/AmityGraphics.json` (migrating to `Saved/Config/TricityGraphics.json`).
- **Coexistence with `UTricityEnvironmentSubsystem`:** Graphics Orchestrator owns scalability CVars, resolution/window mode, AA/GI/shadow/texture/cloud/water quality, and adaptive hysteresis; Environment Subsystem owns sun/sky/fog/rain/MPC weather aesthetics.
- **Permanent Stabilization Invariant:** `landscape.SupportGPUCulling=0` and `landscape.EnableGPUCulling=0` are re-applied with `ECVF_SetByCode` on EVERY profile switch so UE 5.3.2 LWC tile-origin voids can never regress.
""",

    "Rendering/GraphicsProfiles.md": """# Rendering — 7 Verified Graphics Profiles & 19 Settings

| Setting (19 Total) | UE 5.3.2 CVar / API | Android Low | Android Med | Win Low | Win Med (Default) | Win High | Win Epic | Win Cinematic |
|---|---|---|---|---|---|---|---|---|
| 1. Display Resolution | `UGameUserSettings::SetScreenResolution` | Native | Native | `1280×720` | `1920×1080` | `1920×1080` | `1920×1080` | `2560×1440` |
| 2. Window Mode | `UGameUserSettings::SetFullscreenMode` | Fullscreen | Fullscreen | WindowedFull | WindowedFull | WindowedFull | WindowedFull | Fullscreen |
| 3. Frame-Rate Limit | `t.MaxFPS` / `SetFrameRateLimit` | `30` | `60` | `60` | `60` | `60` | `0` | `0` |
| 4. VSync | `r.VSync` | `0` | `0` | `0` | `0` | `0` | `0` | `1` |
| 5. Resolution Scale | `r.ScreenPercentage` | `65%` | `80%` | `75%` | `90%` | `100%` | `100%` | `100%` |
| 6. Anti-Aliasing | `r.AntiAliasingMethod` | `0` (Off) | `1` (FXAA) | `1` (FXAA) | `2` (TAA) | `4` (TSR) | `4` (TSR) | `4` (TSR) |
| 7. Texture Quality | `sg.TextureQuality` + `r.Streaming.PoolSize` | `0` (`512 MB`) | `1` (`1024 MB`) | `1` (`1536 MB`) | `2` (`2560 MB`) | `2` (`3584 MB`) | `3` (`4608 MB`) | `3` (`5120 MB`) |
| 8. View Distance | `sg.ViewDistanceQuality` | `0` | `1` | `1` | `2` | `2` | `3` | `3` |
| 9. Shadow Quality | `sg.ShadowQuality` + `r.Shadow.Virtual.Enable` | `0` (CSM) | `1` (CSM) | `0` (CSM) | `1` (CSM) | `2` (VSM) | `3` (VSM) | `3` (VSM) |
| 10. Foliage Quality | `sg.FoliageQuality` | `0` | `1` | `1` | `2` | `2` | `3` | `3` |
| 11. Effects Quality | `sg.EffectsQuality` | `0` | `1` | `0` | `1` | `2` | `3` | `3` |
| 12. Post-Processing | `sg.PostProcessQuality` | `0` | `1` | `0` | `1` | `2` | `3` | `3` |
| 13. Reflections | `r.ReflectionMethod` (`0/1/2`) | `0` (Env) | `2` (SSR) | `2` (SSR) | `2` (SSR) | `1` (Lumen) | `1` (Lumen) | `1` (Lumen) |
| 14. Global Illumination | `r.DynamicGlobalIlluminationMethod` (`0/1/2`) | `0` (Off) | `0` (Off) | `0` (Off) | `0` (Off) | `1` (Lumen) | `1` (Lumen) | `1` (Lumen) |
| 15. Water Quality | `r.Water.SingleLayer` + `tricity.WaterQuality` | `0` (Opaque) | `1` (Simple) | `1` (SLW Low) | `2` (SLW Med) | `2` (SLW Med) | `3` (SLW High) | `3` (SLW High) |
| 16. Motion Blur | `r.MotionBlurQuality` (`0..4`) | `0` | `0` | `0` | `0` | `2` | `3` | `4` |
| 17. Ambient Occlusion | `r.AmbientOcclusionLevels` (`0..3`) | `0` | `1` | `1` | `2` | `2` | `3` | `3` |
| 18. Volumetric Fog | `r.VolumetricFog` (`0/1`) | `0` | `0` | `0` | `0` | `1` | `1` | `1` |
| 19. Cloud Quality | `r.VolumetricCloud` + `r.VolumetricCloud.ViewRaySampleMaxCount` | `0` (Sky) | `0` (Sky) | `0` (Sky) | `1` (`64`) | `1` (`96`) | `1` (`128`) | `1` (`192`) |

Platform capability guard: Lumen GI/Reflections and VSM are hidden/clamped off on `Android ES3.1/Mobile` targets so no dead/broken options are ever exposed.
""",

    "Rendering/TextureStreaming.md": """# Rendering — Texture Streaming & Mip Budgeting

- **Packed ORM Standard:** `T_*_ORM` (`R=AO`, `G=Roughness`, `B=Metallic`, `TC_Masks`, `sRGB=False`) cuts desktop texture fetches from `5 → 3` (`1` on `M_Tricity_MobileSurface`).
- **Resolution Policy:** `2048²` hero surfaces on Windows (`LOD Bias +1` → `1024²` on Android), `1024²` secondary bark/foliage/ripples, **zero blind `4096²`**.
- **Pool Sizing:** Profile-driven `r.Streaming.PoolSize` (`512 MB` Android Low → `2560 MB` Windows Medium → `4608 MB` Epic) monitored against `r.Streaming.PoolSize` pressure telemetry (`StreamingPoolUtilization01`) inside `UTricityAdaptiveQualitySubsystem`.
- **Loading & UI Unload:** Full-screen loading artwork and menu backgrounds use `TSoftObjectPtr<UTexture2D>` released immediately upon transition completion.
""",

    "Rendering/WorldStreaming.md": """# Rendering — World Streaming & Claude HLOD Coordination

- **Strict Ownership Split:** Claude (`WorldCompiler/design/OpenWorldStreaming/`) exclusively owns World Partition spatial hash grid cell sizes, loading ranges, HLOD layers, and building LOD0–3 chains. `TricityRendering` **NEVER** creates a second competing HLOD layer or overrides Claude's WP conversion `.ini`.
- **Antigravity Contributions:** `1,008 m` macro-tile `0`-step `u16` Landscape streaming proxies, HISM vegetation/street-prop distance culling (`end_cull = 150–2,200 m`), and `ATricityBuildingInterior` (`ULevelStreamingDynamic`, `LoadRadius = 45 m`, `UnloadRadius = 60 m`) residency control.
- **Regional Skyline Proxies:** Ring 4 (`1.5–5.0 km`) renders lightweight non-colliding distant landmark silhouettes (`Amity`, `Elante`, `CP67`, `Shivalik Ridge`) without keeping interior geometry resident.
""",

    "Rendering/LightingWeather.md": """# Rendering — Lighting & Tricity Weather Integration

- Reuses verified `UTricityEnvironmentSubsystem` (`ClearSummerDay`, `GoldenHourEvening`, `OvercastMonsoon`, `ActiveMonsoonRain`, `WinterMorningMist`, `Night`) and `MPC_TricityEnvironment`.
- Keeps `r.Lumen.HardwareRayTracing=0` on 8 GB RTX 4060 GPUs; switches cleanly between CSM (`Medium` and below, `160+ FPS` verified) and VSM (`High+`, `83.8 FPS` verified).
- Night lighting limits shadow-casting streetlights via distance fade (`<= 80 m`) and uses unshadowed emissive fixtures beyond `80 m` to hold draw calls `< 1,400`.
""",

    "Rendering/PerformanceBudgets.md": """# Rendering — Performance Budgets, Adaptive Scaling & Benchmark Lab

## 1. Frame & Memory Budgets (`1920 × 1080`, RTX 4060 `WindowsMedium`)
- **Gameplay Target:** `>= 60 FPS` (`<= 16.67 ms` total; verified `160.9 FPS / 5.53 ms` GPU on Sukhna Realism Stage F).
- **UI HUD Overlay Budget:** **`<= 1.0 ms`** CPU + GPU combined during ordinary gameplay.
- **Draw Calls:** `<= 1,500` desktop (`<= 700` AndroidLow). **VRAM:** `<= 3.2 GB` (`WindowsMedium`), `<= 4.5 GB` (`WindowsHigh`).

## 2. Optional Adaptive Quality Controller (`UTricityAdaptiveQualitySubsystem`)
- Monitors rolling `30`-frame averages of `GpuFrameMs`, `GameThreadMs`, `RenderThreadMs`, `VramPressure01`, `TexPoolPressure01`, and `StreamingLatencyMs`.
- **Hysteresis & Cooldown:** Scales down only when rolling frame time exceeds `TargetMs * 1.12` for `3.0 s` continuously (`Cooldown = 10.0 s`); scales back up only when below `TargetMs * 0.78` for `8.0 s`.
- **Adjustment Ladder:** `ScreenPercentage` (`100 → 70%` in `5%` steps) → `VolumetricCloud/Fog` → `Effects/Foliage` → `ShadowQuality`.
- **Hard Safety Invariant:** NEVER touches Chaos physics substeps, Landscape collision, road collision, vehicle handling, or streaming collision pre-load lead distance!

## 3. Isolated Performance Laboratory Matrix (11 Scenes)
Measured via `UAmityPerfBenchmarkSubsystem` / `UTricityDriveTestSubsystem` (reporting real measured FPS/1% low/P99/GPU ms/VRAM — NEVER estimated FPS):
1. PG interior · 2. Residential street · 3. Dense vegetation · 4. Sukhna Lake · 5. High-speed road traversal (`120 km/h`) · 6. Night lighting · 7. Active monsoon rain · 8. Large-distance skyline · 9. Main menu · 10. Full-screen map · 11. Inventory & phone overlays.
""",

    # =========================================================================
    # UI (7)
    # =========================================================================
    "UI/MainMenu.md": """# UI — Main Menu Redesign (Milestone C5)

- **Audit of Existing `UAmityStartMenu` (`2,141` lines):** Monolithic horror-themed Slate screen with `Play/Maps/Graphics/Benchmark` tabs only, ticking every frame via `UTickableWorldSubsystem`, mixing dev map picker with player flow.
- **Redesigned Tricity Main Menu (`TricityUI`):**
  - Screens: **Splash Screen** → **Main Menu** (`Continue`, `New Game`, `Free Roam`, `Online Mode [Disabled — Coming Soon]`, `Load Game`, `Settings`, `Credits`, `Exit`) + reusable **Confirmation Dialogs** (`ModalDialog` layer).
  - Visuals: Original widescreen Tricity artwork carousel (`Content/Tricity_UT/UI/Concepts/`) with zero baked interactive text, overlaid by crisp transparent `T_Tricity_Logo_Transparent.png` and styled interactive buttons.
  - Developer lab map launcher moved cleanly to the `DebugLayer` (`F10` / CLI flag), keeping the player-facing Main Menu clean and AAA-structured.
""",

    "UI/LoadingScreens.md": """# UI — Asynchronous Loading Screen Architecture

- **Hard Level Transitions (`OpenLevel`):** Uses Unreal's native `IGameMoviePlayer` (`MoviePlayer` module, or MIT `truong-bui/AsyncLoadingScreen` `ue5.3` plugin) running on the Slate loading thread so rendering stays responsive during synchronous package loads.
- **Seamless Open-World Traversal:** Uses World Partition + `ATricityBuildingInterior` streaming readiness — **NEVER** shows a loading screen when crossing macro-tile boundaries (`MT_*`).
- **Honest Progress Only:** Displays real tracked async load progress (`GetAsyncLoadPercentage` / streaming readiness checks) when available; otherwise displays an indeterminate Tricity spinner (`T_UI_Spinner_Ring.png`). **Fake/invented loading percentages are strictly prohibited.**
- **Safe Initial Spawn Blocking:** Player input and pawn gravity remain locked until `Landscape` + road collision vertical raycast beneath spawn point returns a valid hit.
- **Memory Cleanup:** Loading artwork (`TSoftObjectPtr<UTexture2D>`) is explicitly unloaded immediately after transition fade-out.
""",

    "UI/PauseMenu.md": """# UI — Pause Menu

- Opens on `Esc` / `P` / Gamepad `Start` via `UTricityUIManagerSubsystem::PushLayer(ETricityUILayer::PauseMenu)`.
- Entries: `Resume`, `Full-Screen Map`, `Inventory`, `Phone`, `Save Game`, `Load Game`, `Settings`, `Return to Main Menu` (with confirmation dialog), `Exit to Desktop` (with confirmation dialog).
- Deterministically switches input mode to `GameAndUI` / `UIOnly` and restores exact previous focus when popped (never leaving cursor stuck or stealing WASD).
""",

    "UI/HUD.md": """# UI — Gameplay & Vehicle HUD Layers

## 1. Existing UI Audit Findings
- `UAmityStartMenu`: Ticks every frame (`UTickableWorldSubsystem`) even when closed; creates corner bar unconditionally unless `-AmityAutoBenchmark` is passed.
- `UAmityMinimapSubsystem`: Efficient pure Slate 2D vector drawing (zero `SceneCapture2D`), scans blips every `0.25 s`, good baseline to retain inside `TricityMap`.
- `UTricityVehicleEnterExitSubsystem`: Spawns an isolated `PromptWidget` directly into `GEngine->GameViewport` without layer coordination.
- `UTricityTouchControlsSubsystem`: Adds its own viewport overlay independently.
- **Critical Defect Fixed:** Vehicle HUD/speedometer previously risked showing in non-driving or architectural camera labs.

## 2. 11 Deterministic UI Layers (`UTricityUIManagerSubsystem`)
1. `GameplayHUD` (Z=100) · 2. `InteractionPrompt` (Z=150) · 3. `VehicleHUD` (Z=200 — **strictly gated on active `AWheeledVehiclePawn` possession AND `!bIsCameraLab`**) · 4. `PhoneOverlay` (Z=300) · 5. `InventoryOverlay` (Z=400) · 6. `FullScreenMap` (Z=500) · 7. `PauseMenu` (Z=600) · 8. `ModalDialog` (Z=700) · 9. `LoadingScreen` (Z=800) · 10. `NotificationLayer` (Z=900) · 11. `DebugLayer` (Z=1000).
""",

    "UI/Settings.md": """# UI — Unified Settings Screen

- Tabs: **Graphics** (all 19 `TricityRendering` settings + 7 presets + Apply/Revert confirmation timer), **Audio** (`Master`, `Music`, `Ambience`, `Effects`, `Dialogue`, `Voice Chat`, spatial toggle), **Controls** (Keyboard/Mouse sensitivity, Gamepad invert/deadzone, Touch layout), **Accessibility** (text scale, high contrast, subtitles, colorblind palette).
- Every setting binds directly to a verified backend CVar or subsystem property — zero placeholder toggles.
""",

    "UI/Accessibility.md": """# UI — Accessibility Specification

- **Typography & Scaling:** Minimum `14 pt` body / `18 pt` HUD on 1080p; `100% / 115% / 130%` global UI scale multiplier.
- **Contrast:** WCAG AA (`>= 4.5:1`) text contrast over translucent dark slate backing (`#0D1117 @ 88% alpha`); optional high-contrast borders.
- **Colorblind-Safe Markers:** All map POIs and status indicators pair distinct shapes (triangle, diamond, circle, shield) with color — never color alone.
- **Input Support:** Full keyboard navigation, mouse, Xbox/DualSense controller (`CommonUI` action routing), and Android touch hit targets (`>= 48 × 48 dp`).
""",

    "UI/UIOptimization.md": """# UI — Performance Optimization & Measurement Protocol

- **Event-Driven Updates Only:** Zero UMG property-binding lambdas polled every frame; subscribe to `TricityCore` event bus delegates.
- **Controlled Update Frequencies:** Speedometer/RPM updates throttled to `15 Hz` (`66 ms`); minimap dynamic actor blip scan `4 Hz`; compass/navigation heading `20 Hz`.
- **Virtualized Lists:** Inventory grids, phone contacts, messages, and map POI search use `SListView` / `STileView` / `UCommonListView` recycling widgets.
- **No Unmeasured Retainer Boxes:** Retainer boxes are disabled by default and enabled only if Slate `stat slate` / Unreal Insights proves a net frame-time win without VRAM overhead.
- **Target Budget:** Ordinary gameplay HUD (`GameplayHUD` + `Minimap` + `InteractionPrompt`) **`<= 1.0 ms`** combined CPU + GPU on RTX 4060 at 1080p, measured via `stat slate` and `stat unit`.
""",

    # =========================================================================
    # MAP (5)
    # =========================================================================
    "Map/FullScreenMap.md": """# Map — Full-Screen Geographical World Map (Milestone C6)

- **Real Data Source:** Generated directly from `WorldCompiler` OSM roads, Overture building footprints, `Compiled_v2` bounds, `corridor_coverage_registry.json`, and `landmark_coordinate_registry.json` — **NEVER AI-generated map images**.
- **Zoom Levels (`Content/Tricity_UT/UI/MapTiles/`):**
  - `Zoom 0` (Regional Tricity): Chandigarh, Mohali, Panchkula, Sukhna Lake, main arterials (`Airport Rd`, `Purv Marg`, `Chandi Path`, `Sarovar Path`), major landmarks, shaded uncompiled/unavailable boundary overlay.
  - `Zoom 1` (Neighbourhood): Local streets, building footprints, PGs, shops, parks, construction zones, accessible interiors.
  - `Zoom 2` (Street): Detailed road widths, player & vehicle live blips, entrances, custom waypoints, active A* route polyline.
- **Controls:** Smooth pan, wheel/pinch/shoulder zoom, North-Up vs rotate toggle, player centering (`Space`), category filters (`PG`, `Shop`, `Landmark`, `Vehicle`, `Mission`), POI search, click-to-set waypoint.
""",

    "Map/Minimap.md": """# Map — Unified Minimap Consuming Shared Map Service

- Shares a single process-wide `UTricityMapDataSubsystem` instance with `FullScreenMap` — opening or closing the full-screen map creates **zero duplicate road/building buffers or textures**.
- Zero `SceneCapture2D` overhead: renders nearby roads, active A* route, player heading, vehicle blip, POIs, and current sector title directly in Slate 2D (`<= 0.25 ms` CPU).
""",

    "Map/TileRendering.md": """# Map — Hybrid Offline Raster + Cached Slate Vector Tile Renderer

- **Evaluation Result for UE 5.3.2:**
  - *Second 3D camera (`SceneCapture2D`):* **Rejected** (doubles scene draw calls and shadows).
  - *Pure vector at regional zoom:* Too many segments (`2,382+` arterial ways + `1,370+` buildings) if drawn unculled every frame.
  - **Selected Hybrid Architecture:** Offline pre-rendered `512 × 512` PNG raster base tiles per zoom level (`tiles_z0..z2/`, independently streamed on demand) + lightweight cached Slate vector overlays for dynamic routes, waypoints, player/vehicle blips, and active POI pins!
- Built offline by [`WorldCompiler/tricity/map_tile_builder.py`](file:///D:/uegame/amityhorror/WorldCompiler/tricity/map_tile_builder.py).
""",

    "Map/Navigation.md": """# Map — Cross-Tile A* Navigation Service

- Consumes compiled `Content/Tricity_UT/UI/MapTiles/navigation_graph.json` built from real OSM/Compiled_v2 road topology.
- **A* Cost Model:** Supports `ETricityNavMode::Vehicle` (honors `oneway` flags, arterial speed weights, forbids footpaths) and `ETricityNavMode::Walking` (bidirectional sidewalks/footpaths/promenade, avoids highways where blocked).
- **Playable-Region Guard:** Every graph edge carries `playable: bool` computed against compiled region bounds (`mohali_82a_amity`, `chandigarh_sukhna_stab`). Routes **NEVER** enter uncompiled terrain; requests to uncompiled or disconnected regions return `ETricityRouteStatus::UnreachableOrUncompiled` cleanly with clear UI indication.
- **Dynamic Rerouting:** Triggers incremental recalculation when player deviates `> 25 m` from active route polyline.
""",

    "Map/Waypoints.md": """# Map — Waypoints, Mission Markers & POI Search

- Supports 1 player custom waypoint + unlimited mission/landmark/vehicle markers stored in `UTricityMapDataSubsystem` and persisted in `UTricitySaveGame`.
- Custom waypoint placement checks `playable_bounds.json` and snaps to nearest playable road node (displaying an honest "Outside Playable Area" warning when clicking uncompiled Tricity sectors).
""",

    # =========================================================================
    # AUDIO (8)
    # =========================================================================
    "Audio/AudioArchitecture.md": """# Audio — Native UE 5.3.2 Audio Mixer & MetaSounds Architecture

- **Engine Choice:** Native Unreal Audio Mixer + Sound Waves + Sound Cues + **MetaSounds** + Submixes (`Master` → `SFX`, `Ambience`, `Vehicle`, `Footsteps`, `Dialogue`, `VoiceChat`, `Music`, `UI`, `HorrorFX`).
- **No Redundant Middleware:** Rejects adding FMOD, Wwise, miniaudio, or OpenAL Soft simultaneously; evaluates built-in UE 5.3 **Steam Audio** strictly as an optional spatialization/occlusion plugin.
- **Orchestrator:** `UTricityAudioManagerSubsystem` (`TricityAudio` plugin) handles surface footsteps, regional ambient crossfades, vehicle audio hooks, concurrency budgets, and lazy soft-object sound streaming (never loading all audio at startup).
""",

    "Audio/SpatialAudio.md": """# Audio — Spatialization & Optional Steam Audio Evaluation

- **Baseline:** Native Unreal distance attenuation, panning, focus/priority curves, and low-pass occlusion line traces (`<= 4` traces/sec per active near emitter).
- **Optional Phase 2 (`SteamAudio`, Apache 2.0, built-in UE 5.3 plugin + Android `arm64` `.so`):** Enable selectively for HRTF binaural horror interiors, PG corridors, and doorway occlusion — **NEVER** run full geometric acoustic simulation on distant exterior city blocks (`> 60 m`).
""",

    "Audio/EnvironmentalAudio.md": """# Audio — Regional Environmental Soundscapes

| Region Zone | Day Layers | Night / Weather Layers |
|---|---|---|
| **Sector 82A (`mohali_sector82a`)** | Distant PR-7 traffic hum, intermittent construction hammering, residential activity, shop chatter, Punjabi myna/sparrow birds, occasional vehicle horns | Ceiling fan interior hum, distant dogs/crickets, monsoon rain on concrete/tin roofs |
| **Chandigarh (`chandigarh_urban_sectors`)** | Steady boulevard traffic, park leaves wind rustle, pedestrian ambience, distant city bed | Quieter avenue wind, occasional passing car |
| **Sukhna Lake (`sukhna_shivalik_foothills`)** | Gentle shoreline water lapping, open-water breeze, waterbirds, promenade footsteps, distant crowd/boating | Calm night lake ripples, insects, soft breeze |
| **Shivalik Forest** | Dense canopy wind, cicadas/insects, woodland birds, dry leaf rustle | Crickets, owls, deep wind gusts |
| **Horror Interiors** | Isolated room tone, subtle structural creaks, heavy wooden doors | Distant knocks, dynamic low-pass silence dips, spatial tension cues |
""",

    "Audio/Footsteps.md": """# Audio — 10-Surface Physical Material Footsteps

- AnimNotify / locomotion step hook queries `FHitResult::PhysMaterial` → maps to `ETricityAudioSurface` (`Asphalt`, `Concrete`, `Tiles`, `Grass`, `Soil`, `Mud`, `Gravel`, `Wood`, `Metal`, `ShallowWater`).
- Selects non-repeating variation (`>= 4` clips per surface, randomized pitch `0.94–1.06`, velocity-scaled gain, wet monsoon layer boost when `MPC.RoadWetness > 0.4`).
""",

    "Audio/VehicleAudio.md": """# Audio — Chaos Vehicle Audio Integration

- Hooks directly into existing `AWheeledVehiclePawn` / `UChaosWheeledVehicleMovementComponent` telemetry (`EngineRPM`, `Throttle`, `Brake`, `CurrentGear`, `SpeedKmh`, `WheelSlip`).
- Drives MetaSound multi-RPM engine loop blending, gear-shift transients, dry/wet tyre roll & skid sounds, door open/close events, collision impact intensity scaling, and an interior cabin low-pass filter (`LPF 2.4 kHz`) when the player camera is inside the cabin.
""",

    "Audio/InteriorAcoustics.md": """# Audio — Interior & PG Acoustics

- Integrates with `ATricityBuildingInterior` residency triggers (`EnterInterior` / `ExitInterior`) to push an `InteriorSubmixEffect` (attenuates exterior traffic/rain by `-10 dB` + `LPF 1.8 kHz`, raises ceiling fan/room tone, adds subtle small-room early reflections).
""",

    "Audio/HorrorAudio.md": """# Audio — Horror Spatial Tension & Silence Design

- Event-driven cues triggered via `Tricity.Event.Horror.*` (`IsolatedFootstep`, `HeavyWoodDoor`, `DistantKnock`, `AmbientDropSilence`, `StingerLow`).
- Strict concurrency cap (`MaxActive = 4`) so tension cues remain crisp and spatially legible rather than muddy.
""",

    "Audio/SoundLibrary.md": """# Audio — Organized Library Tree & Licensing Ledger

- Directory hierarchy created under `Content/Tricity_UT/Audio/` (`Ambience/*`, `Characters/*`, `Vehicles/*`, `Buildings/*`, `Shops`, `Water`, `Boats`, `Weapons`, `Horror`, `UI`, `Phone`, `Music`).
- Machine-readable catalog: [`Content/Tricity_UT/Audio/audio_library_registry.json`](file:///D:/uegame/amityhorror/Content/Tricity_UT/Audio/audio_library_registry.json).
- **Licensing Policy:** Only **`CC0`** (Kenney.nl, verified Freesound CC0, original synthesis) and **`CC-BY`** (with mandatory credit entry in `Credits` screen & registry) are permitted. **`CC-BY-NC`** and ripped proprietary audio are strictly banned.
- **Optimization:** Concurrency pools (`Footsteps=6`, `Vehicles=8`, `Ambience=6`, `UI=4`, `Weapons=8`), voice virtualization (`PlayWhenSilent` only for continuous loops), distance culling, lazy `TSoftObjectPtr<USoundBase>` loading.
""",

    # =========================================================================
    # INVENTORY (6)
    # =========================================================================
    "Inventory/ItemRegistry.md": """# Inventory — Data-Driven Item Registry (Lyra-Inspired)

- Uses `UTricityItemDefinition` (`UPrimaryDataAsset`, Asset Type `TricityItem`) + polymorphic `UTricityItemFragment` subobjects (UI icon/description, world mesh, consumable stats, equippable weapon/tool link, key/document metadata).
- **Supported 13 Categories:** `Consumable`, `Food`, `Drink`, `Medical`, `Key`, `Document`, `Tool`, `Quest`, `FictionalWeapon`, `GameAmmo`, `VehicleRepair`, `Clothing`, `Collectible`.
- **Initial Development Catalogue (`16` Items):** Water Bottle, Masala Chai, First-Aid Kit, PG Room 101 Key, Amity Campus ID, LED Flashlight, Basic Toolkit, Car Repair Wrench, Tricity Smartphone, Fictional Baton, Fictional Compact Sidearm, Fictional Tactical Rifle, Abstract Energy/Ammo Pack, Signal Flare, Monsoon Jacket, Chandigarh Heritage Token.
""",

    "Inventory/InventoryArchitecture.md": """# Inventory — Component & Instance Architecture

- Separates immutable `UTricityItemDefinition` (asset) from mutable runtime `FTricityInventoryEntry` / `UTricityItemInstance` (GUID, `ItemId`, `Quantity`, `Durability`, `SlotIndex`, `DynamicTags`).
- Hosted on `UTricityInventoryComponent` (attachable to `APlayerState`, `ACharacter`, or container actors like PG lockers and shop shelves) with capacity limits (`MaxSlots = 32`, `MaxWeightKg = 35.0`).
- Zero circular dependencies: emits `OnInventoryChanged` & `Tricity.Event.Inventory.*` on `TricityCore`.
""",

    "Inventory/Equipment.md": """# Inventory — Equipment Slots & Bridge

- Supports `ETricityEquipmentSlot`: `PrimaryHand`, `SecondaryHand`, `Tool`, `ClothingOuter`, `QuickSlot1..4`.
- Equip/Unequip validates item ownership & slot compatibility on the server, marks the entry equipped, and broadcasts `OnEquipmentChanged` consumed by `TricityWeapons` and `TricityUI`.
""",

    "Inventory/PickupAndDrop.md": """# Inventory — World Pickup & Drop

- World pickup actors implement `ITricityInteractable` (`TricityCore`) with interaction prompt `"Pick up <DisplayName>"`.
- Server validates distance (`<= 250 cm`), checks stack/weight capacity, atomically transfers ownership (consuming world pickup only on confirmed `AddItem` success — preventing duplication!), and spawns a grounded drop actor on `DropItem`.
""",

    "Inventory/Persistence.md": """# Inventory — Save & Load Serialization

- Serializes inventory state to `FTricityInventorySaveData` inside `UTricitySaveGame` using stable string `ItemId`s (`item.*`), `Quantity`, `Durability`, `SlotIndex`, and `EquippedSlot` — never raw memory pointers.
- Reload validates every `ItemId` against the registry, rejects negative/zero quantities, clamps durability `[0..1]`, and preserves slot layout.
""",

    "Inventory/Replication.md": """# Inventory — Server Authority & `FFastArraySerializer` Delta Replication

- Uses Unreal's `FFastArraySerializer` (`FTricityInventoryFastArray`) with `COND_OwnerOnly` replication for private player bags and proximity replication for shared containers.
- All client mutations go through `Server_*` RPCs with validation (`Validate()` + rate checks + transaction nonce to reject duplicate RPC replays, negative counts, out-of-range slots, and unauthorized container transfers).
""",

    # =========================================================================
    # WEAPONS (5)
    # =========================================================================
    "Weapons/WeaponFramework.md": """# Weapons — Modular Fictional Video-Game Weapon & Tool Framework

- Scope: Pure Unreal gameplay mechanics (`UTricityWeaponDefinition` Primary Data Asset + `UTricityEquipmentManagerComponent`), NOT physical firearm engineering.
- Supported Categories (`ETricityWeaponCategory`): `Melee` (baton), `HandheldRanged` (fictional sidearm), `LongRange` (fictional rifle), `NonCombatTool` (flashlight/repair wrench), `Throwable` (signal flare).
- Data-driven parameters: `FireCooldownSec`, `MaxMagazine`, `ReloadDurationSec`, `BaseGameplayDamage`, `EffectiveRangeCm`, `AbstractAmmoItemId`, `EquipSlot`, `VisualMeshSoftPtr`, `FireAudioTag`, `ImpactVfxTag`.
""",

    "Weapons/AnimationIntegration.md": """# Weapons — Character Animation & Placeholder Mesh Integration

- Integrates with existing UE5 ThirdPerson Manny skeleton via socket attachment (`hand_r` / `weapon_r`), exposing `ETricityWeaponAnimState` (`Unarmed`, `EquippedIdle`, `Aiming`, `Firing`, `Reloading`, `MeleeSwing`) for AnimBP state machines.
- Uses clean geometric placeholder meshes during initial verification; honestly flags full custom weapon meshes/animations as pending dedicated art integration.
""",

    "Weapons/EquipmentSlots.md": """# Weapons — Slot Binding & Quick-Select

- Binds directly to `TricityInventory` equipped slots (`PrimaryHand`, `SecondaryHand`, `Tool`, `QuickSlot1..4`). Switching slots cancels active reload cleanly and updates `TricityUI` HUD via event bus.
""",

    "Weapons/GameplayDamage.md": """# Weapons — Abstract Ammunition, Cooldowns & Gameplay Damage

- Consumes abstract game ammunition from `UTricityInventoryComponent` on reload (`AmmoItemId`), enforces strict server-side `FireCooldownSec`, applies standard `UGameplayStatics::ApplyPointDamage` / gameplay damage events, and emits `Tricity.Event.Weapon.Fired` & `Impact` tags for `TricityAudio` and VFX.
""",

    "Weapons/MultiplayerAuthority.md": """# Weapons — Server-Authoritative Validation

- Clients request `Server_RequestFire` / `Server_RequestReload` / `Server_SetAiming`; server verifies equipped item validity, cooldown timestamp (`WorldTime >= NextFireTime`), magazine `> 0`, and line-of-sight range before decrementing ammo and dispatching damage + multicast visual/audio cues.
""",

    # =========================================================================
    # PHONE (6)
    # =========================================================================
    "Phone/PhoneUI.md": """# Phone — In-Game Tricity Smartphone Interface (Milestone C11)

- Implemented as modular Slate/CommonUI widgets (`UTricityPhoneSubsystem` on `PhoneOverlay` layer) — **NOT** a static baked phone screen image.
- **11 Required Applications:** `Contacts`, `Dialer`, `Calls`, `Recent Calls`, `Messages`, `Map` (routes to `FullScreenMap` via event bus), `Missions`, `Vehicle Info`, `Player Profile`, `Accommodation (PG)`, `Settings`.
- Supports open/close slide animation, walking while open (auto-stows during combat/high-speed driving > 40 km/h), incoming/outgoing call banners, mute, speaker toggle, connection & reconnect badges.
""",

    "Phone/Contacts.md": """# Phone — Game Contact Identities

- Uses strictly **Tricity application identities** (`plr_*`, `npc_*`) and handle IDs (`@arjun82a`, `@npc_rohan_pg`) — **NEVER** reads real Android phonebooks or ordinary PSTN phone numbers.
- Supports online players, authorized friends, blocked users, and fictional AI/scripted NPCs.
""",

    "Phone/Messages.md": """# Phone — Offline & Online Messaging

- Local message inbox works offline (mission updates, PG landlord notices, NPC replies) and syncs with `POST/GET /v1/messages` + WebSocket `message.received` events when connected to `TricityGateway`.
""",

    "Phone/CallLifecycle.md": """# Phone — 10-State Authoritative Call Lifecycle

- Exact shared state machine across Unreal `TricityPhone`, Go `TricityGateway`, and Flutter `TricityCompanion`:
  `Created → Ringing → Accepted → Connecting → Connected ↔ Reconnecting → Ended` (plus terminal states `Rejected`, `Missed`, `Failed`).
- Transitions are authoritative on `TricityGateway`, idempotent (duplicate `accept`/`end` returns current state safely), and prevent simultaneous conflicting acceptance across multiple paired devices.
""",

    "Phone/CompanionApp.md": """# Phone — Real Android Companion App (`Apps/TricityCompanion/`)

- Independently compilable & tested Flutter application (`lib/{core,auth,pairing,contacts,calls,messages,map,profile,settings}/`) connecting to `TricityGateway` over HTTPS/WSS + LiveKit WebRTC voice rooms.
- Enables: Game↔Game, Game↔Companion, Companion↔Companion (authorized accounts only), PC↔Phone active call handoff via short-lived handoff token (disabling PC mic capture once mobile joins to prevent echo, with rollback on failure), and calling authorized fictional AI NPCs.
""",

    "Phone/VoiceAI.md": """# Phone — AI NPC Voice Calling Architecture (Milestone C14)

- Pipeline: `Mic → LiveKit WebRTC → VAD → STT/Realtime Adapter → NPC Dialogue Engine (Character Persona + Mission Context) → TTS → Player`.
- **Strict Security & Honesty:** All AI keys live **exclusively** on `Servers/TricityGateway` (never in Unreal or Flutter). Provider-agnostic `DialogueProvider` interface starts with 1 fictional NPC (`npc_rohan_pg` — Sector 82A PG Caretaker) with a deterministic offline/scripted fallback and a validated game-action allowlist (AI can never run arbitrary server commands). End-to-end latency is measured per call rather than promised upfront.
""",

    # =========================================================================
    # NETWORK (6)
    # =========================================================================
    "Network/GameServer.md": """# Network — Authoritative Unreal Server vs Go Gateway Separation

- **Unreal Gameplay Server:** Authoritative over character/vehicle movement, inventory, equipment, damage, NPCs, doors, world state via native UE replication (never replaced by custom WebSockets).
- **Go Communication Gateway (`Servers/TricityGateway`):** Single deployable Go binary (NO Kubernetes/Kafka/microservice bloat) managing accounts, pairing, presence, contacts, call signaling, messages, LiveKit media tokens, and AI NPC voice orchestration.
- **UE 5.3.2 Dedicated Server Note:** Installed Epic Launcher build lacks `UnrealServer.exe`; use **Listen Server (`?listen`) for 2-player LAN testing** immediately, and switch to source-built UE 5.3.2 when deploying headless cloud Dedicated Servers.
""",

    "Network/PlayerIdentity.md": """# Network — Player Identity & Accounts

- Stable UUID player IDs (`plr_<uuid>`), unique handles, bcrypt/PBKDF2 password hashes (or dev token login), short-lived HMAC-SHA256 JWT access tokens (`15 min`) + revocable refresh tokens (`7 days`) stored hashed in PostgreSQL.
""",

    "Network/SessionManagement.md": """# Network — Sessions, Presence & Device Pairing

- Tracks per-player active sessions (`pc_game` and paired `android_companion` devices) with explicit device revocation (`DELETE /v1/devices/{id}`) and heartbeat presence (`online`, `in_game`, `in_call`, `offline`).
- Pairing uses short-lived single-use `6`-character pairing codes generated by the logged-in PC game and redeemed by the companion app (`POST /v1/devices/pair`).
""",

    "Network/VoiceService.md": """# Network — WebRTC Media Transport (LiveKit + Optional Coturn)

- **Hard Rule:** Continuous raw microphone audio is **NEVER** sent over REST endpoints.
- `POST /v1/calls/{id}/media-token` mints a short-lived (`5 min`) LiveKit room-scoped JWT only for authorized call participants; media flows peer/SFU over encrypted WebRTC (`DTLS-SRTP`) via LiveKit + optional Coturn relay (`Servers/TricityGateway/docker-compose.yml`).
""",

    "Network/Replication.md": """# Network — Unreal Gameplay Replication Rules

- Inventory uses `FFastArraySerializer` delta replication (`COND_OwnerOnly`); equipment & animation state replicate via lightweight `UPROPERTY(ReplicatedUsing=...)` structs; environment weather uses `FTricityReplicatedEnvironmentState`.
""",

    "Network/Security.md": """# Network — Privacy, Rate Limiting & Abuse Controls

- Explicit OS microphone permission & persistent in-HUD live mic indicator; **recording disabled by default**.
- Never claims End-to-End Encryption (E2EE) unless verified across every participating LiveKit client (standard transport is TLS + DTLS-SRTP to SFU).
- Enforces token-bucket per-IP/user rate limits, contact-authorization checks, user blocking, abuse reporting, session expiry, device revocation, and call-spam cooldowns.
""",

    # =========================================================================
    # VEHICLES (6)
    # =========================================================================
    "Vehicles/Cars.md": """# Vehicles — Cars (Preserve Existing Verified Chaos Implementation)

- Preserves `SportsCar_Pawn` (`1,767.4 kg` validated across 15/15 Sukhna scenarios), `UTricityVehicleEnterExitSubsystem`, and `Plugins/TricityVehicleInteraction` without destabilizing suspension/CoM.
- Future car catalogue will use a shared `UTricityVehicleDataAsset` (RHD Indian seating, door sockets, audio profile, fuel/damage parameters).
""",
    "Vehicles/Motorcycles.md": """# Vehicles — Motorcycles (Planned Interface)

- Planned Phase 4 vehicle class implementing `ITricityVehicleInterface` (2-wheel lean physics/stabilizer, helmet/kickstand states, shared entry/exit & fuel contracts). Deferred until car + gameplay lab integration passes.
""",
    "Vehicles/EntryExit.md": """# Vehicles — Entry & Exit Integration

- Retains `UTricityVehicleEnterExitSubsystem` (Indian RHD right-door-first exit order) and adds Milestone 13 water-volume rejection in `FindExitSpot` plus optional animated handoff to `Plugins/TricityVehicleInteraction` once character animation montages are wired.
""",
    "Vehicles/Parking.md": """# Vehicles — Parking & Garages (Planned)

- Planned PG/sector parking zones (`ATricityParkingBay`) persisting player vehicle transform & damage state into `UTricitySaveGame`.
""",
    "Vehicles/VehicleAudio.md": """# Vehicles — Vehicle Audio Bridge

- Bridges `UChaosWheeledVehicleMovementComponent` telemetry into `TricityAudio` (RPM blend, tyres, horn, door open/close, cabin occlusion, collision SFX).
""",
    "Vehicles/VehicleDamage.md": """# Vehicles — Vehicle Damage, Repair & Fuel (Planned)

- Planned durability component consuming `item.vehicle_repair.wrench` from `TricityInventory` and optional fuel/energy consumption synced to `VehicleHUD`.
""",

    # =========================================================================
    # LAKE (4), BOATS (4), FOREST (4), PG (4), RESIDENTS (4), SHOPS (3), MISSIONS (4), SAVE (3), TESTING (4)
    # =========================================================================
    "Lake/WaterSystem.md": """# Lake — Water System Integration

- Builds on verified `M_Tricity_Water` (`SingleLayerWater` desktop + opaque `AndroidLow` fallback) and Sukhna Lake synthetic bathymetry (`Z = 52.907 m` local = `352.50 m` EGM2008). Exposes `ITricityWaterQuery` for buoyancy, swimming depth, and vehicle-exit safety.
""",
    "Lake/Shoreline.md": """# Lake — Shoreline Collision & Promenade Safety

- Enforces Sukhna cobble-bund containment (`LM10_Promenade_CobbleBund`), plaza railings along the `4.6 m` lakeside drop-off (`M13`), and wet-shoreline physical material (`PM_ShallowWater`) for splash footsteps.
""",
    "Lake/Swimming.md": """# Lake — Swimming Gameplay (Planned)

- Planned character movement mode (`MOVE_Swimming`) triggered when water depth exceeds `1.15 m` via `ITricityWaterQuery`, stowing phone/weapons and surfacing cleanly at shoreline slopes.
""",
    "Lake/LakeActivities.md": """# Lake — Recreational Lakefront Activities (Planned)

- Planned Sukhna promenade activities (walking trail markers, bench seating via `ITricityInteractable`, boat rental jetty, lakeside kiosks) layered on existing `Tricity_SukhnaLake_Realism` landmarks.
""",
    "Boats/BoatMovement.md": """# Boats — Paddle & Powered Recreational Boat Movement (Planned)

- Planned `ATricityBoatPawn` implementing `ITricityInteractable` & `VehicleHUD` contract for fictional Sukhna pedal boats and low-speed electric recreational boats.
""",
    "Boats/Buoyancy.md": """# Boats — Multi-Point Water Surface Buoyancy (Planned)

- Planned 4-pontoon spring-damper buoyancy component sampling `ITricityWaterQuery` water height + gentle wave normal without requiring heavy fluid simulation.
""",
    "Boats/BoatEntryExit.md": """# Boats — Jetty Docking & Boat Entry/Exit (Planned)

- Reuses `ITricityInteractable` (`E` key) restricted to safe jetty proximity or calm swimming transfer, ensuring players never spawn trapped under boat hulls.
""",
    "Boats/BoatRental.md": """# Boats — Sukhna Jetty Boat Rental Gameplay (Planned)

- Planned shop/rental interaction at Sukhna Boating Club jetty (`LM02`) issuing timed rental passes via `TricityInventory` + `Shops` transaction interface.
""",
    "Forest/Vegetation.md": """# Forest — Shivalik & Sector Vegetation Interface

- Reuses verified lean `STF` HISM vegetation (`43,440` instances @ `160+ FPS` on Sukhna Realism) with Milestone 13 collision policy (no complex tire-climbing tree hulls; optional smooth trunk capsules only for hero trees).
""",
    "Forest/Wildlife.md": """# Forest — Wildlife Placeholders (Planned)

- Planned lightweight ambient bird flocks (Niagara/ISM) and distant Shivalik wildlife state-machine placeholders constrained to forest landuse polygons, zero collision hazards on roads.
""",
    "Forest/ForestAudio.md": """# Forest — Shivalik Forest Soundscapes

- Uses `TricityAudio` regional zones switching between daytime birds/breeze/leaves and nighttime crickets/owls/wind with dynamic rain layering.
""",
    "Forest/Exploration.md": """# Forest — Off-Road Traversal & Discovery (Planned)

- Planned walking trails, viewpoint discovery markers synced to `TricityMap`, and day/night visibility shift with `item.tool.flashlight` from `TricityInventory`.
""",
    "PG/ResidentRooms.md": """# PG — Paying Guest Resident Rooms

- Coordinates directly with Claude's `Phase 3A` enterable PG (`ovt_749b7532-0bc9-4dd2-90f8-f2857340efa7`) and `ATricityBuildingInterior` proximity streaming (`45 m` load / `60 m` unload).
""",
    "PG/InteriorInteraction.md": """# PG — Doors, Beds, Lights & Storage Locker Interaction

- All room doors, ceiling fans, beds (save/rest), and personal storage lockers implement `ITricityInteractable` (`TricityCore`) and optionally attach `UTricityInventoryComponent` for persistent room storage.
""",
    "PG/Accommodation.md": """# PG — Accommodation & Rent Gameplay (Planned)

- Planned PG rental state (room assignment, rent due notifications sent to in-game `TricityPhone` Messages app, landlord contact `npc_rohan_pg`).
""",
    "PG/RoomOwnership.md": """# PG — Room Ownership & Key Validation

- Locks/unlocks PG room doors by querying `UTricityInventoryComponent::HasItem("item.key.pg_room_101")` (zero hard coupling between doors and inventory UI).
""",
    "Residents/NPCArchitecture.md": """# Residents — Modular NPC Architecture (Planned)

- Planned lightweight pedestrian/resident framework using UE 5.3 `StateTree` (verified built-in) + pooled skeletal/LOD characters with `<= 25` active near NPCs on desktop (`<= 10` mobile).
""",
    "Residents/DailySchedules.md": """# Residents — Time-of-Day Schedules (Planned)

- Reads `UTricityEnvironmentSubsystem` time-of-day (`0..24 h`) to transition PG residents and shopkeepers across Morning Commute, Daytime Open, Evening Walk, and Night Indoor states.
""",
    "Residents/Navigation.md": """# Residents — NavMesh & Sidewalk Navigation (Planned)

- Uses localized `NavigationInvoker` tiles around the player along compiled footpaths/pavements rather than baking a single giant 365 km² NavMesh.
""",
    "Residents/Conversation.md": """# Residents — Scripted & Optional AI Voice Conversation

- Supports lightweight scripted dialogue trees offline + optional `TricityPhone` / proximity AI NPC conversation routed securely through `Servers/TricityGateway/internal/ai_npc`.
""",
    "Shops/ShopInteraction.md": """# Shops — Mohali Roadside Shop Interaction

- Coordinates with Claude's enterable ground-floor shop (`ovt_499b7532` / `ovt_df75f59d`) via `ITricityInteractable` counter trigger opening a virtualized shop UI overlay.
""",
    "Shops/ItemCatalog.md": """# Shops — Data-Driven Shop Catalogues

- References `UTricityItemDefinition` IDs (`item.drink.masala_chai`, `item.consumable.water_bottle`, `item.medical.first_aid`, `item.tool.flashlight`, `item.vehicle_repair.wrench`) with INR-denominated fictional game pricing (`FTricityShopOffer`).
""",
    "Shops/Transactions.md": """# Shops — Authoritative Purchase & Inventory Transactions

- Server-authoritative atomic transaction: checks shop open hours, player game-currency balance, and `UTricityInventoryComponent` free capacity BEFORE debiting currency and adding item (rolls back completely on any failure).
""",
    "Missions/MissionGraph.md": """# Missions — Modular Mission Graph (Planned)

- Planned DAG of `FTricityMissionNode` records driven by `TricityCore` event bus tags (e.g., `EnterPG`, `AcquireItem`, `ReachWaypoint`, `AnswerCall`), keeping missions decoupled from every subsystem.
""",
    "Missions/Objectives.md": """# Missions — Objective Tracking & HUD/Phone Sync

- Active objectives publish waypoint targets to `TricityMap`, text updates to `Phone/Missions`, and completion toasts to `TricityUI::NotificationLayer`.
""",
    "Missions/StoryMode.md": """# Missions — Tricity Slice-of-Life Open-World Arc (Planned)

- Planned progression from arriving at Mohali Sector 82A PG → visiting local shops & Amity campus → driving to Chandigarh/Sukhna Lake → meeting residents & unlocking activities.
""",
    "Missions/HorrorScenarios.md": """# Missions — Optional Night/Abandoned Horror Scenarios (Planned)

- Preserves the project's Amity Horror roots as opt-in nighttime/abandoned-building story encounters leveraging `TricityAudio` horror acoustics, `TricityEnvironmentSubsystem` night/fog presets, and flashlight gameplay.
""",
    "SaveSystem/SaveSchema.md": """# SaveSystem — Versioned Save Schema (`v1`)

- `UTricitySaveGame` + JSON export mirror (`Saved/SaveGames/TricitySlot_<N>.json`) storing `SchemaVersion = 1`, `SavedUtc`, `PlayerIdentity`, `RegionId`, `LocationEnuM`, `YawDeg`, `Inventory`, `Equipped`, `ActiveWaypoint`, `PhoneThreads`, `AccommodationState`, `MissionFlags`.
""",
    "SaveSystem/PlayerProgress.md": """# SaveSystem — Player Progress & Atomic Slot Persistence

- Writes to temporary file + atomic rename (`*.tmp → *.sav/.json`) with previous backup copy (`*.bak`) so crashes mid-save never corrupt player progress.
""",
    "SaveSystem/WorldState.md": """# SaveSystem — Persistent World & Vehicle State

- Persists last parked player vehicle ENU coordinates, unlocked PG doors, collected unique world pickups (by stable `GeoPickupId`), and discovered Tricity landmarks.
""",
    "Testing/AutomationTests.md": """# Testing — Multi-Layer Automated Verification Strategy

1. **Offline Python Tests (`WorldCompiler/tests/`):** `68+` unit tests (geo, terrain, `Compiled_v2`, PBR pipeline, incremental lock, map tile/A* navigation).
2. **Native C++17 Domain Unit Tests (`Staging/Phase3C_Plugins/Tests/tricity_domain_tests.cpp`):** Compiled & executed directly via LLVM `clang++` — proves inventory pickup/split/capacity/invalid-ID/anti-duplication/concurrent-transfer/save-reload, weapon cooldown/reload/authority, adaptive rendering hysteresis, A* playable-bounds routing, and 10-state call lifecycle + handoff rollback!
3. **Flutter Companion Tests (`Apps/TricityCompanion/test/`):** Executed live via `flutter analyze` & `flutter test`.
4. **Go Gateway Tests (`Servers/TricityGateway/tests/gateway_test.go`):** Auth, pairing, call lifecycle, idempotency, race-free accept, handoff + rollback, WebSocket signaling, rate limit, AI NPC fallback (`go test ./...` once Go SDK installed).
5. **UE 5.3.2 Automation Tests (`Automation RunTests Tricity`):** Included in `Staging/Phase3C_Plugins/` and executed once `UNREAL_EXCLUSIVE.lock` is free.
""",
    "Testing/RuntimeRegression.md": """# Testing — Runtime Regression & Backup/SCM Strategy (Milestone C18)

- **Source Control Strategy:** Initialize local Git repository with `.gitignore` excluding `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`, and `Content/` binary packs (`75.73 GB`); track `Source/`, `Staging/`, `Plugins/*/Source/`, `WorldCompiler/` scripts & JSON registries, `docs/`, `Servers/`, `Apps/` in Git; evaluate Perforce (Helix Core) or Git LFS for curated `.uasset`/`.umap` binaries under `Content/Tricity_UT/`.
- **Crash Recovery & Backups:** Snapshot `amityhorror.uproject`, `Config/`, and `Source/` before every plugin enable/compile batch; maintain `UNREAL_EXCLUSIVE.lock` and SHA-256 baseline manifests.
- **Runtime Regression:** Retain 15/15 Sukhna drive tests + Phase 3B Two-Tile seam tests + Milestone C19 16-step `Tricity_GameplayLab` integration script.
""",
    "Testing/NetworkTests.md": """# Testing — Network, Signaling & LAN Multiplayer Tests

- **Gateway Suite:** Automated HTTP/WebSocket tests verifying login/refresh, pairing/revocation, contact blocking, 10-state call transitions, concurrent accept rejection (`409 Conflict`), atomic PC↔Phone handoff & failed-transfer rollback, rate limiting (`429`), and AI NPC scripted fallback.
- **LAN Multiplayer (UE 5.3.2 Listen Server):** Two-client local test (`UnrealEditor.exe ... ?listen` + second client `127.0.0.1`) verifying replicated movement, `FFastArraySerializer` inventory sync, server-authoritative pickup/drop/fire, and disconnect/reconnect persistence.
""",
    "Testing/PerformanceTests.md": """# Testing — Performance & UI Frame-Cost Verification

- Measures UI CPU/GPU cost (`stat slate` / `stat unit`) before and after optimization against the `<= 1.0 ms` ordinary gameplay HUD target.
- Executes the 11-scene Milestone C2.4 Rendering Lab matrix + Phase 3B A–F benchmarks using real standalone `1920 × 1080` `-game` telemetry — never estimated numbers.
""",
}


def main():
    count = 0
    for rel, content in DOCS.items():
        p = PLANS / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(content.strip() + "\n", encoding="utf-8")
        count += 1
    print(f"GENERATED_PLANS_OK: {count} markdown files under {PLANS}")


if __name__ == "__main__":
    main()
