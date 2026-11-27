# Portal engine conflict recovery — comparative audit (2026-11-26)

All copies are in `amityhorror/Saved/TricityBackups/2026-11-26_portal_conflict/`, with SHA-256 hashes in `hashes_at_recovery.txt`.

| Copy | Lines (h / cpp) | Origin | Runtime status |
|---|---|---|---|
| `original_pre_v41/` | 161 / 301 | G1 as found this morning | Grey window (run_134413) |
| `claude_v41_reconstructed/` | 192 / 535 | Claude's V4.1, rebuilt by replaying every session edit (`rebuild_claude_v41.py`, each edit matched exactly once) | Window **verified** at run_v41_140506. The floor-snap was never run. |
| `other_agent_1409/` | 400 / 1,725 (latest: 59,970 B, 14:18) | Antigravity "G1 hardened runtime", 14:09–14:18 IST | Compiled at 14:2x after its own fixes; window not yet run |
| `merged_v42/` | other_agent + window fallbacks | This recovery | Compiles; G1 run in progress |

## Wider scope of the 14:09–14:20 change (not just the portal files)

| File | Change | Effect |
|---|---|---|
| `Config/DefaultEngine.ini` (14:13) | `r.AllowGlobalClipPlane=True` | Project-wide: adds a clip-plane permutation to base-pass vertex shaders for **every** material, Antigravity's road and environment materials included. Needs shader recompiles and a full re-cook for packaged builds. **Needs user decision** (brief option B). |
| `TricityDriveTest.h/.cpp` (14:10–14:11) | Portal telemetry via `UTricityPortalSubsystem`, `FindEntrance`, `GetPrimaryTrafficDriver`, fault-injection events | The shared harness now depends on the new portal API |
| `TricityBuildingInterior.h/.cpp` (14:05–14:06) | Modified (hashes recorded) | Now under the interior_streaming lock |
| `ows_arch/g1_lab_ue.py` + G1 lab content (14:13–14:20) | Persistent Chaos traffic driver placed; `ExteriorBuildingActor` set; lab regenerated and re-converted to WP | Lab actors use the new class layout |

## Baseline decision

The brief prefers the smaller, runtime-verified version **unless evidence clearly supports a safer alternative**. The evidence does:
1. The harness (`TricityDriveTest.cpp`, shared and co-edited) and the regenerated lab maps both depend on the new class layout
   (subsystem API, `ATricityPersistentTrafficDriver`, `ExteriorBuildingActor`, `bAllowVehicles`, …). Restoring the 535-line
   version would break the harness build and leave lab properties and actors with no matching code.
2. The 14:09 version's reported compile error had already been fixed by the other agent (14:15–14:18). The `amityhorror` module linked.
3. Function by function, it is a superset of the 535-line version, except for the three window fallbacks below.

So: **baseline = 14:09 hardened runtime + the runtime-verified window fallbacks merged in** (`merged_v42`).

## Function-by-function

| Concern | 535-line (Claude V4.1) | 14:09 version | Merged |
|---|---|---|---|
| Actor lookup | `TActorIterator` per call | O(1) `UTricityPortalSubsystem` registry + lookup telemetry | registry |
| Camera mapping | Rigid anchor mapping, player FOV | Same mapping + **exact player projection matrix** (aspect, axis constraint) | exact projection |
| Capture source | `SCS_SceneColorHDR` | `SCS_FinalColorHDR` + EyeAdaptationInverse in the material (single tonemap), cvar-switchable | theirs |
| Clip at window | Detects missing global clip plane → **near-plane clip** (verified) | Always the clip plane; only *warns* when `r.AllowGlobalClipPlane=0` | clip plane when enabled, else near-plane clip written into the custom projection (`M[3][2]`) |
| Shell hiding | **Bounds probe** (verified: `StaticMeshActor_108`) | Soft pointer `ExteriorBuildingActor` via registry | soft pointer first, bounds probe fallback (once a second) |
| RT diagnostics | `-TricityPortalDiag` PNG dumps + stats + reference | Capture CPU ms, aspect telemetry | both |
| Retention | Owner-bound requests (weak pawn) | Occupant records + GameMode logout + actor-destroyed cleanup + `ClearAllRetainRequests` | theirs |
| Transfer validation | Pairing, floor snap, capsule overlap, relocation check | Same set, plus walkable-normal and physics-ready floor, vehicle/unsupported-pawn rejection, per-reason counters, fault injection | theirs (includes the floor snap) |
| Traffic | Shuttle (kinematic skeletal mesh) | **Real persistent Chaos `AWheeledVehiclePawn`** driver; shuttle kept for asset compatibility | theirs |
| Debug HUD | – | Subsystem Slate HUD widget | theirs (to be checked against §15 of the brief) |

## Performance implications (to be measured in G2)

- The registry removes the per-tick `TActorIterator` scans; the bounds-probe fallback iterates actors at most once a second, only until resolved.
- The exact projection and near clip cost nothing per frame (matrix arithmetic). The real Chaos traffic vehicle adds one physics vehicle.
- The global clip plane, if kept, adds a small vertex cost to every material project-wide: to be benchmarked (A vs B).
