# 14 · Open-world streaming policy (W15)

Policy file: `contracts/runtime_residency_policy.json`. All ranges are **proposals**; the Phase 3A WP benchmark (256/768 vs 128/384 vs split grids)
was never run, so nothing here is measured (UNVERIFIED).

## Residency by content kind
| Content | Mechanism | Proposed range | Server |
|---|---|---|---|
| distant terrain (R0/R1) | non-spatially-loaded proxies | always / beyond R2 | no |
| nearby terrain + roads | TerrainGrid (252–504 m cells) | 1.5–2 km, landscape HLOD beyond | yes (collision) |
| collision readiness | TerrainGrid + MainGrid cells Activated | ≥ stopping distance + 2 s at current speed | yes |
| exterior buildings | MainGrid 128 m / 384 m (benchmark vs 256/768) | then HLOD L1/L2 | collision only near players |
| interiors | dynamic levels (`ATricityBuildingInterior`) | load 45 m / unload 60 m; prefetch on door approach, ownership, mission target | only if occupied or mission |
| vegetation | FoliageGrid 64–128 m | ~250 m, canopy HLOD beyond | no |
| audio | region ambience always; point sources with MainGrid | — | no |
| NPCs / traffic | population budget, spawn only in Activated cells | — | authoritative |
| mission resources | runtime Data Layers Loaded → Activated | mission scope only | yes |

## Streaming sources (UE 5.3: target grids Include/Exclude [ENG])
| Source | Shape | Grids |
|---|---|---|
| player | sphere at pawn | all |
| vehicle look-ahead | sphere offset along velocity: offset = speed × 4 s, radius 150 m + speed × 2 s | MainGrid, TerrainGrid (not FoliageGrid) |
| predicted route | 2–3 spheres on the navigation route ahead (TricityMap A* graph) when a destination is set | TerrainGrid |
| mission target | sphere at destination while mission active | MainGrid, TerrainGrid, mission Data Layer |
Camera visibility and resource pressure adjust **priority**, not ranges (to avoid oscillation).

## Driving into a neighbourhood (sequence)
1. Skyline/R1 stay visible. 2. Look-ahead source loads TerrainGrid cells (roads + collision) first. 3. Collision Activated before arrival.
4. HLOD L2 → L1 swap as MainGrid cells load. 5. Building LODs take over. 6. FoliageGrid fills near. 7. Interiors only on approach/door.
No loading screen during ordinary travel.

## Fallbacks
| Missing | Behaviour |
|---|---|
| collision ahead not Activated | vehicle speed governor (reduce target speed until ready); walking: blocking volume at the cell edge |
| interior not loaded | door stays closed / "locked" prompt; no entry |
| HLOD missing | keep the previous representation (never show an empty plot) |
| streaming falls behind (`bBlockOnSlowStreaming` off today) | governor + priority boost for TerrainGrid; never teleport into unloaded terrain |
