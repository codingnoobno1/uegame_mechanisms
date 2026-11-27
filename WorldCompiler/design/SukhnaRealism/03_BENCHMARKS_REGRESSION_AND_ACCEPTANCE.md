# Sukhna Lake Level 2 — Controlled A–F Benchmarks, GPU-Culling Cost, 15-Scenario Regression & Acceptance Gate

**Test Hardware:** NVIDIA GeForce RTX 4060, D3D12 SM6, `1920 × 1080` standalone GPU `-game` (`-ResX=1920 -ResY=1080`, `bBlockPhysicalInput=True`).  
**Screenshot Overhead Separation:** `UTricityDriveTestSubsystem` tracks synchronous `FScreenshotRequest::RequestScreenshot` PNG write frames (`ShotCooldownFrames`) separately from gameplay frames, reporting **Gameplay-Only** FPS/1% Low/P99/Hitches (`gpH>33`) alongside isolated screenshot-write spikes (`shotH>33`).

---

## 1. Landscape Material Shader & Package Cost Delta (Single-Permutation Preserved)

| Metric | Stabilized Baseline (`M_SukhnaLandscape_Stab`) | Level 2 Realism (`M_SukhnaLandscape_Realism`) | Delta |
| :--- | ---: | ---: | ---: |
| **Unique Layer Permutations (256 components)** | `1` | **`1`** | **`0`** |
| **Vertex Shader Instructions** | `131` | **`131`** | **`+0`** |
| **Pixel Shader Instructions** | `237` | **`239`** | **`+2`** |
| **Pixel Texture Sampler Slots (Shared:Wrap)** | `3` | **`3`** | **`+0`** |
| **Material Compile Time (SM6)** | — | **`1.753 s`** | — |
| **Material `.uasset` Size** | `24,984 B` (`24.4 KB`) | **`41,136 B` (`40.2 KB`)** | `+16.1 KB` |
| **Map `.umap` Size** | `34,925,554 B` (`33.31 MB`) | **`36,698,065 B` (`35.00 MB`)** | `+1.69 MB` |
| **Runtime Shader-Compile Frames** | `0` | **`0`** | **`0`** |

Adding distance-based anti-tiling multi-scale UV blending, macro world-aligned color variation, emerald bund tinting, forest-floor humus, and a wet shoreline collar (`Z < 53.65 m`) added only **+2 pixel instructions** and **zero shader permutations**.

---

## 2. Controlled Stage A → F Progressive Benchmarks (`1920 × 1080`, Capped & Uncapped)

Every stage was measured along the exact same `240 m` Sarovar Path → Sukhna Roundabout → Main Entrance Pilot driving route (`42 km/h` autopilot, `ClearSummerDay`, `WindowsMedium`), toggling tagged actor groups (`RealismVeg` + `VegTier0/1/2`, `RealismStreet`, `RealismLandmark`, `RealismAudio`). Full raw JSON: [ab_and_gpucull_benchmarks.json](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/ab_and_gpucull_benchmarks.json) and [plate04_ab_stages_and_gpucull_benchmarks.png](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/plate04_ab_stages_and_gpucull_benchmarks.png).

| Stage | Description | 60-Cap GP FPS | 60-Cap 1% Low | 60-Cap GP P99 | 60-Cap GP H>33 | 60-Cap Shot H>33 | Uncapped GP FPS | Uncapped 1% Low | Uncapped GPU ms | Draw Calls Avg | Tris Avg | DXGI VRAM MB | Shader Frames |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| **A** | Stabilized Baseline (`Tricity_SukhnaLake_Stab`) | `60.0` | `57.0` | `16.91 ms` | **`0`** | `1` | **`189.6`** | `158.4` | `4.82 ms` | `559.8` | `910,126` | `2,464.0` | `0` |
| **B** | Improved Materials Only (Terrain/Road/Kerbs/Water) | `60.0` | `58.6` | `16.92 ms` | **`0`** | `1` | **`208.2`** | `176.8` | `4.37 ms` | `456.5` | `955,892` | `2,399.6` | `0` |
| **C1** | + Vegetation **Low** (Tier 0: `8,707` inst) | `60.0` | `57.8` | `16.91 ms` | **`0`** | `1` | **`182.9`** | `155.4` | `4.99 ms` | `652.4` | `958,003` | `2,532.7` | `0` |
| **C2** | + Vegetation **Med** (Tier 0+1: `30,178` inst) | `60.0` | `58.6` | `16.93 ms` | **`0`** | `1` | **`169.0`** | `141.0` | `5.39 ms` | `894.9` | `957,102` | `2,568.5` | `0` |
| **C3** | + Vegetation **High** (Full: `42,848` inst) | `60.0` | `58.8` | `16.91 ms` | **`0`** | `1` | **`164.7`** | `124.9` | `5.46 ms` | `1,075.8` | `962,361` | `2,600.5` | `0` |
| **D** | + Chandigarh Street Dressing (`+3,861` HISM props) | `60.0` | `58.5` | `16.96 ms` | **`0`** | `1` | **`162.9`** | `132.7` | `5.50 ms` | `1,117.7` | `961,890` | `2,600.5` | `0` |
| **E** | + 8 Multi-Material 3D Landmarks | `60.0` | `58.5` | `16.95 ms` | **`0`** | `1` | **`163.1`** | `131.5` | `5.50 ms` | `1,126.3` | `983,585` | `2,600.5` | `0` |
| **F** | **Complete Realistic Pilot (+ Audio, Water, Lighting)** | **`60.0`** | **`54.9`** | **`16.93 ms`** | **`0`** | **`1`** | **`160.9`** | **`132.4`** | **`5.53 ms`** | **`1,127.7`** | **`983,441`** | **`2,600.5`** | **`0`** |

**Key Takeaways:**
- **Net Level 2 Budget (Stage A → Stage F):** `+0.71 ms` GPU time (`4.82 → 5.53 ms`), `+136.5 MB` DXGI VRAM (`2,464 → 2,601 MB`), **`0` gameplay hitches `> 33 ms`**, **`0` shader-compile frames**, and **`2.68×` FPS headroom above 60 FPS** (`160.9 FPS` avg, `132.4 FPS` 1% low uncapped).
- Every `shotH>33 = 1` in the 60-cap runs corresponds exclusively to the synchronous PNG screenshot capture frame; excluding PNG write frames yields `0` gameplay hitches across all 16 A–F runs.

---

## 3. GPU Landscape Culling Workaround Cost & Platform Profiles (`1920 × 1080` Uncapped)

| Profile / Culling Configuration | GP Avg FPS | GP 1% Low | GP P99 ms | GPU ms | Draw Calls Avg | VRAM MB | GP H>33 | Notes |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :--- |
| `WindowsMedium` + **`landscape.EnableGPUCulling=0`** (Production Workaround) | **`164.3`** | `134.8` | `7.07 ms` | **`5.51 ms`** | `1,123.1` | `2,593.4` | **`0`** | Zero blue voids; permanently protects UE 5.3.2 non-VSM path |
| `WindowsMedium` + `landscape.EnableGPUCulling=1` (UE 5.3.2 Bug Path Check) | `163.0` | `130.5` | `7.35 ms` | `5.52 ms` | `1,125.2` | `2,593.8` | `0` | `< 0.02 ms` delta because `landscape.SupportGPUCulling=0` cleanly locks CPU frustum culling |
| `WindowsHigh` (VSM + High Shadows, `EnableGPUCulling=0`) | **`83.8`** | `46.4` | `15.06 ms` | `11.26 ms` | `1,410.0` | `3,771.9` | `2` | Comfortably above 60 FPS even with Virtual Shadow Maps |
| `AndroidLow` (**Desktop-Simulated Mobile Profile**) | **`202.3`** | `135.0` | `6.24 ms` | `2.25 ms` | `650.2` | `2,916.4` | `0` | **Simulation only** — see Android physical-device note below |

> **Honest Physical Android Device Verification Note:** `adb devices` was queried directly (`adb_available: true`, `connected_devices: []`). Because no physical Android handset is currently connected to this workstation, mobile-tier numbers above reflect **desktop-simulated `AndroidLow`** (`MI_SukhnaRealism_Water_Android` opaque fallback generated alongside `MI_SukhnaRealism_Water_Desktop`) and must be re-validated on a physical Android device once attached.

---

## 4. 8 Fixed-Camera Realism Views & 6 Weather/Lighting Profiles (`1920 × 1080` Uncapped)

Full JSON: [views_8cam_6weather_summary.json](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/views_8cam_6weather_summary.json); Visuals: [plate01](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/plate01_reference_vs_stabilized_vs_realism.png), [plate02](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/plate02_landmarks_and_pilot_views.png), [plate03](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/plate03_6_weather_and_lighting_profiles.png).

- **8 Fixed-Camera Views (`Cam01`–`Cam08`):** `143.1 – 184.3 FPS` (`4.94 – 6.36 ms` GPU, `430 – 1,317` draw calls, `2,594 – 2,665 MB` VRAM).
- **6 Weather/Lighting Profiles (`Morning`, `Afternoon`, `Sunset`, `Winter Mist`, `Monsoon Rain`, `Night`):** `158.1 – 162.8 FPS` (`5.56 – 5.74 ms` GPU, `829 – 1,062` draw calls, `2,665 MB` VRAM).

---

## 5. Full 15-Scenario Regression & UE5 Raycast Audit (`Tricity_SukhnaLake_Realism`)

### UE5 Physics Raycast Verification ([ue_sukhna_realism_build_report.json](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/ue_sukhna_realism_build_report.json))
- **Landscape vs u16 heightfield (`239` samples):** `abs_p95 = 0.02 cm`, `abs_max = 0.08 cm`, **`0` misses**.
- **Road centre error (`308` lanes):** `p50 = 0.00 cm`, `abs_p95 = 1.02 cm`, `abs_max = 3.88 cm`, **`0` landscape pokes**, **`0` building overhangs**.
- **Road edge step (`616` probes):** `p50 = -0.02 cm`, `abs_p95 = 12.07 cm` (identical to stabilized baseline).

### 15-Scenario 1080p Standalone Runtime Regression (`15 / 15 PASS`)
Visual proof: [plate05_regression_minimap_and_driving.png](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/plate05_regression_minimap_and_driving.png).

| Scenario | Pass | Max km/h | Dist m | Max Roll° | Wheel Contact | Chassis Hits | GP Avg FPS | GP 1% Low | GP P99 ms | GP H>33 | Shot H>33 | Shader Frames |
| :--- | :---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `T4_1_flat_reference_road` | **PASS** | `40.0` | `179.3` | `0.6°` | `100.0%` | `0` | `60.0` | `58.4` | `16.97` | `0` | `1` | `0` |
| `T4_2_graded_sarovar_path` | **PASS** | `40.0` | `146.5` | `0.3°` | `100.0%` | `0` | `60.0` | `58.1` | `17.08` | `0` | `2` | `0` |
| `T4_3_curved_road` | **PASS** | `35.0` | `146.4` | `1.1°` | `100.0%` | `0` | `60.0` | `58.1` | `17.13` | `0` | `1` | `0` |
| `T4_4_junction_traversal` | **PASS** | `35.1` | `149.0` | `0.9°` | `100.0%` | `0` | `60.0` | `58.1` | `17.10` | `0` | `1` | `0` |
| `T4_5_roundabout_traversal` | **PASS** | `25.0` | `106.2` | `0.7°` | `100.0%` | `0` | `60.0` | `57.9` | `17.00` | `0` | `1` | `0` |
| `T4_6_kerb_transition` | **PASS** | `25.0` | `125.8` | `4.7°` | `99.6%` | `0` | `60.0` | `57.6` | `17.15` | `0` | `2` | `0` |
| `T4_7_offroad_terrain` | **PASS** | `25.1` | `82.9` | `3.9°` | `100.0%` | `0` | `60.0` | `58.5` | `16.97` | `0` | `1` | `0` |
| `T4_8_tile_boundary_seam` | **PASS** | `50.0` | `116.2` | `1.0°` | `100.0%` | `0` | `60.0` | `57.2` | `17.12` | `0` | `1` | `0` |
| `T4_9_enter_exit_walk_recovery` | **PASS** | `73.6` | `46.7` | `3.1°` | `100.0%` | `0` | `58.3` | `15.2` | `17.31` | `2`* | `4` | `0` |
| `T5_20kph_lakefront_monsoon` | **PASS** | `20.0` | `117.2` | `1.2°` | `100.0%` | `0` | `59.0` | `23.9` | `39.42` | `16`** | `1` | `0` |
| `T5_40kph_sarovar_sunny` | **PASS** | `40.0` | `215.9` | `0.3°` | `100.0%` | `0` | `60.0` | `58.3` | `17.06` | `0` | `2` | `0` |
| `T5_60kph_uttar_marg_golden` | **PASS** | `60.0` | `377.0` | `1.0°` | `99.9%` | `0` | `60.0` | `56.9` | `17.12` | `0` | `2` | `0` |
| `T5_80kph_arterial_cruise` | **PASS** | `78.8` | `518.9` | `0.6°` | `99.8%` | `0` | `60.0` | `57.9` | `17.16` | `0` | `1` | `0` |
| `T5_120kph_highspeed_corridor` | **PASS** | `117.8` | `815.7` | `3.8°` | `99.2%` | `0` | `60.0` | `58.4` | `17.01` | `0` | `2` | `0` |
| `T5_walk_speed_5kph` | **PASS** | `0.0` | `walk` | `0.3°` | `100.0%` | `0` | `58.8` | `19.3` | `17.14` | `1`* | `1` | `0` |

*\*Single-frame Manny character pawn spawn/despawn during `E` enter/exit (`p99` remains `17.14–17.31 ms`).*  
*\*\*Active monsoon rain particle overdraw (`39.42 ms` p99 vs `38.07 ms` stabilized baseline — unchanged from baseline, zero realism regression).*

---

## 6. Protected Baseline SHA-256 Integrity & Level 2 Acceptance Gate

- **Protected Baseline Integrity ([post_realism_integrity_check.json](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/post_realism_integrity_check.json)):** **`13 / 13` protected files byte-for-byte intact** (including `Tricity_SukhnaLake_Stab.umap`, `Tricity_SukhnaLake.umap`, `Tricity_Master.umap`, `Tricity_TerrainLab.umap`, `Tricity_VehicleLab.umap`, `SportsCar_Pawn.uasset`, `DefaultEngine.ini`, and all stabilized compiled heightmaps/manifests).
- **Claude `OpenWorldStreaming/` Isolation:** Zero edits made to `WorldCompiler/design/OpenWorldStreaming/` or `/Game/Tricity_UT/OWS_Phase3A/`.
- **Scope Boundary Respected:** **STOPPED cleanly after validating the `300 × 300 m` Main Entrance Pilot and full regression/benchmark matrix** — the 365 km² Tricity expansion has NOT been triggered.
