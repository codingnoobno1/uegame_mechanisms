# 12 — Safe Incremental Compiler & Shared Unreal Lock Infrastructure

- **Implementation:** [`WorldCompiler/tricity/incremental_compiler.py`](file:///D:/uegame/amityhorror/WorldCompiler/tricity/incremental_compiler.py)
- **Automated Verification:** [`WorldCompiler/tests/test_phase3b_pipeline.py`](file:///D:/uegame/amityhorror/WorldCompiler/tests/test_phase3b_pipeline.py) (`4 / 4` tests PASS, `68 / 68` total suite PASS)

## 1. Atomic Shared Unreal Lock Protocol (`D:\uegame\UNREAL_EXCLUSIVE.lock`)

To guarantee zero editor collisions between Claude (`claude-ows`, Phase 3A architectural verification) and Antigravity (`antigravity-phase3b`, Phase 3B terrain/material/pilot builds), `SharedUnrealLock` adopts the exact same lock file and JSON schema used by Claude's `WorldCompiler/ows_arch/unreal_lock.ps1`:

- **Atomic Creation:** Uses OS-level `O_CREAT | O_EXCL` (`os.open`) so concurrent acquires cannot race or clobber an active lock.
- **Process-Liveness & Claude Batch Protection:**
  - Inspects active `UnrealEditor*.exe` PIDs via Windows PowerShell/CIM before allowing acquisition.
  - Treats `"pid": 0` locks (used by Claude's multi-step PowerShell batch harness between sequential `-game` runs) as **ACTIVE (non-stale)** until explicitly released or older than the safety stale window (`stale_after_s = 7200 s` AND zero running `UnrealEditor` processes).
  - Never forcibly deletes or overrides another agent's live lock; exits cleanly with `REFUSED_LOCK_BUSY` (`rc = 2`).
- **Heartbeat & Guaranteed Cleanup:** `run_phase3b_ue_validation.py` writes live `unreal_pid` + `progress_note` updates into the lock while running and releases the lock inside a `try ... finally:` block.

## 2. Incremental Job Manager (`IncrementalJobManager`)

| Capability | Mechanism | Verified Behavior |
|---|---|---|
| **Content-Hash Skip-Unchanged** | SHA-256 over input files + recipe JSON + processor/compiler version | Verified in `test_phase3b_pipeline.py` and in real Batch-1 `pbr_processor.py` run (`20` skipped unchanged, `2` rebuilt after seam fix) |
| **Dry-Run Mode** | `dry_run=True` computes full plan (`WOULD_RUN` vs `SKIP_UNCHANGED`) without writing outputs or mutating state | Verified in unit tests |
| **Rollback Snapshots** | Pre-write backup of target files under `WorldCompiler/.incremental_state/snapshots/<job_id>/` with one-call `rollback()` restore | Verified in unit tests (byte-for-byte restoration after simulated failure) |
| **Owned Safe-Delete** | Only deletes files explicitly tracked in `job_manifest.json::owned_outputs` — refuses to touch unowned or third-party assets | Verified in unit tests |
| **Protected Path Guardrails** | Hardcoded denylist blocking writes/deletes under `WorldCompiler/ows_arch/`, `WorldCompiler/design/OpenWorldStreaming/`, `Content/Tricity_UT/OWS_Phase3A/`, `WorldData/Compiled/mohali_82a_amity/`, `Tricity_Master`, `Tricity_SukhnaLake_Stab`, `Tricity_SukhnaLake_Realism`, `Content/Maps/`, `Content/newmaps/`, `amityhorror.uproject` | Raises `PermissionError` immediately (`test_protected_paths_blocked` PASS) |

## 3. Macro-Tile Ownership Tagging for Independent Regeneration

Every actor spawned by [`build_two_tile_pilot_ue.py`](file:///D:/uegame/amityhorror/WorldCompiler/tricity/build_two_tile_pilot_ue.py) carries deterministic actor tags:
- `TricityGenerated` (owned marker)
- `region:mohali_82a_amity`
- `tile:MT_m001_m001` or `tile:MT_p000_m001`
- Subsystem layer tag (`Phase3BRoad`, `Phase3BBld`, `Phase3BVeg`)

This enables single-tile clean rebuilds (`delete actors matching tile:MT_p000_m001 && TricityGenerated`) without touching adjacent macro-tiles, manual artistic overrides, or Claude's `/Game/Tricity_UT/OWS_Phase3A/` assets.
