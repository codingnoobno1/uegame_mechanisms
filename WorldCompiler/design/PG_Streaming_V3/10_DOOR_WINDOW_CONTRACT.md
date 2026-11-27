# 10 · Door and window contract

The PG contract stays **v1**; additions are optional fields (schema v2):
| Field | Meaning |
|---|---|
| `apertures[].id` (existing, stable `<building>/A<nnnnn>`) | identity of every door, window and balcony door |
| `apertures[].kind` | entrance_door, room_door, window, balcony_door, vent |
| `apertures[].assembly` | leaf width/height, frame depth, swing side/direction (from kit sizes, not video) |
| `apertures[].owner` | `exterior` (in A's wall) or `interior` (in a partition, inside `L_INT`) |
| `stair_connections[]`, `floor_transitions[]` | link IDs + landing polygons |
State: one authoritative open/closed state per aperture ID in the server world-state service, replicated. Exterior doors are physical
only in A, room doors only in `L_INT` — never two doors in one aperture. Both visuals read the same ID; saved by ID, so states survive
interior unload/reload. Entrance interaction calls `RequestInteriorNow()`; the door opens only when `IsEntrySafe()`.
Any genuine aperture change → contract version + 1, previous archived, dependents invalidated (PG_Architecture_V2 doc 13).
