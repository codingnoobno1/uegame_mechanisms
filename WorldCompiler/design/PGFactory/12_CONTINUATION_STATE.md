# 12 · Continuation state (2026-11-25)

## 1. Created (all new; nothing existing overwritten except as listed in §2)

| Path | What |
|---|---|
| `WorldCompiler/design/PGFactory/00–12_*.md` | this design set |
| `WorldCompiler/design/PGFactory/pg_asset_discovery.py` | asset-registry search by PG category |
| `WorldCompiler/design/PGFactory/manifests/existing_asset_candidates.json` | existing-asset audit (paths, triangles, LODs, materials) |
| `WorldCompiler/design/PGFactory/manifests/pg_001_mesh_manifest.json` | kit registry, groups, leaves, furniture, lights, figures |
| `WorldCompiler/design/PGFactory/manifests/pg_001_material_manifest.json` | slots and temporary instances |
| `WorldCompiler/design/PGFactory/images/` | floor plans (SVG), clay renders, distance contact sheet |
| `WorldCompiler/pg_factory/pg_geom.py` | geometry core |
| `WorldCompiler/pg_factory/pg_001.py` | PG_001 spec, kit, LOD builders |
| `WorldCompiler/pg_factory/preview_pg.py` | offline preview |
| `WorldCompiler/pg_factory/build_pg_001_ue.py` | Unreal builder |
| `WorldCompiler/pg_factory/capture_pg_ue.py` | editor clay renders |
| `WorldCompiler/pg_factory/pg_views.py`, `run_pg_tests.ps1`, `pg_report.py` | in-game tests |
| `source/amityhorror/TricityBuildingInterior.h/.cpp` | `ATricityBuildingInterior`, `ATricityPropInstancer` (compiled 2026-11-25, editor + game targets) |
| `/Game/Tricity_UT/Buildings/PG/**` | materials, kit, PG_001 groups, `Maps/Tricity_PGLab`, `Maps/PG001_Interior`, `Maps/Tricity_PGScale_010/050/100` |
| `Saved/TricityCaptures/PGFactory/` | previews, clay renders, distance series, build and capture logs |

## 2. Modified

| File | Change | Backup |
|---|---|---|
| `source/amityhorror/TricityDriveTest.h/.cpp` | probe-only **views** mode: fixed cameras, per-view perf / LOD / interior / counts. The existing drive-test behaviour is unchanged. | `Saved/TricityBackups/2026-11-25_pgfactory/` |
| `pg_factory/pg_001.py` | balcony doors open inwards; the left room's door hinges on the far jamb | generator source; old behaviour described in 11 §3 #8 |
| `pg_factory/build_pg_001_ue.py` | interior radius 25 / 35 m, furniture cull 20–30 m, Movable capsule tube lights | `Saved/TricityBackups/2026-11-25_pgfactory/build_pg_001_ue.py.before_radius` |

Not modified:
- Tricity_Master
- terrain, vehicle and multiplayer files
- Config (no MapsToCook change yet)
- marketplace assets
- the Android install

## 3. Status (2026-11-25, after the in-game runs)

**Done:**
- The Android install finished; the build tool is back.
- Both targets compiled. This needed `-NoXGE -MaxParallelActions=3`: with default parallelism the PCH ran out of page file on this 16 GB PC.
- Assets regenerated, including the scale maps.
- Editor clay renders redone.
- In-game runs 01–04 done; results in 11.

**Validation:**
- **Geometry and LOD:** PASS.
- **Interior streaming:** PASS.
- **Scaling with HISM:** PASS.
- **Two design defects found and fixed:** balcony doors and black ceilings.

**Open:**
- Frame-pacing hitches during desktop use (INFERRED focus loss, 11 §2).
- HISM per-instance LOD at 1 km (UNVERIFIED).
- Android performance.
- A player walk-through.

## 4. Resume steps (in order)

1. **Walk-through:** the user plays `Tricity_PGLab`. Check stairs, doors, terrace and balcony with the character.
2. **Harness improvements (optional):**
   - a `-NoVSync` uncapped mode;
   - a per-instance LOD probe for HISM.
3. **Cooked game:** if the user wants the lab in their cooked game, add `/Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGLab` to `MapsToCook` and re-cook.
4. **Android:** `WorldCompiler/build_android.ps1 -Install` now that the Android target is installed. PG maps on Android need their own MapsToCook decision.
5. **PBR pass:** follow 06, and generate the textures in 07 after the user's approval.
6. **Variants:** only after the user signs off on 1 and 5 (10).

**Commands:**
```powershell
# compile (memory-safe on this PC)
& "C:\Program Files\Epic Games\UE_5.3\Engine\Build\BatchFiles\Build.bat" amityhorrorEditor Win64 Development "-Project=D:\uegame\amityhorror\amityhorror.uproject" -WaitMutex -NoXGE -MaxParallelActions=3
# regenerate everything
$env:PG_STEPS="materials,kit,groups,maps,scale,manifest"; & "C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "D:\uegame\amityhorror\amityhorror.uproject" -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/pg_factory/build_pg_001_ue.py" -unattended -nosplash -nullrhi -noxgeshadercompile
# in-game tests (leave the PC alone while it runs)
powershell -ExecutionPolicy Bypass -File D:\uegame\amityhorror\WorldCompiler\pg_factory\run_pg_tests.ps1 -Run run_05
```

## 5. Gotchas learned

| Gotcha | Fix |
|---|---|
| Editor captures auto-quit | `-ExecutePythonScript` quits the editor right after the script returns; use `-ExecCmds="py <script>"` for timed or tick-based captures |
| SetAllTriangleMaterialIDs fails from Python | `GeometryScript_Materials.set_all_triangle_material_i_ds` takes an index list; use `enable_material_i_ds` + `remap_material_i_ds(0, id)` |
| Material slots come out generic | `create_new_static_mesh_asset_from_mesh` makes `max(materialID)+1` slots named `Material_0`/`None`; set `static_materials` with named `StaticMaterial` entries afterwards |
| Adding LODs and screen sizes | `StaticMeshEditorSubsystem.set_lod_from_static_mesh(dest, i, src, 0, True)` + `set_lod_screen_sizes` (VERIFIED) |
| Viewer-perspective mirroring | Unreal is left-handed: seen from the road, plot x = 0 is on the viewer's right |
| C1076 / C3859 "paging file too small" during compile | 16 GB RAM: build with `-NoXGE -MaxParallelActions=3` |
| Spawned lights show "LIGHTING NEEDS TO BE REBUILT" | lights default to Stationary; set Movable (Lumen project) |
| Same-size PNGs from captures | captures are stored uncompressed; check brightness, not file size |
