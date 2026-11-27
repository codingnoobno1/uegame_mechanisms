# Phase M3.0 — RoadLab Corrections & 200–260 km/h Endurance Streaming Report

**Engine:** Unreal Engine **5.3.2** (strictly locked, D3D12 SM6)  
**Hardware:** Intel Core i7-14700F, NVIDIA GeForce RTX 4060, `1920 × 1080`  
**Evidence Data:**
- [roadlab_m30_ue_build_report.json](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M3_Delivery/data/roadlab_m30_ue_build_report.json)
- [roadlab_m30_benchmark_summary.json](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M3_Delivery/data/roadlab_m30_benchmark_summary.json)
- [verify_wp_grids.log](file:///d:/uegame/amityhorror/Saved/TricityCaptures/RoadLab_M30/logs/verify_wp_grids.log)

---

## 1. Fix 1 — World Partition `CollisionGrid` & `DebugColor` Serialization

### Root Cause Identified in UE 5.3.2
Two distinct defects caused the 60 `MapCheck: Error: Actor ... has an invalid runtime grid CollisionGrid` warnings in M2:
1. Locale/number formatting emitted `DebugColor=(R=100000,G=0.400000,B=000000)` instead of invariant `[0..1]` floats.
2. **`UE 5.3.2 Engine Behavior:`** `WorldPartitionConvertCommandlet.cpp:242` calls `WorldPartition->RuntimeHash->LoadConfig(*RuntimeHashClass, *LevelConfigFilename)` on a standalone per-map `.ini` file. Standalone `LoadConfig` reads bare **`Grids=(...)`** keys via `GConfig->GetArray()` — NOT hierarchical `+Grids=(...)` prefixes. Because M2 emitted `+Grids=`, `CollisionGrid` was silently ignored and `RuntimeHash` fell back to default `[MainGrid]`.

### Resolution & Verification
- Fixed [`convert_roadlab_wp.ps1`](file:///d:/uegame/amityhorror/WorldCompiler/convert_roadlab_wp.ps1) to format all floats with `[System.Globalization.CultureInfo]::InvariantCulture` `"{0:F6}"` and emit bare `Grids=(...)` entries with `Priority=1, bBlockOnSlowStreaming=True`.
- Verified directly inside UE 5.3.2:
  - **`MapCheck: Map check complete: 0 Error(s), 0 Warning(s), took 1.172ms to complete.`** (down from `60` errors in M2).
  - Live runtime benchmark logs across **all 5 suites (`LGS1`, `LGS2`, `LGS4`, `LOD_Views`, `Endurance_5km`)**: **`invalid_runtime_grid_errors = 0`**.
  - `.umap` World Partition header increased cleanly (`14,206 -> 14,567 bytes`) confirming serialized `MainGrid` + `CollisionGrid` metadata.

---

## 2. Fix 2 — Live `LandscapeGridSize` Proxy Benchmark (`LGS1` vs `LGS2` vs `LGS4`)

Measured on identical Sector 82A M3.0 road + raised-median maps at `1920 × 1080` uncapped (`t.MaxFPS 0`) on RTX 4060 across 4 driving scenarios (ColdStart, 161 km/h Macro-Tile crossing, Raised Median mount, Far-Edge horizon check):

| Metric (4-Scenario Mean / Total) | `LGS1` (`252 m` Proxy, M2 Baseline) | `LGS2` (`504 m` Proxy — **Selected**) | `LGS4` (`1,008 m` Proxy) | `LGS2` vs `LGS1` Delta |
|---|---:|---:|---:|---:|
| Average FPS | `187.4` | **`237.9`** | `238.2` | **`+50.5 FPS (+27.0%)`** |
| **1% Low FPS** | `78.6` | **`167.2`** | `176.0` | **`+88.6 FPS (+112.7%)`** |
| Average Frame Time | `5.47 ms` | **`4.21 ms`** | `4.20 ms` | **`-1.26 ms`** |
| **GPU Time (Measured)** | `3.85 ms` | **`3.77 ms`** | `3.78 ms` | **`-0.08 ms`** (honest: NOT 3–4 ms!) |
| **Game Thread Time** | `4.12 ms` | **`1.93 ms`** | `1.86 ms` | **`-2.19 ms (-53.2%)`** |
| Draw Calls (Avg) | `379.5` | **`382.4`** | `392.1` | `+2.9` |
| Streaming Hitches (`> 33 ms`) | `22` | **`0`** | `0` | **`-22 (100% eliminated)`** |
| WP Incomplete Frames | `67` | **`27`** | `22` | **`-40 (-59.7%)`** |
| Peak RAM / VRAM | `2,565 / 943 MB` | **`2,364 / 882 MB`** | `2,363 / 883 MB` | **`-201 MB RAM / -61 MB VRAM`** |
| Far-Edge Horizon Coverage | Complete | **Complete** | Complete | Verified visually (`far_edge.png`) |

**Honest Engineering Finding:** The earlier projected `3–4 ms` *GPU* win was **not** realized (`gpu_ms` moved by only `-0.08 ms` because Sector 82A Landscape shading was already cheap at `3.85 ms`). However, **`LandscapeGridSize=2` (`504 m` proxies)** produced a massive **`-2.19 ms` Game Thread reduction**, **eliminated 100% of `>33 ms` streaming hitches (`22 -> 0`)**, **more than doubled 1% Low FPS (`78.6 -> 167.2`)**, and cut RAM by `201 MB` while keeping complete horizon visibility and cleaner spatial granularity than `LGS4`. **`LGS2` (`504 m` proxies) is therefore selected for `LV_Tricity_82A_Sukhna_Corridor`.**

---

## 3. Fix 3 — Road LOD Screen-Size Threshold Investigation

### Empirical UE 5.3.2 `SetLodScreenSizes` Probe Results
Direct invocation inside UE 5.3.2 (`setup_road_lab_m30_ue.py`):

| Candidate Input | UE 5.3.2 Readback | Verdict |
|---|---|---|
| `[1.0, 1.15, 0.55]` (M2 proposed) | `[1.0, 0.9999, 0.55]` | **INVALID / SILENTLY CLAMPED:** `LOD1 > LOD0` caused UE 5.3.2 to clamp `LOD1` to `0.9999`, collapsing the `LOD0 -> LOD1` transition band. |
| `[3.5, 1.4, 0.72]` (**Selected**) | `[3.5, 1.4, 0.72]` | **VALID MONOTONIC:** Bit-exact readback; matches measured `252 m` chunk screen size `~451 / d` (`LOD0 -> LOD1` ~`322 m`, `LOD1 -> LOD2` ~`626 m`). |
| `[3.0, 1.15, 0.55]` | `[3.0, 1.15, 0.55]` | Valid monotonic alternative |
| `[1.0, 0.78, 0.48]` | `[1.0, 0.78, 0.48]` | Valid monotonic (`<= 1.0`) |

**Live Runtime Verification (`m30_lod_near_35m`):**
- Near chunks (`screen_size = 1.62–8.61`) render **`LOD 0`** (`5,432–7,229` tris).
- Mid-range chunks (`screen_size = 0.74–1.23`) cleanly transition to **`LOD 1`** (`1,125–2,880` tris).
- Far chunks (`screen_size = 0.08–0.65`) cleanly transition to **`LOD 2`** (`17–1,357` tris).

---

## 4. Fix 4 — Raised Median Cap Collision (`RC01–RC08`)

- Added beveled `+12 cm` raised medians (`median_kerb` `0.30 m` bevel + `median_cap` + `2.5 m` cosine end-nose tapers, respecting junction setbacks) across divided classes `RC01–RC06, RC08` (excluding undivided market `RC07`), strictly preserving M1 determinism via opt-in `emit_median_caps=True`.
- Maintained 100% independent Visual (`MI_Realism_Kerb_BW` + `MI_Env_Pavement` on `MainGrid`/`TerrainRoadGrid`) and Collision (`CollisionGrid`) ownership.
- **Static Raycast Validation:**
  - Sector 82A M3.0: **`300/300` asphalt, `40/40` bridge_deck, `60/60` `median_cap`, `120/120` ground** (`520/520` hits, `0` misses, `0` landscape pokes).
  - Endurance 5 km: **`300/300` asphalt, `60/60` `median_cap`, `120/120` ground** (`480/480` hits, `0` misses, `0.0000 m` max error).
- **Live Chaos Vehicle Impact & Recovery:**
  - Sector 82A `M_B3_RaisedMedian_Mount_60kph` (`59.1 km/h`): `max_abs_roll = 5.05°`, `0` chassis hits, `99.6%` road collision contact, `0` hitches.
  - Endurance `E3_RC01_RaisedMedian_Impact_90kph` (`88.1 km/h`, `1,293.9 m` riding atop the raised `RC01` median cap and recovering cleanly): `max_abs_roll = 4.27°`, `100.0%` collision contact, `0` chassis hits, `249.3 FPS` avg / `188.1` 1% low.

---

## 5. Outstanding M2 Requirement — Live `200 km/h` and `260 km/h` Cold-Streaming Endurance

Tested on isolated `5,040 m` (`20 × 252 m` chunks = `5 × 1,008 m` Macro-Tiles) `Tricity_RoadLab_Endurance_252m_Src_WP` with unmodified stock `SportsCar_Pawn`:

| Scenario | Distance | Achieved Max / Avg Speed | Road Collision Contact | Chassis Hits | Avg FPS / 1% Low | Frame / GPU / Game (ms) | Hitches (`>33 ms`) | RAM / VRAM |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `E1_ColdStream_200kph_5km` | `4,598.6 m` | **`194.9` / `186.3 km/h`** | **`100.0%`** (`0%` fall-through) | `0` | `247.1` / `117.6` | `4.05` / `3.59` / `1.82` | `4` (cold boot) | `2,198` / `795 MB` |
| `E2_ColdStream_260kph_MaxThrottle_5km` | `4,637.6 m` | **`258.0` / `233.3 km/h`** | **`100.0%`** (`0%` fall-through) | `0` | **`249.4` / `182.4`** | **`4.01` / `3.59` / `1.85`** | **`0`** | `2,212` / `799 MB` |
| `E3_RC01_RaisedMedian_Impact_90kph` | `1,293.9 m` | **`88.1` / `85.6 km/h`** | **`100.0%`** | `0` | `249.3` / `188.1` | `4.01` / `3.58` / `1.85` | **`0`** | `2,212` / `831 MB` |

**Honest Reporting:** Stock `SportsCar_Pawn` sustained **`194.9 km/h`** on the `200 km/h` cruise profile and peaked at **`258.0 km/h`** (`avg 233.3 km/h`) at full throttle across all `5` Macro-Tiles with **`100.0%` collision readiness, `0` fall-throughs, `0` chassis hits, `0` streaming hitches at `258 km/h`, and `0` MapCheck grid errors**.
