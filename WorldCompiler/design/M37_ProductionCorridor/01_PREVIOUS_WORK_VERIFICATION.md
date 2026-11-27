# 01 — Previous work verification (M3.5 / M3.6 baseline)

| Claim (brief / M3.6 report) | How checked | Result |
|---|---|---|
| M3.6 on `feat/m36-road-factory-v4` @ `3aa968f`, M3.5 docs @ `49d055a` | `git log` | **VERIFIED** |
| M3.6 maps `/Game/Tricity_UT/Experiments/M36/LV_RoadFactoryV4_{Pilot,Lab}` exist | `Content/.../M36/*.umap` on disk; pilot map loaded by the M3.7 capture pass | **VERIFIED** |
| Compiled segments in `WorldData/Compiled_v4_highway/` | 5 segment folders + REUSABILITY_REPORT.json | **VERIFIED** |
| Determinism of the pilot | recompiled `PURV_MARG_PILOT_A` to a temp dir: SHA `39e785f5…44deb` = stored manifest | **VERIFIED** (also after every M3.7 compiler edit) |
| Seams 0.0 mm internal, ≤ 5.2 mm V3→V4 | M3.6 JSON reports read; the same method re-measured on the M3.7 windows: internal 0.0 mm, V3→V4 ≤ 7.1 mm (slice) | **VERIFIED** (method); M3.6 numbers taken from its reports |
| Perf ~190–216 fps, ≤ 538 draw calls, 874 MB VRAM | `m36/M36_PERF_PROBE.json`, `M36_PERFORMANCE_REPORT.md`. VRAM = DXGI "in use" for the process. | Read from reports, **not re-run** (no game sessions without the user's OK) |
| Video `M36_PurvMarg_V4_drive_60kph.mp4` | file present in `D:\uegame\amityhorror_build\M36\` | **VERIFIED** (exists) |
| ~30 captures in `design/M36_RoadFactoryV4/evidence/` | `baseline_v3/`, `pilot/`, `lab/`, `drive_frames/` present | **VERIFIED** |
| Megascans Fine Road has a baked dashed line | M3.6 finding; the M3.7 PNG export of that texture failed (no source data exportable), so M3.7 uses another scan | INFERRED from M3.6 (not re-viewed) |
| IRC:35 values in `marking_registry_v1.json` | LM02 3/6 m, LM12 3/3 m, LM24 continuous, 0.15 m | **VERIFIED** (file) |
| Tribune Chowk geometry | OSM snapshot: 8 ways `junction=roundabout`, `ref=NH5`, ring ~45 m radius around (4790, 6970) local m | **VERIFIED** (OSM data; real-world current state e.g. any flyover work = UNVERIFIED) |

## New findings while recovering
1. **OSM name variant**: the SW-bound carriageway between Tribune Chowk and local (4599, 6812) is tagged `Parv Marg` (same `ref=NH5`). Without an alias the V4 chain stops 280 m short of the chowk. → `osm_name_aliases` (VERIFIED in data).
2. **IDs not unique across windows**: chunk/lane/interface IDs were `<road>_<A|B>_…`, so two windows of one road produced identical lane IDs. → `id_namespace` (W0/W1/W2). 0 duplicates after the fix (VERIFIED).
3. **Marking stub at section changes**: where the IRC warning section starts, the normal LM02 dash was cut, leaving stubs of 1.0 m and 0.078 m (VERIFIED in the M3.7 windows by connected-component analysis). The M3.6 validator's dash heuristic did not see these. → `snap_marking_sections` moves the section start to a common dash/gap boundary (section length only grows, 127–135 m ≥ 120 m). The M3.6 pilot keeps its original behaviour (left untouched for reproducibility; listed in 18_KNOWN_LIMITATIONS).
4. **GLO-30 is a surface model**: the corridor DEM carries 1–4 m blobs; open road corridors sit 0.35 m below the 40 m-smoothed DEM and building footprints 0.13 m above it (VERIFIED measurement, INFERRED cause). → explicit L0b filter layer.
5. **Shared HISM helper forces a low LOD**: `tricity/ue_hism_helper.py` sets `forced_lod_model` for meshes whose last LOD has < 250 tris (the C++ path it prefers does not exist). This silently degrades foliage in every map that uses it (M3.6 trees included). M3.7 uses its own adder; the shared helper is unchanged (VERIFIED in code).
6. `Scene_RoadsideConstruction` meshes (Megascans shrubs, street props) are on disk but were not listed by the 5.3 asset registry (0 assets returned) — UNVERIFIED cause (possibly saved by a newer engine version); not used.
