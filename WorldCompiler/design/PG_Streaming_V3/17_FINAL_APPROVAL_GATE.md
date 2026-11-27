# 17 · Final approval gate (premium PG streaming lab)

Scope stops at one isolated lab and one premium PG; nothing propagates to other buildings before approval.
| Evidence | Status |
|---|---|
| Streaming audit, WP grid audit, ownership/coordinate/window/proxy/state-machine/distance/door/lighting/MP designs (docs 01–12) | done |
| Wall ownership fix | code done (opt-in), offline-verified; Unreal build pending |
| State machine + policy + barrier + occupancy + MP demand | code done; **editor compile OK** (2026-11-26); runtime test in the lab pending |
| Shipping patch: build + install onto untouched baseline | done: 349,593 B containers; lighting change visible in game (luma 113 → 154) |
| Patch rollback test | done: install = pristine, luma back to 113.2 |
| HLOD Python API probe | done (layer types, actor `hlod_layer`, WP actor descriptors available) |
| V5 HLOD s1–s7 | pending (lock) |
| `LV_PremiumPG_StreamingLab` + premium PG | pending |
| Tests A–H + the four vehicle screenshots | pending |
| Performance (doc 15) packaged + editor | pending |
| Premium patch matrix (doc 16) | pending |
Blocker during this session: the shared Unreal lock was held by Antigravity (RoadLab M2 benchmarks / WP reconvert) for most of the
time; all Unreal work is scripted and queued. Missing inputs: the four reference photographs named in the plan.
