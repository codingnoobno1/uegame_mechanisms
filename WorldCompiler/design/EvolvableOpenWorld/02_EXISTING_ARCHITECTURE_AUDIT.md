# 02 · Existing architecture audit (W1) — what supports an upgradeable world, what couples

Read-only audit, 2026-11-26. Reuses: `TricityMasterArchitecture/*` (Antigravity), `OpenWorldStreaming/00–19` (Phase 2.5),
`OpenWorldStreaming/phase3a/*` (Phase 3A + `PHASE3A_VERIFICATION_REPORT.md`), `pg_factory/*`, `Plugins/*`. Nothing was modified.

## 1. Inventory and verdict
| Component | Where | State (label) | Supports independent upgrades? |
|---|---|---|---|
| Global tile registry | `TricityMasterArchitecture/global_tile_registry.json` | 360 macro tiles × 1,008 m (`MT_p###_m###`), 90 regional tiles × 2,016 m, 252 m component quantum, half-open ownership, per-tile `content_checksum`, DEM provenance; coverage A 208 / B 143 / C 9 (VERIFIED read) | **Yes** — geographic identity is stable and explicitly independent of streaming cells |
| Region registry | `region_registry.json` | 5 regions: `mohali_82a_amity` (4 tiles, compiled), `tricity_terrainlab_82a` (lab), `chandigarh_sukhna` (25, hero map), `corridor_amity_to_sukhna` (96 planned), `panchkula_east_expansion` (48 planned) | **Yes** |
| Terrain contract | `terrain_boundary_contract.json`, `Compiled_v2` | interface **1.2.0**; components carry `height_sha256`, `weight_sha256`, `locked_manual` per 252 m component; shared-halo seam rule | **Yes** — per-component hashes already allow local regeneration |
| Corrected footprints | `building_spatial_eligibility.json` | 1,370 buildings, stable IDs `osm_way_*`/`ovt_*`, WGS84 + ENU + Unreal + yaw, dispositions (1,150 clean, 101 landmark-excluded, 53 quarantined, 47 road-width review, 19 suppressed) | **Yes** — the identity backbone |
| Allocation | `OpenWorldStreaming/registries/proposed_building_allocation.json` | category/template per building, labelled FICTIONAL interpretation | Data only; becomes registry metadata |
| Polygon-extrusion kit | `ows_arch/arch_kit.py`, `arch_far.py` | parametric exteriors from exact footprints; LOD0–3; LOD2/3 facade atlas | Yes for exteriors |
| LOD chain | 10 representative assets | **VERIFIED 2026-11-26**: stage → reload-validate → promote; LOD2/3 = 1 `MI_OWS_FacadeFar` section, atlas UVs in range | Yes |
| Construction stages | `construction_prepared.json`, 43 buildings | stages 0–9, exterior-only | Yes (B7) |
| World Partition | `Tricity_Master` | WP + OFPA, one grid **256 m / 768 m**, 49 *template* HLOD actors, no Tricity HLOD (Phase 2.5 VERIFIED) | Partly — single grid, no HLOD |
| Sukhna | `Tricity_SukhnaLake_Stab/_Realism` | non-WP, 4,032 m landscape, isolated hero; Shipping-packaged 2026-11-25 | Isolated; WP migration is Antigravity's |
| Interior streaming | `ATricityBuildingInterior` (Source) | loads an interior level at the building transform within 45 m, unloads beyond 60 m; HISM furniture via `ATricityPropInstancer` (VERIFIED in PGFactory runs) | **Yes** — the right mechanism already exists |
| PG_001 | `pg_factory/pg_001.py`, `Content/Tricity_UT/Buildings/PG` | shell + reusable kit (doors, windows, railings…) + separate interior level; openings table per wall | **Yes** — closest to the target model |
| Room capacity | `pg_001.py ROOMS` | 4 rooms per upper floor, Room 01 = 2.9 × 4.0 m (≈11.6 m²) with bed+cupboard+study set | Data-only change possible |
| Material library | `M_OWS_Facade` + 56 MIs, `M_OWS_FacadeFar_v2` + atlas; PG materials | shared masters | Yes |
| Gameplay plugins | TricityCore (identity, interactables, save), Inventory, Network (ReplicationGraph, persistence), Map, Phone, Rendering (7 profiles), UI, Weapons, VehicleInteraction, Audio | Antigravity | Interfaces exist; no building/room identity yet |
| Save game | `UTricitySaveGame` | `SchemaVersion`, `PlayerLocationEnuM` (ENU, not actor names — good), `WorldFlags` map, inventory | Needs building/room/ownership records |

## 2. Couplings that block independent updates (VERIFIED unless marked)
1. **Interior geometry inside the exterior mesh (Phase 3A enterable buildings).** LOD0 of `SM_OWS_749b7532` (PG), `…97c9e83d` (house),
   `…499b775d` (shop) contains `MI_OWS_Interior`, `MI_OWS_Floor`, `MI_OWS_Stair` sections (validate report 2026-11-26). Changing a partition
   rebuilds the exterior LOD chain and its HLOD inputs. → interior extraction (doc 24).
2. **One building = one monolithic mesh with all exterior parts.** Fine for B1; for B3–B5 the gate/boundary wall, signage and AC units
   should be separable so a storefront upgrade does not invalidate the facade. → partial separation only when a building is upgraded.
3. **Asset paths encode the pipeline, not the world** (`OWS_Phase3A/Buildings/Pilot/SM_OWS_<id>`). Moving them later creates redirectors;
   acceptable once, per building, at upgrade time (doc 21).
4. **Single WP grid, no HLOD** in `Tricity_Master` → no independent collision/visual residency; distant city disappears beyond 768 m.
5. **Version tracking is per batch, not per component.** Phase 3A `manifest.json` stores spec hash + file SHA per asset (good seed),
   but no versions/dependencies/owners. → version registry (doc 17).
6. **Antigravity and Claude both write under `Content/Tricity_UT`** with no shared change registry; coordination relies on the Unreal lock. → doc 28.
7. **Generated files can overwrite manual work**: builders delete-and-recreate paths. The terrain contract has `locked_manual`; the architecture
   builders do not. → `locked_manual` in the version registry (doc 17).

## 3. Not coupled (contrary to what folder layout might suggest)
- Geographic IDs are independent of assets (registry-level).
- Interiors for PG_001 are already separate levels, and furniture is shared kit (not duplicated per PG).
- The facade atlas is shared by all far LODs; a colour change touches one material instance unless baked into HLOD.
