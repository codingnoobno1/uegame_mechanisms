# 16 — Two-Tile Streaming Pilot Runtime Validation (`MT_m001_m001` + `MT_p000_m001`)

- **Isolated Target Map:** `/Game/Tricity_UT/Simulation/Tricity_TwoTilePilot_82A`
- **UE Builder Script:** [`build_two_tile_pilot_ue.py`](file:///D:/uegame/amityhorror/WorldCompiler/tricity/build_two_tile_pilot_ue.py) (`py_compile` verified; Slate post-tick shader/physics settle + `X = 0` border raycast audit)
- **Lock-Aware Runner:** [`run_phase3b_ue_validation.py`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Scripts/run_phase3b_ue_validation.py) (`--suite twotile`)
- **Offline Compilation Verification:** **PASS (`0` `u16` border steps, `0` buried asphalt, `0` buried floors, `68 / 68` unit tests)**
- **UE 5.3.2 Runtime Execution Status:** **`DEFERRED_PENDING_CLAUDE_LOCK_RELEASE`**

## 1. Verified Offline Seam & Grounding Proof (`MT_m001_m001 ↔ MT_p000_m001`)

| Metric | Measured Offline Value | Target | Status |
|---|---|---|---|
| Macro-tile coverage | `2,016 × 1,008 m` (`1009 × 505` verts, `8 × 4` Landscape components) | Exact `2` macro-tiles | **PASS** |
| Shared `X = 0.0 m` `uint16` terrain seam step (`505` border vertices) | **`0` steps (`0.0000 cm`)** | `0` steps | **PASS** |
| Vertical datum (`EPSG:3855` EGM2008) | `299.593 m` (`ZScale = 200.0`) | Common Tricity datum | **PASS** |
| Road clearance (`211` compiled tiles) | `min +6.24 cm` region / `+6.25 cm` pilot (`0` buried asphalt) | `>= +5.0 cm` | **PASS** |
| Grounded buildings (`MT_m001_m001` + `MT_p000_m001`) | `0` buried floors, `0` floating plinths | `0` / `0` | **PASS** |
| Vegetation collision policy (Milestone 13 fix) | `enable_collision = False` on `STF` tree/bush HISMs | Eliminates Chaos tree-launch | **PASS** |

## 2. Ready-to-Execute Bidirectional Seam & Benchmark Protocol

Deferred cleanly while `claude-ows` (`pid: 49624`) holds `D:\uegame\UNREAL_EXCLUSIVE.lock`. Once free, `run_phase3b_ue_validation.py --suite twotile` automatically executes:
1. Build `/Game/Tricity_UT/Simulation/Tricity_TwoTilePilot_82A` using `Compiled_v2` heightfield slice, `MI_Tricity_*` road/plaster/brick/RCC/roof materials, and tagged macro-tile actor ownership (`tile:MT_m001_m001`, `tile:MT_p000_m001`).
2. `20`-point UE5 Chaos physics vertical raycast across `X = -10 cm` vs `X = +10 cm` (`Y ∈ [-950, -40] m`) verifying runtime collision height continuity.
3. Standalone `1920 × 1080` `-game` bidirectional seam drive (`TwoTile_Seam_Forward_60cap` & `TwoTile_Seam_Reverse_60cap`) plus Configurations **A–F** (`Bench_A_TerrainOnly`, `Bench_B_TerrainRoads`, `Bench_C_TerrainRoadsVeg`, `Bench_D_TerrainRoadsBld`, `Bench_E_Complete` uncapped & 60-cap, `Bench_F_AndroidLow_DesktopSim`).

```powershell
Set-Location D:\uegame\amityhorror\WorldCompiler
.\.venv\Scripts\python.exe AssetPipeline\Scripts\run_phase3b_ue_validation.py --suite twotile
```
