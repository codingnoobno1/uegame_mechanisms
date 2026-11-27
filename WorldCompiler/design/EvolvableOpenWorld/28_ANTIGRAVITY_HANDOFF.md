# 28 · Antigravity handoff and multi-agent ownership (W33)

## Ownership
| Claude | Antigravity | Shared contracts |
|---|---|---|
| architectural classification (B0–B8) | geographic terrain infrastructure (Compiled_v2, tile/region registries) | world coordinates (ENU/UE transform, H0 299.593 m) |
| building exteriors, LOD chains, facade atlas | regional streaming configuration (grids, sources) | stable IDs (buildings, rooms, apertures, entities) |
| interiors, room capacity | rendering orchestration (TricityRendering), environment | asset versions (version registry) |
| aperture contracts | gameplay integration, population | collision ownership |
| landmark architecture | server compatibility (TricityNetwork) | navigation dependencies |
| architectural dependency design | release distribution, update manifests | streaming dependencies |
| existing-asset migration | Sukhna / corridor / Panchkula compilation | source ownership, cooked content compatibility |

## Shared change registry (proposed: `WorldCompiler/ChangeTracking/change_registry.jsonl`, append-only)
One line per change: `utc, agent, component_id, change_type, files_touched[], versions (prev→new), dirty_set[], lock_run_id, status`.
Rules: (1) claim a component before editing (`status=claimed`), (2) never edit files of a component claimed by the other agent,
(3) Unreal work only under the shared lock (`D:\uegame\UNREAL_LOCK_PROTOCOL.md`), (4) contract changes need both agents (`co_owners`).

## Requests to Antigravity (from this plan)
1. GLO-30 `N30_E077` (+ `N31_*` if needed) and a terrain-only `shivalik_foothills` region; decide who produces R0/R1 terrain proxies (doc 06).
2. Road-conflict resolution for the 6 `road_width_review` + 3 quarantined pilot buildings (pending; blocks the road-conflict re-test).
3. TricityCore save schema additions: room ownership, entity states, independent architecture/gameplay schema versions (doc 20).
4. Server streaming configuration plan (`wp.Runtime.EnableServerStreaming`) for regions larger than Sector 82A (doc 16).
5. Release chunk scheme and preserved `Releases/<version>` metadata (doc 19).
6. Streaming grids for the master world: agree Main/Terrain/Foliage grids before the WP benchmark (doc 14).
7. Adopt the change registry and `locked_manual` semantics for their generated content.

## What Claude will not touch
`Tricity_Master`, Sukhna maps, Compiled_v2 outputs, TricityMasterArchitecture registries, Antigravity plugins and repos
(`amityhorror-mp-repo`, `amityhorror-mp-worktree`), the user's Amity assets.
