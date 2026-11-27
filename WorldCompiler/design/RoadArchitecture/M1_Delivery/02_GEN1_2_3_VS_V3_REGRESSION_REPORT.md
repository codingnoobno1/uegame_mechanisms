# 02 — Gen 1 / Gen 2 / Gen 3 vs Canonical Road Solver V3 Regression Report (Milestone M1)

**Target Benchmark Region:** Mohali Sector 82A (`[-1008..+1008] m`, `2×2` Macro-Tiles = `4.06 km²`, Copernicus GLO-30 EGM2008 `H0 = 299.593 m`)  
**Baseline Evidence:** [`01_EXISTING_ROAD_SYSTEM_AUDIT.md`](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/01_EXISTING_ROAD_SYSTEM_AUDIT.md) & [`Compiled_v2/sector82a_pilot_south/road_grading_and_collision.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/road_grading_and_collision.json)  
**V3 Isolated Output:** [`Compiled_v3_pilot/mohali_82a_amity/compile_summary_v3.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_pilot/mohali_82a_amity/compile_summary_v3.json)  
**Legacy Generators Status:** Preserved intact and unmodified (`road_geometry.py`, `roads_3d.py`, `compile_sukhna_stab.py`, `compile_sector82a_v2.py`).

---

## 1. End-to-End Quantitative Regression Matrix (Mohali Sector 82A)

| Metric | Gen 1 (`road_geometry.py` Flat) | Gen 2 (`roads_3d.py` TerrainLab / Sukhna) | Gen 3 (`compile_sukhna_stab.py` / `Compiled_v2`) | **Canonical V3 (`road_solver_v3.py`, M1 Pilot)** | Regression Verdict |
|---|---|---|---|---|---|
| **Road Classifier** | Fixed OSM-tag table (`classify_features.py`) | Fixed OSM-tag table | Fixed OSM-tag table | **16-class functional + 7V/V8 + footprint-calibrated `RC11`** | **IMPROVED** |
| **Graph Edges (82A)** | `702` | ~`707` | `707` | **`707`** | **EXACT PARITY** |
| **Junctions (82A)** | `413` (`+1.0 m` fan) | ~`416` (`+1.0 m` fan) | `416` (`+1.0 m` fan) | **`415`** (analytical curb-fillet, `415/415` valid, `0` self-intersections) | **IMPROVED** |
| **3D Lanes / Connections** | `1,400` / `2,784` (+ `1,400` UE spline actors) | ~`1,413` / ~`2,820` | `1,413` / `2,820` | **`1,420` / `2,851`** (data-only; `0` spline actors) | **IMPROVED** |
| **Macro-Tile Road Portals (`97`)** | `97 / 97` | `97 / 97` | `97 / 97` | **`97 / 97` (`100.0%`)** | **EXACT PARITY** |
| **Chunk Size & Mesh Buckets** | Hardcoded `128 m` (`625` buckets, `2,025` UE actors) | Hardcoded `128 m` | Hardcoded `128 m` (`211` tiles / `881` layer buckets) | **Configurable (`252 m` default: `60` visual + `60` collision chunks; also verified at `128 m`)** | **IMPROVED** |
| **4-Stream Layer Separation** | No (flat combined) | No | Partial (collision policy only) | **Strict 4-stream (`visual` / `collision` / `navigation` / `roadside_anchors`)** | **IMPROVED** |
| **Visual / Collision Triangles** | `80,495` (flat) | ~`190,000` | `233,526` | **`218,581` visual / `86,380` collision (`-60.5%` physics load)** | **IMPROVED** |
| **Buried Asphalt Vertices** | N/A (flat slab) | `1,012` (Sukhna) | **`0`** (`min +6.24 cm`) | **`0`** (`min +6.33 cm`, pilot `min +6.86 cm`, `p50 +10.71 cm`) | **IMPROVED** |
| **Arterial Max Grade** | `0%` (flat) | `289.3%` spike (Sukhna) | `6.00%` (`p99 4.45%`) | **`6.00%`** (`p99 3.17%`) | **IMPROVED** |
| **Local Max Grade** | `0%` (flat) | `>100%` spike | `15.71%` (82A stub) / `42.93%` (Sukhna) | **`8.00%` EXACT CAP** (short local-stub outlier eliminated!) | **FIXED** |
| **Pilot Window Max Grade** | `0%` (flat) | N/A | `2.39%` | **`0.91%`** | **IMPROVED** |
| **Abrupt Grade Kinks (`> 5%`)** | N/A | Severe | `0` (with `0` bridges) | **`0`** (even WITH all `6` live 3D bridges!) | **PARITY + BRIDGES** |
| **Junction Max Seam Error** | Flat Z | `0.000 m` | `0.000 m` | **`0.000000 m`** | **EXACT PARITY** |
| **Kerb Profile (Chaos Physics)** | `+15 cm` vertical | `+15 cm` sheer vertical | `+7 cm / 35 cm` (`11.31°`) beveled | **`+7 cm / 35 cm` (`11.31°`) beveled, `383` overlaps suppressed** | **PRESERVED** |
| **Bridges Supported (82A / Sukhna / TerrainLab)** | `0` | `4` (TerrainLab) | **`0`** (`bridges = []`!) | **`6` (82A) / `7` (Sukhna) / `4` (TerrainLab) — `0` silently discarded!** | **FIXED** |
| **Retaining Walls (`drop > 1.8 m`)** | `0` | Yes | `0` | **`18` segs (82A) / `4` (Sukhna) / `12` (TerrainLab)** | **RESTORED** |
| **Legacy Fan/Overshoot 7 Conflicts** | `85.814 m²` (`7` flags) | Same spline overshoot | `85.814 m²` (`7` flags) | **`0.949 m²` (`6 / 7` exact `0.000 m²`, `-98.9%`!)** | **FIXED** |
| **Claude Southern Pilot 9 Conflicts** | `39.775 m²` (`9` flags) | Same | `39.775 m²` (`9` flags) | **`7.039 m²` (`5` exact `0.000 m²`, `6 / 9` cleared, `-82.3%`, `0` buildings moved!)** | **UNBLOCKED** |
| **Region Building Conflicts (`> 0.5 m²`)** | `134` (`1,016.26 m²`) | Same | `134` | **`81` (`768.72 m²`, `55` cleared + `47` reduced, `0` moved!)** | **IMPROVED** |
| **Dependency-Aware Layer Invalidation** | None | None | Whole-region only | **947 chainage units × 15 SHA-256 components + `locked_manual`** | **NEW CAPABILITY** |
| **Deterministic Bit-Exact SHA-256** | Partial | Partial | Timestamps in manifest | **100% bit-identical across 2 clean runs (`130+` files, `0` diffs)** | **VERIFIED** |

---

## 2. Classification Distribution Shift (Mohali Sector 82A — 451 Classified Halo Ways)

| Road Class (V3 Finalized 16-Class Schema) | Ways | Width Source / Notes |
|---|---:|---|
| `RC05_UrbanArterial` | `8` | Regional primary/secondary arterials (`14.0 m` / `7.0 m` oneway) |
| `RC08_ModernCommercialAvenue` | `55` | Developing IT City / Aerocity tertiary commercial avenues |
| `RC10_ResidentialStreetV6` | `211` | Standard residential streets (`6.0 m`) |
| `RC11_NarrowResidentialLane` | `85` | Narrow access lanes & `62` footprint-calibrated unmarked streets (`4.2 m`) |
| `RC13_DevelopingConstructionRoad` | `4` | Active Sector 82A construction roads (`6.0 m`) |
| `RC15_LakesideRecreationalV7` | `88` | Pedestrian walkways / footpaths (`2.4 m`) |
| **Total** | **`451`** | **`363` vehicular + `88` footpaths; `0` silently discarded** |

---

## 3. Explicit Runtime Performance Disclaimer (Safeguard #11)

Per Safeguard #11, the Phase 4B runtime targets (`<= 0.5 ms` GPU road pass, `<= 250` active road draw calls, `<= 80 MB` active road memory) remain **unbenchmarked targets** in M1. Offline M1 evidence proves dramatic structural reductions (`881` Gen 3 tile buckets → `60` V3 `252 m` visual chunks; `2,025` Gen 1 UE actors → `60` visual + `60` collision chunks + data-only navigation; `86,380` collision tris vs `218,581` visual tris), while actual UE 5.3.2 GPU/CPU/memory telemetry will be measured live in **Milestone M2 (`Tricity_RoadLab`)**.
