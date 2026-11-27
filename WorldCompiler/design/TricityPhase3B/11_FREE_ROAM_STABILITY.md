# 11 — Free-Roam Vehicle Stability & Physics Root-Cause Audit (Milestone 13)

## 1. Evidence Reviewed Before Proposing Any Vehicle Changes

- **15-Scenario Scripted Regression Telemetry (`Tricity_SukhnaLake_Realism`):**
  - [`regression_task4_realism_summary.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/regression_task4_realism_summary.json) (`9/9 PASS`, `0` chassis hits on centerline roads, `max_abs_roll = 4.68°`, `max_abs_pitch = 5.42°`, `99.6–100%` wheel contact)
  - [`regression_task5_realism_summary.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/regression_task5_realism_summary.json) (`6/6 PASS`, `20–120 km/h`, `0` chassis hits, `max_abs_roll = 3.81°`, `max_abs_pitch = 5.35°`)
- **UE 5.3.2 Physics Raycast Audit (`ue_sukhna_realism_build_report.json`):**
  - Landscape collision vs `uint16`: `0` misses, `0.02 cm` p95 / `0.08 cm` max.
  - Road centerline: `0` landscape pokes, `0` building overhangs, `0.00 cm` median error.
  - **CRITICAL FINDING ON ROAD EDGES:** `road_edge_step_cm` had **`55` samples `> 10 cm`** (`min = -20.56 cm`, `max = +982.16 cm` adjacent walls) and `road_shoulder_2_5m_cm` dropped to **`-48.14 cm`**!
- **Enter/Exit Physics (`TricityVehicleEnterExit.cpp`):** Verified `FindExitSpot` tests RHD driver door (+Y right), left, rear, front, and roof fallback with walkable normal `>= 0.7`, capsule overlap test, and cabin line-of-sight.

## 2. Established Root Causes (Prior to Any Vehicle Suspension/Mass Tuning!)

| Free-Roam Defect | Verified Root Cause | Realistic Collision vs Physics Bug | Root-Cause Fix |
|---|---|---|---|
| **Near-vertical vehicle tilting & abnormal launches near trees** | **11 tree HISM species** in `compile_sukhna_realism.py` had `collide: True` (`BlockAll`). `SM_Realism_Palm_01/02` used **`CTF_USE_COMPLEX_AS_SIMPLE` (`double_sided_geometry=True`)** on tapered trunks & fronds, and `STF` trees expose flared-root / low-branch hulls. Chaos `39 cm` front wheels climb angled complex triangles and trigger explosive upward penetration impulses! | **Erroneous physics collision geometry** (trees should stop a bumper cleanly, never act as launch ramps!) | Remove `CTF_USE_COMPLEX_AS_SIMPLE` from all trees; use clean vertical simple trunk capsules (`r = 22–28 cm`) OR non-blocking HISM foliage with dedicated trunk-only vertical colliders. Enforced in `build_two_tile_pilot_ue.py` (`enable_collision=False` on foliage HISM) and ready for Sukhna Realism Pass 3! |
| **Off-road instability & sudden chassis hits off road edges** | `55` unkerbed road edges have `-20..-48 cm` shoulder steps; `LM01_MainEntrancePlaza` drops `4.6 m` vertically at `(6704, 11552)` (`57.465 m → 52.875 m`), and dam backslopes reach `26.1°` directly behind the promenade where `SportsCar_Pawn`'s low `~22 cm` front wedge bumper digs into terrain transitions. | **Geometry/grading step bug** + **expected sports-car ground clearance limit on steep embankments** | Keep road batter grading smooth (`10 m` cosine batter + `<= 7 cm` beveled mountable kerbs at `11.3°`), add perimeter stone/bollard barriers around the elevated entrance plaza drop-off, and distinguish paved roads from steep `>18°` off-road hillsides. |
| **Abrupt geographical map edges** | `Tricity_SukhnaLake_Realism` (`4,032 × 4,032 m`) has **no perimeter containment volumes** along `X = 5700/9732` or `Y = 9600/13632`; driving past perimeter roads drops into empty sky void. | **Missing boundary containment** | Add soft perimeter containment (`BlockingVolume` + safe-road auto-return buffer `35 m` inside the landscape border) on bounded simulation maps until continuous corridor tiles connect. |
| **Safe vehicle exit beside deep water** | `TricityVehicleEnterExit.cpp::FindExitSpot` traces `ECC_Visibility` straight through translucent water to the lakebed (`Z = 48 m`) without rejecting `TricityWaterVolume` overlaps. | **Edge-case exit check gap** | Reject candidate exit spots whose `Spot.Z` lies below active `TricityWaterVolume` water surface (fall back to opposite door or roof!). |
| **Sparse peripheral areas outside pilot** | Outside the `300 × 300 m` pilot & approach corridor, `compile_sukhna_realism.py` thinned groundcover to an `18 m` lattice to stay within ~43k HISM instances. | **Intentional performance budget trade-off** | Keep dense vegetation in active driving corridors and rely on macro Landscape color breakup + medium-distance shrub clusters (`VegTier1`) where VRAM/draw-call budgets allow. |

## 3. Policy on Vehicle Mass, Suspension & CoM

Per Milestone 13, **DO NOT alter `SportsCar_Pawn` mass (`1,767.4 kg`), suspension stiffness, or center of mass** (`Tricity_VehicleLab` parity must remain unbroken!). Every verified defect above is solved cleanly at the **world collision & boundary layer** first, then re-tested with unrestricted free-roam scenarios (kerb crossings, median crossings, U-turns, emergency braking, off-road driving, and flip recovery) alongside all 15 passing regression scenarios.
