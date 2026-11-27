# 03 · UE 5.3.2 compatibility matrix

**Verification sources:**
- **[H]** installed engine headers under `C:/Program Files/Epic Games/UE_5.3/Engine/Source/Runtime/Engine` (read 2026-11-25).
- **[D]** Epic 5.3 docs pages:
  - World Partition: <https://dev.epicgames.com/documentation/en-us/unreal-engine/world-partition-in-unreal-engine?application_version=5.3>
  - WP HLOD: <https://dev.epicgames.com/documentation/en-us/unreal-engine/world-partition---hierarchical-level-of-detail-in-unreal-engine?application_version=5.3>
  - Texture streaming: <https://dev.epicgames.com/documentation/en-us/unreal-engine/texture-streaming-overview-for-unreal-engine?application_version=5.3>
  - City Sample: <https://dev.epicgames.com/documentation/en-us/unreal-engine/city-sample-project-unreal-engine-demonstration>. This page loaded as **5.9** documentation, so it is not evidence for 5.3.
- **[P]** this project's config and maps.

## 1. Native 5.3 feature verification

| Feature | 5.3 status | Evidence |
|---|---|---|
| World Partition + Runtime Spatial Hash grids (CellSize, LoadingRange, bBlockOnSlowStreaming, Priority, HLODLayer per grid) | available | [H] `WorldPartitionRuntimeSpatialHash.h`; [D] |
| Runtime Hash **Set** (`WorldPartitionRuntimeHashSet`, runtime partitions) | present but **gated** by `wp.Editor.WorldPartitionRuntimeHashSet.Enable`, so treat as experimental in 5.3 | [H] `RuntimeHashSet/*.h` + cvar list |
| Streaming sources: priority enum (Highest…Lowest), shapes (radius/sector), TargetState Loaded/Activated, **Velocity** field, `UWorldPartitionStreamingSourceComponent` | available | [H] `WorldPartitionStreamingSource.h`, `Classes/Components/WorldPartitionStreamingSourceComponent.h` |
| HLOD layer types Instancing / MeshMerge / MeshSimplify / MeshApproximate / Custom; **ParentLayer**; per-layer CellSize/LoadingRange; not-spatially-loaded option | available | [H] `HLODLayer.h` (the [D] page lists only 3 types; the header shows 5) |
| HLOD builder commandlet `-run=WorldPartitionBuilderCommandlet -Builder=WorldPartitionHLODsBuilder` (`-SetupHLODs/-BuildHLODs/-DeleteHLODs`) | available | [D] |
| HLOD runtime cvars `wp.Runtime.HLOD`, `.WarmupEnabled/.WarmupNanite/.WarmupVT`, `.ForceDisableShadows` | available | [H] cvar strings |
| WP debug `wp.Runtime.ToggleDrawRuntimeHash2D`, `ToggleDrawStreamingSources`, `ToggleDrawStreamingPerfs`, `OverrideRuntimeSpatialHashLoadingRange`, `MaxLoadingStreamingCells`, `BlockOnSlowStreamingRatio`, `DumpstreamingSources` | available | [H]/[D] (note: the [D] page names `MaxLoadingLevelStreamingCells`; the header has `wp.Runtime.MaxLoadingStreamingCells`) |
| Data Layers (runtime states), OFPA, Level Instances, Packed Level Actors | available | [D] + project uses OFPA (3,416 external actors) [P] |
| Texture streaming pool `r.Streaming.PoolSize`; debug view modes | available; this project sets the pool per device profile [P] | [D]/[P] |
| Nanite (static meshes), Lumen, VSM | available on desktop SM6 | [P] `r.DynamicGlobalIlluminationMethod=1`, `r.Shadow.Virtual.Enable=1`, SM6 target |
| Nanite on Android / Lumen / VSM on mobile | **not assumed**; the Android_Low profile disables Lumen/VSM [P] | [P] |
| PSO caching (`r.ShaderPipelineCache.*`) | engine feature; not configured in this project [P] | config grep |
| Unreal Insights / `stat unit, gpu, rhi, streaming, levels, memory` / ProfileGPU | available; `UnrealTraceServer.exe` was running on this PC | [P] process list |

**Not claimed for 5.3:** fast geometry streaming plugin, Nanite foliage/skinning, and the newer HLOD builder UIs. These are later-version features and must not be planned.

## 2. GTA technique → UE native → project → gap matrix

| GTA SA technique | UE 5.3 native equivalent | Existing project implementation | Missing | Custom work | Cost | Perf risk | Mobile |
|---|---|---|---|---|---|---|---|
| 50 m detail sectors | WP runtime grid | MainGrid **256 m / 768 m** (VERIFIED from umap) | grid tuned to city density | config only | S | low | yes |
| 200 m LOD sectors + LOD instances | HLOD layers (+ParentLayer) | default layer exists; **49 stale template HLOD actors**, none for Tricity | real HLOD layers + build | layer assets + actor assignment | M | med (build time, disk 15 GB free) | yes (Instancing/Simplify) |
| Per-model draw distance | SM LOD screen size, cull distance volumes, HLOD | PG_001 LOD0-3 screen sizes (VERIFIED) | family LOD chains | asset work | M | low | yes |
| Big-building far LOD | not-spatially-loaded HLOD layer / larger-range grid | none | skyline layer | small | S | low | yes |
| Proxy until HD ready | built into HLOD cell swap | n/a | verify on routes | test only | S | med | yes |
| Distance fade | dithered LOD transitions (material) | not enabled (PGFactory/08) | opt-in per master material | material flag | S | low | partial |
| Frustum sector scan | engine culling + HZB occlusion | engine default | — | — | — | — | — |
| Authored occluders | precomputed visibility / HZB | none | not needed in open plains | — | — | — | — |
| LRU memory budget | engine GC + texture pool | pool per profile [P] | telemetry | monitoring subsystem | S | low | yes |
| Velocity prefetch (IPL/COL) | streaming source shape/velocity; extra source component ahead of vehicle | none | measure first | small component | S | low | yes |
| Collision ensured near player | larger-range terrain/collision grid; `bBlockOnSlowStreaming` | none | TerrainGrid | config | S | low | yes |
| LoadScene for teleports | wait for WP streaming completion around the target | none | teleport helper | small | S | low | yes |
| Two I/O channels | async loading / IoStore | engine | — | — | — | — | — |
| Separate interiors | Level instances / data layers | `ATricityBuildingInterior` (dynamic level instance, 25/35 m) | budget, state, MP | subsystem | M | med | yes |
| TXD sharing / parent TXD | shared material instances, trim sheets, texture streaming | constant-colour MIs | facade trim sheet | art | M | low | yes |
| Peds/vehicles in repeat sectors | Mass (experimental per [D] City Sample page) or pooled actors | vehicle lab only | ambient population | later phase | L | high | partial |
