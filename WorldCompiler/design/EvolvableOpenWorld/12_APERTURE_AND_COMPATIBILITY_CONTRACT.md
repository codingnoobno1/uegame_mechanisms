# 12 · Interior–exterior contract and dynamic aperture mapping (W12, W13)

Schemas: `contracts/aperture_contract_schema.json`, `contracts/architecture_compatibility_schema.json`.

## 1. Contract contents
building ID · local origin (front-edge frame: +X along the front edge, +Y into the plot, Z = `z_floor_m` of the ground floor from Compiled_v2) ·
exterior dimensions · usable boundary per floor (inner wall-face polygon) · floor elevations and floor-to-floor · structural wall ownership ·
apertures (windows, doors, balcony doors, entrances, ventilators, internal openings) · stair/lift/roof links · entry & exit transforms ·
collision and navigation requirements · `contract_version` (int) · `exterior_envelope_hash`.

The data already exists: the PG_001 openings table (`wall id, level, start, width, sill, height, unit`) and the Phase 3A
`interior_layout` (`front_wall_index`, `front_door_u_m`, stair core, slabs). The contract formalises it — no new survey.

## 1b. Generated contracts (Phase 4A step 1, 2026-11-26 — data only)
Compiler: `ows_arch/aperture_compiler.py` (reads the generators: `arch_kit.Building.openings()` + interior record; `pg_001.walls()` + `ROOMS`).
Output: `registry/aperture_contracts/*.json`, plans in `visualizations/fig07_aperture_contracts_ground_floor.png`.
| Building | Floors | Rooms (all floors) | Apertures | Entries | Validation |
|---|---|---|---|---|---|
| `ovt_749b7532…` attached PG (pilot) | 3 | 30 | 30 (27 windows, 1 door, 2 balcony doors) | 1 | pass |
| `ovt_97c9e83d…` house (pilot) | 2 | 14 | 28 (26 windows, 1 door, 1 balcony door) | 1 | pass |
| `ovt_499b775d…` shop (pilot) | 1 | 2 | 6 (5 windows, 1 entrance shutter) | 1 | pass |
| `ARCH_PG_001` archetype | 3 | 24 | 64 (30 windows, 17 doors, 6 balcony doors, 5 vents, 5 openings, 1 entrance); 21 internal openings link two rooms | 1 | pass |
Checks: every aperture inside its wall and floor height, no overlaps per wall/floor, entry present, usable area ≥ 4 m²; every interior-dependent
aperture is assigned to a room. Rooms are found by rasterising the floor at 5 cm and flood-filling around partitions (doorway gaps ≤ 1.3 m bridged).
**Finding (corrected 2026-11-26):** the first reading of the plan said the PG door opened into a bedroom — wrong; its contract shows the entry in
the corridor (R05). The real fault was the **house**: `arch_kit.openings()` centred the door on the facade bay, 0.73 m off the corridor
(`front_door_u_m`), opening into room R07. Fixed (door centred on the corridor, clamped in its bay) → house envelope changed →
**contract v1 → v2** automatically (v1 archived in `registry/aperture_contracts/history/`). The compiler now versions contracts: same envelope hash = same version.

## 1c. Compatible vs breaking change, demonstrated (2026-11-26)
| Change | Envelope hash | Contract | Interior rebuilt? |
|---|---|---|---|
| house door moved onto the corridor centre | changed | v1 → **v2** | yes (coordinated, same release) |
| house gate modelled open (enterable buildings) | unchanged (gate is site geometry, not an aperture) | stays v2 | no |

## 2. Compatibility rules
| Change | Contract break? | Coordinated work |
|---|---|---|
| furniture, decoration, interior lights | no | interior version only |
| facade material/colour | no | exterior version; HLOD/atlas if colour is baked |
| facade decoration away from apertures | no | exterior + HLOD cluster |
| aperture moved/resized/added/removed | **yes** | contract++, exterior + interior, collision, nav, HLOD |
| floor height / structural dimensions | **yes** | coordinated; foundation check; save migration |
| entrance moved | **yes** | coordinated; nav; network version; save recovery transforms |
| stair/lift relocation | **yes** | interior + contract + nav |
Release check: `interior.requires.aperture_contract_version == exterior.aperture_contract_version` **and** envelope hashes match; otherwise the release is blocked.
Not every change can be independent; the contract makes the dependent ones explicit.

## 3. Aperture registry (per aperture)
`aperture_id = <building_id>/A<floor><nn>` · parent building · parent room · local transform · width/height/sill · outward normal · floor index ·
material/kit unit · **visibility policy** · interior dependency · lighting-state key (for night windows, doc 15).

## 4. Representation methods — selected only where needed
| Method | Use | Not used for |
|---|---|---|
| 1. Real opening + real geometry | enterable floors of B2/B3/B4, B5 lobbies, PG windows | far LODs |
| 2. Baked window appearance (atlas) | B1 everywhere, all LOD2/3 (verified atlas) | close views of enterable buildings |
| 3. Parallax/cubemap interior mapping | B1/B4 upper floors seen from the street (LOD0/1 only), one shared material with ~8 room cubemaps | enterable rooms |
| 4. Simplified room geometry | optional "room box" behind glass for B4 shopfronts | — |
| 5. Multi-view interior captures | **deferred** (no clear gain over 3) | — |
| 6. Live portal rendering | only a justified B6 mission space; never per window | everything else |
No real-time capture camera per window — ever.
