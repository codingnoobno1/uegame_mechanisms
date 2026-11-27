# 19 — M3.7 delivery report (approval gate)

**Status: delivered for review; stopped at the M3.7 approval gate.** M3.8, corridor-wide migration and any C++ plugin rewrite were not started. Tricity Master, FreeRoam, EXP01, RefKit, M3.6 pilot/lab maps, vehicles, weapons, GPS, weather, registries and earlier evidence were not modified; no shared asset was changed (all new assets are versioned under `/Game/Tricity_UT/Experiments/M37/`).

## Maps (local only — `Content/` is git-ignored; rebuild with `build_m37_ue.py`)
| Map | Content |
|---|---|
| `/Game/Tricity_UT/Experiments/M37/LV_PurvMarg_CalibrationSlice` | 250 m V4 window W0 (overlaps the M3.6 pilot for before/after), 0.40 M-vertex Landscape V2, 157,642 vegetation instances + median hedge, 62 buildings, kept legacy context |
| `/Game/Tricity_UT/Experiments/M37/LV_PurvMarg_ProductionCorridor` | ≈1,020 m of Purv Marg: V4 W1 (353 m) + kept sector-road crossing + V4 W2 (487 m) approaching the kept Tribune Chowk roundabout; 1.57 M-vertex landscape (99 components), 750,376 vegetation instances, 676 m median hedge, 147 buildings, 26 median lamps / 52 lights, 113 drain grates |
Player starts `M37_<W1|W2|W0>_<A|B>` on the kerbside lanes; `BP_M37GameMode` (SportsCar pawn, same controller as M3.6).

## What changed (code, all on `feat/m37-production-corridor`)
- `WorldCompiler/m37/` — new: clean asphalt derivation, Landscape Engine V2 + context clipping (`m37_world.py`), vegetation grammar, building context, sector interfaces, validation, incremental test, manifest, camera plan, Unreal builder/capture/probes, prepared harness specs, profiles, data reports.
- `tricity/road_v4/compile_v4.py` — opt-in `osm_name_aliases`, `id_namespace`, `snap_marking_sections`, extra segment registries (M3.6 output byte-identical, SHA 39e785f5…).
- `tricity/road_v4/validate_v4.py` — `ROAD_V4_OUT` env (default unchanged).
- `tricity/road_v4/registry/segments_m37.json` — W0/W1/W2 geography.
- Docs `design/M37_ProductionCorridor/00–20` + `M37_GENERATION_MANIFEST.json`.
- Asset requests `D:\uegame\TricityAssetExchange\requests\m37_production_corridor_requests.json`.

## Numbers before → after (same cameras, editor captures; M3.6 pilot vs M3.7)
| Item | M3.6 pilot | M3.7 slice / corridor |
|---|---|---|
| V4 road length per carriageway | 220 m | 250 m / 840 m (2 windows, ≈1,020 m corridor) |
| Landscape | 4 m grid crop, 4 layers, 10 m blend, flat green read | 1 m grid, 7 procedural layers, DSM filter, grading guarantee (0 penetrations in 7.6 M samples) |
| Grass / ground cover | none (landscape only) | 155,001 / 739,252 instances, 8 archetypes, 0 on paving |
| Trees | STF avenue trees on V4 anchors | + groves/shrubs/flowering stand-ins (1,073 grove, 129 avenue in corridor) |
| Median | low-poly hedge blocks on orange soil | turf + continuous trimmed hedge (core + foliage shell), lamp gaps, sightline stops |
| Buildings | white/grey cube blockouts | footprint-accurate meshes, 6 facade grammars, night windows |
| Asphalt | Fine Road + shader de-paint | de-cracked marking-free scan, 5 MI variants |
| Dash stubs at section changes | present (undetected) | 0 (strict check) |
| Duplicate lane IDs across windows | n/a (one window) | 0 |
| V3→V4 seam step | ≤ 5.2 mm | ≤ 7.1 mm / ≤ 7.4 mm |
| Frame time | 190–216 fps (M3.6 measured) | **not measured** (needs game session — see gate) |

## Validation outcomes (15)
All M3.7 checks PASS on both maps: strict dashes, seams ≤ 10 mm, unique lane IDs, terrain penetration 0, vegetation envelopes 0 violations, buildings 62/62 and 147/147 with IDs, 0 duplicate legacy geometry, 0 missing assets, deterministic stages, incremental locality. In-editor traces: lanes 796/800 and 2,695/2,704 on V4 collision (rest = window-end overlap with kept legacy collision), drive paths 0 misses.

## Asset reuse
43 existing library meshes referenced (oak later rejected), 7 Megascans landscape sets, 9 exchange material sets, 2 furniture meshes, 1 Epic asphalt scan (derived); 0 new authored source assets.

## Remaining placeholders / limitations
See 18: species trees, hedge, flowering shrubs, temperate grass look, faint asphalt hairlines, flat facades, lamp photometry, unverified night exposure in game, kept legacy junctions, no WP/HLOD, no Android, no frame-time or driving validation.

## Reproduce
`M37_GENERATION_MANIFEST.json` → `reproduce` (offline stages ≈1 min slice / ≈2 min corridor; Unreal builds ≈2 / ≈5–7 min under the lock). Rollback: delete `/Game/Tricity_UT/Experiments/M37` and `WorldData/M37`; code on its own branch.

## Gate questions for the user
1. Approve a **screenshot-free perf session and 30/60/100 km/h drives** on the corridor (`m37/run_m37_harness.ps1 -Kind perf|drives`) — or test it yourself with the starts above.
2. Approve M3.8 (junction model first) after reviewing the captures in `evidence/`.
