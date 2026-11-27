# 09 · Streaming distance configuration

Interior policy: `registry/streaming/interior_policy_v1.json` (schema 1.0.0, engine 5.3.2) → `FTricityInteriorStreamingPolicy`.
Initial values (the plan's proposals, to be benchmarked): preload 35 m, unload 70 m, hold 10 s, collision-ready entry, retain while
occupied / for missions, velocity prediction 4 s (≤ 120 m), window proxy on, load timeout 20 s.
| Profile | Mechanism |
|---|---|
| pedestrian | defaults |
| vehicle | velocity prediction; then restrict to buildings whose entrance portal faces the road within ~15 m lateral (contract `portals`, to implement and measure) so drive-bys in dense sectors do not request every interior |
| entrance interaction | `RequestInteriorNow()`; door opens on `IsEntrySafe()` |
| teleport | `RequestInteriorNow()` before fade-in; enter when `IsEntrySafe()` |
| mission | `AddRetainRequest(id)` / `RemoveRetainRequest(id)` |
| multiplayer | union of player demand; server keeps collision for any occupant |
| memory pressure | future: cap Ready interiors per client, unload the farthest Retained first |
Exterior hierarchy (independent of interiors), benchmark values: skyline 2–5 km · HLOD L2/L1 ≈ 300–2,000 m · BLOD2 ≈ 100–500 m ·
BLOD1 · BLOD0 < 100 m. Final thresholds from screen size and measured cost (doc 15). An exterior never disappears because its interior unloads.
