# 02 · Existing building architecture audit (read from code and registries, 2026-11-26)

All items VERIFIED by reading the named file unless marked otherwise.

## 1. Generators
| Component | File | What it produces today |
|---|---|---|
| Parametric exterior | `ows_arch/arch_kit.py` (756 lines) `Building.build(lod)` | walls per floor with openings, plinth, floor bands, parapet (plain/steel rail/jaali), roof + stair core (mumty), water tanks, solar heater, balconies (open rail/solid parapet/recessed), AC units, signage, **boundary wall + gate**, ground slab; LOD0–3 (LOD3 = massing); 18 material slots `Plaster, Accent, Concrete, Glass, Frame, Railing, Tank, Solar, Shutter, Signage, Door, Terrace, Brick, Interior, Floor, Stair, Soil, Formwork`; plaster colour from `PALETTES[family][palette_variant]` |
| Interior structure | `arch_kit.Building.build_interior()` → `_interior(include_ground=False)` | upper slabs (top `Floor`, underside `Interior`), full-height partitions (`Interior`), shop counter, box stairs (`Stair`) — **one mesh, one wall material** |
| Interior level | `ows_batch_ue.build_interior_levels` | `L_INT_<id>`: `SM_INT_<id>` at origin + point lights from `rec.interior.lights` (lighting package: lumens/radius/temperature, default 1500 lm / 700 cm) + furniture package via `ATricityPropInstancer` (HISM) |
| Interior streaming | `ATricityBuildingInterior` (C++, TricityCore) | radius load/unload around a focus point; measured 4–22 m load, > 60 m unload (2026-11-26). No occupancy/mission hold, no explicit state machine (INFERRED from the properties exposed: `interior_level`, `load_radius`, `unload_radius`, `focus_point`) |
| Furniture | `ows_arch/furnish_planner.py` | per-room bed + cupboard + study table + chair from the aperture contract rooms; FreeFurniturePack meshes |
| Missions | `build_mission_level` | `L_MIS_<id>_v1`: props + **one red movable point light** at the door (the red façade wash) |
| Aperture contract | `ows_arch/aperture_compiler.py` | floors, rooms (5 cm raster flood fill), apertures, entries/exits, vertical links, envelope hash, archive of previous versions |
| PG_001 factory | `PGFactory` / `pg_001.py` (Phase 2) | separate hand-tuned PG with kit (`Tricity_UT/Buildings/PG/Kit`, 65 meshes, 28 MIs) — the richest existing kit |

## 2. Ownership today vs the V2 packages (doc 03)
| Surface / element | Owner today | V2 owner | Defect |
|---|---|---|---|
| outer face of exterior walls | exterior | A exterior | — |
| **inner face of exterior walls** | exterior (`inner_faces` → `Plaster`, exterior palette) | C interior finishing | exterior paint visible indoors (red corridor) |
| ground slab top | exterior (`Floor`) | B structure (geometry) + C finish (material) | finish change would force an exterior rebuild |
| upper slabs, partitions, stairs | interior mesh | B structure | finishing not separable |
| floor tiles, skirting, ceilings | — | C | missing |
| door frames/leaves | — (open holes) | B (interior doors) / A (exterior door assemblies) | missing |
| boundary wall + gate | exterior mesh | H neighbourhood | not independently versionable |
| interior lights | `L_INT` (lighting package) | E | uniform rig |
| mission light | `L_MIS` | F | colours the façade |
| HLOD | none yet (V5 pending) | G | — |

## 3. Registries and pipelines (preserved)
- `registry/version_registry.json` (186 components), `change_registry.jsonl` (append-only, shared with Antigravity),
  `aperture_contracts/` (+ `history/`), `furniture/`, `lighting/`, `overrides/`, `hlod/`.
- Quality registry: doc 22 / `contracts/building_quality_registry.json` (Q0–Q7, validated set from the manifest `validate_run_id`).
- Pipelines: stage → validate-after-reload → promote; run IDs + stale-report rejection; split Shipping pipeline with deterministic shader
  archives (doc 30); patch installation test and V5 lab scripts prepared (`run_patch_test.ps1`, `run_v5_hlod.ps1`).

## 4. Measured defects (screenshots in `current_state/`)
1. Exterior paint on inner wall faces (ownership bug, §2).
2. Corridor overexposed / bedrooms nearly black (lighting rig + fixed exposure — doc 10).
3. Red mission light on the façade.
4. Camera/character clipping in narrow corridors (doc 11).
5. No doors, ceilings, skirting, tiles, kitchens, bathrooms.
6. Furniture surfaces look like checkerboards (cause unverified).
7. Furniture style (military bed, classic cupboard) does not match a modern Indian PG.
