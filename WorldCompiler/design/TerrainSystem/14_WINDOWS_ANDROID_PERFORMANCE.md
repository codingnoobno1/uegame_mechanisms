# 14 · Windows & Android Performance Budgets and Scalability Strategy

> **Measurement Discipline Notice:** Per project engineering rules, **no performance improvement or exact runtime frame time is claimed as achieved until measured** on target hardware via Unreal Insights, `AmityPerfBenchmark`, and `TricityDriveTest`. All numerical budgets below are **design target budgets (UNMEASURED)** used to guide asset authoring, LOD tiers, and shader complexity limits before M6 benchmarking.

---

## 1. Alignment With Existing Project Device Profiles (`Config/DefaultDeviceProfiles.ini`)

Direct audit of `Config/DefaultDeviceProfiles.ini` (`114` lines) and `TricityEnvironmentSubsystem.cpp:1076–1222` confirmed four active profiles already governing `amityhorror`:

| Profile | Renderer / Lighting (Verified Active in Project) | Texture Pool (`r.Streaming.PoolSize`) | Foliage Scalability (`sg.FoliageQuality`) | Resolution Scale |
|---|---|---:|---:|---:|
| **`Windows_Cinematic`** | DX12 SM6, Lumen GI + Reflections, VSM (`4096` pages), VolFog (`Grid=4`), VolClouds (`160` steps), TSR | `4,608 MB` | `3` (Epic) | `100%` |
| **`Windows_High`** | DX12 SM6, Lumen GI + Reflections (SW RT), VSM (`2048` pages), VolFog (`Grid=8`), VolClouds (`96` steps), TSR | `3,584 MB` | `2` (High) | `90%` |
| **`Windows_Medium`** | DX12 SM6, No Lumen (`GI=0`), SSR (`ReflectionMethod=2`), CSM (`VSM=0`), No VolFog, VolClouds (`48` steps), TAA | `3,072 MB` | `1` (Medium) | `100%` |
| **`Android_Low`** | Mobile Forward (`r.Mobile.ShadingPath=0`), `MobileHDR=1`, No Lumen, No VSM, No VolFog, No VolClouds, No ContactShadows, FXAA, `Niagara=0` | **`512 MB`** | **`0` (Low)** | **`75%`** (`MobileContentScaleFactor=0.75`) |

---

## 2. Terrain, Water & Vegetation Scalability Matrix (Design Targets — Unmeasured)

| Subsystem Parameter | `Windows_Cinematic` | `Windows_High` | `Windows_Medium` | `Android_Low` (Vulkan / ES3.1) |
|---|---|---|---|---|
| **Target Frame Rate (Goal)** | `30–60 FPS` @ 1080p–1440p | `60 FPS` @ 1080p (RTX 4060 baseline) | `60 FPS` @ 1080p | `30 FPS` sustained (thermal-safe w/ ADPF) |
| **Landscape Material Path** | `M_TricityLandscape_Master` + RVT (`4K` pages) + Triplanar Rock + Puddle Ripples | `M_TricityLandscape_Master` + RVT (`2K` pages) + Triplanar Rock + Puddle Ripples | `M_TricityLandscape_Master` (Direct 4-layer cap, no triplanar, simplified ripples) | **Mobile `FeatureLevelSwitch` (`ES3_1`):** Direct 4-layer cap, `<= 10` texture samplers total, **NO RVT**, **NO triplanar**, **NO rain ripples**, vertex-baked macro tint |
| **Landscape LOD (`LOD0ScreenSize` / `LODDistribution`)** | `0.5` / `1.25` | `0.5` / `1.5` | `0.35` / `2.0` | `0.25` / `2.5`, `MaxLODLevel = 1` (skips LOD0 on distant proxies), `ExportLOD` simplified HLOD |
| **Landscape Texture Max Size (Cooked)** | `2048 × 2048` (cap all 8K Megascans!) | `2048 × 2048` | `1024 × 1024` | **`512 × 512`–`1024 × 1024`** (ASTC 6×6 / 8×8) |
| **Terrain Streaming Range (`TerrainGrid`)** | `1,024 m` | `768 m` | `512 m` | `384 m` |
| **Water Shader** | `M_TricityWater_SLW` (Single Layer Water + Depth/SDF texture + Lumen reflections + foam + rain ripples) | `M_TricityWater_SLW` (Lumen/SSR + foam + rain ripples) | `M_TricityWater_SLW` (SSR + cubemap, simplified foam) | **`M_TricityWater_Mobile`** (Default Lit **opaque**, vertex-baked depth colour, 1 panned normal, static cubemap + Fresnel, **NO refraction, NO underwater post-process, NO Gerstner WPO**) |
| **Trees (`HISM`)** | Full canopy LOD0–4 + WPO wind (`<= 100 m`), cull `800 m` (HLOD beyond) | Full LOD0–4 + WPO wind (`<= 80 m`), cull `650 m` | Non-Nanite LOD1–4 + WPO (`<= 50 m`), cull `450 m` | **Non-Nanite ONLY** (`<= 4,500` tris LOD0; **NO `EuropeanBeech` 439k/8K!**), **NO WPO wind**, billboard LOD at `50 m`, cull `180 m`, shadow off `> 50 m` |
| **Shrubs & Reeds (`HISM`)** | Cull `200 m`, shadow `<= 80 m` | Cull `160 m`, shadow `<= 60 m` | Cull `110 m`, shadow `<= 35 m` | Cull `55 m`, **CastShadow = False**, **NO WPO** |
| **Grass (`LandscapeGrassType`)** | `DensityScale = 1.0`, cull `100 m` | `DensityScale = 0.85`, cull `80 m` | `DensityScale = 0.55`, cull `55 m` | **`DensityScale = 0.25` (or `0.0` at `sg.FoliageQuality=0`)**, cull `25–30 m`, **NO shadows, NO WPO** |
| **Vegetation & Terrain Memory Target (Resident)** | `<= 1.2 GB` VRAM/RAM | `<= 800 MB` | `<= 550 MB` | **`<= 160 MB`** (strictly inside `512 MB` total pool!) |

---

## 3. Critical Platform Traps & Mitigations (UE 5.3.2 Verified)

1. **8K Megascans VRAM Trap (Verified in Audit):** `/Game/Megascans` contains **`370` textures at `8K+`** (`41.43 GB` on disk). Even a handful of accidentally referenced 8K textures will instantly overflow `Android_Low`'s `512 MB` streaming pool and cause blurry mips on Windows RTX 4060 (`8 GB` VRAM).
   - **Rule:** Never reference `/Game/Megascans/Surfaces/Icelandic_*` (all 8K) or raw `EuropeanBeech` 8K textures without setting `Maximum Texture Size = 2048` (Windows) and `MaxLODSize = 1024` / `512` in `Android_Low` Texture LOD Groups!
2. **Nanite Unavailability on Android in UE 5.3.2:** `EuropeanBeech` (`34/34` meshes) and `149` Megascans meshes have `NaniteEnabled = True`. Because UE 5.3 does NOT run Nanite on Android, every Nanite mesh falls back to its fallback mesh (`FallbackRelativeError`).
   - **Rule:** Roads V2 meshes already have `enable_nanite = False` (`build_ue_world.py:153`). Keep all terrain, water, and Android-eligible vegetation meshes **non-Nanite with clean explicit LOD chains (`4–6` LODs + billboard final LOD)**.
3. **Android OpenGL ES 3.1 vs Vulkan:** Target **Vulkan** as primary Android RHI (`DefaultEngine.ini` / `AndroidEngine.ini`) with ES 3.1 as fallback; keep `M_TricityLandscape_Master` mobile branch under `10` samplers so both Vulkan and ES 3.1 compile without errors.
4. **Shader Cook Hang Workaround (Verified in `Config/DefaultEngine.ini:85–89`):**
   - Incredibuild's XGE worker is broken on this workstation. All future cooks and UAT builds for `Tricity_TerrainLab` and `Tricity_Master` MUST pass `-noxgeshadercompile` (`-AdditionalCookerOptions="-noxgeshadercompile"`) so Landscape material shader permutations never hang!
5. **Android Thermal Throttling:** Integrate UE 5.3's built-in **ADPF (Android Dynamic Performance Framework)** when Android packaging begins, dynamically scaling grass cull distance and screen percentage (`75% → 65%`) before thermal throttling hits.

---

## 4. Planned Measurement Protocol (Milestone M6)

Before making ANY performance claim or tuning pass, measure in `Tricity_TerrainLab` (both flat baseline vs full terrain+hydrology+vegetation):
1. Run `AmityPerfBenchmark` + `TricityDriveTest` automated lap across `Windows_Medium`, `Windows_High`, and simulated `Android_Low` (`Tricity.Env.Profile AndroidLow`).
2. Capture **Unreal Insights** traces (`-trace=cpu,gpu,frame,loadtime,memory`) measuring:
   - Frame time (avg / p95 / p99 ms), Game Thread, Render Thread, GPU `BasePass`, `Landscape`, `SingleLayerWater`, `ShadowDepths`, `Foliage/HISM`.
   - Peak draw calls, triangle count, texture pool usage (`stat streaming`), and World Partition cell load hitch ms.
3. Log verified results into `Saved/TricityCaptures/TerrainLab/TERRAIN_LAB_BENCHMARK.md` before migrating `Tricity_Master`.
