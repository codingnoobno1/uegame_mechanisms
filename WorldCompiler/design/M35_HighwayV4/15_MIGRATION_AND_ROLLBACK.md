# 15 — Migration & Rollback

## Preserve (must not change during M3.6–M3.9)
Tricity_Master · LV_Tricity_FreeRoam_Arcade (+ packaged v3) · LV_Tricity_M35_Playable · LV_Tricity_82A_Sukhna_Corridor · Tricity_RefRoadLab · LV_EXP01_SectorStreaming · M3.1–M3.4 compiled data (`Compiled_v3_corridor`, `Compiled_v3_refkit_lab`) · GPS/route data · vehicles · geographic registry · collision behaviour.

## Isolation
- New compiled outputs in `WorldData/Compiled_v4_highway/<pilot>/`; new content under `/Game/Tricity_UT/RoadV4/…`; new map `LV_M36_HighwayPilot` (later M37…).
- V4 code as new modules (`tricity/road_v4/…`) called behind a `--road-gen v4` flag; v3 path untouched and still default.
- Unreal lock respected for every editor/build stage (existing runner pattern).

## Replacing visuals without breaking navigation
Visual meshes are a consumer of the geography registry; nav graph + lane graph remain the source of truth with stable ids (doc 03). A V4 visual chunk is accepted only if: same chunk id/coverage, collision stream still continuous, nav edge ids unchanged (or an explicit id-mapping file is shipped and the GPS loader reads it).

## Rollback
Git commit per milestone (WorldCompiler + design are tracked). **Correction (M3.6, VERIFIED): C++ IS tracked** — the `.gitignore` whitelist tracks `source/` (lowercase; `core.ignorecase=true`), 42 files incl. the EXP01 streaming subsystem (commit f16a1a0). The M3.5 "untracked" finding came from case-sensitive greps of `git ls-files`. See `design/M36_RoadFactoryV4/SOURCE_CONTROL_NOTE.md`. Content rollback: assets live in new folders → delete folder + revert map; maps under test are copies. Packaged builds kept side by side (FreeRoam v3 pattern).
