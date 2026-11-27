# 00 · Master plan: Tricity Phase 2.5, geographical realism, hierarchical streaming and long-distance rendering

**Status:** planning, research and read-only audit **complete**; **stopped at the approval gate (19)**. Nothing in production was changed.

**Date:** 2026-11-25. Region `mohali_82a_amity` (2 × 2 km, EPSG:32643, origin Amity University 30.641744 N, 76.738906 E; H0 299.593 m EGM2008; UE X = E, Y = −N, Z = up, 1 m = 100 uu).

**Labels used throughout:** VERIFIED (read or measured), INFERRED (explicit rule), PROPOSED (planning config), FICTIONAL (game-world interpretation), UNVERIFIED.

## Package map
| Doc | Content |
|---|---|
| 01 | GTA SA engine concepts from gta-reversed source (commit bc4d03d) |
| 02 | 5 repositories: licences, commits, suitability |
| 03 | UE 5.3.2 feature verification (installed headers + 5.3 docs) + GTA→UE gap matrix |
| 04 | Read-only audit: WP config decoded from the umap; stale HLODs; PG distance-test audit |
| 05 | Building signatures, blocks, adjacency, exclusive land use, size-family evidence |
| 06 | Landmarks (TMA-owned pins + discrepancies) |
| 07 | Allocation solver + executed counts |
| 08 | Diversity engine + street-visibility repetition check |
| 09 | WP design (planning vs runtime cells) |
| 10 | HLOD / proxy tiers A–E |
| 11 | Textures/materials |
| 12 | Predictive streaming |
| 13 | Interiors/gameplay streaming |
| 14 | Platform profiles |
| 15 | Long-distance protocol |
| 16 | Benchmark plan |
| 17 | Pilot selection |
| 18 | Phase 3 roadmap |
| 19 | Approval gate |
| `INTERFACE_RECONCILIATION.md` | contract with the geographical compiler (TMA) |
| `NON_MUTATION_VERIFICATION.md` | before/after fingerprint evidence |

**Registries** (`registries/`):
- building_spatial_signature, urban_block_registry, building_adjacency_graph, land_use_confidence_registry, landmark_registry, construction_stage_registry, archetype_candidate_matrix, proposed_building_allocation, architectural_diversity_audit, streaming_cell_plan, hlod_layer_plan, asset_lod_inventory, texture_budget_plan, benchmark_route_registry, performance_acceptance_matrix.
- Plus validation_report, pilot_candidates, architectural_allocation_plan (contract draft), runtime_streaming_profile (contract draft), _analysis_summary.

**Visualizations** (`visualizations/01–20`).

**Scripts** (`scripts/`): `analyze_open_world.py` (deterministic, ~30 s) and `make_ows_visuals.py`.

## Key results
1. **Current streaming (VERIFIED):** one MainGrid 256 m / 768 m; the only HLOD actors are 49 leftovers from Epic's OpenWorld template landscape; buildings are greybox cubes. TerrainSystem/13's "128 m / 384 m" is not the saved state.
2. **PG distance test:** the 200/500/1,000 m contact-sheet tiles were **digitally zoomed ×3/×6/×10** of FOV-60 frames (the user's suspicion is correct). The dark shadows and ground speckle occur only in the editor SceneCapture series, not in-game run_03. The speckle root cause is unverified, and experiments are listed in 04.
3. **The city is not a template:** 75.8 % unclassified land stays unbuilt. Footprint sizes form a continuum (best k-medoids silhouette 0.477 at k = 2). ~30 PG sizes would be needed for 80 % of PG-eligible lots at 80 % fill. Hence a parametric bay kit snapped to exact polygons, plus a few fixed templates.
4. **Allocation (fictional, deterministic):**
   - 482 standard houses, 226 utility/outbuildings, 84 irregular, 70 neutral shells, 52 warehouse/industrial, 46 shops, 43 construction-stage structures, **73 PG/hostel** (experimental 30 % cap; 56–84 across caps), 20 SCO, 14 mixed use, 24 kothi, 16 small houses, 13 row houses, 8 apartment, 2 office, 24 park pavilions.
   - 101 Amity protected, 53 quarantined, 19 suppressed.
   - 332 buildings on TMA exact templates, 865 on exact-polygon massing.
5. **Validation:** 15 of 18 executed checks pass. Open items:
   - TMA wing_count unpopulated.
   - 7 near-square footprints with ambiguous yaw.
   - Marbella pin unresolved.
   - Industrial-zone evidence weak.
6. **Pilot (recommended):** (50, −550)–(300, −300) ENU m. Alternate (500, 550)–(750, 800) after the Marbella parcel is confirmed.
