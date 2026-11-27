# 06 — Platform Scalability Profiles (Windows & Future Android Low)

## 1. Profile Architecture

Platform profiles are implemented across two synchronized layers:
1. **Runtime C++ Switcher:** `UTricityEnvironmentSubsystem::ApplyEnvironmentProfile(ETricityEnvironmentProfile)` (console command `tricity.envprofile <Name>`, CLI `-TricityEnvProfile=<Name>`), integrating with `UAmityGraphicsSettingsSubsystem` via `ECVF_SetByCode`.
2. **Cooked Device Profile Defaults:** `Config/DefaultDeviceProfiles.ini` defines `Windows_Medium`, `Windows_High`, `Windows_Cinematic`, and `Android_Low` (inheriting `Android`) so packaged builds inherit clean defaults automatically.

---

## 2. Feature & CVar Matrix

| Rendering Feature / CVar | `AndroidLow` (Mobile ES3.1 / Vulkan) | `WindowsMedium` (Default PC) | `WindowsHigh` (Recommended RTX PC) | `WindowsCinematic` (Hero / Capture) |
|---|---|---|---|---|
| **GI (`r.DynamicGlobalIlluminationMethod`)** | **0 (None — SkyLight only)** | **0 (None — SkyLight + SSAO)** | **1 (Lumen GI)** | **1 (Lumen GI Epic)** |
| **Reflections (`r.ReflectionMethod`)** | **0 (None / SkyLight specular)** | **2 (SSR)** | **1 (Lumen Reflections)** | **1 (Lumen Reflections)** |
| **Shadows (`r.Shadow.Virtual.Enable`)** | **0 (CSM, `sg.ShadowQuality=0`, `DistanceScale=0.45`)** | **0 (CSM, `sg.ShadowQuality=2`)** | **1 (Virtual Shadow Maps)** | **1 (Virtual Shadow Maps Epic)** |
| **Contact Shadows (`r.ContactShadows`)** | **0 (Off)** | **1 (On)** | **1 (On)** | **1 (On)** |
| **Volumetric Clouds (`r.VolumetricCloud`)** | **0 (Off — SkyAtmosphere only)** | **1 (On, 48 ray steps)** | **1 (On, 96 ray steps)** | **1 (On, 128 ray steps)** |
| **Volumetric Fog (`r.VolumetricFog`)** | **0 (Off — ExpHeightFog only)** | **0 (Off — ExpHeightFog only)** | **1 (On, `GridPixelSize=8, Z=128`, 80 m)** | **1 (On, `GridPixelSize=4, Z=128`, 120 m)** |
| **SkyLight Real-Time Capture** | **Off** (event recapture only) | **Off** (event recapture only) | **On** | **On** |
| **Anti-Aliasing & Screen %** | FXAA (`r.AntiAliasingMethod=1`), `75%` | TAA (`2`), `100%` | TSR (`4`), `90%` | TSR (`4`), `100%` |
| **Rain & Spray FX** | Single rain curtain shell; Niagara rain disabled; Tyre spray `0.25×`; Ripples bypassed (`MPC.RainIntensity=0`) | Dual rain curtains; Niagara rain `0.65×`; Full spray | Dual rain curtains; Niagara rain `1.0×`; Full spray + VolFog headlights | Full rain + spray + Epic VolFog + Epic Lumen |
| **Headlight Fog Interaction** | `M_TricityHeadlightCone` additive beams + non-shadow spotlights (zero VolFog cost!) | `M_TricityHeadlightCone` + spotlights | Spotlights (`VolumetricScattering`) + subtle additive cones | High-res Volumetric Fog shafts + cones |
| **Shader Compatibility** | 100% native nodes (SM6 + Mobile ES3.1 safe) | D3D12 SM6 | D3D12 SM6 | D3D12 SM6 |

---

## 3. Measured Performance Across All Four Profiles (`profile_bench`, RTX 4060, 1600×900, Uncapped)

| Profile & Weather | Avg FPS | True 1% Low | True 0.1% Low | Avg GPU ms | Avg GT ms | Avg RT ms | Draw Calls | Triangles | DXGI VRAM | Hitches (>33 ms) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **`P4_AndroidLow_Clear`** | **476.7** | 250.9 | 223.4 | **1.0 ms** | 1.4 ms | 1.8 ms | 160 | 156K | 1,577 MB* | **0** |
| **`P7_AndroidLow_MonsoonRain`** | **427.9** | 244.4 | 211.9 | **1.7 ms** | 1.5 ms | 2.1 ms | 177 | 159K | 1,355 MB* | **0** |
| **`P1_WinMed_Clear`** | **285.8** | 204.8 | 187.2 | **3.1 ms** | 1.5 ms | 3.4 ms | 206 | 354K | **744 MB** | **0** |
| **`P2_WinHigh_Clear_Lumen`** | **109.1** | 24.8† | 6.7† | **8.4 ms** | 1.9 ms | 8.9 ms | 202 | 214K | **2,007 MB** | 7† (1st-time PSO) |
| **`P5_WinHigh_MonsoonRain`** | **98.5** | **82.3** | **72.5** | **9.7 ms** | 1.8 ms | 10.0 ms | 218 | 218K | **2,081 MB** | **0** |
| **`P6_WinHigh_WinterFog`** | **113.2** | **94.6** | **90.2** | **8.4 ms** | 1.7 ms | 8.7 ms | 212 | 217K | **2,083 MB** | **0** |
| **`P3_WinCin_Clear_Lumen`** | **51.7** | **47.0** | **39.4** | **18.8 ms** | 1.8 ms | 19.1 ms | 206 | 214K | **3,652 MB** | **0** |

*\*Note on `AndroidLow` VRAM inside `profile_bench`:* `P4` ran immediately after `P3_WinCin_Clear_Lumen` (`3,652 MB`) in the same D3D12 process; DX12 pooled allocator retained freed Lumen/VSM heap pages (~600 MB) and released another ~220 MB by `P7` (`1,355 MB`). Booting fresh in `AndroidLow` on mobile (`r.Mobile.MaxTextureSize=1024`, zero Lumen/VSM/VolCloud/VolFog allocations) avoids creating those heaps entirely.
*†Note on `P2` Hitches:* Traced to a single 0.64 s Render-Thread PSO warmup burst upon enabling Lumen + VSM for the first time in the process; `P3`, `P5`, and `P6` immediately afterward ran with **zero hitches** (`1% low = 82.3–94.6 FPS`).

---

## 4. Android Low Readiness Assessment
- **Zero Expensive Volumetrics or RT/Lumen:** Confirmed visually in `S8_AndroidLow_Clear_view.png` and via CVar audit (`r.DynamicGlobalIlluminationMethod=0`, `r.Shadow.Virtual.Enable=0`, `r.VolumetricCloud=0`, `r.VolumetricFog=0`).
- **Desktop Proxy Cost:** `1.0 ms` clear / `1.7 ms` monsoon rain on RTX 4060 (`160–177` draw calls, `156K–159K` triangles) provides a strong headroom ratio (>15× margin on desktop GPU) for mid-range Snapdragon Adreno / ARM Mali 30 FPS mobile targets once textures are cooked with `MaxTextureSize=1024` / ASTC compression in `DefaultDeviceProfiles.ini`.
- **Remaining Android Verification Step:** Desktop simulation validates CVar scaling, draw-call count, and shader graph safety, but **actual on-device Android APK profiling** (thermal throttling, Adreno/Mali bandwidth, mobile forward vs deferred renderer) remains required before claiming mobile certification (documented in `08_ASSET_GAP_REPORT.md` & `09_CONTINUATION_STATE.md`).
