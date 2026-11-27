# 01 — Existing Lighting, Performance HUD & Baseline Audit

All findings below were measured directly in Unreal Engine 5.3.2 via `WorldCompiler/env_audit_existing.py` (`Saved/TricityCaptures/EnvironmentLab/existing_audit.json`) and `WorldCompiler/env_run_baseline.py` (`Saved/TricityCaptures/EnvironmentLab/Baseline/`).

---

## 1. Performance HUD Methodology Audit (Explaining Video-Overlay Observations)

Prior to V0.3, the 27-second Medium-preset gameplay recording showed:
- `~59.3–60 FPS`, GPU `3.4–4.7 ms`, GT `1.9–2.2 ms`, RT `2.0–2.5 ms`
- `RAM: ~1.96–1.99 GB`, **`VRAM: 225 MB`**
- **`Hitch count: 18 → 22`**, lowest sampled **`1% low: 39.9 FPS`**

Code inspection of the original `source/amityhorror/AmityPerfBenchmark.cpp` (backed up under `Saved/TricityBackups/2026-11-25_environmentlab/`) identified **four methodology flaws**:

### 1.1 Why VRAM Reported `~225 MB` (Texture Streaming Pool Only, Not Process VRAM)
- The original HUD queried `RHIGetTextureMemoryStats(Stats)` and displayed **`Stats.StreamingMemorySize`** (`~175–225 MB`) under the label `VRAM`.
- That counter tracks **only** UE's streaming texture pool — excluding render targets (G-Buffer, HZB, Shadow Maps / VSM page pool, Lumen Radiance Cache & Surface Cache), vertex/index buffers, Niagara/GPU Scene buffers, and D3D12 driver allocations.
- **Upgrade Implemented (`TricityPerfUtils.h` & `AmityPerfBenchmark.cpp`):** Added Win64 `IDXGIAdapter3::QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL)` alongside `RHIGetTextureMemoryStats`.
- **Measured Discrepancy (RTX 4060, DX12 SM6):**
  - **Medium preset (Baseline):** Texture Pool = `175.2–177.3 MB`, **Actual DXGI Process VRAM = `678.3–702.5 MB`** (3.9× higher), system-wide `nvidia-smi` = `2,861–3,100 MiB`.
  - **High preset (Lumen + VSM + VolFog):** Texture Pool = `252 MB`, **Actual DXGI Process VRAM = `2,071–2,084 MB`** (8.2× higher!).
  - The upgraded HUD now explicitly displays both: `VRAM 2084/7189MB (Tex 252MB)`.

### 1.2 Why `1% Low` Flashed `39.9 FPS` & Was Non-Standard
- Original HUD computed a rolling 180-frame (~3 s at 60 FPS) P99 frame-time (`sorted[floor(0.99 * N)]`), not the industry-standard **true 1% low** (average frame time of the slowest 1% of frames across the entire benchmark run) or **0.1% low**.
- Furthermore, it accumulated clamped `World->GetDeltaSeconds()` (`<= 100 ms`), masking stalls >100 ms.
- **Upgrade Implemented:** Both `AmityPerfBenchmark` and `TricityDriveTest` now record **unclamped wall-clock frame intervals** (`FPlatformTime::Seconds()`) and compute **True 1% Low**, **True 0.1% Low**, and **P99 Low**.

### 1.3 Why Hitch Count Rose `18 → 22` During Gameplay
- `LiveSessionHitches` incremented cumulatively from process boot without separating startup/level-load stalls, shader compilation (`GShaderCompilingManager`), PSO creation, screenshot capture (`FScreenshotRequest` ~160 ms stall), or `profilegpu` (~190 ms stall) from steady-state gameplay.
- In earlier recordings (`run_03`), Unreal's own on-screen warnings `Preparing Shaders (142)` and `Sky Light waiting on Shaders for final capture` confirmed background shader compilation was running during early frames.
- **Upgrade Implemented:** Per-hitch forensic events (`hitch_events[]` in `raw_results.json`) now capture exact timestamp `t`, phase, `wall_ms`, `gpu_ms`, `game_ms`, `render_ms`, `draw_calls`, `shader_jobs`, `pso_remaining`, and `wp_complete`.

### 1.4 Critical UE 5.3 CVar Priority Bug Caught by `profilegpu`!
- During Phase 1 baseline `profilegpu` on `Base_VehicleLab_Med_Cap60`, we discovered **`FVirtualShadowMapArray::BuildPageAllocation` (0.31 ms) and VSM `ShadowDepths` (0.48 ms) were STILL RUNNING on the Medium preset!**
- **Root Cause:** `Config/DefaultEngine.ini` sets `r.Shadow.Virtual.Enable=1` at priority **`ECVF_SetByProjectSetting`**. The original `AmityGraphicsSettings.cpp` applied user presets using **`ECVF_SetByGameSetting`**, which UE 5.3 **silently ignores** whenever a higher-priority `ProjectSetting` exists (`LogConsoleManager: Warning: Setting the console variable 'r.Shadow.Virtual.Enable' with 'SetByGameSetting' was ignored as it is lower priority than the previous 'SetByProjectSetting'`).
- **Fix Applied (`source/amityhorror/AmityGraphicsSettings.cpp`):** Changed `ApplyConfig()` CVar writes to **`ECVF_SetByCode`**.
- **Verified Impact:** Immediately disabled VSM on `WindowsMedium` (zero `FVirtualShadowMapArray` passes in `S1_Clear_WinMed` `profilegpu`), dropping steady-state uncapped Medium GPU time to **3.1–3.2 ms**!

---

## 2. Existing Map Lighting Audit (`Tricity_VehicleLab` & `Tricity_Master`)

Automated inspection (`WorldCompiler/env_audit_existing.py`) audited every lighting and atmospheric actor in both existing maps:

| Actor / Property | `Tricity_VehicleLab` (Existing) | `Tricity_Master` (Existing) | Audit Verdict / Defect |
|---|---|---|---|
| **DirectionalLight** | Pitch `-49.5°`, Yaw `112.4°`; Intensity **`6.0`**; Temp `6500 K`; `ContactShadowLength = 0.0`; `CastCloudShadows = false`; CSM `20000 cm` / 4 cascades | Pitch **`-16.3°`**, Yaw `112.4°`; Intensity **`6.0`**; Temp `6500 K`; `ContactShadowLength = 0.0`; `CastCloudShadows = false` | Under-lit (`6.0 lux` instead of physically plausible `10–12` midday); zero contact shadows causing floating tyres/kerbs; `Tricity_Master` stuck at low 16° pitch with cool 6500 K noon colour temperature. |
| **SkyLight** | `Intensity = 1.0`, `RealTimeCapture = true`, `LowerHemisphereIsBlack = true`, **`LowerHemisphereColor = (0,0,0)`** | Identical (`RealTimeCapture = true`, `LowerHemisphereColor = (0,0,0)`) | Real-time cubemap capture runs even on Medium; pure-black lower hemisphere creates unnaturally crushed dark shadows under vehicle chassis & wheel arches when Lumen GI is off. |
| **SkyAtmosphere** | UE default Rayleigh `0.0331`, Mie `0.0040`, GroundAlbedo `(170,170,170)` | Identical | Functional physical base, but completely static (no dust/haze/monsoon/golden-hour modulation). |
| **VolumetricCloud** | `m_SimpleVolumetricCloud_Inst`, Bottom `5 km`, Height `10 km` | Identical | Static default cloud cover; consumed **`1.09–1.21 ms` (17.8–19.6% of total GPU frame)** on baseline Medium! |
| **ExponentialHeightFog** | Located at **`Z = -6850 cm`** (68.5 m underground!), `FogDensity = 0.0436`, `StartDistance = 0`, `VolumetricFog = false` | Identical (`Z = -6850 cm`, `FogDensity = 0.0436`) | Leftover UE OpenWorld template offset puts fog origin 68.5 m below the road plane (`Z = 0`), making density/height-falloff tuning unintuitive and inconsistent. |
| **PostProcessVolume** | **NONE** | **NONE** | **Critical defect:** Auto-exposure was completely unbounded (UE default EV100 `-10..+20`), causing severe brightness pumping between bright sky, dark shadows, and wet surfaces. |

---

## 3. Phase 1 Baseline Profiling Summary (Unmodified Maps)

Measured on unmodified `/Game/Tricity_UT/Simulation/Tricity_VehicleLab` and `/Game/Tricity_UT/MasterWorld/Tricity_Master` at **1920×1080** (`Medium`, 85% resolution scale, before Environment Lab changes, with `-LogCmds="LogTemp Warning,LogBlueprintUserMessages Warning"` and Unreal Insights `.utrace` enabled):

| Scenario | FPS Cap | Avg FPS | 1% Low | 0.1% Low | Avg GPU ms | Avg GT ms | Avg RT ms | DXGI VRAM | Tex Pool | Process RAM | WP Incomplete Frames | Hitches (>33 ms) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `Base_VehicleLab_Med_Cap60` | 60 | 59.18 | 25.27* | 5.50* | 5.30 | 3.70 | 1.36 | 678.3 MB | 175.2 MB | 1,748.8 MB | 0 | 3* (0 gameplay) |
| `Base_VehicleLab_Med_Uncapped` | 0 | 178.74 | 59.27* | 14.37* | 3.71 | 3.85 | 1.31 | 682.2 MB | 175.2 MB | 1,841.4 MB | 0 | 2* (0 gameplay) |
| `Base_MasterWP_Med_Cap60` | 60 | 59.77 | 40.66* | 12.66* | 5.15 | 4.62 | 1.37 | 698.8 MB | 177.3 MB | 2,122.8 MB | 133 | 3* (0 WP hitches) |
| `Base_MasterWP_Med_Uncapped` | 0 | 151.89 | 56.24* | 19.71* | 3.97 | 4.70 | 1.49 | 702.5 MB | 177.3 MB | 1,967.9 MB | 167 | 2* (0 WP hitches) |

*\*Note on Baseline Hitches:* Forensic inspection of `Baseline/*/raw_results.json` proved that **100% of the 2–3 hitches (>33 ms)** in every Phase 1 baseline run occurred at the exact timestamps of our own mid-run `RequestScreenshot` (`t = 7.17 s`, ~160 ms) and `profilegpu` (`t = 8.02 s / 8.26 s`, ~190 ms). **Zero gameplay hitches and zero World Partition streaming hitches** occurred on `Tricity_Master` even across 133–167 active WP cell-streaming frames (`WPIncompleteFrames`). Consequently, all Phase 6/7 Environment Lab benchmark legs (`weather_bench`, `profile_bench`, `traction_bench`) strictly exclude mid-run screenshots and `profilegpu`, isolating those into `visual_shots`.

### Phase 1 Artifacts Saved
- `Saved/TricityCaptures/EnvironmentLab/existing_audit.json`
- `Saved/TricityCaptures/EnvironmentLab/Baseline/baseline_metrics.csv`
- `Saved/TricityCaptures/EnvironmentLab/Baseline/baseline_summary.json`
- `Saved/TricityCaptures/EnvironmentLab/Baseline/vehicle_lab/vehicle_lab.utrace` (69.2 MB)
- `Saved/TricityCaptures/EnvironmentLab/Baseline/master_wp/master_wp.utrace` (220.7 MB)
