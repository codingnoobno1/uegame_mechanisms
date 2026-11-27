# Interface reconciliation with the geographical compiler (TricityMasterArchitecture)

**Contract:** `TricityMasterArchitecture/12_CLAUDE_INTERFACE_CONTRACT.md` (`tricity-geo-render-interface-v1`).
- This package **reads** TMA registries and never writes into `TricityMasterArchitecture/`.
- TMA never writes here (their invariant 4).
- Consumer responses are drafted **here**: `registries/architectural_allocation_plan.json`, `registries/runtime_streaming_profile.json`.

## Consumed (READ-ONLY)
| TMA file | Used for |
|---|---|
| `building_spatial_eligibility.json` | `eligible_templates_exact` + per-template coverage (allocation gate), party-wall neighbours (owner rule), urban context zones, land-use confidence |
| `landmark_coordinate_registry.json` | H0 = 299.593 m, landmark pins, inferred heights for visibility scoring |
| `rendering_interface_schema.json` | contract version (hashed in inputs) |

## Items for TMA (found by executed checks, `registries/validation_report.json`)
| # | Item | Evidence | Proposed resolution |
|---|---|---|---|
| R1 | **Vertical datum**: Phase 1 used 299.80 m | recomputed: bilinear 299.593 = TMA H0; nearest pixel 299.795 | adopt TMA H0 (done here) |
| R2 | **Yaw convention**: TMA `rotation_yaw_enu_deg` = Phase 2 long-axis yaw + 90° for 1,363 buildings; the 7 exceptions are near-square (aspect 1.1–1.75) | V14 | document as the frontage-axis convention; consumer uses TMA yaw |
| R3 | **`wing_configuration.wing_count` = 0 for all 1,370** | V15 | TMA to populate from Phase 2 wing decomposition (1,130 single, 240 multi-wing) |
| R4 | **Party-wall rule**: TMA marks 182 buildings attached where gaps are 0.10–0.25 m with no ≥ 2 m shared edge | V16 detail | consumer adopts TMA (owner); TMA to document its tolerance |
| R5 | **Marbella Grand pin** (−598, +1,449) is outside the region; OSM `node/11892007743` address "Near Marbella Grand IT City Sector 82A" is at (+478, +600) inside the region; RERA says GH Site 3 Sector 82A | 06 | TMA to re-pin or mark ambiguous; user confirms the parcel |
| R6 | **Industrial zone (194)** is described as "proven" but rests on one `addr:street` tag of one office building | OSM tags | relabel `inferred_low`; consumer applies it only as a PG exclusion |
| R7 | **Template-less representation**: the contract requires `chosen_template_id ∈ eligible_templates_exact`, but 865 footprints have no template with ≥ 55 % coverage | 07 | MINOR contract extension: `representation = exact_polygon_extrusion`, `template_id = null` |
| R8 | **WP grid claim** in TerrainSystem/13 (128 m / 384 m current) contradicts the saved map (256 m / 768 m) | 04 | correct the document |
