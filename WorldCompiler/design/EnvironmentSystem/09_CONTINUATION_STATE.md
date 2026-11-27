# 09 — Continuation State & Production Rollout Guide

- **Date:** 2026-11-25
- **Build Status:** `UnrealEditor-amityhorror.dll` compiled & linked cleanly (`Build.bat amityhorrorEditor Win64 Development -NoXGE -MaxParallelActions=4`, exit code 0).
- **Lab Map Status:** `/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab.umap` built, shader-verified, visually inspected across 11 frames, and benchmarked across 28 controlled runs (+ 4 unmodified Phase 1 baseline runs = 32 total verified runs).

---

## 1. Exact Inventory of Created & Modified Files

### C++ Source (`D:\uegame\amityhorror\source\amityhorror\`)
- **NEW** `TricityPerfUtils.h` — DXGI Process VRAM (`IDXGIAdapter3`), Texture Pool, Draw Calls, Triangles, Shader/PSO counters, True 1% & 0.1% low math.
- **NEW** `TricityWeatherTypes.h` — `ETricityWeatherPreset` (6), `ETricityEnvironmentProfile` (4), `ETricitySurfaceTractionMode` (4), `FTricityWeatherState`, `FTricityTyreFrictionProfile`, `UTricityWeatherPresetDataAsset`, `FTricityReplicatedEnvironmentState` (~28 B).
- **NEW** `TricityEnvironmentSubsystem.{h,cpp}` — Full reusable Environment Director (`UTickableWorldSubsystem`), Mohali solar math, 6 presets, smooth blending, rainwater accumulation/drying, MPC updates, VolumetricCloud tuning, camera-local rain curtains + Niagara rain, non-destructive SportsCar attachment (tyre spray, headlights, fog cones, wet sheen), weather audio, decoupled Chaos wheel traction controller (ResetVehicle-safe!), platform profile switcher, replication helpers, console commands.
- **MODIFIED** `amityhorror.Build.cs` — Added `Niagara`, `PhysicsCore`, Win64 `dxgi.lib`.
- **MODIFIED** `AmityPerfBenchmark.{h,cpp}` — Upgraded HUD & benchmark telemetry (real DXGI VRAM + TexPool, Draw Calls, Tris, unclamped wall-clock ms, True 1%/0.1% lows, `-AmityBenchFpsCap=`).
- **MODIFIED** `AmityGraphicsSettings.cpp` — Fixed UE 5.3 CVar priority (`ECVF_SetByGameSetting` → `ECVF_SetByCode`) so Medium/Low presets actually disable VSM.
- **MODIFIED** `AmityMinimap.{h,cpp}` — Added `bExternalVisibilityLock` so `SetMinimapVisible(false)` stays hidden during clean beauty captures.
- **MODIFIED** `TricityDriveTest.{h,cpp}` — Backward-compatible environment/weather/traction/profile/fps-cap scenario fields, unclamped wall-clock frame stats, per-hitch forensics (`hitch_events[]`), wheel ABS/slip telemetry, post-`Teleport()` traction re-application.

### Configuration & Pre-Change Backups
- **NEW** `Config/DefaultDeviceProfiles.ini` — `Windows_Medium`, `Windows_High`, `Windows_Cinematic`, `Android_Low` profiles.
- **BACKUP** `Saved/TricityBackups/2026-11-25_environmentlab/` — Pre-V0.3 originals of all modified C++/Config files.

### Unreal Assets Created (Isolated Under `/Game/Tricity_UT/Environment/` & `/Game/Tricity_UT/Simulation/`)
- **Map:** `/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab.umap`
- **Materials:** `MPC_TricityEnvironment`, `M_TricitySurface_Weather` (`VS=131, PS=496`), 8 scanned `MI_Env_*` instances (`Asphalt`, `Kerb`, `Pavement`, `Footpath`, `RoadMarking`, `Grass`, `Soil`, `BuildingPlaster`), `MI_TricityVolumetricCloud`, `M_TricityHeadlightCone`, `M_TricityRainCurtain`, `M_TricityTyreSpray`.
- **Presets:** 6 `UTricityWeatherPresetDataAsset` assets (`DA_Weather_ClearSummerDay`, `DA_Weather_DrySummerHaze`, `DA_Weather_OvercastMonsoon`, `DA_Weather_ActiveMonsoonRain`, `DA_Weather_WinterFog`, `DA_Weather_GoldenHourEvening`).
- **FX & Audio:** `NS_TricityRain`, `NS_TricityTyreSpray`, and 5 imported SoundWaves (`SW_TricityRain_Light`, `SW_TricityRain_Heavy`, `SW_TricityWind_Loop`, `SW_TricityThunder_Distant`, `SW_TricityThunder_Close`).

### Automation Scripts (`WorldCompiler/`)
- `env_audit_existing.py` — Headless audit of existing maps, textures, cloud material, and SportsCar wheels.
- `env_generate_audio.py` — Synthesizes placeholder 48 kHz stereo weather WAVs into `WorldCompiler/WorldData/EnvAudio/`.
- `env_run_baseline.py` — Runs Phase 1 unmodified baseline suite (`Tricity_VehicleLab` & `Tricity_Master`) with `.utrace` & `nvidia-smi`.
- `build_environment_lab.py` — Reproducibly builds/rebuilds all Environment Lab assets, compiles & verifies SM6 shaders, and builds `Tricity_EnvironmentLab.umap`.
- `env_run_suite.py` — Runs reproducible `weather_bench`, `profile_bench`, `traction_bench`, and `visual_shots`, merging all completed legs into CSV/JSON reports.

### Saved Verification Evidence (`Saved/TricityCaptures/EnvironmentLab/`)
- `existing_audit.json`
- `Baseline/baseline_metrics.csv`, `Baseline/baseline_summary.json`, `Baseline/vehicle_lab/vehicle_lab.utrace`, `Baseline/master_wp/master_wp.utrace`
- `environment_lab_benchmarks.csv` (28 runs), `environment_lab_report.json`
- `weather_bench/weather_bench.utrace` (275.5 MB), `profile_bench/profile_bench.utrace` (281.6 MB)
- `Screenshots/` — 11 visually verified 1600×900 PNG captures (`S1`..`S10_blend`, `S10_drying`)

---

## 2. Exact Commands to Reproduce or Iterate

> **Machine Rule:** Always pass `-noxgeshadercompile` to `UnrealEditor*.exe` and `-NoXGE -MaxParallelActions=4` to `Build.bat` (Incredibuild XGE stalls on this host, and >4 parallel MSVC compiles exhaust the paging file on PCH).

1. **Rebuild C++:**
   ```powershell
   & "C:\Program Files\Epic Games\UE_5.3\Engine\Build\BatchFiles\Build.bat" amityhorrorEditor Win64 Development -Project="D:\uegame\amityhorror\amityhorror.uproject" -WaitMutex -FromMsBuild -NoXGE -MaxParallelActions=4
   ```
2. **Rebuild Environment Lab Assets & Map (with full D3D12 SM6 shader verification):**
   ```powershell
   Remove-Item -Force -ErrorAction SilentlyContinue "D:\uegame\amityhorror\Content\Tricity_UT\Simulation\Tricity_EnvironmentLab.umap"
   & "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "D:\uegame\amityhorror\amityhorror.uproject" -ExecutePythonScript="D:\uegame\amityhorror\WorldCompiler\build_environment_lab.py" -unattended -nosplash -noxgeshadercompile -abslog="D:\uegame\amityhorror\Saved\TricityCaptures\EnvironmentLab\build_lab_gpu.log"
   ```
3. **Run Full Verification Suite (or individual legs `weather_bench`, `profile_bench`, `traction_bench`, `visual_shots`):**
   ```powershell
   python "D:\uegame\amityhorror\WorldCompiler\env_run_suite.py"
   ```
4. **Interactive Play-Test Inside Unreal:**
   ```powershell
   & "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor.exe" "D:\uegame\amityhorror\amityhorror.uproject" /Game/Tricity_UT/Simulation/Tricity_EnvironmentLab -game -windowed -ResX=1600 -ResY=900 -NoAmityStartMenu -TricityEnvDirector -TricityEnvProfile=WindowsHigh -TricityWeather=ActiveMonsoonRain -noxgeshadercompile
   ```
   Then open console (`~`) and test `tricity.weather WinterFog 4`, `tricity.traction StandingWater`, `tricity.wetness 0.9 0.8`, `tricity.thunder 1`, `tricity.envprofile WindowsMedium`.

---

## 3. Recommended Next Phase (V0.4 Production Rollout)

1. **Promote Lighting & Materials to `Tricity_Master`:** Place a `TricityEnvironmentDirector_Anchor` (tag `TricityEnvironmentDirector`) and `ENV_PostProcessVolume_BoundedExposure` into `Tricity_Master`, relocate `ExponentialHeightFog` from `Z = -6850` to `Z = 0`, and assign the 8 `MI_Env_*` instances inside the WorldCompiler road/landuse builder.
2. **Integrate Multiplayer Replication (in `amityhorror-mp-worktree`):** Add `UPROPERTY(ReplicatedUsing=OnRep_EnvironmentState) FTricityReplicatedEnvironmentState EnvironmentState` to the networked `AGameStateBase`, forwarding `OnRep` directly to `UTricityEnvironmentSubsystem::ApplyReplicatedState()`.
3. **Close Asset Gaps G1, G2, G7:** Swap the 5 synthesized WAVs for real licensed field recordings, author custom GPU-sim `NS_TricityRain` / `NS_TricityTyreSpray`, collect a `-logPSO` bundled PSO cache, and run on-device Android Low profiling.
