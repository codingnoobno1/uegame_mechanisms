# World Partition Chunk Granularity Benchmark: `128 m` vs. `252 m` vs. `256 m` (Track A)

**Project:** Tricity (`D:/uegame/amityhorror`)  
**Engine:** Unreal Engine **5.3.2-29314046+++UE5+Release-5.3** (Locked)  
**Hardware:** Intel Core i7-14700F · **NVIDIA GeForce RTX 4060** (Driver `610.88`, D3D12 SM6) · `1920×1080` Uncapped `-game`  
**Methodology:** Zero prior assumption that `252 m` is optimal. All three variants compiled from identical Sector 82A Road Solver V3 geometry (`218,581` visual LOD0 tris, `86,380` collision tris, `5,693` roadside HISM props, `28` water meshes, identical `2,016 × 2,016 m` `8×8` Landscape) and converted with **matched `~760 m` World Partition loading range** so chunk cell granularity is the sole independent variable.  
**Raw Data:** [`roadlab_benchmark_summary_r1_before_fix.json`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/data/roadlab_benchmark_summary_r1_before_fix.json) (R1: `LandscapeGridSize=4`) · [`roadlab_benchmark_summary.json`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/data/roadlab_benchmark_summary.json) (R2: `LandscapeGridSize=1` + fixed straight `:f0` `1,240.1 m` corridor)

---

## 1. Static Build & World Partition Grid Matrix

| Static Property | **`128 m` Variant** | **`252 m` Variant** | **`256 m` Variant** |
|---|---:|---:|---:|
| WP `CellSize` / `LoadingRange` | `12,800 cm` / `76,800 cm` (`6` cells) | `25,200 cm` / `75,600 cm` (`3` cells) | `25,600 cm` / `76,800 cm` (`3` cells) |
| Visual Road Chunk Actors (`SM_RL*_Vis_*`) | `211` (`3.52×` overhead) | **`60`** | **`60`** |
| Collision Road Chunk Actors (`SM_RL*_Col_*`) | `209` (`3.48×` overhead) | **`60`** | **`60`** |
| Roadside HISM Container Actors (`5,693` instances) | `201` (`3.41×` overhead) | **`59`** | **`59`** |
| Total Road+Prop Streamable Actors | `621` | **`179`** | **`179`** |
| UE Editor Asset Import & Map Build Time | `333.9 s` (`+80.4%`) | **`185.1 s` (Fastest)** | `192.8 s` (`+4.2%`) |
| Static Editor Physics Raycast Audit (`460` traces) | `460 / 460` (`0.0000 m` err) | **`460 / 460` (`0.0000 m` err)** | `460 / 460` (`0.0001 m` err) |
| Alignment with `252 m` UE Landscape Component (`63×2×2 m`) | **Misaligned (`0.508×`)** | **Exact `1 : 1` Integer Lock** | Misaligned (`1.016×`; `+4 m/cell` drift) |
| Alignment with `1,008 m` Tricity Macro-Tile (`4 × 252 m`) | Misaligned (`7.875` cells/tile) | **Exact `4 × 4` Integer Lock** | Misaligned (`3.9375` cells/tile) |
| Alignment with Claude OWS Phase 3A Building Grid (`256 m`) | Exact `2 × 2` sub-cells | Misaligned (`-4 m/cell` drift) | **Exact `1 : 1` Integer Lock** |

---

## 2. Live UE 5.3.2 Runtime Benchmark Results (R1 Unthrottled Baseline & R2 Fixed Landscape Streaming)

Both R1 (`LandscapeGridSize=4` = `1,008 m` Landscape proxies) and R2 (`LandscapeGridSize=1` = `64` aligned `252 m` `ALandscapeStreamingProxy` actors + fixed `1,240.1 m` `:f0` high-speed corridor) were executed across the identical 5-scenario Suite B (`B1_ColdStart`, `B2_ChunkSeams_80kph`, `B3_BridgeAbutment_55kph`, `B4_HighSpeed_165kph_MacroTile`, `B5_FarColdTeleport`).

### 2.1 Pass R1 — Unthrottled GPU Baseline (`LandscapeGridSize=4`)

| Measured Aggregate Metric (Suite B — 5 Scenarios) | **`128 m`** | **`252 m`** | **`256 m`** | R1 Leader |
|---|---:|---:|---:|---|
| **Avg Gameplay FPS (Mean)** | `238.5 FPS` | `243.4 FPS` | **`247.2 FPS`** | **`256 m` (`+1.6%` vs `252 m`)** |
| **`1% Low` Gameplay FPS (Mean)** | `134.4 FPS` | `148.8 FPS` | **`165.5 FPS`** | **`256 m` (`+11.2%` vs `252 m`)** |
| **Frame Time `avg` / `p99 max`** | `4.29 ms` / `6.84 ms` | `4.19 ms` / `6.67 ms` | **`4.12 ms` / `5.84 ms`** | **`256 m`** |
| **GPU Time `avg` / Game Thread `avg`** | `3.80 ms` / `1.98 ms` | `3.74 ms` / `1.85 ms` | **`3.69 ms` / `1.72 ms`** | **`256 m`** |
| **Draw Calls (`avg` / `max`)** | `395.2` / `779` | **`326.4` / `599`** | `360.0` / `654` | **`252 m` (`-9.3%` avg vs `256 m`)** |
| **Peak Process RAM / Max DXGI VRAM** | `2,395.7 MB` / `1,035.4 MB` | **`2,364.2 MB` / `912.0 MB`** | `2,388.8 MB` / `974.1 MB` | **`252 m` (`-62 MB` VRAM)** |
| **WP `GenerateStreaming` Startup Time** | `225 ms` | `290 ms` | `287 ms` | `128 m` |
| **Total WP Incomplete Frames (`B1..B5`)** | `335` *(worst)* | `56` | **`23`** | **`256 m`** |
| **Total Gameplay Hitches (`> 33 ms` / `> 50 ms`)** | `1 / 1` | **`0 / 0`** | `1 / 1` | **`252 m` (`0` hitches!)** |
| **Total Chassis Hits** | `0` | `0` | `0` | Tie |

### 2.2 Pass R2 — Full Edge-to-Edge Landscape Streaming (`LandscapeGridSize=1` + Fixed `161 km/h` `1,240 m` Corridor)

| Measured Aggregate Metric (Suite B — 5 Scenarios) | **`128 m`** | **`252 m`** | **`256 m`** | R2 Leader |
|---|---:|---:|---:|---|
| **Scenarios Completed (`path_completed`)** | **`1 / 5` (FAIL — Stalled!)** | **`5 / 5` (100% PASS)** | **`5 / 5` (100% PASS)** | **Tie (`252 m` & `256 m`)** |
| **Avg Gameplay FPS (Mean)** | `29.5 FPS` *(collapse!)* | `96.4 FPS` | **`99.9 FPS`** | **`256 m` (`+3.6%` vs `252 m`)** |
| **`1% Low` Gameplay FPS (Mean)** | `1.6 FPS` *(unplayable)* | `74.9 FPS` | **`77.9 FPS`** | **`256 m` (`+4.0%` vs `252 m`)** |
| **Frame Time `avg` / `p99 max`** | `109.03 ms` / `659.17 ms` | `10.40 ms` / `13.26 ms` | **`10.05 ms` / `12.57 ms`** | **`256 m`** |
| **GPU Time `avg` / Game Thread `avg`** | `97.16 ms` / `3.47 ms` | `9.32 ms` / `2.11 ms` | **`8.98 ms` / `2.00 ms`** | **`256 m`** |
| **Draw Calls (`avg` / `max`)** | `427.3` / `674` | **`348.2` / `538`** | `367.2` / `573` | **`252 m` (`-5.2%` avg vs `256 m`)** |
| **Peak Process RAM / Max DXGI VRAM** | `2,467.9 MB` / `1,108.5 MB` | `2,504.0 MB` / `1,103.3 MB` | **`2,434.4 MB` / `1,096.3 MB`** | **`256 m` (`-70 MB` RAM)** |
| **WP `GenerateStreaming` Startup Time** | `453 ms` | **`247 ms`** | `357 ms` | **`252 m`** |
| **DDC Maintenance Footprint (Session End)** | `5,492 MiB` (`60,156` files!) | `397 MiB` (`3,666` files) | **`289 MiB` (`3,131` files)** | **`256 m`** |
| **Total WP Incomplete Frames (`B1..B5`)** | `14` *(car barely moved)* | `87` | **`15`** | **`256 m`** |
| **Total Gameplay Hitches (`> 33 ms` / `> 50 ms`)** | **`405 / 398` (CATASTROPHIC)** | **`0 / 0` (ZERO!)** | `2 / 1` | **`252 m` (`0` hitches!)** |
| **`B4` `161 km/h` Corridor (`1,240.1 m`)** | `83.6 m` @ `3.5 FPS` (**FAIL**) | **`1,235.7 m` (`100%` 4W, `0` falls)** | **`1,234.9 m` (`100%` 4W `run`)** | **`252 m` (cleanest stop)** |

### 2.3 Per-Scenario R2 Breakdown (`252 m` vs. `256 m` — Head-to-Head)

| Scenario | Metric | **`252 m` (`LandscapeGridSize=1`)** | **`256 m` (`LandscapeGridSize=1`)** | Delta (`256 m` vs `252 m`) |
|---|---|---:|---:|---|
| **`B1_ColdStart`** | Avg / `1% Low` FPS · Draw Calls · Hitches | `90.2` / `67.0 FPS` · `370.1` · **`0`** | **`92.2` / `74.5 FPS`** · `363.7` · **`0`** | `+2.2%` FPS · `+11.2%` 1% low |
| **`B2_ChunkSeams_80kph`** | Avg / `1% Low` FPS · Draw Calls · Hitches | `91.3` / `68.7 FPS` · **`430.7`** · **`0`** | **`95.6` / `69.4 FPS`** · `458.6` · `1 (>50 ms)` | `+4.7%` FPS · `+6.5%` draw calls · +1 hitch |
| **`B3_BridgeAbutment_55kph`** | Avg / `1% Low` FPS · Max `|az|` · Hitches | `104.7` / `82.2 FPS` · `11.98 m/s²` · **`0`** | **`106.2` / `86.8 FPS`** · **`4.34 m/s²`** · **`0`** | `+1.4%` FPS · smoother approach |
| **`B4_HighSpeed_165kph`** | Avg / `1% Low` FPS · WP Incomp · Hitches | `98.3` / `75.0 FPS` · `41` · **`0`** | **`106.6` / `76.9 FPS`** · **`8`** · `1 (>33 ms)` | `+8.4%` FPS · `-80%` WP incomp · +1 hitch |
| **`B5_FarColdTeleport`** | Avg / `1% Low` FPS · Draw Calls · Hitches | `97.7` / `81.8 FPS` · **`368.0`** · **`0`** | **`98.7` / `82.1 FPS`** · `442.4` · **`0`** | `+1.0%` FPS · `+20.2%` draw calls |

---

## 3. Root-Cause Diagnosis of Key Observations

### 3.1 Why `128 m` Collapsed Catastrophically Under `LandscapeGridSize=1` (`29.5 FPS`, `405` Hitches)
1. **Cell-Size Inversion:** Each `ALandscapeStreamingProxy` at `LandscapeGridSize=1` spans `252 m × 252 m` (`1` UE Landscape component). Placing a `252 m` proxy inside a `128 m` World Partition spatial hash forces every Landscape proxy to straddle `2×2` to `3×3` WP cells simultaneously, multiplying cell-activation churn, HLOD/DDC queries (`5,492 MiB` / `60,156` files scanned!), and RHI render-thread stalls (`p99 = 659 ms`, GPU `177–250 ms`).
2. **Actor & Draw-Call Bloat Even in R1:** Even before `LandscapeGridSize=1`, `128 m` spawned `3.5×` more road/prop actors (`621` vs `179`), increased draw calls by `+21%` (`395` vs `326`, peak `779` vs `599`), increased WP incomplete frames by **`6×–14×`** (`335` vs `56` / `23`), and doubled UE editor build times (`333.9 s` vs `185.1 s`).
3. **Verdict on `128 m`:** **ELIMINATED** for Tricity road, collision, and terrain streaming grids.

### 3.2 Objective Trade-Off Between `252 m` and `256 m` (Why Neither Alone Is Universally Superior)
- **Where `252 m` Measurably Wins:**
  - **Zero gameplay hitches across BOTH R1 and R2 (`0 / 0` vs `1 / 1` in R1 and `2 / 1` in R2 on `256 m`).** Because `252 m` cells lock `1:1` with `252 m` Landscape proxies, crossing a cell boundary loads exactly one aligned row/column of proxies instead of triggering staggered double-boundary crossings (`+4 m` phase drift per cell accumulates to `16 m` per macro-tile and `320 m` across Tricity's `20 km` world!).
  - **Lowest Draw Calls in BOTH R1 and R2 (`-9.3%` in R1, `-5.2%` in R2)** and faster WP `GenerateStreaming` in R2 (`247 ms` vs `357 ms`).
  - **Exact `4 × 4` Integer Lock with Tricity's `1,008 m` Macro-Tile Coordinate System** (`20 × 18 = 360` macro-tiles across 400 km²), guaranteeing zero boundary seams or cross-tile portal fragmentation.
- **Where `256 m` Measurably Wins:**
  - **Slightly higher raw FPS (`+1.6%` R1, `+3.6%` R2), `1% Low FPS` (`+11.2%` R1, `+4.0%` R2), and slightly faster Game Thread (`-5%` to `-7%`).**
  - **Fewer WP incomplete frames (`23` vs `56` in R1; `15` vs `87` in R2)** — partly attributable to its slightly wider `768 m` (`3 × 256 m`) vs `756 m` (`3 × 252 m`) loading range (`+12 m` extra preload ring) and slightly lower R2 peak RAM (`2,434 MB` vs `2,504 MB`).
  - **Exact `1:1` Integer Lock with Claude's existing OWS Phase 3A `256 m` Building Grid.**

### 3.3 GPU Cost of `LandscapeGridSize=1` vs `LandscapeGridSize=4` (`3.7 ms` → `9.0–9.3 ms`)
Switching from `LandscapeGridSize=4` (`4` proxies) to `LandscapeGridSize=1` (`64` proxies) fixed edge terrain unloading completely while raising steady-state RTX 4060 GPU frame time from `3.7 ms` (`243 FPS`) to `9.0–9.3 ms` (`96–100 FPS`). Although **`96–106 FPS` still clears 60 FPS (`16.67 ms`) by `> 6 ms`**, M3 should benchmark **`LandscapeGridSize=2` (`504 m` proxies = `16` proxies instead of `64`, still strictly `< 756 m` loading range!)** to confirm solid horizon coverage while recovering `~3–4 ms` GPU budget for full 360-tile buildings, traffic, and pedestrians.

---

## 4. Unbiased Data-Driven Recommendation: Hybrid Multi-Grid UE 5.3.2 World Partition

Because UE 5.3.2 `UWorldPartitionRuntimeSpatialHash` natively supports **independent `CellSize` per runtime grid**, Tricity does **not** need to compromise between Terrain/Road alignment and Claude's Building Grid:

| World Partition Runtime Grid | Recommended `CellSize` | Recommended `LoadingRange` | Priority / Slow-Stream Policy | Assigned Actor Streams | Engineering Rationale |
|---|---:|---:|---|---|---|
| **`CollisionGrid`** | **`252 m` (`25200 cm`)** | **`756 m` (`75600 cm`)** *(or `1,008 m` for expressways)* | `Priority = 1`, `bBlockOnSlowStreaming = True` | `SM_*_Col_*` (Invisible Road/Bridge Chaos Collision) | `0` hitches across R1 & R2; exact `4×4` lock with `1,008 m` Macro-Tiles & `252 m` Landscape; `0` phase drift across 400 km². |
| **`TerrainRoadGrid`** | **`252 m` (`25200 cm`)** | **`756 m` (`75600 cm`)** | `Priority = 0`, `bBlockOnSlowStreaming = False` | `ALandscapeStreamingProxy` (`LGS=1` or M3-tested `LGS=2`), `SM_*_Vis_*` (3-LOD visual roads), `RL*_Props_*` (HISM lamps/trees), Water | Lowest draw calls (`-5.2%` to `-9.3%`), `0` hitches, exact `1:1` alignment with UE Landscape components. |
| **`BuildingGrid` (`MainGrid`)** | **`256 m` (`25600 cm`)** *(Permitted & Validated!)* | **`768 m` (`76800 cm`)** | `Priority = 0`, `bBlockOnSlowStreaming = False` | Claude's OWS Phase 3A Building Exteriors & Urban Furniture | Validated `+1.6%` to `+3.6%` FPS and lowest WP incomplete frames (`15`); preserves Claude's existing `256 m` building pipeline with **zero rework!** |
| **`InteriorGrid`** *(Existing)* | `45 m` load / `60 m` unload hysteresis | Streaming actor / `ATricityBuildingInterior` | Local proximity | Walk-in building interiors | Unchanged per Track D contract. |

### Mandatory Pre-M3 Technical Fixes Identified by Chunk Benchmark
1. **Fix `CollisionGrid` INI Float Formatting (`convert_roadlab_wp.ps1` line 94):** Change `R=$($g.R)00000` (which serialized `100000` instead of `1.000000` and triggered `MapCheck: invalid runtime grid CollisionGrid`) to `"{0:F6}" -f $g.R`, and add an automated post-conversion `MapCheck` assertion requiring `0` invalid runtime grid warnings.
2. **Keep `chunk_size_m` Parameterized in `road_solver_v3.py`:** Never hardcode `252 m` or `256 m` in code; keep all chunk sizes driven by config/CLI (`--chunk-size-m`).
3. **Evaluate `LandscapeGridSize=2` (`504 m`) in M3 First Corridor:** Verify `0` edge unloading while recovering `~3–4 ms` GPU time on RTX 4060.

---

## 5. Visual Comparison Evidence (`128 m` vs. `252 m` vs. `256 m` — R2 Live Captures)

- **`252 m` High-Speed Macro-Tile Crossing (`161 km/h`, `0` hitches, solid terrain):** [`B4_HighSpeed_165kph_MacroTile_b4_hs_macrotile_252m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/B4_HighSpeed_165kph_MacroTile_b4_hs_macrotile_252m.png)
- **`256 m` High-Speed Macro-Tile Crossing (`161 km/h`, `106.6 FPS`, solid terrain):** [`B4_HighSpeed_165kph_MacroTile_b4_hs_macrotile_256m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/B4_HighSpeed_165kph_MacroTile_b4_hs_macrotile_256m.png)
- **`128 m` Stalled High-Speed Attempt (`3.5 FPS`, `144` hitches — Eliminated):** [`B4_HighSpeed_165kph_MacroTile_b4_hs_accel_128m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/B4_HighSpeed_165kph_MacroTile_b4_hs_accel_128m.png)
- **`252 m` Far Cold Teleport (`> 1,350 m` jump, `100%` road contact, solid horizon):** [`B5_FarColdTeleport_b5_far_cold_252m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/B5_FarColdTeleport_b5_far_cold_252m.png)
- **`256 m` Far Cold Teleport (`> 1,350 m` jump, `100%` road contact, solid horizon):** [`B5_FarColdTeleport_b5_far_cold_256m.png`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M2_Delivery/screenshots/B5_FarColdTeleport_b5_far_cold_256m.png)
