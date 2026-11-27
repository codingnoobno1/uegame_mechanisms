# 08 · Interior streaming state machine (implemented in code; compile pending the Unreal lock)

`ATricityBuildingInterior` is extended, not duplicated: `ETricityInteriorState` = Unloaded, Requested, Loading, GeometryLoaded,
CollisionReady, Ready, Occupied, Retained, UnloadRequested, Unloading, Failed; `OnStateChanged` delegate; one log line per transition
with elapsed time.
| Transition | Condition |
|---|---|
| Unloaded/Failed → Requested → Loading | nearest demand < `PreloadDistanceCm` (velocity-predicted), a retain request, or `RequestInteriorNow()`; Failed retries after 5 s |
| Loading → GeometryLoaded | level loaded **and** visible |
| Loading → Failed | `ELevelStreamingState::FailedToLoad` or `LoadTimeoutSeconds` (entrance barrier stays closed) |
| GeometryLoaded → CollisionReady | every colliding primitive in the interior level has its physics state (`IsPhysicsStateCreated`) |
| CollisionReady → Ready | entrance barrier opens, window proxies hide |
| Ready ↔ Occupied | a player pawn inside `OccupancyBoundsLocal` |
| → Retained | not occupied, but in range / retain request / hold time running |
| Retained → UnloadRequested → Unloading → Unloaded | beyond `UnloadDistanceCm` for `UnloadDelaySeconds`, not occupied, no retain request; barrier closes, proxies show |
Telemetry: `GetLastGeometrySeconds / GetLastCollisionSeconds / GetLastReadySeconds`.
Backwards compatible: `bUseLegacyRadii = true` by default, so existing maps keep 45/60 m, no hold, no barrier. Lab streamers come from
`ows_batch_ue.spawn_interior_streamer_v3` (registry policy, contract-derived occupancy box and entrance barrier).
Original source kept in `Saved/TricityBackups/2026-11-26_streamingV3/`.
