# 04 · Five partitioning systems (W3)

Contract: `contracts/geographic_ownership_schema.json`. The five systems cooperate through **IDs**, never by sharing boundaries.

| # | System | Unit | Decides | Authority / UE 5.3 mechanism | Boundary example |
|---|---|---|---|---|---|
| 1 | Geographical | MacroTile 1,008 m, RegionalTile 2,016 m, component 252 m | where data belongs | `global_tile_registry.json` (Antigravity) | building centroid rule |
| 2 | Development ownership | component: exterior, interior, floor, road segment, terrain component, HLOD cluster, mission layer | what can change alone | version registry (doc 17) + `owner`, `locked_manual` | one PG interior |
| 3 | Runtime streaming | WP runtime cell per grid (64–256 m) + dynamic interior levels + runtime Data Layers | what is loaded | `WorldPartitionRuntimeSpatialHash` grids [ENG], streaming sources with target grids [ENG] | 128 m cell |
| 4 | Rendering | mesh LOD0–3, HLOD layer clusters, R0/R1 proxies | what is visible | HLOD layers + `ParentLayer` [ENG] | 256 m HLOD cluster |
| 5 | Distribution | release chunk | what a patch ships | Primary Asset Label `ChunkId` [ENG], pak/IoStore, `-generatepatch` | "mohali_82a interiors" chunk |

## Rules
1. **A macro tile is never a streaming cell** (TMA independence contract). One 1,008 m tile holds 64 cells at 128 m.
2. **Development unit ≤ distribution unit.** A release chunk groups many units (doc 19): *never one pak per building*.
3. **HLOD clusters cross development units**: a neighbourhood HLOD represents many buildings; an exterior change marks its cluster dirty (doc 18).
4. **Interiors are their own streaming unit** (dynamic level), even though they are owned by their building — because WP Level Instances in
   5.3 are only `Partitioned` (their actors are merged into the outer partition) [ENG `LevelInstanceTypes.h`], so they cannot be streamed per building through WP.
5. **Mission content uses runtime Data Layers** (states Unloaded / Loaded / Activated [ENG]). External Data Layers do not exist in 5.3
   (no `ExternalDataLayer*` in the engine source [ENG]), so mission layers must live in the same WP map's data-layer set.
6. **Ownership field per component**: `owner ∈ {antigravity_geography, antigravity_infrastructure, antigravity_rendering, antigravity_gameplay,
   claude_architecture, user_manual, shared}` + `co_owners` for contract-crossing changes.

## UE 5.3.2 choices per layer
| Layer | Choice | Why |
|---|---|---|
| Streaming | 3 runtime grids: **MainGrid** (buildings, props), **TerrainGrid** (landscape/roads, larger range), **FoliageGrid** (small range); interiors via dynamic levels | multiple grids supported [ENG `TArray<FSpatialHashRuntimeGrid> Grids`] |
| Rendering | HLOD L1 (Instancing or MeshMerge, 64–128 m) → L2 (MeshApproximate, 256 m) → R1/R0 proxies | layer types present [ENG] |
| Development | OFPA actors per building placement; one exterior asset per building; one interior level per interior | OFPA already in use |
| Distribution | chunk = region × content kind + shared kit chunk | avoids thousands of paks |
