# 16 — Validation & Acceptance Criteria (defined before implementation)

## Tooling (exists, VERIFIED)
TricityDriveTest harness (path-following car, blocked physical input, FPS/1 % low/hitches/draw calls/VRAM/RAM/collision events/screenshots, probe-only views), EXP01 spec generator and report scripts, M3.0 endurance scenarios (cold streaming at 200/260 km/h, median impact). **Automated runs only when the user agrees and is not using the PC** (user instruction, 2026-11-27).

## Test matrix
| Area | Scenario | Pass criteria |
|---|---|---|
| First-person | walk footpaths, kerbs, crossings | no fall-through, kerb step heights as profile, zebra continuity |
| Low speed | 30 km/h pilot both directions | 0 wall hits not caused by layout, no stuck > 3 s |
| High speed | 100/120/160 km/h | no hitch > 50 ms, 1 % low ≥ 60 FPS (capped config) / documented uncapped |
| Junction | all movements at Tribune Chowk | lane connectivity matches junction record; give-way/stop markings present |
| Roundabout | full circulation + exits | no kerb strikes on design path at design speed |
| Sector entry/exit | EXP01 entrance via contract | no gap/overlap/Z step > 1 cm, continuous collision, nav route continuous |
| Profile transitions | taper, divided↔undivided | no marking stretch, no mesh cracks |
| Collision seams | sweep traces across every chunk/sector seam | 0 misses |
| Streaming | predictive at 30–120 km/h | detail ready before entry; inside-without-detail frames = 0 |
| Visual consistency | same view, 3 stages | no colour/footprint mismatch |
| Day / night / wet | fixed views | markings legible at night with headlights; wet sheen consistent |
| Long-distance | 2 km / 1 km / 600 m views | sector silhouette present, no popping during approach |
| GPS | route through pilot | route length change ≤ 1 %, no "None" road names |

## Comparison set
For each of ~12 fixed camera positions (same location, bearing, FOV 70°, height 1.6 m): real photo (doc 02) · M3.3 corridor · M3.4 RefKit lab archetype · M3.5+ pilot. Stored as a side-by-side sheet.

## Objective visual criteria (to agree with the user before M3.6)
Marking dimensions within ±5 % of the approved spec; kerb heights within ±1 cm; lane widths within ±5 cm of profile; no world-aligned texture direction on any road band; asphalt/kerb/marking materials from the approved set; reviewer sign-off on the comparison sheet.
