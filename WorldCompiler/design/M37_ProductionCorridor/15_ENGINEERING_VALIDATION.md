# 15 — Engineering validation (M3.7H)

Reproduce: `python -I m37/m37_validate.py slice|corridor` → `m37/data/M37_VALIDATION_{SLICE,CORRIDOR}.json`; in-editor traces in `m37/data/M37_{SLICE,CORRIDOR}_BUILD_REPORT.json` (`verify`); incremental test `m37/data/M37_INCREMENTAL_TEST_{SLICE,CORRIDOR}.json`. All VERIFIED by those runs on 2026-11-27.

## Road (V4 factory suite per window + strict M3.7 checks)
| Check | Target | Slice (W0) | Corridor (W1 + W2) |
|---|---|---|---|
| Invalid triangles | 0 | 0 / 3,994 | 0 / 5,036 + 0 / 6,460 |
| Internal chunk seams | 0.0 mm (same method) | 0.0 mm (10 seams) | 0.0 mm (14 + 20 seams) |
| UV continuity | 0 jump | 0.0 | 0.0 |
| Road width vs profile | ≤ 10 mm | 0.1 mm | 0.1 mm |
| Cross-slope | 2.5 % (runoff 20 m at legacy ends) | max dev 0.0012 % | 0.0016 % |
| Marking width | ≤ 10 mm | 0.12 mm | 0.12 mm |
| **Strict dashes** (connected components, global chainage) | every interior dash 3.000 m, gaps 3/6 m, phase on 9 m/6 m grid, warning ≥ 120 m | 63 dashes, 0 bad length/gap/phase; warning 134.8 m | 206 dashes, 0 / 0 / 0; warning 127.0, 127.0, 131.9 m |
| M3.6 dash heuristic | — | pass | **fails** on W1/W2 (it misreads warning-section dashes as merged pieces); superseded by the strict check above — this is how the stub-dash defect (01, finding 3) was found and fixed |
| Collision continuity (offline, 0.5 m) | 0 misses | 0 / 2,116, ≤ 10.1 mm | 0 / 7,072, ≤ 10.8 mm |
| Lanes: duplicate IDs (across all windows) | 0 | 0 (4 lanes) | **0** (8 lanes; before `id_namespace` the two windows produced identical IDs) |
| LHT side violations | 0 | 0 | 0 |
| Max shift from OSM | ≤ 0.10 m | 0.029 m | 0.036 m |
| Determinism (re-compile SHA) | identical | yes | yes |
| Stable IDs | yes | yes | yes |
| **V3→V4 seam step** (lane endpoints vs v3 collision, 0.25 m outside) | ≤ 10 mm | **7.1 mm** max (8 endpoints) | **7.4 mm** max (16 endpoints) |
| In-editor lane traces hit V4 collision | — | 796 / 800 within 9.2 mm | 2,695 / 2,704 within 10.4 mm |
| Drive-path traces (0.5 m) | 0 misses | 0 misses, max 1.6 cm per 0.5 m | 0 misses (4 paths, 3,198 samples), max 1.9 cm per 0.5 m |
The trace "misses" (4 and 9) are lane points within ~1 m of a window end that hit the overlapping kept legacy collision first (legacy collision is only removed where V4 fully covers it, so there is never a hole); same behaviour as M3.6.

## Terrain / vegetation / buildings / duplicates
| Check | Target | Slice | Corridor |
|---|---|---|---|
| Terrain penetration of V4 road/gutter/kerb/footpath/median (≤ 0.25 m sampling, both diagonals) | 0 | **0** of 758,798 (terrain ≥ 9.7 cm below) | **0** of 2,709,948 (≥ 9.7 cm below) |
| Terrain penetration of kept legacy paving | 0 | 0 of 1,215,219 | 0 of 4,904,853 |
| Grass / ground cover on asphalt, gutters, kerbs, paved footpaths (exact polygons) | 0 | **0** of 155,001 | **0** of 739,252 |
| Any vegetation inside its archetype clearance | 0 | 0 | 0 |
| Median hedge within 0.3 m of any kerb/paving | 0 | 0 of 856 | 0 of 3,016 |
| Trees within 1.2 m (avenue) / 3 m (groves) of paving | 0 | 0 | 0 |
| Building footprints: generated = input, IDs preserved | yes | 62 / 62 | 147 / 147 |
| Building degenerate triangles | 0 | 0 | 0 |
| Legacy roadway visual triangles left inside V4 | 0 | 0 | 0 |
| Legacy collision triangles fully under V4 | 0 | 0 | 0 |
| Missing assets (library + landscape textures on disk) | 0 | 0 | 0 |
| Determinism of terrain / vegetation / buildings (fresh run vs stored) | identical | yes / yes / yes | yes / yes / yes |
| World frame | unchanged | `tricity_regions.json` SHA recorded | same |

## Incremental regeneration (slice; corridor file alongside)
| Edit (one profile value) | Outputs changed | Unchanged |
|---|---|---|
| `GR_MAINTAINED.density` 2.6 → 2.9 | 31 vegetation (cell × GR_MAINTAINED) entries only | 582 |
| hedge `shell_spacing` 0.55 → 0.5 | `hedge.json` only | 612 |
| GrassGreen near tile 3 → 3.5 m (terrain material) | 0 data outputs (only landscape material parameters) | 613 |
| verge weight mix | 4 weightmaps + 55 colour-dependent grass entries; heightmap, buildings, trees unchanged | 554 |
Not incremental: the Unreal build rebuilds the whole map (slice ≈ 110 s, corridor ≈ 395 s).

## Not validated (needs a game session or data that does not exist)
Wheel contact / jolts at 30/60/100 km/h on the new windows (specs prepared: `m37/m37_drive_spec.py`, `m37/run_m37_harness.ps1`), first-person walk, frame-time metrics (14), image-based ghost-marking check in game (texture-level check done: 07).
