# 12 · Weather & Environment Director Integration (Phase 7)

This document specifies how the Landscape material system, Hydrology water shaders, and Vegetation materials integrate cleanly with the **already-implemented Tricity Environment Director** (`UTricityEnvironmentSubsystem`, `source/amityhorror/TricityEnvironmentSubsystem.{h,cpp}`, `TricityWeatherTypes.h`, and `/Game/Tricity_UT/Environment/Materials/MPC_TricityEnvironment`).

---

## 1. Verified Existing Environment Director Contract

Direct audit of `build_environment_lab.py:195–257` and `TricityEnvironmentSubsystem.cpp:1465–1498` verified that `/Game/Tricity_UT/Environment/Materials/MPC_TricityEnvironment` is **already live** with `11` scalar parameters and `4` vector parameters driven every frame across `6` North-Indian climate presets:

### Existing `MPC_TricityEnvironment` Parameters (Preserve Unchanged!)

| Type | Parameter Name | Live Driving Logic (`TricityEnvironmentSubsystem.cpp`) | Terrain / Water / Foliage Consumer |
|---|---|---|---|
| Scalar | `RoadWetness` (`0..1`) | Accumulates in rain, dries by `SunIntensity` & `WindIntensity` | `UrbanGround`, `Gravel`, `Rock`, `DrySoil` immediate surface darkening & sheen |
| Scalar | `PuddleIntensity` (`0..1`) | Fills after `RoadWetness > 0.30`; halved on `AndroidLow` | Low-roughness reflective puddles on flat `UrbanGround`, `WetSoil`, compacted `DrySoil` |
| Scalar | `RainIntensity` (`0..1`) | Direct from weather state (`0.0` forced on `AndroidLow`) | Rain-ripple normal amplitude on puddles, river/lake surface, and wet foliage drip |
| Scalar | `RainRippleTime` | Advances by `dt * (0.5 + RainIntensity * 2.5)` | Animated rain ripple phase in puddles & water surfaces |
| Scalar | `WindIntensity` (`0..1`) | Direct from weather state (`0.08` fog → `0.78` monsoon) | Foliage canopy/grass sway amplitude + water wave agitation |
| Scalar | `SurfaceDust` (`0..1`) | `S.SurfaceDust * (1 - clamp(RoadWetness * 1.5))` | Punjabi June "Loo" dry dust coating on `UrbanGround`, `Gravel`, `HealthyGrass`, lower foliage |
| Scalar | `CloudCoverage` / `CloudDensity` | Cloud deck parameters | Ambient shadowing/contrast cues |
| Scalar | `TimeOfDayNormalized` (`0..1`) | `TimeOfDayHours / 24.0` | Optional night specular/emissive tuning |
| Scalar | `VehicleWetness` (`0..1`) | Vehicle body clearcoat sheen | Vehicle subsystem (untouched) |
| Scalar | `FogHeadlightScatter` | Winter fog headlight boost | Vehicle headlights (untouched) |
| Vector | `WindDirection` (`cos, sin, 0, WindIntensity`) | Normalized XY wind vector + magnitude in `A` | Directional grass/tree bending & water surface wave drift |
| Vector | `SunColor` | Current solar linear color | Subsurface foliage scatter tint & water specular glint |
| Vector | `DustTintColor` | `(0.56, 0.47, 0.34, 1.0)` warm Punjabi alluvial dust | Albedo lerp tint under `DrySummerHaze` |
| Vector | `PuddleTintColor` | `(0.05, 0.06, 0.07, 1.0)` | Standing puddle tint on flat terrain & urban pads |

### Proposed Backwards-Compatible Additive MPC Extensions (Future M4)
Adding four optional parameters to `MPC_TricityEnvironment` (never renaming or breaking existing GUIDs!):

| Type | New Parameter | Default | Physical Meaning |
|---|---|---|---|
| Scalar | `TerrainSoilMoisture` (`0..1`) | `0.0` | Slower-drying subsurface soil moisture (`DryRate = 0.25 × RoadDryRate`) so Mohali mud/earth stays dark and damp for hours after asphalt has already dried! |
| Scalar | `SeasonGreenness` (`0..1`) | `0.65` | Macro seasonal shift: `0.20` (`DrySummerHaze` June parched plains) → `1.00` (`OvercastMonsoon` / `ActiveMonsoonRain` lush July–Sept) → `0.55` (`WinterFog` Jan). Blends `HealthyGrass` ↔ `DryGrass` tints & foliage vitality! |
| Scalar | `WaterRippleIntensity` (`0..1`) | `0.15` | Combined wind + rain agitation for `M_TricityWater_SLW` / `_Mobile`. |
| Vector | `SeasonalFoliageTint` | `(1.0, 1.0, 1.0, 1.0)` | Subtle warm/dusty summer vs deep emerald monsoon vs cool winter canopy color multiplier. |

---

## 2. Per-Layer Physical Weather Response Matrix

Different terrain soils respond very differently to rain, puddles, and Punjab dust (`M_TricityLandscape_Master` stores per-layer scalar response multipliers matching the proven `M_TricitySurface_Weather` pattern):

| Landscape Layer | `WetDarken` | `WetRoughness` | `PuddleResponse` (Flat Slope `< 6°` Only!) | `DustResponse` | `SeasonGreenness` Response |
|---|---:|---:|---:|---:|---|
| `HealthyGrass` | `0.58` | `0.28` | `0.08` (grass absorbs water) | `0.30` | Shifts lush emerald (`1.0`) ↔ warm dry olive (`0.2`) |
| `DryGrass` | `0.50` | `0.32` | `0.05` | `0.55` | Partial monsoon green-up (`0.35`) |
| `DrySoil` | `0.38` | `0.16` | `0.65` (clay-silt puddles form!) | `0.85` | Darkens toward `WetSoil` with `TerrainSoilMoisture` |
| `WetSoil` | `0.34` | `0.10` | `0.85` (muddy standing pools) | `0.20` | High moisture retention |
| `Sand` | `0.48` | `0.38` | **`0.00`** (porous — darkens, no glossy mirror puddles!) | `0.40` | Minimal |
| `Gravel` | `0.46` | `0.20` | `0.40` (inter-stone wet pockets) | `0.70` | Minimal |
| `Rock` | `0.45` | `0.14` | **`0.00`** (steep — glossy wet sheen, zero pools) | `0.45` | Slight moss tint on damp Shivalik slopes |
| `RiverbedSediment` | `0.40` | `0.12` | `0.50` (exposed bars only) | `0.15` | Minimal |
| `AgriculturalSoil` | `0.35` | `0.14` | `0.75` (flooded monsoon paddy furrows!) | `0.75` | Dark loamy shift during monsoon |
| `UrbanGround` | `0.46` | `0.16` | `0.70` (matches `MI_Env_Pavement` / `Asphalt`) | `0.60` | Minimal |

**Slope Gate on Puddles:** Multiply `PuddleMask` by `smoothstep(0.994, 0.998, VertexNormalWS.Z)` (`slope < 6°`) so mirror puddles NEVER appear sideways on hillsides or riverbanks!

---

## 3. Climate Preset Behavior Across Terrain, Water & Vegetation

| Existing Preset (`ETricityWeatherPreset`) | Landscape & Soil Look | Water Surface (`M_TricityWater_*`) | Vegetation (`M_TricityFoliage_Master`) |
|---|---|---|---|
| **1. `ClearSummerDay`** | Crisp dry plains, light dust (`0.16`), zero puddles | Clean reflections, gentle `0.16` breeze ripples | Light gentle breeze sway (Win) |
| **2. `DrySummerHaze`** (June "Loo") | Dusty ochre overlay (`SurfaceDust=0.82`), parched grass (`SeasonGreenness=0.20`) | Slightly hazy warm reflection, dusty shoreline | Dry warm tint, stronger warm gust sway (`0.42`) |
| **3. `OvercastMonsoon`** | Rich damp earth (`TerrainSoilMoisture=0.55`), lush green grass (`0.95`), residual puddles (`0.22`) | Cool slate reflection, moderate ripples (`0.48`) | Saturated emerald foliage, steady SE monsoon wind (`135°`) |
| **4. `ActiveMonsoonRain`** | Drenched dark soil/urban pads (`0.96`), widespread puddles (`0.88`) with animated rain ripples | Active raindrop ring ripples, darker turbid water, higher wind wave normal (`0.78`) | Strong directional wind sway (`145°`), wet glossy leaf specular (`Roughness -> 0.25`) |
| **5. `WinterFog`** (Jan Radiation Fog) | Cool morning dew sheen (`0.28`), zero dust, soft misty contrast | Mirror-calm (`Wind=0.08`), heavy aerial perspective / fog fade | Still canopy, cool dew tint |
| **6. `GoldenHourEvening`** | Long warm raking shadows exposing micro-normal relief on soil, sand, and furrows | Warm amber specular path across lake/river | Warm backlit subsurface scattering through leaves |

---

## 4. Critical Subsystem Safeguards Found During Audit

1. **Decoupled Chaos Vehicle Physics Preserved:** `UTricityEnvironmentSubsystem` explicitly keeps visual MPC wetness (`RoadWetness`, `TerrainSoilMoisture`) decoupled from Chaos tyre friction unless `bLinkTractionToWeather` is opted in (`TricityEnvironmentSubsystem.h:118`). Terrain materials obey the same separation: visual mud sheen does NOT mutate Chaos wheel friction—surface physical traction comes solely from `UPhysicalMaterial` (`PM_Mud_Wet`, `PM_Grass`, `PM_Asphalt`) and the explicit `ETricitySurfaceTractionMode`!
2. **`ExponentialHeightFog` Elevation Anchor (`TricityEnvironmentSubsystem.cpp:1372–1377`):**
   - Audit caught that `ApplyLightingAndAtmosphere()` currently snaps `HeightFog` to **`Z = 0.0 cm`** (`if (Abs(FogLoc.Z) > 100) SetActorLocation(Z=0)`).
   - **Implication for Non-Flat Terrain:** In Mohali (`Z ≈ -5..+15 m`), `Z = 0` works cleanly. When players later drive up into Sukhna/Panchkula Shivalik foothills (`Z = +50..+300 m`), a fog plane anchored rigidly at `Z = 0` with `FogHeightFalloff = 0.22` will thin out completely on hills (making winter radiation fog disappear uphill, or leaving valley mist below).
   - **Design Note for Future Foothills (M8):** Add an optional `bFollowTerrainBaseElevation` flag on `UTricityEnvironmentSubsystem` (default `false` so existing labs never change!) that tracks local terrain elevation smoothly for mountain fog while preserving valley fog pools around Sukhna Lake!
3. **Zero Custom HLSL LWC Errors:** Every Landscape, Water, and Foliage weather node MUST use UE 5.3 native material expressions (`MaterialExpressionCollectionParameter` with explicit `parameter_id` GUID binding, `MaterialExpressionWorldPosition`, `MaterialExpressionNoise`), matching `build_environment_lab.py` so SM6 and Mobile ES3.1/Vulkan both compile cleanly with `PS instructions > 0`.
