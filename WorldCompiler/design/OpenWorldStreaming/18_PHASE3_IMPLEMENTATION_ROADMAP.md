# 18 · Phase 3 implementation roadmap (after approval only)

Each step works on an **isolated copy or pilot map first**. Back up before touching anything; log every changed file; never edit Antigravity repos, Roads V2, vehicle assets, Amity maps or `WorldData/Raw`.

| Step | Work | Files/assets expected to change | Gate |
|---|---|---|---|
| P3.0 | Read-only editor dump of 04-D unknowns (only when no other Unreal process runs) | new JSON under `OpenWorldStreaming/raw/` | none (read-only) |
| P3.1 | Resolve Marbella pin, Falcon identity, industrial-zone confidence, TMA wing_count field, yaw convention | TMA registries (owned by TMA), this package | user + TMA |
| P3.2 | Free disk: ≥ 30 GB on D: (current 15 GB) | user action | user |
| P3.3 | Create pilot map `Tricity_UT/Simulation/Tricity_OWS_Pilot` (WP, 128 m MainGrid + 256 m TerrainGrid) with exact-polygon massing for the pilot + 1 km surround | new map + new external actors; generated meshes under `/Game/Tricity_UT/Mohali/Sectors/Sector_82A/GeneratedAssets/OWS_Pilot/` | **G2, G3** |
| P3.4 | Facade kit v1: `M_Facade_Master`, `M_Facade_Far`, trim sheet; parametric bay kit for house/PG/SCO; templates for the top 6 sizes | new materials/meshes under `/Game/Tricity_UT/Buildings/Kit/` | **G4** |
| P3.5 | Allocation importer: reads `architectural_allocation_plan.json`, spawns into the pilot map with TMA ownership tags | new script `WorldCompiler/ows_pilot_build.py` | G3 |
| P3.6 | HLOD layers (L0, L1, skyline) on the pilot only; commandlet build | new `HLOD_*` assets; HLOD actors in the pilot map only | **G6** |
| P3.7 | InteriorStreamingSubsystem (replaces per-building tick) | `source/amityhorror/TricityInteriorStreamingSubsystem.*`, edit `TricityBuildingInterior.*` | **G7** (C++ build `-NoXGE -MaxParallelActions=3`) |
| P3.8 | Telemetry: WP cell states + route harness extension | `TricityDriveTest.*` (additive) | G7 |
| P3.9 | Benchmarks 15 + 16 on the pilot (standalone, then packaged) | `Saved/TricityCaptures/OWS/` | none |
| P3.10 | Only after pilot sign-off: plan `Tricity_Master` migration with TMA's 13_MASTER_WORLD_MIGRATION_PLAN (stale HLOD purge, grid change, building replacement) | Tricity_Master + external actors | **separate approval** |

**Rollback:**
- Pilot work lives in new folders and maps. Rollback = delete the new map, folders and generated assets (list kept in a change log).
- C++ changes are additive behind a cvar; revert the commit (the project is not a git repo, so initialise git or keep file backups first; see gate G1).
- Tricity_Master is untouched until P3.10.
