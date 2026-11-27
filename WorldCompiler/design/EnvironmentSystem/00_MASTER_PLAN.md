# 00 — Tricity V0.3 Master Plan: Lighting, Weather & Environmental Realism Lab

- **Project:** `D:\uegame\amityhorror` (Unreal Engine 5.3.2, DX12 SM6)
- **Hardware Reference:** Intel Core i7-14700F, NVIDIA GeForce RTX 4060 (8 GB VRAM, 7,957 MB dedicated, Driver 610.88), Windows 11 25H2
- **Isolated Lab Map:** `/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab` (640 m × 640 m Mohali Sector 82A window built from existing real `RoadsV2` static meshes)
- **Date Verified:** 2026-11-25

---

## 1. Objective & Preservation Guardrails

Tricity V0.3 establishes a physically calibrated outdoor lighting laboratory, scanned PBR weathering pipeline, reusable C++ Environment Director subsystem, decoupled Chaos Vehicle wet-traction controller, and multi-platform scalability profiles — **without disrupting production maps, Roads V2, SportsCar assets, or multiplayer repositories**.

### Preservation Contract (Verified Intact)
| Preserved Domain | Policy | Status |
|---|---|---|
| Production world (`/Game/Tricity_UT/MasterWorld/Tricity_Master`) | Read-only audit + Phase 1 baseline profiling only | Untouched |
| Existing vehicle lab (`/Game/Tricity_UT/Simulation/Tricity_VehicleLab`) | Read-only audit + Phase 1 baseline profiling only | Untouched |
| Original Amity horror maps (`/Game/Maps/*`) | Never edited or resaved | Untouched |
| Generated Roads V2 meshes (`/Game/Tricity_UT/Mohali/Sectors/Sector_82A/GeneratedAssets/RoadsV2`) | Reused as static mesh assets; materials overridden per-instance only inside `Tricity_EnvironmentLab` | Untouched |
| Vehicle assets (`/Game/Vehicles/SportsCar/*`) | Non-destructive runtime component attachment & runtime wheel instance tuning only | Untouched |
| External vehicle interaction plugin (`Plugins/TricityVehicleInteraction`) | Excluded from modifications | Untouched |
| Multiplayer repositories (`D:\uegame\amityhorror-mp-worktree`, `amityhorror-mp-repo`) | Replication contracts defined solely inside main repo headers (`FTricityReplicatedEnvironmentState`) | Untouched |
| Pre-change backups | Saved under `Saved/TricityBackups/2026-11-25_environmentlab/` | Verified |

---

## 2. Phase-by-Phase Execution Status

| Phase | Scope | Key Implementation Artifacts | Verification Status |
|---|---|---|---|
| **Phase 1 — Baseline Profiling** | Audit perf HUD methodology; explain VRAM ~225 MB & hitch counter; record capped & uncapped metrics + `.utrace` + `profilegpu` on `Tricity_VehicleLab` & `Tricity_Master` | `TricityPerfUtils.h`, `AmityPerfBenchmark.{h,cpp}`, `AmityGraphicsSettings.cpp` (VSM CVar priority fix), `env_run_baseline.py` | **Complete & Measured** (4 scenarios, 2 `.utrace` files, `profilegpu`, `nvidia-smi`) |
| **Phase 2 — Lighting Laboratory** | Isolated `Tricity_EnvironmentLab` with real `RoadsV2` geometry; DirectionalLight, SkyAtmosphere, SkyLight, VolumetricCloud, ExponentialHeightFog, PostProcessVolume; compare Medium/CSM vs Lumen High | `build_environment_lab.py`, `/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab.umap`, `MI_TricityVolumetricCloud` | **Complete & Verified** (visual inspection + `profilegpu` GPU delta measured: +5.3 ms / +1.26 GB VRAM) |
| **Phase 3 — Material Enrichment** | Audit existing Megascans & Marketplace textures; build LWC-safe PBR weathering master shader (`VS=131, PS=496`) with scale-exact world UVs; apply to Asphalt, Kerbs, Pavements, Footpaths, Markings, Grass, Soil, Buildings | `M_TricitySurface_Weather`, 8 `MI_Env_*` instances using 2K Megascans PBR sets | **Complete & Visually Verified** (zero checkerboard fallback, 100% scanned textures) |
| **Phase 4 — Environment Director** | Reusable `UTricityEnvironmentSubsystem` + `UTricityWeatherPresetDataAsset` + `MPC_TricityEnvironment`; 6 North-Indian Tricity climate presets; smooth transitions; solar math for Mohali (30.7046° N) | `TricityWeatherTypes.h`, `TricityEnvironmentSubsystem.{h,cpp}`, 6 `DA_Weather_*` DataAssets, `MPC_TricityEnvironment` | **Complete & Verified** (6 presets + smooth 5 s `Rain → Clear` blend & drying verified in telemetry & screenshots) |
| **Phase 5 — Weather Effects & Chaos Traction** | Camera-local rain curtains + Niagara rain, wet asphalt + dynamic puddle masks + ripples, accumulation & drying, rear-wheel tyre spray, wet vehicle metallic sheen, rain/wind/thunder audio, fog + twin headlights, strictly decoupled Chaos wet traction | `M_TricityRainCurtain`, `M_TricityHeadlightCone`, `M_TricityTyreSpray`, `NS_TricityRain`, `NS_TricityTyreSpray`, 5 audio WAVs, Chaos wheel runtime controller | **Complete & Measured** (Dry 5.94 m → Damp 9.64 m → Wet 16.93 m → StandingWater 28.06 m; Decoupled Visual Rain / Phys Dry = 5.94 m bit-exact) |
| **Phase 6 — Weather Testing** | Identical 175 m Sector 82A vehicle route under all 6 presets; clean beauty screenshots + HUD verify + transition captures; hitch forensics | `env_run_suite.py`, `environment_lab_benchmarks.csv` (28 runs), `environment_lab_report.json`, 11 verified PNGs, 2 `.utrace` traces | **Complete & Visually Verified** (0 hitches on 5/6 presets; every hitch traced via Render/Game/GPU ms) |
| **Phase 7 — Platform Profiles & MP Contracts** | `WindowsMedium`, `WindowsHigh` (Lumen), `WindowsCinematic`, `AndroidLow` (zero Lumen/VSM/VolFog/VolCloud); compact ~28-byte replication struct `FTricityReplicatedEnvironmentState` | `Config/DefaultDeviceProfiles.ini`, `ApplyEnvironmentProfile()`, `BuildReplicatedState()` / `ApplyReplicatedState()` | **Complete & Measured** (`AndroidLow`: 476.7 FPS / 1.0 ms GPU clear, 427.9 FPS / 1.7 ms GPU rain) |

---

## 3. Document Map (`WorldCompiler/design/EnvironmentSystem/`)

1. **`00_MASTER_PLAN.md`** — This roadmap, preservation guardrails, and verified summary.
2. **`01_EXISTING_LIGHTING_AUDIT.md`** — Headless inspection of `Tricity_VehicleLab`, `Tricity_Master`, HUD counter audit (why VRAM showed 225 MB & hitches rose 18→22), and the UE 5.3 `ECVF_SetByGameSetting` VSM priority bug fix.
3. **`02_LIGHTING_CONFIGURATION.md`** — Physically calibrated outdoor lighting rig, Mohali solar astronomy, bounded EV100 auto-exposure, volumetric cloud parameter calibration, and Medium/CSM vs Lumen High `profilegpu` pass comparison.
4. **`03_WEATHER_ARCHITECTURE.md`** — `UTricityEnvironmentSubsystem` architecture, `UTricityWeatherPresetDataAsset` schema, `MPC_TricityEnvironment`, all 6 preset tables, rainwater accumulation/drying equations, console commands, and multiplayer replication contract.
5. **`04_MATERIAL_WEATHERING.md`** — Scanned texture audit (Megascans 2K vs AutomotiveBridgeScene sRGB defects), native UE 5.3 LWC-safe `M_TricitySurface_Weather` shader graph, UV scaling table, puddle masks, ripples, and auxiliary VFX shaders.
6. **`05_CHAOS_WET_TRACTION.md`** — Decoupled physical traction design, Chaos `ResetVehicle()` physics-wipe root-cause fix, `SportsCar` friction math, and measured 50→0 km/h braking telemetry across Dry/Damp/Wet/StandingWater + Decoupling Proof.
7. **`06_PLATFORM_PROFILES.md`** — Windows Medium/High/Cinematic & Android Low CVar matrices, `DefaultDeviceProfiles.ini`, VRAM & GPU scaling curves, and Android ES3.1 compatibility notes.
8. **`07_PERFORMANCE_BENCHMARK.md`** — Full Phase 1 baseline + Phase 6/7 benchmark dataset (all 32 runs across Baseline + EnvironmentLab), `profilegpu` breakdowns, Unreal Insights `.utrace` inventory, and evidence-backed hitch forensics.
9. **`08_ASSET_GAP_REPORT.md`** — Transparent accounting of reused scanned assets, placeholder synthesized weather audio, duplicated Niagara templates, texture import defects found in Marketplace packs, and production upgrade path.
10. **`09_CONTINUATION_STATE.md`** — Exact workspace state, file inventory, CLI commands to reproduce every run, and recommended rollout plan into production `Tricity_Master` & multiplayer integration.
