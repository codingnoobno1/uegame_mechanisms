# 18 · Premium PG approval gate

The premium PG reference is built **in isolation**: same building ID footprint and aperture contract as the pilot PG
`ovt_749b7532…`, but its assets live in `/Game/Tricity_UT/PG_Premium/` and it is placed only in `Maps/EOW_PremiumLab`.
Production pilot assets, the pilot/reference-street maps and the Tricity master map are not modified. Nothing propagates to other
buildings before this gate is approved.

## Evidence required (status as of writing)
| # | Evidence | Status |
|---|---|---|
| 1 | Real PG analysis with timestamped frames (doc 01) | done |
| 2 | Architecture audit, separation design, contract, factory, dependency graph, streaming, HLOD, lighting, camera, profiles (docs 02–13) | done (design) |
| 3 | Shipping patch installed onto the untouched B1 baseline + rollback | pending (lock) |
| 4 | V5 HLOD scenarios s1–s7 | pending (lock) |
| 5 | Premium PG built (exterior A, structure B, finishing C, furniture D, lighting E, neighbourhood H) | pending |
| 6 | Collision + navigation (walk-in, stairs, terrace, all rooms reachable; no camera clipping) | pending |
| 7 | Streaming lifecycle (Ready before entrance opens; hold while occupied; hysteresis) | pending |
| 8 | Independent patch matrix (doc 14) with actual `_P` container sizes + install + rollback | pending |
| 9 | Performance within the doc 15 budget, packaged + editor | pending |
| 10 | Before/after captures from the same cameras (doc 16) | pending |
| 11 | Quality registry update evidence-based (Ext/Int/Gameplay Q), manifest `validate_run_id` bookkeeping preserved | pending |
A better-looking screenshot alone does not promote the building.

## Decisions requested at the gate
1. Approve the premium PG as the reusable standard (or list changes).
2. Approve replacing the production pilot PG with it (validate → promote).
3. Approve building profiles PG02–PG06 (doc 12).
