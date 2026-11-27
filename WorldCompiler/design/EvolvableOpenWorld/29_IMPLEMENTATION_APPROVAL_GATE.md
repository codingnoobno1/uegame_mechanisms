# 29 · Implementation approval gate

Nothing below has been implemented. Phase 4A performed no Unreal launch, compile, test, rebuild or packaging.

**1. How should Tricity represent distant mountains and skylines?**
R0: a small always-resident ring of terrain silhouette meshes (250 m sampling of GLO-30, beyond the lattice) plus atmosphere; R1: one proxy per
2 km regional tile (63 m sampling). Skylines: HLOD up to ~5 km; beyond that only V3/V4 items (towers ≥ 45 m, verified regional landmarks, the ridge)
get tiny dedicated proxies (≤ 200 tris), never copies of exteriors (docs 06, 07). Morni hills need DEM `N30_E077` (not on disk).

**2. How do distant representations transition into playable environments?**
R0 → R1 → landscape + landscape HLOD → full landscape + foliage → collision Activated, all from the same DEM; proxies skirted 0.5 m below and
hidden per regional tile only when the TerrainGrid cells under them are visible; a parent hides only when all its children are ready (docs 05, 06, 14).

**3. Exterior-only → exterior + interior?**
Keep the same exterior asset; generate its aperture contract; add real openings on enterable floors if it had baked windows (exterior minor version);
author an interior level against the contract; place the existing `ATricityBuildingInterior` at the building transform. No duplicate exterior (doc 10).

**4. Genuinely necessary methods.**
LOD0–3 with atlas far LODs (verified) · WP HLOD L1/L2 · R0/R1 terrain + skyline proxies · dynamic interior levels · aperture contract ·
version registry + dependency graph · runtime Data Layers for missions · multiple runtime grids + vehicle look-ahead source · chunked releases.

**5. Unnecessary or deferred.**
Live portals (except a justified mission), per-window capture cameras, multi-view interior captures, MLO-style room/portal culling for small buildings,
Runtime Hash Set, a six-level hierarchy for small structures, one pak per building, engine upgrade, full-city regeneration.

**6. Stable geographic and gameplay identity.**
The WorldCompiler building ID (`osm_way_*`/`ovt_*`, `LM_*`) owned by the macro tile of its centroid; children by suffix
(`/EXT`, `/INT`, `/F01/R02`, `/A102`, `/NPC03`). Saves and gameplay use these IDs, never actor names (docs 03, 09, 20).

**7. Upgrade one exterior independently?**
Bump the exterior version, stage-build → validate after reload → promote (proven 2026-11-26); dependency engine marks its HLOD cluster (and skyline if V3);
interior untouched while the contract (envelope hash) is unchanged (docs 10, 17, 18).

**8. Upgrade one interior independently?**
Edit/regenerate its interior level (or furniture package); exterior, HLOD and terrain untouched; release only the region's interior chunk (docs 11, 19).

**9. Which changes need coordinated exterior + interior updates?**
Aperture position/size/count, floor heights, structural dimensions, entrance moves, stair/lift moves, room ID removals (doc 12).

**10. HLOD invalidation.**
Exterior LOD3/material change → its HLOD cluster dirty → its parent layer cluster dirty → (skyline if V3). Colour baked into HLOD textures fans out.
Rebuild by the HLOD builder; whether unchanged clusters are skipped by `HLODHash` must be measured (UNVERIFIED) (doc 18).

**11. How much Phase 3A architecture can be preserved?**
Nearly all: footprints, foundations, kit, verified LOD chain, atlas, construction, PG_001 split. Only the 3 enterable pilot buildings need interior extraction;
155 context cells will be replaced by HLOD; paths migrate lazily (doc 24).

**12. WorldCompiler changes.**
Add VersionRegistry, DependencyGraph, ChangeTracking (change registry), ApertureCompiler, HLOD/Skyline compilers, ReleaseManifest; teach builders
`locked_manual`; keep the stage/validate/promote and run-ID gates as the standard pipeline (docs 17, 18, 21).

**13. Collision independent of visual detail?**
Collision lives with terrain/road/building/interior actors on gameplay grids; HLOD and proxies carry none; graphics profiles never change collision;
the server loads gameplay representations only (doc 16).

**14. Mission context and residency?**
Missions declare scope (zones, cells, Data Layers); priority boosts apply only inside that scope; assets are pre-authored and layers go Loaded → Activated;
no geometry is rebuilt on activation (doc 15).

**15. Preserving saves across updates?**
ID-keyed records (rooms, entities, ownership), independent architecture/gameplay schema versions, mapping tables for renamed rooms, recovery transforms
from the contract, server validation of saved positions on reconnect (doc 20).

**16. Small incremental updates?**
Chunks by region × content kind; stable package paths; content-hash skip; release metadata kept for `-basedonreleaseversion`/`-generatepatch`;
one building update = the changed packages in one or two chunks. Cooked WP cell packages may enlarge patches — to be measured (doc 19).

**17. UE 5.3.2 limitations.**
Level Instances only `Partitioned` in WP; no External Data Layers; HLOD rebuild granularity unknown; server WP streaming off by default;
Runtime Hash Set experimental; GeometryScript deferred LOD writes unreliable; Python API gaps; Interchange naming. None blocks the plan (doc 25).

**18. Minimum milestone that proves it works.**
`EOW_Lab` Area D on one existing PG (doc 27): v1 → v2 (interior only) → v3 (exterior only) → v4 (mission layer) → v5 (HLOD), with dirty set = changed packages,
IDs stable, a v1 save valid in v5, and measured patch sizes. Prerequisites: version registry seed + aperture contract + interior extraction for that PG.

## Approval requested
- [ ] Approve the architecture (docs 00–28) as the basis for implementation.
- [x] First implementation step, data-only — **done 2026-11-26** at the user's request ("continue with your planning"):
      version registry (183 components) + aperture contracts for 4 buildings (all validated); no Unreal, no compile, no asset changes.
- [x] Interior extraction for the 3 enterable pilot buildings — **done 2026-11-26** (approved): 6/6 validated + promoted, interiors stream in place,
      walks into PG/house/shop all pass (doc 24 §3). It also exercised a contract-breaking change (house door, contract v2) and a compatible one (gate).
- [x] `EOW_Lab` Area D v1–v4 — **done 2026-11-26**: interior-only 104 KB, exterior-only 717 KB (contract unchanged), mission 110 KB; each touched only
      its predicted packages (doc 27 results). Shader-archive cook noise **fixed 2026-11-26** (deterministic archive order, doc 19; re-cook noise 0 files).
      Open: v5 HLOD (needs WP map); release scripts must split cook and stage to run the canonicalize step.
- [ ] Antigravity requests in doc 28 forwarded.
