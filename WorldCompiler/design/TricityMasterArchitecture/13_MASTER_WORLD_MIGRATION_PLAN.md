# 13 · Master World Migration Plan, Dependency Order & Rollback Strategy

**Machine-Readable DAG:** [migration_dependency_graph.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/migration_dependency_graph.json)

---

## 1. Strictly Protected Production Assets (Zero Modification Guarantee)

Throughout ALL future migration stages until explicit final cutover, the following production assets remain **100% frozen and untouched**:
- `Content/Tricity_UT/MasterWorld/Tricity_Master.umap` *(legacy flat reference)*
- `Content/Tricity_UT/Simulation/Tricity_SukhnaLake.umap` *(isolated verified Sukhna hero map)*
- `Content/Tricity_UT/Simulation/Tricity_TerrainLab.umap` *(isolated 252 m QA sandbox)*
- `Content/Tricity_UT/Buildings/PG/*` *(existing `PG_001` assets)*
- `WorldCompiler/build_ue_world.py` *(legacy greybox builder kept intact)*
- `WorldCompiler/WorldData/Compiled/mohali_82a_amity/*` *(Phase 1 SHA-256 baseline)*
- `WorldCompiler/design/OpenWorldStreaming/*` *(Claude's active directory)*

---

## 2. Ordered Implementation Dependency Graph (`S0` → `S7`)

```mermaid
flowchart TD
    S0["S0: Explicit User Approval Gate"] --> S1["S1: Global 252m/1008m Lattice + Halo Terrain Seam Fixes"]
    S1 --> S2["S2: Halo-Buffered Cross-Tile 3D Road & Lane Stitcher"]
    S1 --> S3["S3: Isolated sync_tricity_master.py (Ownership + WAL + Dry-Run)"]
    S2 --> S3
    S3 --> S4["S4: Re-Snap 82A (DEM + M1 Polygons) & Sukhna into Tricity_Master_WP"]
    S4 --> S5["S5: Extract & Sync Coverage-A Corridor Backbone (14 Route-1 Tiles)"]
    S4 --> S6["S6: Consume Claude Architectural Allocation & Streaming Profile"]
    S5 --> S7["S7: Incremental Citywide Expansion (Mohali 66-68, Chd 17/22/34, Panchkula)"]
    S6 --> S7
```

| Stage | Objective | Exact Files Expected to Change (Only After Approval!) | Stage-Specific Rollback Strategy |
|---|---|---|---|
| **`S0`** | Explicit Approval Gate | **NONE** (planning frozen) | N/A |
| **`S1`** | Global `1,008 m` macro-tile helpers + shared-halo terrain grading & border weightmap parity | `WorldCompiler/tricity/geo.py` *(additive helpers)*; `WorldCompiler/tricity/terrain_compiler.py` *(halo-padded grading & border weightmap intersection)*; `WorldCompiler/config/tricity_regions.json` *(add snapped v2 regions)* | Revert additive helpers; legacy `WorldData/Compiled/*` untouched. |
| **`S2`** | Cross-tile 3D road halo profile pinning & boundary portal ledger | `WorldCompiler/tricity/roads_3d.py` *(edge-level halo solving)*; `WorldCompiler/tricity/generate_roads.py` *(midpoint ownership + portal table)* | Legacy `roads_v2` outputs remain isolated per region. |
| **`S3`** | Build isolated region-scoped `sync_tricity_master.py` with 4-part ownership guard, `--dry-run`, `.sync.lock`, and WAL recovery | **NEW** `WorldCompiler/sync_tricity_master.py`; **NEW** `WorldCompiler/WorldData/SyncState/` | Delete new script & `SyncState/`; legacy `build_ue_world.py` untouched. |
| **`S4`** | Compile snapped `mohali_82a_amity` (DEM + M1 polygons) & snapped `chandigarh_sukhna` (`5×5` tiles) into brand-new `Tricity_Master_WP.umap` | **NEW** `WorldData/Compiled_v2/{mohali_82a_amity,chandigarh_sukhna}/`; **NEW** `Content/Tricity_UT/MasterWorld/Tricity_Master_WP.umap` + `/Game/Tricity_UT/Generated/` | Delete `Tricity_Master_WP.umap` & `Compiled_v2/`; zero impact on legacy maps or labs. |
| **`S5`** | Extract & sync Coverage-A backbone along Route 1 (`14` missing tiles: Airport Rd → Purv Marg → Chandi Path → Vigyan Path) | **NEW** `WorldData/Raw/corridor_amity_to_sukhna/`; **NEW** `WorldData/Compiled_v2/corridor_amity_to_sukhna/` | `--op rollback` or prune `region:corridor_amity_to_sukhna`; 82A & Sukhna remain intact! |
| **`S6`** | Integrate Claude's `architectural_allocation_plan.json` & `runtime_streaming_profile.json` via v1 interface contract | Consume Claude's JSON artifacts inside `sync_tricity_master.py` (never modifying Claude's files) | Switch `sync_tricity_master.py` flag back to `--arch-mode cdt_massing` & re-sync tile-by-tile. |
| **`S7`** | Expand tile-by-tile across Route 2 (`Himalaya/Uttar Marg`, Sectors `66–68`, `34/22/17`), Aerocity (`MCC`), `Falcon View`, and `Panchkula 5/10/20` | Additive per-region `Compiled_v2/<region>/` bundles | Per-region `--op prune-stale` / `--op rollback` without disturbing any existing region. |

---

## 3. Top Engineering Risks & Concrete Mitigations

| Risk | Severity | Concrete Mitigation Built into Architecture |
|---|---|---|
| **1. Unverified Landmark Pins (Marbella Grand `1.36 km` conflict, MCC, Falcon)** | High | Flagged `MEDIUM` in `landmark_coordinate_registry.json`; hard gate blocks skyline tower placement until exact GMADA parcel polygons are verified. |
| **2. Overpass / Overture API Rate Limits or Incomplete Corridor OSM** | Medium | Cache every raw tile under `WorldData/Raw/<region>/` with `.source.json` SHA-256; compile offline strictly from cached raw data; start with `14` Route-1 tiles first. |
| **3. Landscape Weightmap Visual Seam Across `252 m` Component Edges** | Medium | Enforce border-vertex weight normalization over adjacent-component active-layer intersection (`max_diff ≤ 1/255`) tested automatically before Unreal sync. |
| **4. Editor Crash During Multi-Tile OFPA Sync** | High | Mandatory WAL transaction journal + `.sync.lock` + `--recover-journal` cleanup of partial `generation:<id>` actors before allowing any subsequent sync. |
| **5. Accidental Cross-Agent Contention with Claude** | High | Strict directory & schema boundary (`12_CLAUDE_INTERFACE_CONTRACT.md`); zero writes to `OpenWorldStreaming/`, `Config/*.ini`, or rendering settings. |
