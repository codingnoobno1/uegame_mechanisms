# 18 · Change dependency and invalidation engine (W20)

Graph: `contracts/change_dependency_graph.json` · figure: `visualizations/fig06_dependency_graph.png`.

## Examples (from the graph; parentheses = conditional)
| Change | Invalidates |
|---|---|
| A. interior furniture | furniture pkg → interior level → (interior lighting) → (navigation) → release chunk |
| B. exterior facade geometry | exterior geometry → LOD chain → neighbourhood HLOD cluster → (skyline proxy if V3+) → release chunk |
| C. window relocation | aperture contract → exterior geometry + interior level → exterior collision → navigation → HLOD cluster |
| D. road elevation | road geometry → road collision → adjacent foundations → navigation → terrain component interface → vehicle routes |
| E. material colour | material instance → (facade atlas / HLOD material if the colour is baked) |

## Dirty-asset registry (record per change)
changed asset · change type · previous version · new version · affected dependencies (graph traversal) · required rebuild scope ·
required validation (e.g. reload-validate for meshes, LOD lab views, route tests) · affected cooked packages · rollback info (previous hashes).

## UE 5.3.2 limits that widen the rebuild scope (labelled)
| Limit | Effect | Label |
|---|---|---|
| HLOD build is a commandlet over the whole map (`WorldPartitionHLODsBuilder`); HLOD actors carry `GetHLODHash()` | unchanged clusters *should* be skipped by hash, but the run still loads the map; per-cluster invocation is not a documented option | hash: [ENG]; skip behaviour: **UNVERIFIED** |
| Mesh distance fields rebuild on every mesh build (`r.GenerateMeshDistanceFields=True`) | each exterior rebuild costs DF time (Phase 3A root cause of the 46-min rebuild) | VERIFIED (Phase 3A) |
| Cooking is per package and references are by path, so a material-instance change rebuilds only that MI package — unless HLODs **baked** the colour into their own textures | a colour change in a baked HLOD material fans out to every HLOD cluster that used it | INFERRED |
| `copy_mesh_to_static_mesh` with deferred post-edit left LODs empty in 5.3 | LOD import must use the LODSrc path | VERIFIED (Phase 3A, 2026-11-26) |
| Level Instances in WP are `Partitioned` only | interior variants cannot be swapped as WP level instances; use dynamic levels | [ENG] |
Fine-grained regeneration is **not** claimed beyond what is verified: asset-level rebuild is proven; HLOD per-cluster skip is to be measured.
