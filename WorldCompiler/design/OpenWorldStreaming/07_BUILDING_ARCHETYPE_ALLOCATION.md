# 07 · Building archetype allocation (PROPOSED, fictional interpretation)

**Outputs:**
- `registries/proposed_building_allocation.json`: per building, the category, template, representation, score components, alternatives, rejected-by-constraint reasons and visual parameters.
- `registries/archetype_candidate_matrix.json`
- `registries/architectural_allocation_plan.json`: contract response draft for TMA.

## 1. Solver choice
| Approach | Fit for this problem |
|---|---|
| Greedy (pure) | fast, but ignores neighbourhood context |
| Graph-based combinatorial optimisation | good for neighbour terms; harder to explain |
| MIP / OR-Tools CP-SAT | exact for quotas; needs an extra dependency (`ortools` not installed; would need approval) |
| **Weighted deterministic greedy with hard-constraint filtering + ordered neighbourhood terms** | **chosen**: constraints are per-building (containment, party wall, stairs, land use), and the soft terms only need prior neighbours in row order; same input gives the same output (V12 PASS) |

CP-SAT is the upgrade path if hard quotas (for example exact SCO counts per corridor) are later approved.

## 2. Hard constraints (all executed)
- **Template must be in TMA `eligible_templates_exact`** (exact rotated containment, zero stretch), with **coverage ≥ 0.55**. Otherwise the building uses **exact-polygon extrusion** with a facade kit. V01/V02 PASS.
- Party wall (TMA): attached-only categories need a party wall; detached-only categories must have none. Side windows are only allowed on detached sides.
- Stair-core feasibility (Phase 2) for multi-storey categories.
- Commercial/office need major-road frontage ≤ 25 m, except in the inferred industrial zone.
- Kiosk only at the kerb (≤ 6 m to carriageway). Small footprints (< 40 m²) set back from the road become utility/outbuilding.
- **No PG in the inferred JLPL industrial zone** (V04), **none in parks** (V05; 24 footprints in parks become park pavilion/neutral).
- No allocation on Amity campus (101), quarantined (53) or suppressed (19) footprints (V03).
- **Buildings are never moved or reshaped**, and no footprint is created on vacant or unclassified land (V06).

## 3. Soft score (PROPOSED weights)
`0.35 fit (template coverage or polygon fit) + 0.25 neighbourhood prior (block character) + 0.15 road appropriateness + 0.10 commercial clustering + 0.15 diversity` (penalties for a third identical category in a row, block PG share over the cap, and neutral shells).

**PG share (fix 7):** the 30 % per-block cap is an **experimental planning knob, not a population target**. Sensitivity (executed):

| Cap | PG total | detached | attached | large hostel |
|---|---:|---:|---:|---:|
| none | 84 | 51 | 27 | 6 |
| 0.45 | 81 | 49 | 27 | 5 |
| **0.30 (shown)** | **73** | 41 | 27 | 5 |
| 0.15 | 56 | 26 | 25 | 5 |

## 4. Executed result (cap 0.30)
| Category | Count | Category | Count |
|---|---:|---|---:|
| standard residential house | 482 | irregular custom | 84 |
| utility / outbuilding | 226 | unknown neutral shell | 70 |
| landmark campus (protected) | 101 | unallocated quarantined | 53 |
| warehouse / industrial | 52 | shop / kiosk | 46 |
| construction-stage structure | 43 | detached PG | 41 |
| attached PG | 27 | kothi | 24 |
| park pavilion / neutral | 24 | commercial SCO | 20 |
| unallocated suppressed | 19 | small independent house | 16 |
| mixed use | 14 | attached row house | 13 |
| apartment complex | 8 | large student accommodation | 5 |
| office | 2 | **total** | **1,370** |

- **Representation:** template_exact_containment 332; exact_polygon_extrusion 865; neutral_massing_only 53; not_rendered_pending_review 19; hand_built_campus 101.
- **Templates used (14 of 15 TMA templates):** Small_House_6x10 72, Kothi_Detached_10x15 62, Kiosk_3x4 46, Office_Commercial_12x18 29, SCO_Standard_5.5x15 23, PG_Wide_11x17 22, PG_Detached_8x14 21, Attached_Row_House_7.5x14 13, PG_Compact_Detached_7x12 12, PG_Attached_Row_9x16 10, Apartment_Block_16x24 8, Shop_SCO_Compact_5x10 6, PG_Large_Hostel_14x20 5, PG_Narrow_Row_6x13 3.

## 5. Honest limits
- **Every category except 3 tagged buildings is FICTIONAL.** The large "standard residential house" count reflects the lack of use evidence plus the residential zoning envelope. It is not a survey.
- **Floor counts are fictional** (archetype ranges); no height is verified.
- Mapping categories onto TMA templates is a consumer decision. `template_id = null` (exact-polygon) needs a **MINOR contract extension** (proposed in `architectural_allocation_plan.json`).
