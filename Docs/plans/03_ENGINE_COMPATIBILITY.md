# 03 — UE 5.3.2 Engine Compatibility & Source Repository Research (C10 & C17)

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
