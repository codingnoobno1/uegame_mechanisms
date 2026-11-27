# 03 — Tricity Weather Architecture & Environment Director

## 1. Subsystem Overview

The Environment Director is implemented as a self-contained, reusable C++ `UTickableWorldSubsystem` — **`UTricityEnvironmentSubsystem`** (`source/amityhorror/TricityEnvironmentSubsystem.{h,cpp}`) backed by data-driven types in `source/amityhorror/TricityWeatherTypes.h`.

### Key Architectural Properties
- **Auto-Activation Isolation Guard:** Activates automatically **only** when the loaded map contains `Tricity_EnvironmentLab`, an actor carries tag `TricityEnvironmentDirector`, or `-TricityEnvDirector` is passed on the command line. Production `Tricity_Master` and legacy Amity horror maps experience **zero overhead or side effects** until opted in.
- **Data-Driven Presets:** Loads 6 `UTricityWeatherPresetDataAsset` assets from `/Game/Tricity_UT/Environment/Presets/DA_Weather_*`, with compiled C++ fallbacks (`MakeBuiltinPresetState`) so maps never break even if a preset asset is moved or omitted.
- **Global Material Parameter Collection:** Drives `/Game/Tricity_UT/Environment/Materials/MPC_TricityEnvironment` (11 scalars + 4 vectors) every tick so every road, kerb, pavement, grass, soil, building, and rain shader stays globally synchronized with zero per-actor material loops.
- **Decoupled Visual vs. Physical Layers:** Visual `CurrentRoadWetness` and `CurrentPuddleIntensity` are strictly separated from `ActiveTractionMode` (`ETricitySurfaceTractionMode`). Changing weather presets **never** silently alters Chaos Vehicle physics unless game logic explicitly calls `SetSurfaceTractionMode()`.

---

## 2. Six North-Indian (Chandigarh / Mohali) Weather Presets

Stored as editable `UTricityWeatherPresetDataAsset` assets under `/Game/Tricity_UT/Environment/Presets/`:

| # | Preset Asset | ToD (IST) | Sun Lux / Temp | Cloud Cov / Dens | Fog Density / Start | Rain / Wind | Target Wet / Puddle / Dust | EV100 Bounds | Headlights |
|---|---|---:|---|---|---|---:|---|---|---:|
| 1 | `DA_Weather_ClearSummerDay` | 10:45 | 11.5 / 5850 K | 0.22 / 0.85 | 0.0022 / 35 m | 0.00 / 0.16 | 0.00 / 0.00 / 0.16 | `-0.8..+1.8` | Off (0.0×) |
| 2 | `DA_Weather_DrySummerHaze` | 14:30 | 9.2 / 5100 K | 0.14 / 0.60 | 0.0135 / 12 m | 0.00 / 0.42 | 0.00 / 0.00 / 0.82 | `-0.8..+1.8` | Off (0.0×) |
| 3 | `DA_Weather_OvercastMonsoon` | 13:30 | 3.8 / 6800 K | 0.82 / 1.95 | 0.0085 / 18 m | 0.00 / 0.48 | 0.42 / 0.22 / 0.05 | `-1.4..+1.0` | Low (0.65×) |
| 4 | `DA_Weather_ActiveMonsoonRain` | 15:15 | 2.6 / 7200 K | 0.96 / 2.80 | 0.0180 / 6 m | 0.92 / 0.78 | 0.96 / 0.88 / 0.00 | `-1.8..+0.8` | High (2.2×) |
| 5 | `DA_Weather_WinterFog` | 07:45 | 3.8 / 4800 K | 0.45 / 1.10 | 0.0620 (+0.036) / 1.8 m | 0.00 / 0.08 | 0.28 / 0.06 / 0.06 | `-1.4..+1.0` | Max Fog (2.8×) |
| 6 | `DA_Weather_GoldenHourEvening` | 16:50 | 9.2 / 4150 K | 0.35 / 1.15 | 0.0072 / 18 m | 0.00 / 0.22 | 0.00 / 0.00 / 0.20 | `-1.1..+1.5` | Dusk (1.4×) |

---

## 3. Smooth Preset Transitions & Rainwater Accumulation / Drying

### 3.1 Smooth Preset Blending
- `TransitionToPreset(NewPreset, BlendDurationSeconds)` snapshots `FromState` and `TargetState`, advancing `TransitionElapsedSec` every tick with cubic smoothstep:
  $$\alpha = 3u^2 - 2u^3, \quad u = \text{clamp}\!\left(\frac{t}{\Delta T}, 0, 1\right)$$
- Every lighting, sky, cloud, fog, exposure, rain, wind, dust, headlight, and audio scalar/color interpolates smoothly with zero snapping or frame-time spikes.

### 3.2 Rainwater Accumulation & Evaporation Model
Executed inside `UpdateSurfaceWetnessSimulation(S, DeltaTime)` (unless overridden via `SetSurfaceWetnessOverride`):
- **During Rain (`RainIntensity > 0.02`):**
  - `CurrentRoadWetness` rises linearly toward $\max(\text{TargetRoadWetness}, 1.15 \cdot R)$ at rate $k_{\text{acc}} (0.4 + R)$.
  - Once surface film saturates (`CurrentRoadWetness > 0.30`), `CurrentPuddleIntensity` fills at $0.72 \cdot k_{\text{acc}}$.
  - `CurrentVehicleWetness` rises faster ($1.25 \cdot k_{\text{acc}}$) to drive body sheen.
- **After Rain Stops (`RainIntensity <= 0.02`):**
  - Evaporation rate scales physically with solar heating and wind:
    $$k_{\text{dry,eff}} = k_{\text{dry}} \cdot \text{clamp}\!\left(\frac{I_{\text{sun}}}{10}, 0.25, 1.6\right) \cdot (1 + 0.6 W)$$
  - Surface road film dries at $k_{\text{dry,eff}}$ while **puddles linger longer** at $0.55 \cdot k_{\text{dry,eff}}$, creating realistic sunlit puddles on drying asphalt!
- **Measured Unreal Engine Verification (`S10_Transition_RainToClear`, 5.0 s blend from ActiveMonsoonRain → ClearSummerDay):**
  - `t = -0.48 s` (monsoon start): `RoadWetness = 1.000`, `PuddleIntensity = 0.9004`
  - `t = +2.50 s` (`S10_Transition_RainToClear_blend.png`): Sky clearing to blue, rain needles tapering, glossy puddles reflecting clearing clouds
  - `t = +6.36 s`: `RoadWetness = 0.6129` (-0.387), `PuddleIntensity = 0.5545` (-0.346)
  - `t = +13.23 s` (`S10_Transition_RainToClear_drying.png`): `RoadWetness = 0.4570` (-0.543), `PuddleIntensity = 0.4687` (-0.432) — rain stopped, tyre spray ceased, sunlit puddles smoothly lingering and drying!

---

## 4. Material Parameter Collection (`MPC_TricityEnvironment`)

| Parameter Name | Type | Range / Units | Driven By |
|---|---|---|---|
| `RoadWetness` | Scalar | `0..1` | `CurrentRoadWetness` (accumulated/drying or manual override) |
| `PuddleIntensity` | Scalar | `0..1` | `CurrentPuddleIntensity` (halved on `AndroidLow`) |
| `RainIntensity` | Scalar | `0..1` | `CurrentState.RainIntensity` (`0.0` ripple bypass on `AndroidLow`) |
| `RainRippleTime` | Scalar | Accumulating sec | Advances by `dt * (0.5 + 2.5 * RainIntensity)` |
| `WindIntensity` | Scalar | `0..1` | `CurrentState.WindIntensity` |
| `SurfaceDust` | Scalar | `0..1` | `SurfaceDust * (1 - clamp(RoadWetness * 1.5))` (rain washes away dust!) |
| `CloudCoverage` | Scalar | `0..1` | `CurrentState.CloudCoverage` |
| `CloudDensity` | Scalar | `0..3` | `CurrentState.CloudDensity` |
| `TimeOfDayNormalized` | Scalar | `0..1` | `TimeOfDayHours / 24.0` |
| `VehicleWetness` | Scalar | `0..1` | `CurrentVehicleWetness` |
| `FogHeadlightScatter` | Scalar | `0..6` | `CurrentState.HeadlightFogScatteringBoost` |
| `WindDirection` | Vector | `(cos, sin, 0, strength)` | `WindDirectionDeg` + `WindIntensity` |
| `SunColor` | Vector | Linear RGBA | `CurrentState.SunColor` |
| `DustTintColor` | Vector | `(0.56, 0.47, 0.34, 1)` | Punjabi alluvial summer dust albedo |
| `PuddleTintColor` | Vector | `(0.05, 0.06, 0.07, 1)` | Deep standing-water absorption tint |

---

## 5. Runtime Controls & Console Commands

Available in-game (and via CLI `-TricityWeather=`, `-TricityEnvProfile=`, `-TricityTraction=`):
- `tricity.weather <0..5|Name> [blendSeconds]` — e.g. `tricity.weather ActiveMonsoonRain 6`
- `tricity.time <hours>` — override solar time of day (`0..24`), e.g. `tricity.time 17.2`
- `tricity.wetness <wet01> [puddle01]` — visual wetness override (physically decoupled!)
- `tricity.traction <Dry|Damp|Wet|StandingWater>` — explicit physical Chaos traction mode
- `tricity.envprofile <WindowsMedium|WindowsHigh|WindowsCinematic|AndroidLow>`
- `tricity.thunder [close=0|1]` — trigger thunder strike + lightning flash pulse

---

## 6. Multiplayer-Friendly Weather Replication Contract (Phase 7)

Defined in `source/amityhorror/TricityWeatherTypes.h` (`FTricityReplicatedEnvironmentState`, **~28 bytes serialized**, zero modifications to `amityhorror-mp-worktree` or `amityhorror-mp-repo`):

```cpp
USTRUCT(BlueprintType)
struct FTRICITY_API FTricityReplicatedEnvironmentState
{
    ETricityWeatherPreset FromPreset;
    ETricityWeatherPreset ToPreset;
    float TransitionStartServerTimeSec;   // Clients evaluate smoothstep locally via ServerWorldTime!
    float TransitionDurationSec;
    float TimeOfDayEpochHours;            // Deterministic solar time without per-tick RPCs
    float TimeOfDayServerEpochSec;
    float TimeOfDayRateHoursPerSec;
    uint8 QuantizedRoadWetness;           // 0..255 -> 0..1 (1 byte)
    uint8 QuantizedPuddleIntensity;       // 0..255 -> 0..1 (1 byte)
    ETricitySurfaceTractionMode AuthoritativeTractionMode; // Server-authoritative physics mode
    int32 WeatherRandomSeed;              // Synchronizes thunder timing & lightning flashes across clients
};
```

- **Bandwidth Cost:** Replicated via a single `UPROPERTY(ReplicatedUsing=OnRep_EnvironmentState)` on `AGameStateBase` ONLY on preset changes, explicit overrides, or periodic 5–10 s wetness checkpoints (**~0.004 KB/s** steady-state).
- **Late-Join Determinism:** Calling `UTricityEnvironmentSubsystem::ApplyReplicatedState(RepState)` reconstructs exact blend progress from `ServerNow - TransitionStartServerTimeSec`, initializes `WeatherRng(WeatherRandomSeed)`, restores quantized wetness/puddles, and enforces `AuthoritativeTractionMode` on local predicted Chaos vehicles.
