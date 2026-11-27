# Session checkpoint — Tricity V4.1 (G1 portal)

Machine-readable twin: `checkpoint.json` (written by `ows_arch/run_g1_v41.ps1` at each stage).
Last updated: 2026-11-26 (session start + window fix written).

## Recovered state (verified on disk)

| Item | State |
|---|---|
| Portal classes | `source/amityhorror/TricityPortal.h/.cpp`: ExteriorStreamingSource, PortalWindow, TrafficShuttle, PortalEntrance (no duplicates) |
| Interior streamer | `TricityBuildingInterior.h/.cpp` (state machine; G1 load Requested→Ready in 0.59 s, `game_g1_walk.log`) |
| Lab | `/Game/Tricity_UT/GameplayLabs/Maps/LV_ExpandedInterior_G1_WP` + `G1/L_INT_EXP_PG_001` (not regenerated this session) |
| Registry | `design/EvolvableOpenWorld/registry/portals/EXP_PG_001.json` (area ratio 187.5; the "125x" free-text note is stale) |
| Last G1 run | `D:/uegame/amityhorror_build/V4_G1/run_134413` (grey window, return walk hit a wall) |
| V4 design docs 19/27/29/30 | **NOT FOUND on disk.** `design/PG_Streaming_V4/` did not exist before this session. |
| Git | Project is not a Git repository. Backups: `Saved/TricityBackups/2026-11-26_G1_window/` (TricityPortal.h/.cpp, run_ows_test.ps1 originals) |

## Changes this session

| File | Change |
|---|---|
| `TricityPortal.cpp/.h` | Window: clip-plane detection, exterior-shell hiding, per-frame near clip, `-TricityPortalDiag` RT dumps + exterior reference, EndPlay releases the retain request. Entrance: hardened TryTransfer (pairing, capsule clearance, floor, verified relocation, throttled hold log). Source: owner-bound requests, auto-released when the pawn is gone. |
| `ows_arch/run_ows_test.ps1` | New `-ExtraArgs` (appended engine args). Default behaviour unchanged. |
| `ows_arch/g1_specs.py` | New `spec_walk_v2.json` (balanced strafe, 72 s return walk, unload observation). Old specs unchanged. |
| `ows_arch/run_g1_v41.ps1` | New resumable runner (lock-waiting, skip-if-compiled, diag run). |

## UPDATE 2026-11-26 ~14:35 IST — ownership granted, conflict resolved, G1 round trip PASSED

- User granted claude-ows exclusive ownership of the portal + interior streaming engine. Locks: `D:/uegame/locks/portal_engine.lock`,
  `interior_streaming.lock`. Manifest: `WorldCompiler/registry/source_ownership.json`.
- All versions preserved with hashes: `Saved/TricityBackups/2026-11-26_portal_conflict/` (original, Claude V4.1 rebuilt, other agent 14:09-14:18, merged_v42).
- Baseline = other agent's hardened runtime (the harness + regenerated lab depend on it) + merged runtime-verified window fallbacks.
  Rationale: `PORTAL_CONFLICT_RECOVERY_AUDIT.md`.
- **G1 continuous round trip PASSED** (run `amityhorror_build/V4_G1/run_v41_142803`): `G1_RETURN_PORTAL_VALIDATION.md`,
  `G1_STREAMING_LIFECYCLE_RESULTS.json`.
- **Open decision:** `r.AllowGlobalClipPlane=True` (set by another agent 14:13) — keep (mode B, exact clipping) or revert (mode A fallback, verified).
- Next: P6 view variants (first-person/crouch/oblique, depth markers) -> G2 benchmarks (A vs B) -> overlay check -> G0 -> Premium PG.

## CONFLICT (2026-11-26 14:09 IST) — stopped

At 14:09:44 another agent replaced `TricityPortal.h/.cpp` with a "G1 hardened runtime" version (1,725 lines: portal subsystem,
persistent Chaos traffic driver, exact projection matching, transfer validation) and also changed `TricityDriveTest.h`. It
removed every change from this session, and in that state it does not compile (`C2039 'BeginPlay': is not a member of 'UObject'`
at cpp 1353/1378/1704). This session did not touch the file again.

What this session **verified** before the overwrite (run `amityhorror_build/V4_G1/run_v41_140506`), for whichever implementation goes forward:
1. Root cause of the grey window: `r.AllowGlobalClipPlane` is off, so `bEnableClipPlane` is ignored. The other version's header
   still relies on clipping at the window plane.
2. Fix that worked in Unreal: hide the exterior shell from the capture (bounds probe 60 cm behind the window resolved
   `StaticMeshActor_108`) + per-frame custom near clip. The raw RT then showed the real street, parked car and traffic, and the
   window showed view-dependent sky and rooftops when strafing.
3. The big grey rectangle in old screenshots is the wall panel; the 140 px window sits behind the third-person character.
4. Return transfer: the exterior vestibule floor is higher than the interior floor, so a capsule placed at the same relative Z
   overlaps it. Snap the destination onto the traced floor before the clearance test.

## Status (before the conflict)

- **Compile:** pending. Antigravity held the lock from 08:28 UTC (RoadLab M3.0); the runner waits and never takes over.
- **Window fix:** written, not yet verified in Unreal.
- **Return portal:** spec fixed, not yet run.

## Next command

```
powershell -ExecutionPolicy Bypass -File D:\uegame\amityhorror\WorldCompiler\ows_arch\run_g1_v41.ps1
```
(already started in the background this session; console log `D:\uegame\amityhorror_build\V4_G1\run_g1_v41_console.log`)

## Remaining acceptance tests (from the V4.1 brief)

G1 window pixels + parallax · return portal + interior unload + retention release · camera-mapping doc · G0 packaged
HLOD launch check · G2 benchmarks · debug overlay · Premium PG (G3). Not started: G4/G5.
