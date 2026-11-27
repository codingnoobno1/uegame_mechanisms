# 05 · Region-Scoped Incremental World Compiler Design

**Machine-Readable Contract:** [compiler_ownership_schema.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/compiler_ownership_schema.json)  
**Legacy Script Audited:** [build_ue_world.py](file:///d:/uegame/amityhorror/WorldCompiler/build_ue_world.py#L287-L300)  
**Implementation Status:** **DESIGN SPECIFICATION ONLY — `sync_tricity_master.py` is NOT implemented yet pending approval.**

---

## 1. Root-Cause Audit of `build_ue_world.py::remove_previous_generation()`

Inspecting [build_ue_world.py](file:///d:/uegame/amityhorror/WorldCompiler/build_ue_world.py#L287-L300) proves three fatal architectural flaws that make multi-region incremental compilation impossible today:

```python
# CURRENT UNSAFE BEHAVIOR in build_ue_world.py lines 287-300:
descs = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
guids = [d.guid for d in descs if str(d.label).startswith("TRC_")]
if guids:
    unreal.WorldPartitionBlueprintLibrary.load_actors(guids)
old = [a for a in actors_sub.get_all_level_actors() if a.get_actor_label().startswith("TRC_")]
actors_sub.destroy_actors(old)
```

1. **Global Cross-Region Wipe:** Calling `build_ue_world.py` for `chandigarh_sukhna` loads and **destroys every `TRC_*` actor in `mohali_82a_amity`** and every other region in the World Partition map.
2. **Prefix-Only Deletion Hazard:** Any hand-authored artist/gameplay actor accidentally labeled `TRC_*` (e.g., a custom Amity trigger or manual signpost) is **unconditionally deleted**.
3. **Zero Change Detection or Rollback:** Every run tears down and re-spawns 100% of actors from scratch (`0` caching, `0` diffing, `0` crash recovery if the editor crashes halfway through saving OFPA packages).

---

## 2. Proposed Ownership Architecture (`sync_tricity_master.py`)

The future isolated tool `WorldCompiler/sync_tricity_master.py` (leaving legacy `build_ue_world.py` completely untouched) enforces strict **scoped ownership** via mandatory actor tags and deterministic actor keys.

### 2.1 Mandatory Ownership Tag Tuple (Every Compiler-Owned Actor)
Every actor spawned by `sync_tricity_master.py` MUST carry all 7 structured tags:
1. `TricityGenerated` — machine-generated sentinel
2. `region:<region_id>` — e.g., `region:mohali_82a_amity`, `region:chandigarh_sukhna`
3. `tile:<MT_tile_id>` — e.g., `tile:MT_p000_p000`
4. `source:<source_id>` — e.g., `source:osm_overture_m1`, `source:copernicus_glo30`, `source:sukhna_hero`
5. `generation:<generation_id>` — monotonic UTC generation token (`gen_20261125T160000Z`)
6. `content_sha256:<16hex>` — deterministic hash of the exact compiled payload that produced this actor
7. `actor_key:<deterministic_stable_id>` — canonical format:
   $$\texttt{TRC\_\_\{region\_id\}\_\_\{tile\_id\}\_\_\{layer\}\_\_\{feature\_stable\_id\}}$$

### 2.2 Four-Part Manual Content Protection Guard (NEVER Delete by Prefix!)
An existing actor in Unreal may be updated or deleted by `sync_tricity_master.py` **IF AND ONLY IF ALL FOUR conditions hold simultaneously**:
1. Actor carries tag `TricityGenerated`.
2. Actor carries exact target `region:<target_region>` (and `tile:<target_tile>` when running tile-scoped sync).
3. Actor's `actor_key` AND UE Actor GUID are recorded in `WorldData/SyncState/<map_name>/ownership_manifest_<region_id>.json`.
4. Actor does **NOT** carry `TricityManualLock` or `TricityManualOverride`.

**Result:** A manually placed actor—even if named `TRC_CustomGate`—fails checks (1) and (3) and is **strictly immune to compiler deletion** (logged as `SKIPPED_UNOWNED_MANUAL_ACTOR`).

---

## 3. Nine Explicit Compiler Lifecycle Operations

| # | CLI Operation | Scope & Behavior | Mutates Other Regions? |
|---|---|---|---|
| 1 | `--op create-region --region <id>` | Fails safely if `<id>` already has a committed manifest; spawns all tiles & records ownership manifest. | **NEVER** |
| 2 | `--op update-region --region <id>` | Diffs compiled `content_sha256` per tile/actor against deployed manifest; mutates ONLY changed tiles inside `<id>`. | **NEVER** |
| 3 | `--op update-tile --region <id> --tile <MT_id>` | Loads ONLY the WP cells overlapping `<MT_id>`, diffs actors owned by `(region, tile)`, leaves all sibling tiles untouched. | **NEVER** |
| 4 | `--op regen-changed` | Re-generates StaticMesh/Landscape/HISM assets ONLY where `compiled_sha256 != deployed_sha256`. | **NEVER** |
| 5 | `preserve-unchanged` *(default invariant)* | Tiles/actors with identical `content_sha256` are zero-touch no-ops (packages never dirtied or resaved). | **NEVER** |
| 6 | `--op prune-stale --region <id>` | Deletes ONLY actors present in `old_manifest \ new_manifest` that pass all 4 ownership-guard checks. | **NEVER** |
| 7 | `--op rollback --generation <gen_id>` | Replays WAL journal in reverse, removes uncommitted actors of `<gen_id>`, restores prior manifest snapshot. | **NEVER** |
| 8 | `--op dry-run --region <id> [--tile <MT_id>]` | Read-only diff report printing exact `create / update / preserve / prune` counts and asset paths with **0 Unreal writes**. | **NEVER** |
| 9 | `--op validate-deps --region <id>` | Pre-flight gate verifying DEM SHA-256, snapped `1,008 m` bounds, neighbor `128 m` halo parity, and cross-tile road portal match before touching Unreal. | **NEVER** |

---

## 4. Asset Ownership & Content Path Isolation

Generated Unreal `.uasset` meshes are scoped strictly by region and tile so updating one tile never breaks StaticMesh references in another region:
```
/Game/Tricity_UT/MasterWorld/Tricity_Master_WP.umap      (Unified World Partition Master Level)
/Game/Tricity_UT/Generated/<region_id>/<MT_tile_id>/
    Roads3D/SM_Road_<layer>_<MT_tile_id>_<subtile>
    Buildings/SM_BldgExtrusion_<MT_tile_id>              (or Claude-assigned archetype proxies)
    Water/SM_Water_<wb_id>_<MT_tile_id>
    Props/HISM_<category>_<MT_tile_id>
```
Orphan `.uasset` cleanup runs ONLY via `--op prune-stale --include-assets` after confirming zero asset-registry referencers outside the pruned region/tile.
