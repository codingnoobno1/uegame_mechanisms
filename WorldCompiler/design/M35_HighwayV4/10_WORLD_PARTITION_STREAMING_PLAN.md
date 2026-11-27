# 10 — World Partition Streaming Plan (400 km²)

## Measured / verified today
- Grids (FreeRoam/M35): TerrainRoadGrid 252 m cells / 1,008 m range; CollisionGrid 252/756 (block on slow streaming, priority 1); FoliageGrid 252/504; BuildingMainGrid 256/768. HLOD layer assets exist but grids use `HLODLayer=None` (INFERRED: no HLOD).
- Corridor area 224.55 km² terrain (17.975 km route) runs in packaged builds (M35); EXP01 measured 275–287 FPS avg in a 2.8 km crop (not world-scale).
- EXP01 predictive subsystem: camera-based stage switching + data-layer residency; latency measured.

## Layered representation (proposal)
| Layer | Content | Streaming |
|---|---|---|
| L0 near | full road surface, markings, kerbs, roadside HISM, sector detail | WP cells ~252 m, range by speed |
| L1 mid | merged road + simplified roadside, mid building proxies | larger cells / HLOD level 1 |
| L2 far | HLOD buildings + vegetation clusters | HLOD level 2 |
| L3 skyline | region silhouettes, terrain far LOD | always loaded, tiny |
| Sector interiors | Level Instances + data layers (doc 09) | anchor-driven predictive |
| Collision | corridor collision persistent within a radius band; sector collision with the sector | CollisionGrid + anchor |

## Predictive loading inputs
vehicle position/speed/heading, camera direction, **road-network look-ahead** (next N km along the lane graph/GPS route), sector anchors (EXP01). Ranges derived from measured latency × speed + margin (EXP01 formula), not fixed numbers.

## To investigate in benchmarks (not assumed)
HLOD generation cost/quality for road+building chunks; Nanite suitability (current policy non-Nanite for Android parity — keep a non-Nanite path); ISM vs HISM for 100k+ props; async loading at 120–200 km/h (M3.0 endurance E1/E2 cold-stream tests exist — reuse); shared material residency (texture pool, ~840 MB tex in user screenshot).

## Risks
Memory: EXP01 RAM peak grew to 2.6–2.9 GB on a small crop → world-scale budget must be measured; HLOD build time; GPS needs the nav graph loaded regardless of WP cells.
