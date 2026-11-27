# 03 · Exterior–interior separation V2 (packages A–H)

Identity first: the building ID (`osm_way_*` / `ovt_*`), verified footprint, WorldFrame transform and aperture contract are permanent.
Every package below is a *representation* owned by that ID; none of them may move the footprint or the contract origin.

## 1. Packages, assets and runtime home
| Pkg | Owns | Source data (versioned) | Asset (stable path, never versioned in the name) | Runtime home |
|---|---|---|---|---|
| **A Exterior** | walls (outer faces), shell, roof, façade, cladding panels, balconies, external window/door assemblies, external stair, pipes, AC, tanks, solar, exterior weathering, **ground slab structure** | registry record + `overrides/<id>.json` + exterior profile | `Buildings/Pilot/SM_OWS_<short>` (LOD0–3) | WP actor in the world map (always visible from the road) |
| **B Interior structure** | partitions, upper slabs, internal stairs + landings, internal door frames, structural collision | contract + structure profile | `Interiors/SM_INTS_<short>` | inside `L_INT_<short>` |
| **C Interior finishing** | wall linings on the inner side of exterior walls and both sides of partitions (paint), floor finish layer, skirting, false ceilings + coves, door trims, sills, feature panels | `finishing/<id>_v<n>.json` | `Interiors/SM_INTF_<short>` | inside `L_INT_<short>` |
| **D Furniture + fixtures** | beds, wardrobes, desks, chairs, curtains, kitchen cabinets/counters/sinks, bathroom fixtures, fans, switch boards, door leaves | `furniture/<id>_v<n>.json` (exists) | shared kit meshes (HISM batches via `ATricityPropInstancer`) | inside `L_INT_<short>` |
| **E Lighting** | per-room light rigs (ceiling, downlights, LED cove, task), corridor/stair/bath lights, interior exposure volume | `lighting/<id>_v<n>.json` (exists, extended to per-room profiles) | actors in `L_INT_<short>` | inside `L_INT_<short>` |
| **F Mission** | NPCs, interactables, events, triggers, mission-only lights | mission spec | `Missions/L_MIS_<short>_<mission>` | own streaming level |
| **G HLOD** | simplified exterior clusters, regional proxies, skyline | `hlod/<map>_v<n>.json` (exists) | HLOD layers + generated HLOD actors | WP HLOD |
| **H Neighbourhood** | boundary wall, gates, garden, parking, driveway, entrance paving, trees, shared utilities | `neighbourhood/<id>_v<n>.json` | `Neighbourhood/SM_NBH_<short>` + kit instances | WP actor beside the exterior |

Logical separation ≠ runtime fragmentation: B, C, D and E share **one** streaming level per building (`L_INT_<short>`), so a building
interior is still one load request. Independence comes from separate *source* assets with stable paths: a finishing change rewrites
`SM_INTF_<short>` only; `L_INT_<short>` references it by the same path, so the level package does not change (to be verified, doc 14).

## 2. Surface ownership rules (no duplicates, no z-fighting)
| Surface | Rule |
|---|---|
| exterior wall | A emits **outer face, reveals and openings only** when the building has an interior (`inner_faces=False`); exterior-only buildings keep inner faces (cheap, never seen up close) |
| inner side of exterior walls | C emits the lining on the inner wall plane (contract `usable_boundary`), interior paint material — fixes the red corridor |
| partitions | B emits the partition volume with a neutral structural material; C may add finish linings 3 mm proud of each face; B's own faces are then omitted (flag in the finishing package) |
| ground floor | A owns the slab volume (top at plinth level, neutral concrete); C adds the floor finish layer 10 mm above it (tiles are physically thicker); the top face of A is never visible inside |
| upper floors | B owns slab volume; C adds the floor finish layer on top and the ceiling (flat paint or false ceiling) below; false ceilings sit ≥ 0.25 m below the slab and keep the contract's clear height ≥ 2.6 m |
| openings | A owns the hole, frame and glazing of exterior windows/doors; C owns the inner trim/sill; B owns internal door frames, D owns door leaves (animated interaction later) |
| stairs | B owns flights + landings and the connection points declared in the contract (`vertical_links`); C owns tread/riser finish and railings |
| collision | A: simple collision for the shell + openings; B: structural collision (walls, slabs, stairs); C, D: no collision except furniture blocking volumes (D); E, F: none unless gameplay requires |

## 3. Visible-from-outside guarantee
With the interior unloaded the exterior still shows: glazing (glass material with interior cubemap/dim emissive proxy — doc 09) and,
behind exterior doors, a closed door leaf owned by A for exterior doors. The interior entrance stays physically closed (door leaf /
blocking volume) until the interior level reports `Ready` (doc 08) — no void behind an open door.

## 4. What changes in code (implementation scope)
`arch_kit.Building.build(lod, inner_faces=...)` driven by `has_interior`; `build_interior()` split into `build_structure()` and
`build_finishing(profile)`; neighbourhood elements moved from `_boundary_wall` into `build_neighbourhood()`; new batches
`int_structure`, `int_finishing`, `neighbourhood`; `build_interior_levels` places `SM_INTS` + `SM_INTF`. Only the premium PG reference
building is regenerated (doc 18 approval boundary).
