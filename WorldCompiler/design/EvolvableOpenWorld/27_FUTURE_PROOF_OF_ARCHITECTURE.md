# 27 · Future proof-of-architecture laboratory (W31) — plan only, not built

One isolated WP map `EOW_Lab` (copy of nothing in production), ~2 × 2 km, using existing data. Nothing here is authorised yet.

| Area | Content | Proves |
|---|---|---|
| A mountain | R0 ring segment + R1 regional proxy + Compiled landscape tile from the NE foothill tiles (`MT_p013_p013` area) + local forest (FoliageGrid) | proxy → terrain transition without shape change, gaps or double terrain; collision gating |
| B residential street | the Phase 3A reference street: B0 hut, B1 exterior-only house, B2 enterable shop, B3 PG (interior level), B7 construction | class defaults; interior streaming; aperture contract |
| C commercial landmark | fictional HQ: exterior + skyline proxy, parallax upper floors, `L_INT_HQ_Lobby`, one office floor level | zone residency; skyline swap |
| D upgrade demo | the B3 PG through five versions | independent updates |

## Area D versions
| Version | Change | Must NOT change | Measured |
|---|---|---|---|
| v1 | basic exterior + basic interior at the registry placement | — | baseline assets, hashes |
| v2 | improved interior only | exterior asset hash, HLOD hash, terrain, other buildings, IDs | dirty set = interior only; patch = interior chunk |
| v3 | improved exterior only (same contract) | interior asset, contract version, room IDs | HLOD cluster rebuilt; interior untouched |
| v4 | mission content added (Data Layer) | exterior, interior | layer activates without rebuilding geometry |
| v5 | improved neighbourhood HLOD | building assets | HLOD rebuild scope (per cluster or whole map?) — the key UE 5.3 unknown |

## Results — Area D run 2026-11-26 (approved by the user)
Building `ovt_749b7532…` (pilot attached PG) in isolated map `EOW_Lab`; script `ows_arch/run_upgrade_demo.ps1`; evidence
`D:/uegame/amityhorror_build/EOW_Demo/evidence/` (`upgrade_demo_report.md/json`, cooked-file hash snapshots, patch paks in `../paks`).
Method: cook each version into an isolated folder, hash every cooked file, diff against the previous version, pak exactly the changed files
with UnrealPak (Oodle). (UE 5.3 UAT staging ignores `-CookOutputDir`, so UAT's own `-generatepatch` saw no project content — verified, not used.)
v1 was cooked twice to measure cook noise.

| Version | Change | Cooked files changed (noise excluded) | Content patch | Must-not-change touched | Verdict |
|---|---|---|---|---|---|
| v2 | interior only: furniture package (21 rooms, 84 items; screenshots `Saved/TricityCaptures/OWS_Phase3A/eow_demo_views`) | `L_INT_749b7532.umap/.uexp`, `AssetRegistry.bin` | **104 KB** | none | PASS |
| v3 | exterior only: override data (solar heater, 3 AC units, palette) — **contract stayed v1** (envelope `aefff60d53b6`) | `SM_OWS_749b7532.uasset/.uexp/.ubulk`, `AssetRegistry.bin` | **717 KB** | none (interior level + mesh untouched) | PASS |
| v4 | mission layer: `L_MIS_749b7532_v1` + its streamer in the lab map | `L_MIS_…_v1.umap/.uexp`, `EOW_Lab.umap/.uexp`, `AssetRegistry.bin` | **110 KB** | none (no building package) | PASS |
Baseline cooked content 7,829 files / 923 MB → each upgrade ships 0.01–0.08 % of it.

**Finding — cook noise (fixed 2026-11-26):** an identical re-cook changed the two shared shader archives (≈ 54 MB) — same shaders, different
order. Fix: `ows_arch/shader_archive_tool.py canonicalize` after every cook (doc 19). Re-run of the whole demo with the fix: v1 → v1b **0 files**;
raw patches (nothing excluded) v2 103,848 B · v3 716,256 B · v4 110,086 B, all PASS; runtime-checked in a cooked lab build.
`AssetRegistry.bin` changes with every content change (expected, small).
**Not done:** v5 (neighbourhood HLOD) needs a World Partition map + HLOD build — separate step.
Side effect (intended): the pilot PG asset itself was upgraded (furniture, rooftop/AC, palette), so it also changed in the pilot and reference-street maps.

## Acceptance (to be run only after approval)
1. Each version's dirty set from the dependency engine equals the set of changed packages (diff of package hashes).
2. Stable IDs (building, rooms, apertures) unchanged across v1–v5; a v1 save loads in v5 with ownership intact.
3. No visible popping beyond one-frame swaps; no double terrain; collision Activated before reach (route tests with the strict pass rules from Phase 3A).
4. Patch sizes per version recorded (cook + `-generatepatch` on the lab only).
