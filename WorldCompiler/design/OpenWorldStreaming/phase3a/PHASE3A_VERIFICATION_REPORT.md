# Phase 3A verification report — 2026-11-25 (in progress, blocked)

Labels: **VERIFIED** = measured/seen in Unreal this session; **INFERRED** = follows from verified data; **UNVERIFIED** = not yet tested.
Machine: RTX-class GPU (VRAM budget 7,189 MB), 16 GB RAM, UE 5.3.2, `-game` from the editor binary, 1920×1080, vsync off, uncapped.
All numbers below are from editor `-game` runs (not a cooked build); cooked RAM is typically much lower (Sukhna: 1.1 GB cooked vs 3.9 GB editor-game).

Evidence lives in `Saved/TricityCaptures/OWS_Phase3A/`:
`verify_01/` (full pass), `verify_03/` (far-LOD re-check), `*/report/` (contact sheets + `view_metrics.csv` with frame time, GPU time,
draw calls, triangles, RAM, VRAM and the LOD each building actually selected per view).

## 1. What was run (VERIFIED)
| Pass | Map | Shots | Result |
|---|---|---|---|
| LOD lab, `r.ForceLOD 0..3` | OWS_LODLab | 4 × 33 | ran; defects below |
| Reference street views | OWS_RefStreet | 10 | ran |
| Walk to enterable PG | OWS_RefStreet | 3 | ran, but did not test the PG (harness bug, fixed) |
| Pilot views 5 m–2 km | OWS_PilotSouth_Src | 76 | ran |
| Drives R1–R6 + Insights trace | OWS_PilotSouth_Src | 11 | 1 of 5 routes completed (route bug, fixed) |

## 2. Measurements (VERIFIED, verify_01)
**Forced LOD, averages over 33 lab views (6 building families + 4 construction stages):**

| Forced LOD | Triangles | Draw calls | Frame ms | GPU ms |
|---|---|---|---|---|
| 0 | 49,957 | 91 | 3.90 | 2.71 |
| 1 | 12,727 | 86 | 4.09 | 2.70 |
| 2 | 2,267 | 67 | 4.09 | 2.70 |
| 3 | 1,694 | 66 | 4.27 | 2.69 |

LOD geometry reduction works: −75 % at LOD1, −95 % at LOD2, −97 % at LOD3.

**Pilot (63 buildings + 43 construction + context), selected LOD per distance (attached PG camera):**

| Camera | Frame ms | GPU ms | Draw calls | Triangles | Buildings at L0/L1/L2/L3 |
|---|---|---|---|---|---|
| 5 m | 3.70 | 2.97 | 154 | 185,825 | 5 / 27 / 28 / 42 |
| 25 m | 4.18 | 2.74 | 458 | 312,668 | 5 / 23 / 32 / 42 |
| 100 m (40 m up) | 5.38 | 2.71 | 1,231 | 188,188 | 0 / 10 / 50 / 42 |
| 300 m | 5.03 | 2.91 | 1,194 | 123,183 | 0 / 0 / 60 / 42 |
| 750 m | 4.22 | 3.04 | 1,517 | 139,528 | all 102 at L3 |

All 76 pilot views: average frame 4.15 ms, worst p99 12.6 ms, draw calls max 2,096, process RAM max 2,955 MB, VRAM max 952 MB.
(The constant 42 buildings at L3 are the construction satellite ~1 km away — expected.)

**Drives** (R3, 3.8 km at 80 km/h, completed): frame avg 4.0 ms, p99 5.8 ms, p99.9 7.9 ms, draw calls max 1,511, peak RAM 2.9 GB,
0 collisions. Every ~320 ms "hitch" in all runs is flagged `during_screenshot` — capture cost, not gameplay.

**Streaming:** the pilot maps are non-World-Partition, so these runs contain **no** streaming transitions (`stream_teleports = 0`).
Streaming-transition evidence needs the WP variants (item 4) — UNVERIFIED.

## 3. Defects found and fixed
| # | Defect (VERIFIED in screenshots/data) | Root cause | Fix | Status |
|---|---|---|---|---|
| D1 | LOD2/3 showed bumpy grey plaster, no windows; construction brick turned navy at LOD1+ | old LOD import kept far-LOD sections on material slot 0 | builder sets each LOD section's slot explicitly (`set_lod_material_slot`) | code done, **not yet re-verified** |
| D2 | Facade atlas texture never existed in Unreal | UE 5.3 Interchange ignores `destination_name` → saved as `OWS_FacadeAtlas`; `M_OWS_FacadeFar` compiled with no texture | rename on import; new `M_OWS_FacadeFar_v2`; `MI_OWS_FacadeFar` re-parented (same path) | **fixed and present** (`T_OWS_FacadeAtlas`) |
| D3 | New single-asset LOD path rendered LOD0 at every LOD (verify_03) | `copy_mesh_to_static_mesh` with deferred post-edit left LOD1–3 without mesh data | old import path is default again; copy path only with `OWS_LODMODE=copy` | code done; **the 10 representative assets are currently in the broken D3 state** until the next rebuild |
| D4 | Drives R1/R2/R4 stalled against building corners | route points 30–50 m apart; pure-pursuit aimed corner-to-corner | paths densified to 3 m, 12–15 km/h within 20 m of sharp turns | code done, UNVERIFIED |
| D5 | R6 "completed" at t = 0 | route ends at its start; harness ends within 4 m of last point | loop routes trimmed 30 m short | code done, UNVERIFIED |
| D6 | Walk started at the PlayerStart, 119 m from the PG | harness `Teleport()` moved only the car | on foot it now moves the possessed character (`TricityDriveTest.cpp`, editor module compiled OK) | UNVERIFIED |
| D7 | Interior shots faced partition walls | camera at centroid looking +X | camera 1 m inside the front door looking in, plus a doorway-from-street view | UNVERIFIED |

Also found (not fixed — geography): building `ovt_e42b9650…` overlaps its road by 0.55 m (`road_gap_m = −0.553`); its corner sits in the R1/R4 turn.

## 4. Observations that matter for the next steps (INFERRED)
- Far LODs cut triangles but **not draw calls**: at 750 m, 102 buildings all at L3 still cost ~1,500 draw calls. Per-building far meshes will not scale;
  neighbourhood HLOD (item 5) is the lever for distance draw calls.
- GPU time stays ~2.7–3.0 ms everywhere in the pilot — the pilot is CPU/draw-call bound, not GPU bound.
- Editor `-game` RAM 2.9 GB for the pilot; a cooked build will be far lower.

## 5. Blocked (2026-11-25 23:56)
Between 23:53 and 23:56 eight new plugins were added and enabled in `amityhorror.uproject`
(TricityAudio, TricityCore, TricityInventory, TricityMap, TricityPhone, TricityRendering, TricityUI, TricityWeapons) without being compiled.
Every Unreal launch now stops: *"Plugin 'TricityInventory' failed to load because module 'TricityInventory' could not be found."*
Not touched by Claude (not our work). Unreal verification resumes after their owner builds the editor target.

## 6. Status of the 10-item plan
| Item | Status |
|---|---|
| 1 Six families + four construction stages in Unreal | LOD0/LOD1 VERIFIED visually; far LODs failed → fixed in code, re-verification blocked |
| 2 Reference street, PG traversal, house/shop | street views VERIFIED (look acceptable); walk/interiors invalid in pass 1 → harness fixed, re-run blocked |
| 3 Antigravity 82A terrain handoff | no published handoff found |
| 4 Grid benchmarks 256/768 vs 128/384 vs split | not started (needs WP variants) |
| 5 Neighbourhood HLOD | not started; §4 shows it is needed for draw calls |
| 6 Predictive streaming | not started |
| 7 Residency budgets | not started; first numbers in §2 |
| 8 Corridor context | not started |
| 9 Mohali/Chandigarh profiles | not started |
| 10 Coordinate with Antigravity | shared lock in use; plugin block reported |

## 7. Resume — recovery plan Priorities 1–2 (prepared 2026-11-26, waiting for Antigravity to release the lock)
One command: `powershell -ExecutionPolicy Bypass -File WorldCompiler\ows_arch\run_p1_p2.ps1`
- Refuses to start while any lock file exists (also stale ones) or any Unreal/game process runs.
- **Stage → validate → promote**: the 10 assets are built into `/Game/Tricity_UT/OWS_Phase3A/Staging/…`; a *separate* editor process
  (= reload from disk) runs `ows_validate.py`: LOD count, sections per LOD, triangles read back from each LOD vs the generator (±2 %),
  LOD1+ fewer triangles than LOD0, every LOD's materials vs the generator, LOD2/3 all `MI_OWS_FacadeFar` → `M_OWS_FacadeFar_v2` →
  `T_OWS_FacadeAtlas`, far-LOD UV bounds inside the atlas. A check that cannot run counts as a failure. Production assets are deleted
  only for assets that passed; failing assets keep the current production version.
- **Stale reports rejected**: every batch has a run id; `run_batches.ps1` accepts a report only with the same run id, a start time
  after launch, a finish time, exit code 0 and status ok; the chain stops otherwise. `run_ows_test.ps1` exits non-zero when no fresh
  `raw_results.json` appears, which stops `run_verification.ps1`.
- **Runtime**: forced LOD0–3 lab; street views; walks W1–W3 from 12 m outside the real door of the PG, house and shop (pass = ends inside
  the footprint, started at the spec point); five drives on 3 m-dense paths.
- **Route pass** (`verify_report.py` → `route_results.csv`): path completed, completion time > 0, run time ≥ 60 % of length at target
  speed, travelled ≥ 90 % of route length, ≥ 95 % of checkpoints. Re-scoring verify_01 with these rules: R3 PASS; R1, R2, R4 FAIL
  (checkpoints 55 %, 6 %, 33 %); R6 FAIL (zero duration); W1 FAIL (wrong start).

## 7b. Recovery run results (2026-11-26, stopped by the user to start Phase 4A planning)
**Priority 1 — PASSED (VERIFIED).** Run `ows-20261126-005753`: 10/10 staged assets built (exit 0), validated after a reload in a separate
editor process (23 or 19 checks each, 0 failures), promoted to production. Far LODs now carry real geometry and one `MI_OWS_FacadeFar`
section, e.g. house 1,398 / 244 / 50 / 26 triangles; atlas UV bounds inside [0,1]. LOD lab screenshots (`verify_20261126_0057/report/lod_*.jpg`)
show windows, doors, balconies and shutters at LOD2/3; party walls blank with floor lines.
Minor visual notes: shop sign red at LOD2/3 vs green at LOD0/1; PG LOD3 strips show door-like bays on upper floors; far-LOD tint slightly
lighter than LOD0 plaster (possible brightness pop at the switch).

**Priority 2 — partly passed.**
| Test | Result | Evidence |
|---|---|---|
| W1 walk into PG | **PASS** — entered through the real door, ended inside | `verify_20261126_0139_p2` |
| W3 walk into shop | **PASS** | both runs |
| W2 walk into house | **FAIL** — blocked after 7 m (boundary wall / gate alignment) | `verify_20261126_0139_p2` |
| R2 west–east 2.4 km | **PASS** (strict rules, complete run) | `verify_20261126_0057` |
| R4 pilot → Amity frontage | **PASS** (strict rules, complete run) | `verify_20261126_0057` |
| R1 pilot loop, R3 high speed | met distance/checkpoint/time criteria (R1 352/362 m, 99 %; R3 2,945/2,968 m, 99.9 %, 0 collisions) after the spur fix, but the run was stopped before the result file was finalised → **not a formal pass** | `verify_20261126_0139_p2` (incomplete) |
| R6 direction change | **not completed** (harness completion fix compiled; run stopped) | — |
Not run: pilot views at distance with the fixed far LODs; road-conflict test (Antigravity resolution not published).

## 8. Antigravity terrain handoff (read-only check, 2026-11-26)
`WorldData/Compiled_v2/sector82a_pilot_south/handoff_manifest.json`: interface `tricity-geo-render-interface-v1` **1.2.0**,
compiler 2.1.0-stab-sector82a. VERIFIED: all 9 output checksums match; its source checksums match the current Claude pilot,
construction and context specs (built from what we have). Per-building foundation (`z_floor_m`, plinth), entrance apron/threshold,
boundary-wall elevations and road grading/kerb spec are present; QA: 0 buried ground floors, 0 floating plinths (63 pilot, 43 construction).
Road conflict: `ovt_e42b9650…` is `candidate_build_flag_road_width_review` — **not resolved yet**, so the road-conflict re-test waits.
Priority 3 (placing buildings on this terrain) starts after Priorities 1–2 pass.
