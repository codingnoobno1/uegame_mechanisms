# 04 — RefKit Factory Gap Analysis → Highway Corridor Factory V4

## What exists (VERIFIED in source)
| Capability | road_solver_v3 | refkit_road_factory |
|---|---|---|
| Real OSM centrelines swept along chainage | **Yes** | No (lab bays are synthetic 250 m curves) |
| Per-class cross-section widths | Yes (`road_profiles_v3.json`) | Yes (spec dicts, 4 kits) |
| Camber / crown | No (config only) | No |
| Kerb types | 1 mountable bevel (7 cm) | bevel pairs (8 / 14 cm) |
| Median cap / hedge strip | Yes (divided classes) | Yes |
| Service roads | No (separate OSM ways only) | Yes in RK05 lab |
| Shoulders / cycle tracks / footpaths | Yes (widths) | Yes |
| Markings | universal 3.0/4.5 × 0.12 m, edge, stop, give-way | dashes 3.5/6.5 × 0.16, edge |
| Junction trims, roundabouts | Yes (fillets, OSM radius) | RK07 lab chowk only |
| Transitions (tapers, pockets, bus bays) | No | No |
| Roadside props by chainage rules | anchors stream | **Yes — used corridor-wide (61,468 props)** |
| Decals | No | wear/drain/dust (8,341 corridor-wide) |
| UVs | world-aligned (/4 m) | strip-local |
| Collision split | Yes (4 streams) | lab visual/collision pair |
| LOD | 3 LODs by layer subset (FreeRoam builder) | none |
| Navigation | lanes_3d/junctions produced; corridor ships edge graph only | none |

## Gaps to close for V4 (per brief §5)
1. **One engine, two inputs** — merge: geometry sweep from v3 (real centrelines, grading, junctions) + appearance/environment rules from RefKit specs. Not a third road generator.
2. **Profile object** (doc 05) replacing both the profile dicts and the RefKit spec cross-section blocks.
3. **Cross-section sweep with camber, crown, gutter, kerb catalogue** (doc 05/§7).
4. **Transitions**: lane-count changes (4↔6), divided↔undivided, service-road merge/diverge, sector-entrance flare, roundabout approach flare, widening + turn pockets, bus bays, bridge ramps — C1 Hermite taper (already specified in `transition_rules`, never implemented).
5. **Marking engine** (doc 06) driven by profile + junction + lane graph.
6. **Chainage UV contract** — u = cumulative chainage / tile length (rule exists in config `marking_uv_rule`, not implemented for surfaces).
7. **Variation** — deterministic seed per segment (exists for props) extended to wear decals, patch repairs, kerb paint age.
8. **Lane graph export** shipped with every compile (GPS/traffic consumers).
9. **Per-segment overrides** (lane count, kerb colour, median type) from the reference catalog (doc 02).

## Replace / keep
Keep: OSM extraction, classifier, DEM grading, bridges, junction trims, chunking, collision stream, chainage prop rules, deterministic seeds.
Replace: v3 marking emitter, single kerb bevel, world-aligned UVs, RefKit synthetic showcase geometry (keep only as a visual target).

## Risks
- Kerb realism vs Chaos drivability: higher kerbs (15 cm) need tyre/suspension testing (M3.4 report notes median-impact endurance tests E3 exist — reuse).
- The solver is 2.5 k lines with tightly coupled emit stage; refactor risk → implement V4 as new modules called by the existing compile driver, behind a version flag (doc 15).
