# 12 — Streaming, LOD and ownership (M3.7G)

## State verified before changing anything
| Item | Finding | Label |
|---|---|---|
| UE 5.3 `FSpatialHashRuntimeGrid` defaults | `CellSize 12800`, `LoadingRange 25600`, `HLODLayer(nullptr)` — a grid has no HLOD unless one is assigned | VERIFIED (engine header `WorldPartitionRuntimeSpatialHash.h`) |
| Tricity_Master grids | umap name table contains `MainGrid`, `HLODLayer`, `DefaultHLODLayer`, `Tricity_Master_HLOD0_Instancing`; M3.5/OWS decoded MainGrid 256 m / 768 m with `HLODLayer=None` and 49 template landscape HLOD actors | names VERIFIED; values **not re-decoded** in M3.7 (UNVERIFIED here) |
| M3.6 / M3.7 maps | non-World-Partition levels created from `Template_Default` | VERIFIED |
| EXP01 sector streaming | C++ `ATricitySectorAnchor` + `UTricitySectorStreamingSubsystem`, 3 stages (far shells / mid proxies / runtime data layer), collision kept persistent | VERIFIED (tracked source) |
| V5 HLOD finding | ground/road tiles in default HLOD layers get rewritten every build → exclude them | from `EvolvableOpenWorld/30_V5_GATE_EVIDENCE.md` (read, not re-tested) |

**Nothing about World Partition, HLOD or the master map was changed in M3.7.** The production corridor is an isolated non-WP map; this keeps the experiment reversible and avoids the documented HLOD rebuild churn.

## What M3.7 provides for streaming now
- **Ownership units** that map 1:1 onto WP cells/data layers later: V4 road chunks (50 m, per window `W1`/`W2`), vegetation cells `C_i_j` (64 m, one actor each with its HISM components), building cells `B_i_j` (64 m mesh each), landscape components (126 quads = 126 m), legacy junction chunks. Every unit has a content hash → only changed units need re-cooking.
- **Distance policy per class** (camera cull distances on the HISM components / meshes): grass 35–120 m, tussocks 220 m, shrubs 200–300 m, trees and avenue trees 1.5 km, buildings 1.2 km, lamps 900 m, lamp lights 300 m (+50 m fade), drain grates 120 m.
- **Representation bands** from the road envelope (04/08) decide what is generated at all (detailed grass only to 40 m from paving, mid-tier to 100 m, groves to 300 m).
- **Sector interfaces** (`sector_interfaces.json`) name the streaming anchor each junction needs (entrance position, footprint owner, content lists) without placing anchors (sector footprints are unknown).

## LOD
| Content | LOD state |
|---|---|
| Foliage assets | authored LOD chains kept (M3.7 HISM adder does NOT force a LOD, unlike the shared helper) |
| V4 road chunks | LOD0 only (same as M3.6; LOD1/2 rules exist in the profile, not built) |
| Buildings | single LOD (≈60 tris per building); no HLOD/impostor yet |
| Landscape | engine LOD (non-WP landscape, 99 components in the corridor) |

## Not done (honest)
WP conversion of the corridor, HLOD layers for buildings/trees (to be authored *excluding* ground/road tiles per the V5 finding), road chunk LODs, runtime data layers per sector, streaming latency measurement, keeping 400 km² of collision unloaded (requires the WP conversion). These are M3.8+ steps and need the user's approval.
