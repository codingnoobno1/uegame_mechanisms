# 25 · UE 5.3.2 technical feasibility (W29)

Evidence: **[ENG]** = read in the installed engine (`C:/Program Files/Epic Games/UE_5.3`) on 2026-11-26; **[P]** = verified earlier in this project;
**[DOC-2.5]** = 5.3 docs read in Phase 2.5 (`OpenWorldStreaming/03_UE53_COMPATIBILITY_MATRIX.md`); Epic's docs host was unreachable this phase.

| Capability | 5.3.2 status | Evidence | Use in this plan |
|---|---|---|---|
| World Partition, runtime spatial hash | stable | [ENG][P] `Tricity_Master` | yes |
| Multiple runtime grids | supported (`TArray<FSpatialHashRuntimeGrid> Grids`) | [ENG] | Main/Terrain/Foliage grids |
| Runtime Hash **Set** (partitions) | present but gated by `wp.Editor.WorldPartitionRuntimeHashSet.Enable` | [DOC-2.5][ENG] | **no** (experimental) |
| Streaming sources with target grids | `EStreamingSourceTargetBehavior` Include/Exclude grids/HLOD layers | [ENG] | vehicle look-ahead, mission sources |
| HLOD layers | Instancing, MeshMerge, MeshSimplify, MeshApproximate, Custom; `ParentLayer` | [ENG] | L1/L2 |
| HLOD rebuild scope | builder commandlet over the map; HLOD actors carry `GetHLODHash()` | [ENG] | skip-by-hash **UNVERIFIED** → measure |
| Landscape HLOD | `LandscapeHLODBuilder` present | [ENG] | terrain far representation |
| Level Instances in WP | runtime behaviour `Partitioned` only (actors merged into the outer partition) | [ENG] `LevelInstanceTypes.h` | authoring convenience only; not per-building streaming |
| Packed Level Actors | present | [ENG] | static prop clusters |
| Dynamic level streaming | `ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr` | [ENG][P] `ATricityBuildingInterior` | interiors |
| Data Layers | runtime states Unloaded / Loaded / Activated; `DataLayerAsset` | [ENG] | missions, seasonal states |
| External Data Layers | **absent** (5.4+) | [ENG] no `ExternalDataLayer*` | mission content must be in the map's data layers |
| One File Per Actor | in use (3,416 external actors) | [P] | per-placement packages |
| Non-spatially-loaded actors | `bIsSpatiallyLoaded` | [ENG] | R0/R1 proxies |
| Soft references / Asset Manager | `PrimaryAssetLabel` (`ChunkId`, `Priority`, rules) | [ENG] | chunks |
| Async loading | standard | — | interiors, proxies |
| HISM | used (`ATricityPropInstancer`) | [P] | furniture, dressing |
| Pak / IoStore packaging | Shipping build 2026-11-25 | [P] | releases |
| BuildPatchTool | `BuildPatchTool.exe` present | [ENG] | distribution (Antigravity) |
| Dedicated-server WP streaming | `wp.Runtime.EnableServerStreaming` default **0** (server loads everything), read-only at runtime | [ENG] `WorldPartition.cpp` | enable for large worlds |
| GeometryScript LOD write (`copy_mesh_to_static_mesh`, deferred) | left LODs empty | [P] 2026-11-26 | use LODSrc import |
| Python API gaps | no `set_lod_count`, no `get_number_sections`; use `StaticMesh.get_num_sections`, `get/set_lod_material_slot` | [P] probe | builders |
| Interchange import | ignores `destination_name` | [P] | rename after import |

## Limitations to design around
1. No per-building WP streaming via Level Instances → interiors as dynamic levels (already working).
2. No External Data Layers → missions as runtime Data Layers inside the map, or separate mission levels loaded dynamically.
3. HLOD rebuild granularity unknown → measure on the pilot before promising daily HLOD updates; fall back to rebuilding one map at night.
4. Server streaming off by default → must be configured for multiplayer at scale.
**No engine upgrade is needed** for the essential requirements; 5.4+ features (External Data Layers, newer HLOD tooling) would be conveniences, not prerequisites.
