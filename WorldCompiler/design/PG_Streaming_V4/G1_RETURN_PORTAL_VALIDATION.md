# G1 — Continuous round trip (merged portal v4.2)

Run: `D:/uegame/amityhorror_build/V4_G1/run_v41_142803` (`game_g1_walk_v3.log`, `walk_v3/shots/`, `diag/`, `views/`)
Build: `merged_v42` (hashes in `Saved/TricityBackups/2026-11-26_portal_conflict/hashes_at_recovery.txt`). One continuous `-game` session, same pawn throughout.

| # | Step | Result | Evidence (log line, abridged) |
|---|---|---|---|
| 0 | Real traffic | **PASS** | `PersistentTrafficDriver spawned real Chaos vehicle SportsCar_Pawn_C_1` |
| 1 | Approach, interior loads | **PASS** | `Unloaded -> Requested (12 m)` … `CollisionReady -> Ready (t+0.388 s)` |
| 2 | Entry transfer (~2 km, same pawn) | **PASS** | `ENT_EXT -> ENT_INT … X=32507 → X=232060 (validated floor+capsule+reloc, auth_occ=1, ext_reqs=1)` |
| 3 | Occupancy + exterior retention | **PASS** | `registered authoritative occupant … count=1`; `exterior streaming source ENABLED (trigger=occupant_…)` |
| 4 | Live window | **PASS** | 509 captures. RT dumps show the street, road and Chaos car (`diag/portal_rt_WIN_001_c0300.png`). Close-up `walk_v3/shots/G1v3_09_window_close.png` |
| 5 | Return transfer | **PASS** | `ENT_INT -> ENT_EXT … X=232219 → X=32488 (validated floor+capsule+reloc, auth_occ=0)` (the destination Z was floor-snapped: 92.15 → 97.50) |
| 6 | Retention cleanup | **PASS** | `released occupant … reason=portal_exit, remaining=0`; `exterior streaming source disabled (0 requests)` |
| 7 | Interior unload after walking away | **PASS** | `Occupied -> Retained` (t+41.4 s) → `UnloadRequested at 120 m` (t+65.2 s) → `Unloaded` (t+65.4 s) |
| 8 | Window teardown | **PASS** | `window WIN_001 cleanup complete (reason=EndPlay, total_captures=509)`; benchmark windows WIN_002–004 have 0 captures |
| 9 | Registry | info | 48,362 lookups, 100 % hits, 0 world fallbacks, 0.46 µs average |

What made the return pass where earlier runs failed: re-centring after the strafes (`spec_walk_v3`), and the floor-snapped destination
validation (exterior vestibule floor about 5 cm higher than the interior).

## Not yet covered (P6 / G2)

- First-person, crouched and oblique views; depth-reference objects for measured parallax. The third-person character hides the
  window centre, which is where the parked car appears.
- Clip mode A (near-plane fallback) was **not** exercised. `r.AllowGlobalClipPlane=True` (set by another agent at 14:13) put the
  window on the clip-plane path (`clip=1`). Mode A was runtime-verified earlier in `run_v41_140506`.
- Performance comparison (G2), the debug overlay check (§15), and the HLOD packaged launch (G0).
