# 11 · Landscape Material System Architecture (Phase 7)

This document designs the single reusable master Landscape material (`M_TricityLandscape_Master`) covering all **10 required semantic terrain layers**, reusing verified local Quixel Megascans textures before requesting any custom textures, integrating directly with `MPC_TricityEnvironment`, and obeying UE 5.3.2's strict **16-sampler mobile limit** on Android.

---

## 1. The 10 Semantic Landscape Layers — Verified Local Asset Mapping

Every single texture path below was verified directly in `audit_amityhorror.jsonl` and `megascans_library.json`. All `8K` Icelandic/volcanic surfaces in `/Game/Megascans` are **explicitly excluded** (wrong geology, excessive VRAM).

| # | Layer Name (`ULandscapeLayerInfoObject`) | Verified Primary Local Texture Set (2K Runtime Target) | Secondary / Variant Source | Physical Material (`UPhysicalMaterial`) | Weightmap Driver |
|---:|---|---|---|---|---|
| 1 | **`HealthyGrass`** | `/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0` (`oeecI_2K_Albedo`, `_Normal`, `_Roughness`) *(already verified in `MI_Env_Grass`!)* | `/Game/Megascans_2K/Surface/02_Grass_Uncut_oeeb70` | `PM_Grass` | OSM `park`, `garden`, `grass`, `sports`, irrigated lawns |
| 2 | **`DryGrass`** | `/Game/Megascans_2K/Surface/14_Grass_Wild_pjwky20` (`pjwky2_2K_Albedo`, `_Normal`, `_Roughness`) — warm sun-parched straw tint | `/Game/Megascans_2K/Surface/03_Grass_Uncut_oilpt0` | `PM_Grass_Dry` | OSM `scrub`, empty plots, unwatered verges, seasonal blend with `HealthyGrass` |
| 3 | **`DrySoil`** | `/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220` (`pjut22_2K_Albedo`, `_Normal`, `_Roughness`) *(already verified in `MI_Env_Soil`!)* | `/Game/Megascans_2K/Surface/12_Soil_Hardened_peDhm20` + Bridge `viudajm` (Weedy Dry Soil) | `PM_Soil_Dry` | OSM `construction`, default bare Mohali alluvial plains, unpaved verges |
| 4 | **`WetSoil`** | `/Game/Megascans_2K/Surface/09_Soil_Mud_pkbc30` (`pkbc3_2K_Albedo`, `_Normal`, `_Roughness`) | `/Game/Megascans_2K/Surface/05_Soil_Clay_pkbdj0` | `PM_Mud_Wet` | Riverbank moisture band (`0–3 m` above water), wetlands, low drainage depressions |
| 5 | **`Sand`** | `/Game/Megascans/Surfaces/Dry_Sand_xflsfcd` (`T_Dry_Sand_xflsfcd_2K_D`, `_N`, `_ORDp`) | `/Game/Megascans_2K/Surface/01_Soil_Sand_pjuuz0` + Bridge `xfgpdii` | `PM_Sand` | River point bars, Sukhna sandy margins, construction sand piles |
| 6 | **`Gravel`** | `/Game/Megascans/Surfaces/Gravel_Ground_vmgmafun` (`T_Gravel_Ground_vmgmafun_2K_D`, `_N`, `_ORDp`) *(already verified in `MI_Env_Footpath`!)* | `/Game/Megascans/Surfaces/Gravel_Ground_wkfheja`, `Gravel_Ground_xfridfb` | `PM_Gravel` | Road shoulders (`0.5–2.0 m` outside kerb/asphalt), unpaved tracks, railway/drainage ballast |
| 7 | **`Rock`** | `/Game/Megascans/Surfaces/Rock_Cliff_vmgkdbdg` (`T_Rock_Cliff_vmgkdbdg_2K_D`, `_N`, `_ORDp`) | `/Game/Megascans/Surfaces/Rough_Rock_xffjccg` + Bridge `vjdqcba` (Rocky Ground) | `PM_Rock` | Auto-slope blend (`slope > 32°`), steep road cuts, Shivalik foothill escarpments |
| 8 | **`RiverbedSediment`** | `/Game/Megascans/Surfaces/Swamp_Floor_xdoufaa` (`T_Swamp_Floor_xdoufaa_2K_D`, `_N`, `_ORDp`) | Blended with `09_Soil_Mud_pkbc30` + `01_Soil_Sand_pjuuz0` | `PM_Riverbed` | Submerged channel beds (`z < z_water - 0.15 m`) carved by `HydrologyCompiler` |
| 9 | **`AgriculturalSoil`** | `/Game/Megascans_2K/Surface/11_Soil_pftlE20` (`pftlE2_2K_Albedo`, `_Normal`, `_Roughness`) + procedural furrow directional normal/macro modulation | `/Game/Megascans_2K/Surface/16_Soil_Clay_pkbdj20` *(custom tilled Punjab farmland scan tracked as P1 enhancement in `15_`)* | `PM_Soil_Farmland` | OSM `farmland`, `orchard` polygons |
| 10 | **`UrbanGround`** | `/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj` (`T_Concrete_Pavement_wfxjchj_2K_D`, `_N`, `_ORDp`) | `/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3` | `PM_Concrete` | Graded building pads (`footprint + 1.5 m`), `amenity=parking`, plazas, under-road subgrade |

> **Important Texture Normalization Step:** Notice `/Game/Megascans/Surfaces/*` uses packed `ORDp` (`R=AO, G=Roughness, B=Displacement`) while `/Game/Megascans_2K/Surface/*` (UE 4.23 import) has separate `Roughness` + `Displacement` textures (no AO channel). Before feeding into `M_TricityLandscape_Master`, channel-pack all 10 layer texture sets offline into a unified **`2048 × 2048`** (`1024 × 1024` cooked on Android via `LODGroup = TEXTUREGROUP_Terrain_Heightmap` / `World` + `LODBias`) **`BC` (sRGB DXT1/ASTC)** + **`N` (NormalMap BC5)** + **`ORD` (Linear `R=AO, G=Roughness, B=Height` DXT1/ASTC)** trio!

---

## 2. Solving the UE 5.3.2 Texture Sampler & Mobile Shader Budget Problem

A naive 10-layer Landscape material sampling `3` textures per layer (`BaseColor`, `Normal`, `ORD`) requires **`30` texture samplers + `3` weightmap samplers + `2` noise/macro textures = `35` samplers**!
- **On Windows SM6:** Works only with `SAMPLERSOURCE_SharedWrap`, STILL compiles massive shader permutation counts (`2^10`) and costs heavy pixel ALU evaluating 10 layers per pixel.
- **On Android Mobile (OpenGL ES 3.1 / Vulkan Mobile):** **HARD CRASH / SHADER COMPILE FAILURE** — mobile GPUs enforce a hard limit of **`16` total texture samplers** per draw call (and Landscape itself reserves `2–4` samplers for heightmap/weightmaps/lightmaps, leaving only **`~12` samplers** for material textures!).

### Production Solution: Dual-Tier Compiled Material Architecture (100% Native UE 5.3 LWC-Safe Nodes)

1. **Texture2DArray Packing (`TA_TricityTerrain_BC`, `TA_TricityTerrain_N`, `TA_TricityTerrain_ORD`) — OR Shared-Wrap + Per-Component Weight Cap:**
   - **Preferred Architecture (Windows + Android Unified):** Pack the 10 standardized `2048 × 2048` layer maps into **3 `UTexture2DArray` assets** (10 slices each: `Slice 0 = HealthyGrass` ... `Slice 9 = UrbanGround`)!
   - **Why `Texture2DArray` is transformative:** All 10 terrain layers consume only **`3` texture sampler slots total** instead of `30`!
   - **Per-Component 4-Layer Cap (`TerrainCompiler` Weightmap Enforcer):** At compile time, for every `126 × 126 m` Landscape component, `TerrainCompiler` guarantees at most **`4` non-zero weight layers** exist per vertex (sorting weights descending, keeping top `4`, re-normalizing sum to `1.0`). Most Mohali urban components only need `{UrbanGround, DrySoil, HealthyGrass, Gravel}`; riverbank components need `{RiverbedSediment, WetSoil, DrySoil, DryGrass}`; Shivalik components need `{Rock, DryGrass, DrySoil, HealthyGrass}`.
   - **Shader Cost Reduction:** Each component evaluates **at most 4 active layers** (using UE's automatic `LandscapeLayerBlend` weight-zero component stripping OR top-4 index blending), keeping pixel shader instructions lean on both Windows and Android!
2. **Runtime Virtual Texturing (RVT) on Windows (`WindowsHigh` / `WindowsCinematic`):**
   - Enable **Virtual Texture Output (`RuntimeVirtualTextureOutput`)** on `M_TricityLandscape_Master` writing `BaseColor`, `Specular`, `Roughness`, `Normal`, `WorldHeight` into an `RVT_TricityTerrain` volume (`WindowsMedium` / `High` / `Cinematic`).
   - **Two Massive Benefits:**
     - Caching multi-layer landscape shading into RVT turns expensive 4–10 layer terrain blending into a **single cheap virtual texture read per pixel** at runtime!
     - Roads V2 verges, rocks, and building plinths can sample `RVT_TricityTerrain` to blend seamlessly into adjacent dirt/grass/gravel with zero harsh geometric seams!
   - **Android Mobile Fallback (`FeatureLevelSwitch` → `ES3_1`):** Bypasses RVT write/read entirely, executes a lean `4-layer` direct `LandscapeLayerBlend` with shared samplers (`<= 10` total samplers, `1` macro tint, zero triplanar, zero puddle ripples), keeping mobile pixel cost minimal!

---

## 3. Core Visual Features of `M_TricityLandscape_Master`

Built using **100% native UE 5.3 Material Expression nodes** (strictly avoiding raw Custom HLSL LWC float-precision errors, following the verified pattern in `WorldCompiler/build_environment_lab.py`):

1. **Anti-Tiling Dual-Scale Macro Variation:**
   - Near detail UV (`TileMeters = 2.5–4.0 m` per layer, world-aligned via LWC-safe `WorldPosition / (TileMeters * 100)`).
   - Far macro UV (`TileMeters = 24–40 m`), blended smoothly between `35 m` and `110 m` camera distance (`CameraDepthFade`), plus low-frequency native 3D Simplex noise (`scale = 0.00045`, albedo modulation `0.86–1.14`) so large Mohali fields and Shivalik hills never show checkerboard tiling from elevated cameras or vehicles.
2. **Height-Lerped Layer Transitions:**
   - Uses `ORD.B` (packed micro-height) inside `LandscapeLayerBlend` (`LB_HeightBlend`) so gravel stones, grass blades, and mud cracks interlock organically instead of soft airbrushed fades.
3. **Automatic Steep-Slope Rock Blending:**
   - Computes `1 - abs(VertexNormalWS.Z)` to automatically expose `Rock` (`Layer 7`) on slopes exceeding **`32°`** (`32° → 45°` smoothstep) — essential for Shivalik cliffs, deep river cuts, and steep road embankments. Triplanar projection on `WindowsHigh/Cinematic`; standard XY projection on `AndroidLow`.
4. **Weather & Seasonal Integration (`MPC_TricityEnvironment`):**
   - Direct binding to `RoadWetness`, `PuddleIntensity`, `RainIntensity`, `RainRippleTime`, `SurfaceDust`, `DustTintColor`, `PuddleTintColor`, plus additive `TerrainSoilMoisture` and `SeasonGreenness` (full contract in `12_WEATHER_INTEGRATION.md`).
5. **`LandscapeGrassOutput` Integration:**
   - Drives GPU `ULandscapeGrassType` densities directly from `HealthyGrass`, `DryGrass`, and `AgriculturalSoil` weights multiplied by an explicit **`VegetationExclusionMask`** (`NoWeightBlend` weightmap layer painted `1.0` on roads, buildings, parking, water, and Amity campus!) so GPU grass **never pokes through asphalt or building floors**.
6. **Per-Layer Physical Materials:**
   - Each `ULandscapeLayerInfoObject` references its corresponding `UPhysicalMaterial` (`PM_Grass`, `PM_Soil_Dry`, `PM_Mud_Wet`, `PM_Sand`, `PM_Gravel`, `PM_Rock`, `PM_UrbanConcrete`) so Chaos Vehicle off-road traction, dust/mud tyre FX, and footstep audio automatically detect the ground type under each wheel/foot!
