# 23 · Daily world improvement system and 365-day model (W26, W27)

Registry: `contracts/daily_improvement_registry.json` (empty entry list, fields defined). No validation or publication happens in this phase.

## Workflow (one improvement unit)
```
select unit from the quality registry (lowest Q in a priority area)
 → resolve IDs: building/room/street/tile + owners (abort if another agent owns it, or locked_manual)
 → load only the relevant source (spec, kit, interior level) - no full-map open
 → modify the component
 → dependency engine: dirty set (doc 18)
 → stage-build the dirty assets (staging folder, production untouched)
 → validate after reload (mesh checks) + local runtime check (LOD lab view, walk/drive in the street map)
 → promote; bump versions; update quality registry
 → (later, batched) cook + patch build for the affected chunk(s)
 → publish approved release
```
Gates reuse what was proven in Phase 3A: shared Unreal lock, run IDs, stale-report rejection, validate-before-replace (`run_p1_p2.ps1`, `ows_validate.py`).

## Improvement units
building exterior · building interior · room · street · park · construction site · commercial complex · terrain tile · forest section · landmark · mission · performance fix.

## Metrics (development stays measurable when the map does not grow)
units completed · area improved (m²) · buildings improved (by Q step) · interiors improved · street length improved · environment sections ·
gameplay readiness (Q4+) count · asset-quality histogram · performance delta (frame time / draw calls in the affected street map) · estimated patch bytes.

## 365-day model (effort-weighted, not "365 buildings")
| Track | Share | Typical units | Example yearly output (illustrative, not a commitment) |
|---|---|---|---|
| A geographical coverage | ~30 % | compile corridor/Panchkula tiles (Antigravity), R1 proxies, roads | Amity–Sukhna corridor drivable with proxies |
| B architectural quality | ~45 % | exterior Q2→Q3 batches, interiors, streets, parks, construction variety, landmarks | 1–3 streets per week to Q3; 1 interior per day once kits exist |
| C gameplay quality | ~25 % | interactions, population, missions, UI, perf | each finished street gets residents/shops |
Rule: a new region is not opened while the previous priority street is below Q3 exterior / Q4 playable — coverage must not outrun quality.
Effort units differ: a B0 shed ≈ minutes (generated), a furnished PG floor ≈ a day, a landmark exterior ≈ 1–2 weeks.
