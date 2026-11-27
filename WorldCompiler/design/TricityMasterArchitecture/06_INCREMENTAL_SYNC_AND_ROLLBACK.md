# 06 · Incremental Sync, Transaction Journals & Crash Rollback Architecture

**Machine-Readable Specification:** [compiler_ownership_schema.json](file:///d:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/compiler_ownership_schema.json)

---

## 1. Persistent Sync State Layout (`WorldData/SyncState/<map_name>/`)

All compiler ownership state is stored offline in version-friendly deterministic JSON (separate from Unreal binary `.uasset` files):

```
WorldCompiler/WorldData/SyncState/Tricity_Master_WP/
  .sync.lock                                    # Exclusive OS lockfile (PID, host, UTC start, target region/tile)
  global_sync_index.json                        # Deployed regions, active generation_id, last verified SHA-256
  manifests/
    ownership_mohali_82a_amity.json             # Every owned actor_key -> {ue_guid, tile_id, layer, content_sha256, uasset_refs}
    ownership_chandigarh_sukhna.json
    ownership_corridor_amity_to_sukhna.json
  snapshots/
    <region_id>/<generation_id>.manifest.json   # Pre-sync immutable snapshot for rollback
  journals/
    <generation_id>.wal.json                    # Write-Ahead Log tracking every actor/package mutation
```

---

## 2. Deterministic Change Detection Algorithm

Before loading any Unreal World Partition cell:
1. Load `Compiled_v2/<region_id>/region_manifest_v2.json` (which computes per-`MT` tile SHA-256 hashes over sorted feature payloads: terrain `.r16`, road meshes, building polygons, water meshes, vegetation instances).
2. Compare against `manifests/ownership_<region_id>.json`:
   - `UNCHANGED_TILES`: `new_tile_sha == deployed_tile_sha` → **WP cells are NEVER even loaded!** (O(1) skip).
   - `CHANGED_TILES`: `new_tile_sha != deployed_tile_sha` → diff individual `actor_key` hashes inside ONLY those tiles into `CREATE`, `UPDATE`, `PRESERVE`, and `STALE_DELETE`.
3. If `--dry-run` is active, write `dry_run_report.json` and exit `0` with zero editor mutations.

---

## 3. Write-Ahead Log (WAL) Transaction State Machine & Crash Recovery

Headless Unreal Editor (`UnrealEditor-Cmd.exe`) can crash on OOM, GPU TDR, or power loss midway through spawning OFPA External Actors. Without a WAL, half-spawned orphan actors permanently pollute the World Partition map.

```mermaid
stateDiagram-v2
    [*] --> PREPARED : Validate deps + Dry-run diff
    PREPARED --> LOCKED : Acquire .sync.lock (exclusive PID)
    LOCKED --> SNAPSHOT_SAVED : Save prior ownership manifest snapshot
    SNAPSHOT_SAVED --> ACTORS_WRITTEN : Load target WP cells, spawn/update tagged generation:<id>
    ACTORS_WRITTEN --> PACKAGES_SAVED : Save dirty OFPA actor & uasset packages
    PACKAGES_SAVED --> MANIFEST_COMMITTED : Atomic rename new ownership manifest + release lock
    ACTORS_WRITTEN --> FAILED : Editor crash / exception
    PACKAGES_SAVED --> FAILED : Disk / save error
    FAILED --> ROLLED_BACK : --recover-journal cleans partial generation:<id> actors
    MANIFEST_COMMITTED --> [*]
    ROLLED_BACK --> [*]
```

### Exact Recovery Rules
1. **Stale Lock Detection:** Before acquiring `.sync.lock`, verify if any journal in `journals/*.wal.json` has terminal state outside `{MANIFEST_COMMITTED, ROLLED_BACK}`. If found, **refuse new sync** and print exact recovery command:
   ```powershell
   sync_tricity_master.py --recover-journal <generation_id>
   ```
2. **Crash Recovery (`--recover-journal`):**
   - Loads ONLY the WP cells listed in `wal.touched_tiles`.
   - Destroys any newly created actors tagged `generation:<failed_gen_id>` that were NOT present in the pre-sync snapshot.
   - Re-spawns any updated/pruned actors from the pre-sync snapshot's compiled revision (or flags tile `NEEDS_RESYNC` if prior compiled payload was overwritten).
   - Marks journal `ROLLED_BACK` and releases `.sync.lock`.
3. **Safe Deletion Ordering:** Always spawn/verify replacement actors (`ACTORS_WRITTEN`) and verify `PACKAGES_SAVED` **before** deleting stale actors in the final cleanup phase (avoiding empty voids on crash), using distinct temporary `generation:<new_id>` tags during swap!
4. **Concurrent Compilation Safeguards:**
   - Offline Python compilation (`compile_region_v2.py --tile MT_*`) writes atomically to per-tile temp directories and renames on completion, allowing safe parallel multi-tile offline compilation.
   - Unreal Editor sync (`sync_tricity_master.py`) strictly enforces single-writer exclusivity via `.sync.lock` because Unreal OFPA + World Partition asset registry cannot be safely mutated by two simultaneous `UnrealEditor-Cmd.exe` instances on the same `.umap`.

---

## 4. Non-Destructive Migration from Legacy `build_ue_world.py`

- Legacy `/Game/Tricity_UT/MasterWorld/Tricity_Master.umap` and `WorldCompiler/build_ue_world.py` remain **100% frozen and untouched**.
- All new incremental sync runs target a brand-new map `/Game/Tricity_UT/MasterWorld/Tricity_Master_WP.umap` backed by `WorldData/Compiled_v2/` and `WorldData/SyncState/Tricity_Master_WP/`.
- Only after `Tricity_Master_WP` passes every acceptance test (terrain seam proof, cross-tile road drive test, manual-actor preservation test, and Claude's streaming verification) can the user optionally designate it as the default project map.
