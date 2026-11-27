# 05 · Geographical urban realism: Sector 82A as data, not a template city

**Executed:** `scripts/analyze_open_world.py` (deterministic; latest run 2026-11-25, 30 s). Inputs are SHA-256-pinned in `registries/building_spatial_signature.json::inputs_sha256`. They include the Phase 2 corrected registries and the geographical compiler's (TMA) `building_spatial_eligibility.json` and `landmark_coordinate_registry.json`.

## 1. Building signature (all 1,370 stable IDs) → `building_spatial_signature.json`
Each record holds:
- **Geometry:** full GeoJSON geometry (all rings; 1,370 Polygon, 0 holes, 0 multipart, VERIFIED); local E/N centroid; Unreal XYZ (current flat master).
- **Terrain:** bilinear DSM elevation and Z relative to contract H0.
- **Shape:** area, frontage, depth, aspect, rectangularity, wing count (Phase 2), yaw in both conventions.
- **Neighbours:** party-wall count, shared boundary, nearest-neighbour gap, row ID.
- **Road access:** nearest vehicular road (gap to carriageway, class, estimated width), major-road gap.
- **Context:** block ID, usable areas, stair feasibility, Phase 2 families, TMA eligible templates and their exact coverage.
- **Confidence:** geographic and use confidence, construction proximity, Amity exclusion.

**Geometric compatibility ≠ real-world use.** Only 3 of 1,786 raw source buildings carry any use tag (1 office, 2 house; Overture class). Every allocation in 07 is therefore labelled FICTIONAL unless tagged.

## 2. Vertical datum (fix 1)
| Value | Source |
|---|---|
| **299.593 m** EGM2008 | TMA contract H0 = bilinear DSM at origin; recomputed here = **299.593** |
| 299.795 m | nearest-pixel DSM at origin (recomputed) |
| 299.80 m | Phase 1 quote (nearest pixel) |

**Resolution:** all Z in this package is relative to **299.593 m**. The 0.20 m difference is a sampling-method artefact. The DSM is a surface model (TMA 04 applies bare-earth suppression), so building Z must come from the TMA terrain contract in Phase 3, not from this DSM sample.

DSM relief (DSM minus 300 m local median) at every footprint is < 5 m (max 4.7 m), so the DSM **contains no height evidence** for recent towers. Its attribution (WorldDEM 2010–2014 / Airbus 2014–2018) predates them.

## 3. Blocks, adjacency, rows
- **Road-bounded blocks:** 209 (region minus buffered open vehicular roads; blocks < 500 m² dropped). By character (rule-based, INFERRED): mixed_infill 52, no_mapped_buildings 53, sparse_developing 45, detached_plots 23, campus_protected 16, row_terrace 12, commercial_frontage_candidate 3, large_complex 3, developing_construction 2.
- **Adjacency (STRtree, gap ≤ 3 m):** 309 party-wall edges (TMA owner rule) and 248 near-gap edges.
- **Attached rows:** 155 connected components, sizes 2 (104), 3 (26), 4 (13), 5 (4), 6 (2), 8/9/12/16 (1 each), 10 (2).
- **Party-wall rule reconciliation:** attachment is consumed from TMA (the owner). A strict rule (shared boundary ≥ 2 m within 0.10 m) would call 182 TMA-attached buildings detached; TMA accepts gaps up to ~0.25 m. ML-footprint noise favours TMA's rule.

## 4. Land use (fix 5: mutually exclusive) → `land_use_confidence_registry.json`
Strict precedence: building > road corridor > park/green/sports > construction > scrub > parking > unclassified. Closure is asserted per 100 m cell (max error < 1e-6).

| State | Area m² | Share |
|---|---:|---:|
| building footprint (verified built) | 223,866 | 5.6 % |
| road corridor (carriageway buffer, estimated widths) | 438,044 | 11.0 % |
| park / green / sports (OSM) | 138,140 | 3.5 % |
| construction mapped (OSM, edits 2024-09-28 & 2025-08-30) | 49,481 | 1.2 % |
| open land / scrub (OSM 2025-10-25) | 118,197 | 3.0 % |
| parking | 1,232 | 0.03 % |
| **unclassified** | **3,031,040** | **75.8 %** |

**Why this differs from Phase 1 (73.56 %):** Phase 1 counted kerb, pavement and footpath polygons as road surface. This partition uses carriageway buffers only. Both closures are exact.

**Unclassified stays unclassified:** no building, plot or PG is generated on it (validation V06).

Overlays that are **not** part of the partition:
- Amity exclusion r = 230 m (protected).
- OSM residential zoning envelope (60 %; zoning, not ground cover).
- TMA "JLPL industrial" context (194 buildings), inferred from **one** `addr:street=JLPL industrial area Sector 82` tag on `way/540614417`, so **low confidence**. It is applied only as a conservative PG exclusion plus commercial/industrial priors (fix 3).

## 5. How many architectural size families does the data need? (fix 2, required family count)
Population: 969 single-wing, rectangularity ≥ 0.85 candidate footprints.
- **Clustering:** K-medoids on standardized log(frontage), log(depth) gives its best silhouette **0.477 at k = 2**, falling to 0.33–0.38 for k = 3–16. Sizes form a **continuum, not discrete families.**
- **Unstretched template cover** (template ≤ footprint, fill ≥ threshold):

| Population | Fill ≥ | Templates for 80 % | 90 % | 95 % |
|---|---|---:|---:|---:|
| all simple footprints (969) | 0.80 | **107** | 151 | 192 |
| all simple footprints (969) | 0.70 | **48** | 70 | 88 |
| PG-eligible (295) | 0.80 | **30** | 42 | 53 |
| PG-eligible attached (59) | 0.80 | 12 | 18 | 21 |
| PG-eligible detached (236) | 0.80 | 30 | 42 | 53 |

- **TMA's 15 fixed templates** reach 768 / 1,197 candidates at coverage ≥ 0.40, **557 at ≥ 0.55**, 290 at ≥ 0.70 and 128 at ≥ 0.80.

**Conclusion (evidence-based PG variation requirement):** a fixed catalogue of PG variants cannot represent the real footprints without large unbuilt gaps or stretching. Covering 80 % of PG-eligible footprints at 80 % fill needs about **30 distinct PG sizes**. Recommended: a **parametric, bay-based PG/house kit** (2.9–3.6 m room bays, 1.45 m corridor, stair core module) that is **snapped to each exact polygon**, plus a small fixed template set for the most common sizes. The top fixed sizes are 9 × 16 m (covers 45 PG lots), 10 × 18, 15 × 19.5, 11.5 × 19.5 and 8 × 14. Footprints that no template covers at ≥ 55 % use **exact-polygon extrusion with facade kits** (865 of 1,197 in the current allocation).

## 6. Developing-city state
- **Evidence:**
  - 7 OSM construction polygons (6 in 2024-09, 1 in 2025-08), with 26 buildings inside.
  - 5 construction road ways (2025-03).
  - 5 scrub polygons (2025-10).
  - 24 park/grass polygons plus 4 pitches.
- **Not evidenced:** the current on-ground stage of any site. OSM edit date ≠ survey date.
- **Construction stages** in `construction_stage_registry.json` are **FICTIONAL** (graph-coloured so adjacent plots differ; distribution: stage 3:7, 4:3, 5:4, 6:6, 7:7, 8:8, 9:8). Fictional stages are allowed only inside or within 75 m of evidenced construction.
- **Reusable kit:** the existing `/Game/Scene_RoadsideConstruction` has cement bags, gravel/rubble piles, wheelbarrow, jersey barriers, pallets, metal sheets, barricades and cones. **Missing:** Indian brick stacks, sand piles, bamboo/steel scaffolding, plywood formwork, rebar, GI sheet fencing, RCC frame / brick-infill / partial-slab modules, fictional builder signage.

Maps: `visualizations/01–07`.
