# 00 — M3.7 project recovery (M3.7A)

Recovered 2026-11-27 from Git, code, data and files on disk. Labels: **VERIFIED** (checked by command/file this session), **INFERRED** (reasoned from verified data), **UNVERIFIED** (not checked / not checkable).

## Repository state at start
| Item | Finding | Label |
|---|---|---|
| Project | `D:\uegame\amityhorror\amityhorror.uproject`, UE 5.3.2 at `C:\Program Files\Epic Games\UE_5.3` | VERIFIED |
| Branch / HEAD | `feat/m36-road-factory-v4` @ `3aa968f` (M3.6 pilot); M3.5 docs at `49d055a`; C++ baseline `f16a1a0` | VERIFIED (`git log`) |
| Worktrees | one (main checkout) | VERIFIED (`git worktree list`) |
| Uncommitted changes | 17 modified + 13 untracked files belonging to other agents (G1/PG streaming, multiplayer tests, corridor scripts). **Not touched, not staged.** | VERIFIED (`git status`) |
| Ignore rules | `Content/`, `*.jpg`, `WorldData` outputs are git-ignored; `source/` (lowercase) is tracked | VERIFIED (M3.6 SOURCE_CONTROL_NOTE + `git ls-files`) |
| Unreal lock | `D:\uegame\UNREAL_EXCLUSIVE.lock` free at start; acquired/released per step through `ows_arch/unreal_lock.ps1` (`m37/run_m37_ue.ps1`) | VERIFIED |
| RAM | 16 GB, ~0.5 GB free at start (browsers, other agents). Builds ran sequentially, one editor at a time. | VERIFIED |

## Isolation decision
Content is git-ignored, so a separate worktree would have no maps/assets to build against. M3.7 therefore works **in the main checkout with new files only** (`WorldCompiler/m37/`, `design/M37_ProductionCorridor/`, `tricity/road_v4/registry/segments_m37.json`, M3.7 assets under `/Game/Tricity_UT/Experiments/M37/`). The commit is made on a new branch `feat/m37-production-corridor` created from `3aa968f` via a separate worktree, so the shared checkout's branch is never switched (other agents work in it).

Three existing tracked files received **backward-compatible** edits (opt-in fields only); the M3.6 pilot recompiles byte-identically after each edit (content SHA `39e785f5…44deb` before and after):
- `tricity/road_v4/compile_v4.py`: optional `osm_name_aliases`, optional `id_namespace`, optional `snap_marking_sections`, extra segment registries `segments_m3*.json`.
- `tricity/road_v4/validate_v4.py`: `ROAD_V4_OUT` env selects the compiled root (default unchanged).
- Backup of the original compiler: `D:\uegame\amityhorror_build\M37\compile_v4.py.m36_backup`.

## Architecture summary (as found)
- **Offline compiler (Python, `WorldCompiler/`)**: `tricity/road_v4/` (Road Factory V4: profiles, IRC:35 marking registry, arc-length frames, swept cross-section, lanes, roadside anchors, interfaces, validator); `tricity/road_solver_v3.py` (legacy corridor, 881 roads); `WorldData/Compiled_v3_corridor/corridor_82a_sukhna/` (visual/collision/building/foliage chunks, 4 m terrain heightmap); `config/tricity_regions.json` (world frame).
- **Unreal side**: editor-Python builders (`m36/build_m36_pilot_ue.py`), C++ helpers `UTricityTerrainEditorLibrary` (landscape import from manifest, layer infos, layer-blend config, shared-wrap samplers, MPC GUID binding) and `UTricityEnvironmentSubsystem` (time of day, weather, exposure), EXP01 `ATricitySectorAnchor` streaming subsystem.
- **World frame** (unchanged): EPSG:32643, origin Amity 82A, local x = east, y = north; Unreal X = x·100, Y = −y·100, Z up, 1 m = 100 uu.

## What M3.7 added (overview; details in docs 02–20)
`WorldCompiler/m37/`: clean-asphalt derivation, Landscape Engine V2 (`m37_world.py`), vegetation grammar (`m37_vegetation.py`), building context (`m37_buildings.py`), sector interfaces, validation, incremental test, camera plan, Unreal builder/capture scripts, profiles (`m37/profiles/*.json`), data reports (`m37/data/`).
