# 11 — Connected corridor implementation (M3.7F)

## Method
The V4 factory is **re-run on real geography** for each junction-free window (no stretching of the M3.6 220 m mesh). Windows are defined only as geography in `tricity/road_v4/registry/segments_m37.json`; profiles (`CHD_V2_BOULEVARD`), marking registry and compiler are the M3.6 ones plus three opt-in fields:
- `osm_name_aliases: ["Parv Marg"]` — OSM spelling variant of the SW-bound carriageway near Tribune Chowk;
- `id_namespace: W0|W1|W2` — chunk, lane and interface IDs unique across windows of one road;
- `snap_marking_sections: true` — IRC warning sections start on a common dash/gap boundary (no stub dashes).

| Window | Segment | A-chainage (aliased) | Lengths A / B (m) | Chunks | Visual / collision / marking tris | Dashes | Z range (m) | Max shift vs OSM | Content SHA |
|---|---|---|---|---|---|---|---|---|---|
| W0 slice | PURV_M37_SLICE | 2790 – 3040 | 250.0 / 250.0 | 12 | 1,866 / 1,602 / 526 | 66 | 28.5 – 29.7 | 0.029 m | de43b763… |
| W1 south | PURV_M37_S | 2243 – 2596 | 353.0 / 353.0 | 16 | 2,350 / 2,016 / 670 | 90 | 24.8 – 28.2 | 0.024 m | 8001e009… |
| W2 north | PURV_M37_N | 2775 – 3262 | 487.0 / 487.0 | 22 | 2,998 / 2,574 / 888 | 129 | 28.1 – 31.4 | 0.036 m | 052d9e70… |

Preserved per the brief: OSM way IDs and positions (centreline = OSM chain resampled 2 m + light smoothing), classification (trunk, 2 lanes/direction), left-hand traffic, lane IDs (stable under profile changes, M3.6 test), collision aligned with the visual surface (≤ 10.8 mm lane vs collision), chunk boundaries on the global 50 m chainage grid, route compatibility (lanes keep `predecessors/successors` empty: junction connectivity is M3.8).

## Joining the legacy network
Same validated seam method as M3.6: 20 m camber runoff to 0 % at each window end, end heights pinned to the v3 surface over 15 m. Legacy v3 visual geometry is now clipped **exactly** along the V4 footprint (straddling triangles are cut and re-triangulated, 132 pieces in the slice) instead of dropping whole triangles — the M3.6 rule left a visible hole at window ends (seen in the first slice review, fixed). Legacy collision keeps the M3.6 rule (only triangles fully under V4 are removed) so there is never a collision gap; overlap at the seams is reported in 15. Legacy lamps standing on carriageway asphalt (a v3 defect, 29 in the slice) are dropped; kept junction props otherwise unchanged.

No overlapping V3/V4 roadway meshes, duplicate markings or duplicate collision inside the windows (15: 0 legacy roadway triangles inside V4, 0 legacy collision triangles fully inside V4).

## Corridor map
`/Game/Tricity_UT/Experiments/M37/LV_PurvMarg_ProductionCorridor` = W1 + kept sector-road crossing + W2, approaching the kept Tribune Chowk roundabout, ≈1,020 m (A-s 2243 → 3262), crop 1.39 × 1.13 km. Calibration map `/Game/Tricity_UT/Experiments/M37/LV_PurvMarg_CalibrationSlice` = W0. Player starts on the kerbside lane of every window and direction (`M37_<W>_<A|B>`), game mode `BP_M37GameMode` (same parent/pawn/controller as M3.6).

## Sector connection interface
`WorldData/M37/corridor/sector_interfaces.json` — 8 records (every window end): sector ids (UNRESOLVED + evidence), corridor/junction ids, entry position/tangent/height/cross-slope, lane endpoints, profile, collision and marking ownership on both sides, streaming-anchor proposal, content ownership (highway chunks, legacy junction chunks, building cells, vegetation cells, proxies), asset dependencies. The interfaces at J_PM_SECTOR_CROSSING are the corridor's sector connection boundary.
