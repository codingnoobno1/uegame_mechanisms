# M3.6 Production Road Factory V4: delivery report (approval gate)

**Status: delivered for review. Stopped at the approval gate.** M3.7 is not started. No corridor road was regenerated. Tricity Master, FreeRoam, EXP01, RefKit maps, M3.1–M3.4 outputs and corridor collision assets are untouched.

Branch `feat/m36-road-factory-v4`. Maps, local only because `Content/` is gitignored:
- **Demo A (real road):** `/Game/Tricity_UT/Experiments/M36/LV_RoadFactoryV4_Pilot`. Purv Marg, 220 m per carriageway, spliced into the legacy corridor.
- **Demo B (synthetic lab):** `/Game/Tricity_UT/Experiments/M36/LV_RoadFactoryV4_Lab`. Straight with a lane-width transition and warning section; 37° diagonal at 3 % grade; R = 120 m curve.

All M3.6 assets live under `/Game/Tricity_UT/Experiments/M36/`: Materials, Meshes/<segment>, Meshes/Legacy (clipped copies) and BP_M36GameMode.

## 1. Blockers resolved
| Blocker | Resolution |
|---|---|
| IRC:35-2015 values | Read from the PDF text layer and the Annexure A tables into `tricity/road_v4/registry/marking_registry_v1.json`: 33 markings, 3 rules, user-supplied values checked. |
| References and licences | `REFERENCE_CATALOG.md`. No Street View imagery used. Site photos requested from you. |
| "Source/ not tracked" | Incorrect: it is tracked as lowercase `source/`. See `SOURCE_CONTROL_NOTE.md`. Docs 00 and 15 corrected. C++ baseline committed before any change (f16a1a0). |
| OSM validation | `GEOGRAPHY_RECORD.md`: way IDs, no junction in the window, alignment shift ≤ 0.028 m, Z from the v3 surface. |

## 2. What the factory does (code)
- `tricity/road_v4/`:
  - profile registry (7 profiles, `CHD_V2_BOULEVARD` validated);
  - arc-length frames;
  - swept cross-section with 2.5 % unidirectional camber, 150 mm median and outer kerbs, gutter, footpath, median fill and terrain hand-off;
  - global-chainage UVs (UV0 texture, UV1 metres for wear and dust);
  - IRC marking generator with dash phase anchored to global chainage;
  - lane graph (left-hand traffic, stable IDs);
  - roadside grammar anchors, boundary interfaces and footprint;
  - validator, reusability test.
- New in this step: **legacy interfaces**, with a 20 m camber runoff and end heights pinned to the neighbouring v3 surface. The validator expects the runoff.
- `WorldCompiler/m36/`:
  - terrain crop (buried under v4, blended out, clamped under legacy roads);
  - pilot plan (starts, drive paths, views);
  - legacy-context clipping;
  - Unreal builder (materials, meshes, roadside, landscape, game mode, trace verification);
  - lock-safe runners, harness specs, drive and seam reports, video encoder.

## 3. Material system
`M_RoadV4_Surface`:
- **Base:** UV0 road-aligned sampling.
- **Variation:** world-noise macro variation, sparse patch repairs and ageing desaturation.
- **Wear and dust:** wheel-path wear (UV1 lateral, at 0.27 and 0.73 of lane width) and edge dust (UV1 lateral vs the gutter edge).
- **Weather:** MPC `RoadWetness`, `PuddleIntensity`, `SurfaceDust` and `DustTintColor`, the same controls as the rest of the world.
- **Paint removal:** a static switch `RemoveBakedPaint` that removes the white dashed line baked into the Megascans Fine Road scan. **Finding:** this baked line is also what produces the stray "marks" on the existing v3 roads (baseline top-down capture).

`M_RoadV4_Paint` is masked thermoplastic-style paint with chipping, dirt and wetness. There are 7 material instances, named in the profile.

## 4. Acceptance results
| Criterion (brief) | Result |
|---|---|
| Seams ≤ 1 cm (v4 chunk↔chunk) | **0.0 mm**, 10 seams (pilot); all segments 0.0 |
| Seams ≤ 1 cm (v3↔v4 splice) | **≤ 5.2 mm** on all 8 lane endpoints (`m36/M36_SEAM_CHECK.json`) |
| Markings ≤ 1 cm | width deviation 0.11 mm; validator checked 9 re-joined dashes at 3.000 m, 0 phase breaks |
| 0 invalid triangles | 0 of 3,670 (pilot), 0 in all 5 segments |
| 0 duplicate lane IDs | 0; 0 left-hand-traffic side violations |
| 0 missing references | 0 (material references check; no build warnings) |
| Collision continuity | 0 misses / 1,858 offline samples. In game: 699/704 lane points hit v4 collision within 6.7 mm; the 5 others are seam endpoints that hit the overlapping legacy collision first. Drive-path traces: 0 misses |
| Determinism and stable IDs | same SHA on re-run; profile change keeps road, lane and chunk IDs |
| Reusability | Himalaya Marg built by the same command and profile; profile overrides propagate |
| Drives 30 / 60 / 100 km/h | all paths completed; 0 chassis hits; cruise 29.1 / 58.7 / 97.7 km/h; 4 wheels in contact at every seam; seam vertical speed ≤ 0.54 m/s; worst jolts (up to 1.07 m/s) are on legacy road 66–124 m from the seams |
| Driving video | `D:\uegame\amityhorror_build\M36\M36_PurvMarg_V4_drive_60kph.mp4` (110 frames, about real time at 4 fps; see limitation 16) |
| Performance | about 190–216 fps average, GPU about 3.2 ms (RTX 4060, 1080p, editor -game); v4 road 2,194 visual + 1,556 collision triangles. See `M36_PERFORMANCE_REPORT.md` |
| Same views, original vs new | `evidence/baseline_v3/` vs `evidence/pilot/`: driver, pedestrian, elevated, top-down, asphalt close-up, kerb/gutter, chunk boundary, long distance, night, wet |

## 5. Issues found and fixed during M3.6 (in-game review)
1. A 5–6 cm step at the v3 seams (v4 camber vs flat v3). Fixed with the camber runoff and pinned end heights; now ≤ 5.2 mm.
2. Terrain blend rising through the legacy asphalt before the seam. The blend is now clamped 10 cm under legacy roads (17 vertices).
3. Ghost dashes from the asphalt scan. Fixed with the `RemoveBakedPaint` switch (sharp plus blurred luminance mask, replaced half a tile across).
4. Leopard-spot patch noise. Retuned to sparse, larger, softer patches.
5. Camera views below the surface, from using a constant Z. Views now sample the real surface height.

## 6. Placeholders (not claimed as final quality)
Median hedge, avenue trees (not Chandigarh species), lamp heads and photometry, and the kerb-paint scheme (confidence C). The asset requests are in `D:\uegame\TricityAssetExchange\requests\m36_road_factory_v4_requests.json`. The full list is in `KNOWN_LIMITATIONS.md`.

## 7. Gate
Next steps need your approval; see `M37_READINESS.md`. The first M3.7 decisions are the junction model and a clean asphalt texture.

Deliverables in this folder: this report, `M36_PERFORMANCE_REPORT.md`, `KNOWN_LIMITATIONS.md`, `M37_READINESS.md`, `GEOGRAPHY_RECORD.md`, `REFERENCE_CATALOG.md`, `SOURCE_CONTROL_NOTE.md` and `evidence/` (30 captures, kept local because the repository ignores `*.jpg`; full-size originals are in `D:\uegame\amityhorror_build\M36\harness\*\out\shots`). Data reports are in `WorldCompiler/m36/*.json`. Compiled segments are in `WorldCompiler/WorldData/Compiled_v4_highway/` (gitignored, regenerable).
