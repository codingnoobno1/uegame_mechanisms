# Root cause of the 46-minute Phase 3A rebuild (2026-11-25, 18:38–19:24 local)

## Facts (measured)
- Process: PID 47640 `UnrealEditor-Cmd.exe -ExecutePythonScript=.../ows_arch/build_phase3a_ue.py` (headless, no window),
  started 18:38:06, finished 19:24:40, exit 0, report status **ok**. It was never stalled: during sampling the newest asset
  advanced (SM_OWSCtx_04_05 -> 05_06 in 45 s), the log grew, disk writes rose.
- The GUI window showing "Executing Python" belongs to Antigravity: PID 40088 `UnrealEditor.exe -ExecCmds="py .../SukhnaRealism/
  scripts/setup_sukhna_realism.py"`, started 19:12 local, i.e. concurrently with this rebuild. A further Antigravity process
  (PID 10388, same script) was running at 19:3x when this report was written.
- Stage timings (log, UTC): materials 33 s | 63 pilot buildings 1,334 s (21.2 s each) | 43 construction 1,125 s (26.2 s each)
  | 155 context cells 266 s (1.7 s each) | 2 maps 34 s | total 2,759 s.
- 474 mesh assets were built **1,830 times** (avg 3.9 builds each; enterable PG 16x). Pure mesh-build time summed to **65 s**.
- Every build ran a **mesh distance field** build (`r.GenerateMeshDistanceFields=True`, Lumen): 126^3 sparse SDF,
  **1.0–4.6 s each**, ~1,300 occurrences, ~9 CPU cores busy.
- Memory: private 9.9 GB but only ~0.7 GB resident (paged out); machine at 1,726 pages/s, 2.3 GB available, while
  Antigravity's editor held 15.4 GB private.

## Root cause
1. **Redundant rebuilds x distance fields (pipeline design defect, mine).** Each building was created as LOD0, then 3 separate
   LOD-source assets were created (each with its own distance field), then each `set_lod_from_static_mesh`, the screen-size
   call and every per-section `enable_section_collision` call triggered a full rebuild of the parent mesh including its
   distance field. Distance-field generation, not geometry, dominated the time.
2. **No garbage collection between assets** let the process grow to 9.9 GB.
3. **Concurrent Unreal processes without a lock**: from 19:12 the two editors together exceeded physical RAM and paged,
   slowing the construction/context/map stages.

## Fixes implemented
- `ows_arch/ows_batch_ue.py`: one asset per mesh with all LODs written via `GeometryScript_AssetUtils.copy_mesh_to_static_mesh`
  (deferred PostEditChange), no LODSrc assets, no per-section collision calls, one final build; GC every 8 assets;
  checksum manifest + skip-unchanged; heartbeat.json every asset; per-batch progress CSV and report (timestamps, asset id,
  done/total, seconds per asset, working set / private memory, asset bytes + SHA-256, errors, retries).
- Batches: atlas | rep6 | con4 | lodlab | refstreet | pilot_rest | con_rest | context.
- `ows_arch/unreal_lock.ps1` + `run_batches.ps1` + `D:\uegame\UNREAL_LOCK_PROTOCOL.md`: shared exclusive Unreal lock.
- The new single-asset path has **not yet been run** (Unreal occupied by Antigravity); its timing is unverified.
