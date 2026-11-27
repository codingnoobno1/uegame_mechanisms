# 12 · Predictive streaming engine (design; measure before building)

## 1. Options compared
| Strategy | Native in 5.3? | Use |
|---|---|---|
| Player-centred (PlayerController source) | yes | baseline |
| Velocity-aware prefetch | partly: the source struct has `Velocity` and shapes; an extra `UWorldPartitionStreamingSourceComponent` can be placed ahead of the vehicle | GTA did this for collision and placements (01) |
| Road-graph prediction | custom: next junctions on the connected network (`benchmark_route_registry.json` graph: 1,016 nodes, 5 components, largest 86 %) | only if velocity prefetch is insufficient |
| Intersection-aware prefetch | custom: low-priority sources on candidate exits when approaching a junction | same |
| Camera-aware landmark priority | native: skyline layer not spatially loaded | yes |
| Teleport preparation | custom helper: register a source at the target, wait for WP streaming completion, then move (GTA `LoadScene`) | yes |

## 2. Prefetch distance
`prefetch_distance = speed_mps × P95(asset_readiness_latency_s) + safety_margin_m`

- **P95 latency is UNMEASURED.** Measure cell request → visible on R2/R3 with Unreal Insights (LoadTime / WorldPartition channels) and `wp.Runtime.ToggleDrawStreamingPerfs`.
- Until measured, no value is claimed. Figure 13 draws a 2 s placeholder only to illustrate the formula.
- **Current margin check:** with the 768 m range, a car at 33 m/s (120 km/h) has 23 s of lead. Hitches, not range, are the likely failure. Measure first.

## 3. Cell states
- **Native:** WP cell runtime states (unloaded / loaded / activated), streaming-source target state (Loaded / Activated), level streaming states.
- **Custom monitoring (PROPOSED):**
  - REQUESTED: first frame the cell is targeted.
  - READY: loaded + collision present + mips above threshold.
  - EVICTION_PENDING: outside range, inside hysteresis.
  - FAILED: timeout or load error.

These are telemetry only; the engine keeps control (figure 14).

## 4. Policies
| Policy | Rule |
|---|---|
| **Priority** | collision/terrain grid > player cell > velocity cone > camera frustum > landmarks > ambient |
| **Cancellation / duplicates** | engine deduplicates cells; custom sources must be pooled (max 3) and removed when stale |
| **Budget / concurrency** | `wp.Runtime.MaxLoadingStreamingCells` sweep; `wp.Runtime.UpdateStreamingStateTimeLimit` |
| **Unload hysteresis** | separate unload range = load + 1 cell (custom sources), so crossing cell borders does not thrash |
| **Timeouts / failure** | log FAILED after N s; retry ×3; never block gameplay. `bBlockOnSlowStreaming` is only acceptable on the terrain/collision grid, measured with `wp.Runtime.BlockOnSlowStreamingRatio` |
| **Memory pressure** | engine GC + texture pool; telemetry alarm at 90 % of the RAM/VRAM budget |
| **Teleport** | fade out, register source, wait for completion, then move |
| **Multiplayer** | server streaming (`wp.Runtime.EnableServerStreaming`) and client sources per player; plan only, no migration |

**Hard rules:**
- No synchronous loads in gameplay.
- Terrain and collision ready before the player enters a cell.
- Never rely on HLOD/proxy collision.
