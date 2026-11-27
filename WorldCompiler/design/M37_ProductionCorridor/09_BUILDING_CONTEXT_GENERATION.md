# 09 — Building context generation (M3.7E)

Code `m37/m37_buildings.py`; profile `m37/profiles/building_profile_m37_v1.json` (`BLD_CHD_CONTEXT` v1.0.0); facade master `/Game/Tricity_UT/Experiments/M37/Materials/M_M37_Facade` + one MI per grammar.

## Inputs (unchanged, reused)
Footprints, heights, classes and stable IDs from the existing corridor building registry (`Compiled_v3_corridor/.../building_chunks_256m`, Overture `ovt_*` IDs; Google/Microsoft/OSM sources as recorded). No footprint is invented or edited except a 0.15 m simplification (max deviation reported). Buildings within 8 m of a V4 window footprint are dropped by the same rule as M3.6 (0 dropped in both crops). No interiors, no hand modelling.

## Grammar selection (ordered rules)
| Grammar | Match | Storey / bay / window | Wall texture (project exchange set) | Features |
|---|---|---|---|---|
| CHD_UTILITY | h ≤ 4 m and area ≤ 40 m² | 3.0 / none | grey cement render | no parapet, no windows |
| CHD_INSTITUTIONAL | class institutional/education/government/… | 3.8 / 2.4 / 1.2 × 2.0 | aged brick | concrete fins (brise-soleil) |
| CHD_SCO_COMMERCIAL | commercial/retail/office | 3.6 / 4.2 / 2.4 × 1.8 | aged brick | glazed ground-floor shopfronts |
| CHD_INDUSTRIAL | industrial/warehouse | 4.5 / 4.0 / 2.6 × 1.6 | grey cement render | high sills |
| CHD_APARTMENT | residential, h ≥ 11 m | 3.0 / 3.6 / 1.6 × 1.5 | cream plaster | slab/chajja lines |
| CHD_HOUSE | residential, h < 11 m (fallback) | 3.2 / 3.2 / 1.3 × 1.4 | cream plaster | compound wall |
Typologies are plausible reconstructions of Chandigarh styles (confidence C), not surveyed facades. Note: the registry's `industrial` class on the SE side has a known provenance issue (OpenWorldStreaming hand-over: some labels derive from one address tag) — kept as data, flagged.

## Geometry (per building, merged per 64 m cell)
Walls from the real footprint polygon (one quad per edge, base on the lowest M3.7 ground under the footprint − 0.25 m, up to eave + 0.9 m parapet), inner parapet faces, parapet cap (ring), flat roof by constrained Delaunay of the footprint, optional compound wall (houses within 120 m of the road: OBB + 3 m, 1.5 m high, 3.2 m gate gap on the road-facing side, dropped wherever it would touch paving or another building). UVs carry the facade grammar: UV0 = (metres from edge centre, metres above ground), UV1 = (eave height, per-building random), UV2 = (edge half length, storey height). The facade material evaluates windows (with frames), slab lines, fins, plinth, shopfronts, per-building tint between two grammar tints, glass roughness/specular, and at night lights a hashed 35 % of windows (MPC time of day). Corners never get cut windows (edge-length test).

| | Slice | Corridor |
|---|---|---|
| buildings | 62 (37 industrial, 16 apartment, 9 house) | 147 (73 / 45 / 29) |
| cell meshes | 46 | 118 |
| triangles | 3,412 | 8,902 |
| max footprint deviation (simplify) | ≤ 0.15 m | ≤ 0.15 m |
| IDs preserved | yes (index `buildings/buildings_index.json`) | yes |
Collision: complex-as-simple on the cell meshes. Draw distance 1.2 km.

## Not done
Balconies, rooftop water tanks, gates as geometry, window recess depth, ground-floor variety per plot, distant HLOD/skyline proxies. The facade is shader-detail on flat walls: convincing at 40–100 m, flat at 5 m.
