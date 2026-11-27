# 05 · Shared coordinate contract

One frame: WorldFrame ENU metres → Unreal cm (x = E·100, y = −N·100, z up; yaw_unreal = −yaw_enu). Building origin = contract
`local_origin.centroid_enu_m` (also stored as `unreal_cm`), z = plinth bottom.
| Contract field | Use | Applied by |
|---|---|---|
| `local_origin` | building actor + streamer location | map builder (once) |
| interior local origin | = building origin (interior level authored at 0,0,0) | `LoadLevelInstanceBySoftObjectPtr(.., GetActorLocation(), GetActorRotation())` |
| `entries[].entry/exit_transform_local` | entrance barrier, vehicle start probe, walk tests | streamer, lab builder |
| `floors[].z_floor_m`, `ftf_m` | slabs, finishes, occupancy height | arch_kit, streamer |
| `apertures[]` (+ optional `assembly`) | window/door positions shared by A, B, C and the aperture assemblies | factories |
| `floors[].usable_boundary` | occupancy bounds, wall linings | streamer, finishing |
| `vertical_links` (+ optional `stair_connections`) | stairs, balcony/roof access | B, C |
Rule: the origin is applied exactly once (actor transform); interior content never contains world coordinates.
VERIFIED for the current PG: streamer at (28277.1, 51969.4, 0) cm = contract `unreal_cm`; interior aligned with the exterior (walk tests passed).
