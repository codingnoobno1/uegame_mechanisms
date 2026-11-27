# 10 · Exterior factory redesign (W10)

Schema: `contracts/exterior_asset_schema.json`. Basis: the verified Phase 3A kit (`arch_kit.py`, `arch_far.py`) and its
stage → validate-after-reload → promote pipeline (`ows_validate.py`, VERIFIED 2026-11-26).

## Ownership (exterior side of the contract)
| Exterior owns | Interior owns | Shared by contract (single owner named) |
|---|---|---|
| outer envelope **and the inner face of external walls** | partitions | ground slab: **exterior** (foundation plinth) |
| roof, parapet, mumty, tanks, solar | upper slabs + stairs (enterable buildings) | upper slab edges visible outside: exterior owns a 0.15 m slab edge band |
| balconies, chajjas, railings | door leaves, interior frames | door/window **frames**: exterior; leaves/curtains: interior |
| window & entrance frames at aperture positions | furniture, decoration | aperture positions: **aperture contract** (doc 12) |
| exterior lights, signage, AC units | interior lights, audio | gameplay door identity: contract ID `…/A<floor><nn>` |
| gate + boundary wall (separate mesh, same version) | interior nav modifiers | collision: exterior hull vs interior volumes never overlap (inner face is the boundary) |
| LOD0–3, far LOD atlas mapping, HLOD inputs | — | — |

## Factory outputs per building
1. `SM_EXT_<id>` — LOD0–3; LOD2/3 one `MI_OWS_FacadeFar` section (verified pattern).
2. `SM_EXT_<id>_Site` — gate, boundary wall, steps (optional, so a storefront/gate upgrade does not touch the facade).
3. `ApertureContract` data (from the generator's openings — data that already exists in `arch_prepare` and `pg_001` openings tables).
4. `exterior_envelope_hash` = hash(usable boundary per floor + floor elevations + aperture list) — the compatibility key for interiors.

## Avoiding the listed defects
| Defect | Rule |
|---|---|
| duplicate walls | interior never models external walls; its boundary is the inner face polygon from the contract |
| duplicate floors / z-fighting | ground slab only in exterior; upper slabs only in interior (enterable) **or** in exterior for non-enterable classes — never both |
| overlapping collision | exterior collision = outer hull + inner face for enterable buildings; interior collision = partitions, stairs, furniture |
| incompatible windows | both sides read the same aperture list; validation compares envelope hashes (doc 12) |
| shell rebuilt for furniture | furniture lives only in interior levels; changing it never touches `SM_EXT_*` |

## Promotion B1 → B2/B3 (exterior-only → exterior + interior)
1. Generate the aperture contract for the existing exterior (no geometry change if real openings already exist; B1 with baked windows needs
   real openings on enterable floors → exterior **minor** version + HLOD cluster dirty).
2. Author the interior level against the contract.
3. Add `ATricityBuildingInterior` placement (existing actor) at the building transform.
4. No duplicate "enterable" copy of the exterior mesh is created.

## Hand-built / landmark exteriors
`locked_manual = true` in the version registry: generators may read them (for HLOD) but never delete/recreate them.
