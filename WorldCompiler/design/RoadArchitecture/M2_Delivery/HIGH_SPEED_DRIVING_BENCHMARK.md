# High-Speed Driving & Macro-Tile Streaming Benchmark (Track A)

**Corridor Tested:** `12`-leg continuous `RC08_ModernCommercialAvenue` arterial (`osm_way_383639361` `:f0`, **`1,240.1 m`**, max bend `1.3°`) running from ENU `(-308.9, -980.4)` to `(+732.4, -307.2)`, crossing the **`X = 0` `1,008 m` Macro-Tile boundary (`MT_m001_m001 -> MT_p000_m001`)** and traversing `5` (`252 m`/`256 m`) to `9` (`128 m`) World Partition streaming cells.  
**Target Speed:** `165 km/h` (`45.8 m/s`, actual achieved **`161.1 km/h`** on `252 m` and `256 m`, Gear 3).

---

## 1. Before-and-After Engineering Proof (R1 Failure Diagnosis → R2 Live Fix)

### 1.1 What Failed in R1 (`LandscapeGridSize=4` + Lane-Shift Jog)
In R1 (`roadlab_benchmark_summary_r1_before_fix.json`), running `S12` / `B4` on all three chunk variants failed at `t ≈ 4.5–7.5 s` (`enu ≈ (-208, -914)`) with the car dropping into the void (`z_min = -4,468 m`):
1. **Root Cause A (UE 5.3.2 World Partition Landscape Proxy Bug):** Default `LandscapeGridSize=4` packed the `2,016 × 2,016 m` Landscape into `1,008 m` proxies; starting at `(-308.9, -980.4)` (`1,027 m` from origin `> 756 m` loading range) caused World Partition to unload the Landscape completely ([`S12_HighSpeed_Streaming_MacroTile_s12_highspeed_accel.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/S12_HighSpeed_Streaming_MacroTile_s12_highspeed_accel.png)).
2. **Root Cause B (Divided Median Gap + Lane-Swap S-Jog):** `_chain_straight` jumped from `:f0` to `:f1` across a `15.3°` S-jog at `(-288, -968)`, sending the car at `116 km/h` into the `1.2 m` unpaved median between the two divided carriageways where no Landscape existed underneath.

### 1.2 Live Verification After Fix in R2 (`LandscapeGridSize=1` + Same-Lane `:f0` Corridor)
Reconverting with `LandscapeGridSize=1` (`64` aligned `252 m` `ALandscapeStreamingProxy` actors) and chaining cleanly along `:f0` (`max_bend = 1.3°`) **completely eliminated both failures on `252 m` and `256 m`:**
- [`B4_HighSpeed_165kph_MacroTile_b4_hs_accel_252m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/B4_HighSpeed_165kph_MacroTile_b4_hs_accel_252m.png) (`126 km/h`, Gear 2 — solid Landscape & median ground!)
- [`B4_HighSpeed_165kph_MacroTile_b4_hs_macrotile_252m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/B4_HighSpeed_165kph_MacroTile_b4_hs_macrotile_252m.png) (`161 km/h`, Gear 3 — smooth crossing of `X = 0` macro-tile border!)
- [`B4_HighSpeed_165kph_MacroTile_b4_hs_far_252m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/B4_HighSpeed_165kph_MacroTile_b4_hs_far_252m.png) (`161 km/h`, Gear 3 — `1,235.7 m` completed with `0` falls!)

---

## 2. Measured R2 High-Speed Telemetry (`B4_HighSpeed_165kph_MacroTile`, `1920×1080` Uncapped)

| Metric | **`128 m` (`LandscapeGridSize=1`)** | **`252 m` (`LandscapeGridSize=1`)** | **`256 m` (`LandscapeGridSize=1`)** |
|---|---:|---:|---:|
| **Corridor Completed (`1,240.1 m`)** | **NO** (`83.6 m` — GPU stall) | **YES (`1,235.7 m`)** | **YES (`1,234.9 m`)** |
| **Max Speed Achieved** | `124.2 km/h` (stalled) | **`161.1 km/h`** | **`161.1 km/h`** |
| **4-Wheel Ground Contact (`run` phase)** | `90.7%` | **`100.0%`** | **`100.0%`** |
| **On Road Collision Mesh (`RL*_Col_*`)** | `100.0%` | **`100.0%`** | **`100.0%`** |
| **Chassis Hits / Unexpected Impulses** | `0 / 0` | **`0 / 0`** | **`0 / 0`** |
| **Max Vertical Accel (`|az|` `run` phase)** | `13.68 m/s²` | **`5.98 m/s²` (`0.61 g`)** | `6.01 m/s²` (`0.61 g`) |
| **Streaming Prep Time ($T_{\text{prep}}$)** | `18,298 ms` *(thrashing!)* | `317 ms` | **`268 ms`** |
| **WP Incomplete Frames During Run** | `0` *(barely moved)* | `41` | **`8`** |
| **Avg FPS / `1% Low FPS` (Gameplay)** | `3.5` / `1.5 FPS` | `98.3` / `75.0 FPS` | **`106.6` / `76.9 FPS`** |
| **Frame Time (`avg` / `p95` / `p99`)** | `283.3` / — / `659.2 ms` | `10.17` / — / `13.26 ms` | **`9.38` / — / `12.57 ms`** |
| **GPU Time `avg` / Game Thread `avg`** | `250.04` / `7.34 ms` | `9.11` / `2.17 ms` | **`8.32` / `2.07 ms`** |
| **Draw Calls (`avg`)** | `379.9` | `314.6` | **`311.0`** |
| **Gameplay Hitches (`> 33 ms` / `> 50 ms`)** | `144` / `144` | **`0 / 0`** | `1 / 0` |
| **Peak RAM / Max VRAM** | `2,467.9 MB` / `1,108.5 MB` | `2,504.0 MB` / `1,103.2 MB` | **`2,434.4 MB` / `1,096.1 MB`** |

*(Note: `256 m` recorded `z_min = -18.09 m` at `t = 34.74 s` during the post-completion `stop` phase after coasting past the edge of the `1,240 m` corridor; during the entire `1,234.9 m` `run` phase it remained `100.0%` on `RL256_Col_*`.)*

---

## 3. Empirical Predictive Streaming Calibration (Replaces Phase 4B Estimates with Measured UE 5.3.2 Data!)

Using the **measured UE 5.3.2 streaming preparation times** across `252 m` and `256 m` (`T_prep_typical = 0.22–0.32 s`, `T_prep_worst_case = 0.46 s` on uncooked editor binaries with cold disk/memory cache):

$$D_{\text{lookahead}} = v \cdot T_{\text{prep,worst}} + D_{\text{safety}}$$

| Speed Band | Max Speed ($v$) | Measured $v \cdot T_{\text{prep}}$ (`0.46 s`) | Safety Margin ($D_{\text{safety}}$) | Required Predictive Lookahead | Current `756 m` Grid Headroom |
|---|---:|---:|---:|---:|---|
| Residential (`40 km/h`) | `11.1 m/s` | `5.1 m` | `120 m` | `126 m` | **`6.0×` margin** |
| Urban Arterial (`70 km/h`) | `19.4 m/s` | `8.9 m` | `160 m` | `169 m` | **`4.5×` margin** |
| Highway (`120 km/h`) | `33.3 m/s` | `15.3 m` | `220 m` | `236 m` | **`3.2×` margin** |
| **Measured M2 Corridor (`161 km/h`)** | **`44.8 m/s`** | **`20.6 m`** | **`260 m`** | **`281 m`** | **`2.7×` margin (`0` falls!)** |
| SuperCar (`260 km/h` target) | `72.2 m/s` | `33.2 m` | `350 m` | `384 m` | **`2.0×` margin** *(add speed governor + `1.5 s` cooked-streaming budget for 360-tile world)* |

### Actionable M3 Safety Improvements Derived Directly from M2 Data
1. **Mandatory `LandscapeGridSize=1` (`252 m` proxies)** on every World Partition road/terrain map so terrain never unloads at edges.
2. **Add Dedicated Median Cap / Skirt Mesh on Divided Boulevards (`RC01..RC08`)** inside Road Solver V3 so even if a vehicle jumps a median kerb at `160+ km/h`, there is continuous raised median collision rather than relying purely on bare Landscape between split carriageways.
3. **Budget Headroom Note:** Adding `64` individual `LandscapeGridSize=1` proxies increased steady-state RTX 4060 1080p GPU frame time from `3.7 ms` (`243 FPS` @ `LandscapeGridSize=4`) to `9.0–9.3 ms` (`96–100 FPS` @ `LandscapeGridSize=1`). While **`96–106 FPS` still comfortably exceeds our 60 FPS (`16.67 ms`) budget** on RTX 4060, M3 should evaluate `LandscapeGridSize=2` (`504 m` proxies = `16` proxies instead of `64`, still `< 756 m` loading range!) to recover `~3–4 ms` GPU headroom when full buildings, traffic, and pedestrians are added!
