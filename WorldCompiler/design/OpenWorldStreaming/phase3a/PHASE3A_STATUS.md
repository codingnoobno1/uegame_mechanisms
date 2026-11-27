# Phase 3A status (2026-11-25, interrupted by usage limit)

## Done (verified offline)
- Infra recheck: D: 96.4 GB free, C: 143 GB, RAM 16 GB (~3.4–4 GB available), no git repo, no concurrent Unreal.
- Backup: `D:/uegame/amityhorror_backups/phase3a_20261125_163600` (Config, source, uproject, pg_factory, PG assets + SHA-256 manifest).
- Fingerprint before Phase 3A: `baseline/phase3a_fingerprint_before.tsv` (24,090 files incl. all Content).
- `ows_arch/pilot_spec.py`: approved south pilot (63 footprints: 7 attached PG + 1 hostel kept; 3 quarantined = neutral massing),
  wall loops inset inside the exact footprint (validated), blind/party intervals, stair cores, fictional boundary walls (15),
  template remainder accounting, construction satellite (43 buildings, 3 OSM construction sites), context massing (1,137, non-production).
- Enterable: attached PG `ovt_749b7532…` (real 16.8 m party wall), house `ovt_97c9e83d…`, shop `ovt_df75f59d…` (ground floor only).
- `ows_arch/arch_prepare.py`: constrained triangulation (0 area mismatches), generic interiors (no furniture).
- `ows_arch/arch_kit.py`: parametric modules + LOD0–3 + construction stages 3–9; offline build 0 errors.
  Pilot tris LOD0 310,504 (max 23,756) / LOD1 78,910 / LOD2 25,026 / LOD3 2,352. Previews: `preview_*.png`.
- UE 5.3 API probe: runtime spatial hash NOT exposed to Python; WP maps must come from `WorldPartitionConvertCommandlet`
  with a per-map `<map>.ini` (grids + HLOD layer sections).
- `ows_arch/ows_tests.py`: routes revalidated for the south pilot (R1 566 m, R2 2,447 m, R3 3,821 m,
  R4 pilot→Amity frontage 416 m, R6 direction change 3,366 m), 79 fixed views (FOV 60), walk spec.
- `ows_arch/run_ows_test.ps1`: -game runner (1920x1080, vsync off, optional Insights trace, refuses concurrent Unreal).

## Editor batch 1 (VERIFIED)
- `OWS_STEPS=materials,pilot` finished with status "ok" (exit 0, 461 s): 56 material instances on the new
  `M_OWS_Facade` master (ISM usage flag set) + 63 pilot building meshes with LOD chains.
- Disk: `Content/Tricity_UT/OWS_Phase3A` = 16.3 MB after this batch (~0.26 MB per building incl. LOD sources).
- Not yet checked visually in Unreal.

## Editor batch 2 (VERIFIED)
- Pilot source map `/Game/Tricity_UT/OWS_Phase3A/Maps/OWS_PilotSouth_Src` (non-WP): 289 ground tiles, 625 RoadsV2 references,
  34 park overlays, 158 context cells (non-production), 63 pilot buildings, 12 interior lights. OWS_Phase3A = 30.5 MB.
- FINDING: `/Game/Scene_RoadsideConstruction` (458 assets, 4.8 GB) is saved with UE5 package version 1012; UE 5.3.2 supports
  up to 1009, so none of it loads. Construction props are generated at real dimensions instead (+ Megascans concrete debris).
- Construction buildings without stage evidence now render as ordinary exterior-only buildings (was: empty mesh -> failure).

## Rebuild v2 + batch reorganisation (2026-11-25 19:30)
- Rebuild v2 finished OK (46 min; root cause in REBUILD_ROOT_CAUSE.md). Backup: `D:/uegame/amityhorror_backups/phase3a_assets_20261125_192831`
  (721 files, 33.9 MB, SHA-256 list beside it).
- Batch inventory (offline): `Saved/TricityCaptures/OWS_Phase3A/batches/asset_batches.json`; manifest seeded with spec hashes for all
  106 buildings (skip-unchanged). Legacy LODSrc assets (306) remain until their parents are rebuilt by `ows_batch_ue.py`.
- Unreal left to Antigravity (PID 10388). Next Claude runs go through `run_batches.ps1` (shared lock): lodlab, refstreet, then
  runtime tests. No buildings need rebuilding for those.

## Left
1. Run builder steps `construction,context,ground,maps` (creates OWS_PilotSouth_Src + OWS_ConstructionSW, non-WP).
2. Measure `Content/Tricity_UT/OWS_Phase3A` size after each batch.
3. Generate/write conversion ini (`-GenerateIni`), convert to WP variants: 256/768, 128/384, 128/384 + TerrainGrid.
4. HLOD variants A–D on a copy; measure disk on a small batch first; never touch Tricity_Master's 49 template HLODs.
5. Runtime tests (views, drive R1–R6, walk) with Insights traces; report actual numbers vs targets.
6. After-fingerprint + non-mutation report; next approval gate.
- Interface item for TMA: their only party-wall neighbour for `ovt_1cbb0185` is a 10.5 m² shed 0.56 m away.
