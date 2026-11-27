# Tasks 4 & 5 — Chaos Vehicle Verification & 1080p Multi-Speed Runtime Validation

**Validated Map:** `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab`  
**Runtime Configuration:** Standalone `UnrealEditor.exe -game`, `1920 × 1080` (`-ResX=1920 -ResY=1080`), `WindowsMedium` profile, `60 FPS` cap, `NVIDIA GeForce RTX 4060`  
**Chaos Vehicle Integrity:** `SportsCar_Pawn` **100% UNCHANGED** (`mass_kg = 1767.38 kg`, Front wheels `r=39 cm, w=35 cm, steer=40°`, Rear wheels `r=40 cm, w=40 cm, steer=0°`, SHA-256 `21d0e34f8366fade` verified identical in [isolation_verification.json](file:///d:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/data/isolation_verification.json))  
**Telemetry & Reproducible Routes:**
- [task4_vehicle_8scenarios_summary.json](file:///d:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/data/task4_vehicle_8scenarios_summary.json)
- [task5_1080p_multispeed_summary.json](file:///d:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/data/task5_1080p_multispeed_summary.json)
- [reproducible_test_routes.json](file:///d:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/data/reproducible_test_routes.json)
- [run_sukhna_stab_validation.py](file:///d:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/scripts/run_sukhna_stab_validation.py)

---

## 1. Task 4 — Independent Chaos Vehicle Verification (All 8 Terrains/Roads + Enter/Exit & Flip Recovery)

All 9 standalone 1080p `-game` scenarios (`T4_1` through `T4_9`) **PASSED (`all_pass = True`)** with `0` chassis collision hits, `0` shader-compile frames, and `99.6–100.0%` wheel contact across every terrain/road class:

| Scenario | Route / Surface Tested | Max Speed (km/h) | Distance (m) | Max Roll / Pitch (°) | Ang Vel p95 / Max (°/s) | Wheel Contact | Susp Travel `[min, max]` | Chassis Hits | Avg FPS / p99 Frame | Shader Frames | Status |
|---|---|---:|---:|---|---:|---:|---|---:|---|---:|---|
| **T4_1 Flat Reference** | Flat Sector 26 straight (`asphalt_M_11_19`) | `40.0` | `178.9` | `0.55°` / `4.97°` | `2.1` / `6.1` | `100.0%` | `[0.457, 0.871]` | `0` | `59.4` / `17.01 ms` | `0` | **PASS** |
| **T4_2 Graded Road** | Graded Sarovar Path (`asphalt_M_12_21..22`, Minimap ON) | `40.0` | `146.5` | `0.28°` / `4.55°` | `6.0` / `9.0` | `100.0%` | `[0.482, 0.874]` | `0` | `58.6` / `16.96 ms` | `0` | **PASS** |
| **T4_3 Curved Road** | Sweeping curved road (`asphalt_M_15_26`) | `35.0` | `146.4` | `1.12°` / `3.31°` | `3.3` / `6.3` | `100.0%` | `[0.457, 0.885]` | `0` | `59.3` / `16.97 ms` | `0` | **PASS** |
| **T4_4 Junction Traversal** | Multi-way arterial junction (`asphalt_M_13_20`) | `35.0` | `148.1` | `0.09°` / `3.76°` | `4.8` / `13.8` | `100.0%` | `[0.485, 0.923]` | `0` | `59.4` / `16.94 ms` | `0` | **PASS** |
| **T4_5 Roundabout** | Real OSM Chandigarh roundabout (`asphalt_M_11_25`) | `25.0` | `106.3` | `0.71°` / `2.65°` | `25.8` / `29.5` | `100.0%` | `[0.500, 0.791]` | `0` | `59.3` / `16.96 ms` | `0` | **PASS** |
| **T4_6 Kerb Transition** | `+7.4 m` excursion: `asphalt → +7 cm beveled kerb → pavement → Landscape → return` | `25.0` | `125.7` | **`4.70°`** / `3.98°` | `14.3` / `26.9` | `99.6%` | `[0.072, 1.000]` | `0` | `58.9` / `16.95 ms` | `0` | **PASS** |
| **T4_7 Off-Road Terrain** | 100% pure open grass meadow (`SUKHNA_Stab_Landscape`) | `25.1` | `82.9` | `3.92°` / `5.39°` | `3.7` / `5.9` | **`100.0%`** | `[0.493, 0.818]` | `0` | `59.2` / `16.95 ms` | `0` | **PASS** |
| **T4_8 Tile Boundary Seam** | `512 m` macro-tile seam (`M_12_22 → M_12_23`, Uttar Marg) | `50.0` | `116.2` | `0.98°` / `5.25°` | `10.3` / `23.0` | `100.0%` | `[0.247, 0.922]` | `0` | `59.0` / `16.97 ms` | `0` | **PASS** |
| **T4_9 Enter/Exit, Walk & Recovery** | `E` exit → walk `38.1 m` → `E` re-enter → deliberate `flip` → `BackSpace` recovery → drive | `74.0` | `47.0` (+`38.1` walk) | `3.14°` / `4.70°` (post-rec) | `5.0` / `12.8` | `99.9%` | `[0.459, 1.000]` | `0` | `57.3` / `17.05 ms` | `0` | **PASS** |

### Key Task 4 Verification Findings
- **Kerb transition (`T4_6`) confirmed across all 5 collision layers:** Telemetry explicitly recorded continuous traversal over `SUKHNA_Stab_Road_asphalt_M_12_21`, `SUKHNA_Stab_Road_kerb_M_12_21`, `SUKHNA_Stab_Road_pavement_M_12_21`, `SUKHNA_Stab_Landscape`, and back onto `SUKHNA_Stab_Road_asphalt_M_12_22` with only `4.70°` peak roll and `0` chassis snag/impacts (proving the beveled `+7 cm` `11.3°` mountable kerb & non-colliding `visual_skirt` completely eliminated edge-tilting/catching without altering vehicle physics).
- **Pure off-road terrain (`T4_7`):** `100.0%` four-wheel contact across `82.9 m` of rolling `SUKHNA_Stab_Landscape` grass meadow (`Z ∈ [56.29, 59.23] m`), peak roll `3.92°`, `0` snags or holes.
- **Enter/Exit, Safe Exit Grounding, Walking & Flip Recovery (`T4_9`):** Player exited cleanly via `E` onto Sarovar Path, walked `38.1 m` on foot (`Z > 58.6 m` continuously), re-entered via `E`, survived deliberate `flip` event, recovered upright via `BackSpace` (`< 15°` roll), and accelerated smoothly to `74.0 km/h`.

---

## 2. Task 5 — Repeatable 1080p Multi-Speed Standalone Runtime Validation

All 6 repeatable 1080p (`1920 × 1080`) multi-speed runtime scenarios **PASSED (`all_pass = True`)** with `0` shader-compile frames and `0` World Partition incomplete frames:

| Scenario | Target / Measured Speed | Weather & Traction | Distance (m) | Max Roll / Pitch (°) | Wheel Contact | Chassis Hits | Avg FPS | Live HUD 1% Low (excl. PNG I/O) | Telemetry 1% Low (incl. PNG I/O) | p99 Frame Time | Hitches >33 ms (Shots Taken) | Shader Frames | Status |
|---|---|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| **T5 Walk (~5 km/h)** | On-foot walk + `E` exit/re-enter | `ClearSummerDay` (`Dry`) | `30.6` (walk) | `0.28°` / `1.99°` | `100.0%` | `0` | `58.0` | `58.3` (walk) | `13.3` | `17.03 ms` | `2` (`1` shot + pawn swap) | `0` | **PASS** |
| **T5 20 km/h Lakefront** | `20.0 km/h` | `ActiveMonsoonRain` (`Wet`) | `117.2` | `1.16°` / `5.06°` | `100.0%` | `0` | `58.7` | **`58.5`** | `19.5` | `38.07 ms`\* | `17` (`1` shot + rain FX start) | `0` | **PASS** |
| **T5 40 km/h Sarovar Path** | `40.0 km/h` | `ClearSummerDay` (`Dry`) | `216.0` | `0.28°` / `4.55°` | `100.0%` | `0` | `59.0` | **`59.1`** | `22.4` | **`16.94 ms`** | `2` (`2` shots → **`0` gameplay hitches**) | `0` | **PASS** |
| **T5 60 km/h Uttar Marg** | `60.0 km/h` | `GoldenHourEvening` (`Dry`) | `376.8` | `1.01°` / `5.32°` | `100.0%` | `0` | `59.2` | **`58.8`** | `24.7` | **`16.97 ms`** | `2` (`2` shots → **`0` gameplay hitches**) | `0` | **PASS** |
| **T5 80 km/h Arterial** | `78.8 km/h` | `ClearSummerDay` (`Dry`) | `518.9` | `0.55°` / `4.98°` | `99.8%` | `0` | `59.6` | **`58.9`** | `35.3` | **`16.92 ms`** | `1` (`1` shot → **`0` gameplay hitches**) | `0` | **PASS** |
| **T5 120 km/h High-Speed** | **`117.8 km/h`** | `ClearSummerDay` (`Dry`) | `815.7` | `3.81°` / `4.97°` | `99.2%` | `0` | `59.2` | **`59.0`** | `25.8` | **`16.91 ms`** | `2` (`2` shots → **`0` gameplay hitches**) | `0` | **PASS** |

\* *Note on frame-time reporting:* `TricityDriveTest` takes synchronous 1920×1080 PNG screenshots (~`205–225 ms` disk write each), which accounts for `1` or `2` wall frames `> 33 ms` per scenario (`hitches_gt_33ms == num_shots` on `40/60/80/120 km/h`, confirming **zero gameplay frame hitches** during driving!). Both the raw telemetry `true_1pct_low_fps` (which includes synchronous PNG-write frames) and the live on-screen `AmityPerfBenchmark` `1% Low` (`58.5–59.1 FPS`, steady-state driving) are reported transparently above. In `T5_20kph_lakefront_monsoon`, Niagara rain curtain activation added `16` brief `33–50 ms` frames (`hitches_gt_50ms = 1`, which was the PNG write), settling cleanly to `60.0 FPS / 58.5 1% Low` by capture time.

---

## 3. Before vs After Standalone Runtime Comparison (`Tricity_SukhnaLake` vs `Tricity_SukhnaLake_Stab`)

| Runtime Metric (`ClearSummerDay` Sarovar Path @ 40 km/h) | Baseline (`Tricity_SukhnaLake`, `SK1`) | Stabilized (`Tricity_SukhnaLake_Stab`, `T5_40kph`) | Improvement |
|---|---|---|---|
| **Visible Unexplained Terrain Holes / Blue Voids** | Massive (`~32%` lower screen, blue/white/cream voids) | **`0`** (`0.00–0.02%` verified across all 1080p shots) | **ELIMINATED** |
| **Shader-Compile Frames During Gameplay** | `804–1,038` (`Preparing Shaders: 3,984`) | **`0`** | **100% ELIMINATED** |
| **Frame Hitches > 33 ms (excl. PNG capture)** | `109` (`max = 555.7 ms`, `1% low = 3.77 FPS`) | **`0`** (`p99 = 16.94 ms`, live `1% low = 59.1 FPS`) | **100% ELIMINATED** |
| **Fall-Throughs / Unintended Launches / Rollovers** | Vehicle drove over visually missing terrain; kerb tilts | **`0`** fall-throughs, **`0`** launches, **`0`** rollovers, **`0`** chassis hits | **PASS** |
| **Water Covering Dry Land** | `0` (verified sky void, not water) | **`0`** (`wb_sukhna_lake` strictly within shoreline) | **PASS** |
| **Floating / Buried Building Foundations** | `114` buried floors, `+517.8 cm` OBB road overhang | **`0`** buried, **`0`** floating, **`0`** road overhangs | **FIXED** |
| **Minimap Representation** | Broken (fell back to 32 m indoor Amity radar) | **Live Sukhna Lake vector map** (`799 roads · 260 bldgs`, `SAROVAR PATH`, `PROMENADE`, lake outline) | **FIXED** |
| **VRAM Footprint (`1920×1080` Medium)** | `~2.4 GB` + shader stalls | **`2.27–2.49 GB / 7.19 GB`** (`GPU 5.6–6.1 ms`) | **STABLE** |

---

## 4. Acceptance Criteria Checklist (Task 5 Gate)

- [x] **Zero visible unexplained terrain holes** (verified visually and via automated pixel audit across all Task 4 & Task 5 1080p screenshots + Plate 3/4/5)
- [x] **Zero vehicle or player fall-throughs** (`min_z > 49.3 m` across all 15 scenarios; `0` misses across 240/240 UE5 Landscape raycasts)
- [x] **Zero unintended launches or rollovers** (max roll `0.09°–4.70°` across all 15 scenarios, even crossing `+7 cm` kerb onto grass shoulder and at `117.8 km/h`)
- [x] **Zero disconnected road segments along tested routes** (`100%` path completion across all driving scenarios, `0 mm` junction seam mismatch, `0` chassis hits)
- [x] **Zero water covering unrelated dry land** (`0` water triangles flooding dry land `> 2 cm`; lake strictly confined to `Z = 52.91 m` basin)
- [x] **Zero floating building foundations** (`0/260` buried floors, `0/260` floating plinths, exact concave extrusions)
- [x] **Stable road-to-terrain transitions** (`0` asphalt poke-throughs, smooth beveled `+7 cm` kerbs, `T4_6` roll `4.70°` crossing kerb + sidewalk + grass)
- [x] **Repeatable performance metrics recorded** (Avg FPS `58.0–59.6`, Live 1% Low `58.3–59.1`, Telemetry 1% Low `13.3–35.3` incl. PNG writes, `p99 = 16.91–17.03 ms` dry, `0` shader-compile frames)
- [x] **Complete Sukhna Lake minimap verified in standalone `-game`** (`AmityMinimap.cpp` updated & verified across Sunny, Monsoon, Golden Hour, Walk, and 120 km/h)
- [x] **All automated geometry/runtime tests pass (`T1–T7`)** ([test_sukhna_stabilization.py](file:///d:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/scripts/test_sukhna_stabilization.py) exit code `0`)
- [x] **Legacy maps, legacy compiled data, `SportsCar_Pawn` physics, and Claude's `OpenWorldStreaming/` untouched** ([isolation_verification.json](file:///d:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/data/isolation_verification.json))

**Tricity world expansion remains PAUSED pending explicit approval.**
