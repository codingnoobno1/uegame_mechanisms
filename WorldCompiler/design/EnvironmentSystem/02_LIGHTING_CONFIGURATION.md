# 02 — Lighting Laboratory Configuration & Lumen Cost Comparison

## 1. Isolated Laboratory Setup (`/Game/Tricity_UT/Simulation/Tricity_EnvironmentLab`)

Built cleanly by `WorldCompiler/build_environment_lab.py` without touching `Tricity_Master` or `Tricity_VehicleLab`:
- **Geometry:** Real Sector 82A Mohali `RoadsV2` static meshes across a 640 m × 640 m window (`WINDOW = (-3, 1, -3, 1)`, 79 road layer actors covering `asphalt`, `marking`, `kerb`, `pavement`, `footpath`), 122 footprint-accurate building blocks, 8 landuse grass parcels, 2 roadside soil shoulder corridors, and a 720 m × 720 m grass ground plane.
- **GameMode & Vehicle:** Uses `/Game/Tricity_UT/Simulation/BP_TricityLabGameMode` spawning the unmodified Chaos `SportsCar_Pawn` on the longest straight tertiary corridor (`~175–220 m`).
- **Director Activation:** Contains anchor actor `TricityEnvironmentDirector_Anchor` tagged `TricityEnvironmentDirector`, activating `UTricityEnvironmentSubsystem` automatically only inside this lab (or via `-TricityEnvDirector`).

---

## 2. Physically Calibrated Outdoor Lighting Rig

### 2.1 Solar Astronomy (Mohali / Chandigarh: Latitude `30.7046° N`)
Instead of arbitrary viewport sun rotations, `UTricityEnvironmentSubsystem::ComputeTricitySunRotation(TimeOfDayHours, SolarDeclinationDeg)` calculates true solar elevation $\alpha$ and azimuth $A$ for North India:
$$\sin \alpha = \sin\phi\sin\delta + \cos\phi\cos\delta\cos H, \quad H = (T_{\text{IST}} - 12.0) \times 15^\circ$$
- **Clear Summer Day** (`10:45 IST`, $\delta = +20^\circ$): High crisp ~68° sun casting tight, grounded vehicle and kerb shadows.
- **Winter Fog** (`07:45 IST`, $\delta = -20.5^\circ$): Low eastern morning sun warming the right-hand mist horizon.
- **Golden Hour & Evening** (`16:50 IST`, $\delta = -8^\circ$): Low ~12° western sun casting dramatic long diagonal shadows across the dual carriageway.

### 2.2 Core Lighting Actors & Calibrated Clear-Day Baseline
| Component | Baseline Lab Configuration (`ClearSummerDay`) | Engineering Rationale |
|---|---|---|
| **DirectionalLight** | `Intensity = 11.5 lux` (engine outdoor scale), `UseTemperature = true`, `Temp = 5850 K`, `AtmosphereSunLight = true`, `SourceAngle = 0.54°` (physical solar disc), `ContactShadowLength = 0.08` (screen-space), CSM `22000 cm` / 4 cascades / exp `3.0` | Physically plausible sunlight; `0.08` contact shadow grounds tyres, kerbs, and bumper lips without distant self-shadow artifacts. `bCastCloudShadows = false` avoids unpredictable dark bands over test corridors. |
| **SkyAtmosphere** | `RayleighScatteringScale = 0.0331`, `MieScatteringScale = 0.0042`, `MieAnisotropy = 0.78`, `GroundAlbedo = (112, 108, 98)` (North Indian dusty earth/asphalt bounce) | Physically coupled to `DirectionalLight`; Mie scale ramps up to `0.024` (Dry Summer Haze "Loo") and `0.045` (Winter Fog). |
| **SkyLight** | `Intensity = 1.05`, `LowerHemisphereIsBlack = true`, `LowerHemisphereColor = (0.09, 0.085, 0.072)`, `RealTimeCapture` **off** on Medium/Android (periodic `RecaptureSky()` on preset change) and **on** on High/Cinematic | Subtle warm ground-bounce fill (`0.09`) prevents black-crushed vehicle undersides when Lumen is off; skipping per-frame real-time capture saves ~0.15–0.30 ms on Medium/Android. |
| **VolumetricCloud** | Material `MI_TricityVolumetricCloud` (parent `/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst`), Bottom `4.5–5.0 km`, Height `8.0 km`, dynamic `BaseNoiseExp` (`22 → 3.2`) & `ExtinctionScale` (`0.025 → 0.11`) | Calibrated around Epic's default `ExtinctionScale = 0.05` (preventing blocky over-dense brick clouds seen when exceeding `0.2+`). Ray step budget capped at `48` on Medium, `96` on High, `128` on Cinematic, disabled on Android Low. |
| **ExponentialHeightFog** | Relocated to **`Z = 0.0`** (road plane); Clear `FogDensity = 0.0022`, `HeightFalloff = 0.24`, `StartDistance = 3500 cm`, `MaxOpacity = 0.65`; dual-layer `SecondFogData` for low-lying Winter Fog (`0.036`) & Monsoon mist (`0.008`); Volumetric Fog enabled **only** on High/Cinematic | Fixing `Z = -6850 → 0` makes density directly predictable at road elevation. Dual-layer fog creates realistic valley-mist density near tarmac without blanketing the zenith sky. |
| **PostProcessVolume** | `Unbound = true`, `Priority = 10.0`, `AutoExposureMethod = AEM_Histogram`, bounded EV100 **`[-0.8, +1.8]`** (Clear/Haze), **`[-1.4, +1.0]`** (Overcast/Fog), **`[-1.8, +0.8]`** (Monsoon Rain), `AutoExposureBias = +0.10..+0.25`, `LocalExposure` (`Highlight = 0.82, Shadow = 0.85`), `BloomIntensity = 0.35–0.52` | Eliminates wild exposure pumping while keeping dark wet monsoon asphalt legible and sunny sky highlights unclipped. |

---

## 3. Existing Medium (CSM, No Lumen) vs. Lumen High — Measured Cost Analysis

Every cost below was measured on the identical 175 m route at **1600×900** on the RTX 4060 (`profile_bench` uncapped steady-state + `visual_shots` `profilegpu` dumps):

### 3.1 Steady-State Performance & Memory (`profile_bench`, Uncapped, Zero Instrumentation Stalls)
| Metric | `P1_WinMed_Clear` (CSM + TAA) | `P2_WinHigh_Clear_Lumen` (Lumen + VSM + VolFog + TSR) | Delta (`High - Med`) | `P3_WinCin_Clear_Lumen` (Epic Lumen) |
|---|---:|---:|---:|---:|
| **Average FPS** | **285.8 FPS** | **109.1 FPS** | -176.7 FPS (-61.8%) | **51.7 FPS** |
| **GPU Frame Time (Avg)** | **3.1 ms** | **8.4 ms** | **+5.3 ms (+171%)** | **18.8 ms** |
| **Game Thread (Avg)** | 1.5 ms | 1.9 ms | +0.4 ms | 1.8 ms |
| **Render Thread (Avg)** | 3.4 ms | 8.9 ms | +5.5 ms | 19.1 ms |
| **DXGI Process VRAM** | **744 MB** | **2,007 MB** | **+1,263 MB (+170%)** | **3,652 MB** |
| **Scene Draw Calls** | 206 | 202 | -4 | 206 |

### 3.2 `profilegpu` Pass-by-Pass GPU Cost Attribution (`visual_shots/game.log`)
| GPU Render Pass | `S1_Clear_WinMed` (CSM + TAA) | `S2_Clear_LumenHigh` (Lumen + VSM + VolFog + TSR) | `S5_MonsoonRain_LumenHigh` | `S6_WinterFog_LumenHigh` | Feature Cost Attribution |
|---|---:|---:|---:|---:|---|
| **PrePass + HZB** | 0.21 ms | 0.09 ms | 0.10 ms | 0.10 ms | Baseline geometry depth prepass |
| **BasePass** | 0.53 ms | 0.27 ms | 0.27 ms | 0.27 ms | Scanned `M_TricitySurface_Weather` (496 PS ops; scales cleanly with 90% TSR on High) |
| **ShadowDepths / VSM** | **0.44 ms** (CSM only) | **0.83 ms** (VSM Build 0.21 + Depths 0.62) | 0.67 ms | 0.42 ms | **+0.39 ms** for Virtual Shadow Maps |
| **Lumen GI + Reflections** (`SceneUpdate` + `SceneLighting` + `DiffuseIndirectAndAO`) | **0.00 ms** (SSAO `1.26 ms` + Refl `0.22 ms` = `1.48 ms`) | **2.75 ms** (0.07 + 0.63 + 2.05) | **2.82 ms** (glossy wet refl jumped `0.36 → 0.96 ms`) | **2.68 ms** | **+1.27 ms net** over SSAO/SSR, plus **+0.60 ms** reflection spike on wet puddles |
| **Lights (Direct + Headlights)** | 0.38 ms | 0.51 ms | 0.57 ms | 0.54 ms | Twin non-shadow-casting `USpotLightComponent`s add **+0.06 ms** |
| **Volumetric Fog** | **0.00 ms** (Off) | **1.40 ms** | **1.44 ms** | **1.42 ms** | **+1.40 ms** (`GridPixelSize=8, GridSizeZ=128`) |
| **Volumetric Cloud** | 0.88 ms (48 steps) | 1.01 ms (96 steps) | 0.89 ms | 1.05 ms | **+0.13–0.17 ms** for doubled ray-march quality |
| **SkyAtmosphere + ExpHeightFog** | 0.21 ms | 0.14 ms | 0.12 ms | 0.14 ms | Negligible (<0.22 ms across all presets) |
| **Translucency (Rain/Spray/Cones)** | 0.07 ms | <0.06 ms | **1.38 ms** | <0.06 ms | **+1.31 ms** during active torrential rain + tyre spray |
| **PostProcessing (TAA vs TSR)** | 0.90 ms (TAA) | 3.09 ms (TSR) | 3.39 ms (TSR) | 3.10 ms (TSR) | **+2.19 ms** for High TSR + bloom/local exposure |
| **Total `Scene` GPU** | **5.68 ms** | **11.31 ms** | **13.01 ms** | **11.10 ms** | Well inside 16.67 ms (60 FPS) budget on RTX 4060! |

### 3.3 Recommendation
- **Windows High (Lumen + VSM + VolFog + TSR @ 90% scale)** sustains **98.5–113.2 FPS uncapped** (`8.4–9.7 ms` GPU, **~2.08 GB VRAM**) on RTX 4060 even during heavy Monsoon Rain — comfortably exceeding 60 FPS with >6 ms GPU headroom and delivering dramatic visual gains on wet road reflections, vehicle body reflections, and headlight fog scattering (`S2_ClearSummerDay_LumenHigh_view.png`, `S5_ActiveMonsoonRain_LumenHigh_view.png`, `S6_WinterFog_LumenHigh_view.png`).
- **Windows Medium (CSM + TAA, No Lumen, No VolFog)** runs at **202.8–285.8 FPS uncapped** (`3.1–4.5 ms` GPU, **~0.81 GB VRAM**) and remains the ideal default for lower-tier GPUs or dense future Sector 82A traffic/buildings.
- **Windows Cinematic** (`18.8 ms` GPU, `51.7 FPS`, `3.65 GB VRAM`) should remain opt-in for screenshot/photo mode or RTX 4070+ class hardware.
