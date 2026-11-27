# 05 — Deterministic Regeneration & Automated Test Results (Milestone M1)

**Test Suite:** [`WorldCompiler/tests/test_road_solver_v3.py`](file:///d:/uegame/amityhorror/WorldCompiler/tests/test_road_solver_v3.py)  
**Runner Command:**
```powershell
WorldCompiler\.venv\Scripts\python.exe -m unittest -v WorldCompiler\tests\test_road_solver_v3.py
```
**Measured Result:** **`8 / 8` tests PASSED (`OK` in `64.947s`, `0` failures, `0` errors).**

---

## 1. Bit-Exact Deterministic Regeneration Proof (`test_02`)

Two completely independent clean builds were executed into fresh temporary directories (`run_a/` and `run_b/`) using `compile_sector82a_v3(out_root=..., chunk_size_m=252.0)`.

| Artifact / Stream | File Count | Bit-Exact SHA-256 Parity (`run_a == run_b`) | Verified Digest (SHA-256) |
|---|---:|---|---|
| `roads_v3_visual/C252_*.json` | `60` | **`60 / 60` IDENTICAL (`0` diffs)** | All 60 hashes match bit-for-bit |
| `roads_v3_collision/C252_*.json` | `60` | **`60 / 60` IDENTICAL (`0` diffs)** | All 60 hashes match bit-for-bit |
| `navigation/*.json` (6 files) | `6` | **`6 / 6` IDENTICAL (`0` diffs)** | All 6 hashes match bit-for-bit |
| `roadside_anchors/street_prop_anchors.json` | `1` | **IDENTICAL** | Exact match |
| `road_upgrade_manifest.json` (`947` units) | `1` | **IDENTICAL** | `a18d9f870c4b9936a6dd24cc7945ceddb6bfecd4af352d0e8537e8005871abe7` |
| `road_grading_and_collision.json` (`v1.3.0`) | `2` | **IDENTICAL** | `339b703e5d2e843a9100cee906d7ae7c650ab02f19e5fb5208026129b6bae902` |
| `roads_classified_v3.json`, `bridge_and_structure_manifest.json`, `building_conflict_report_for_claude.json`, `compile_summary_v3.json` | `4` | **`4 / 4` IDENTICAL (`0` diffs)** | Exact match |
| **Total Output Files Verified** | **`134`** | **`134 / 134` (`100.0%` BIT-EXACT)** | **`0` non-deterministic bytes** |

---

## 2. Configurable Chunking & 4-Stream Layer Separation Proof (`test_03`)

Verified by compiling the same Sector 82A inputs at **two independent chunk dimensions** (`252.0 m` and `128.0 m`):
- Chunk IDs dynamically follow configured size (`C252_*` vs `C128_*` — zero hardcoded chunk sizes).
- Visual chunk count scales cleanly (`60` chunks at `252 m` vs `>200` chunks at `128 m`).
- Total geometry areas for `asphalt`, `kerb`, `pavement`, and `bridge_deck` conserve within `< 0.05%` across chunk dimensions.
- **Zero collision-stream leaks:** Every single file in `roads_v3_collision/` at both `252 m` and `128 m` was parsed and verified to contain **0** triangles from `marking`, `visual_skirt`, `footpath`, `cycleway`, `bridge_pier`, or `roadside_anchors`.

---

## 3. Dependency-Aware Layer Invalidation & `locked_manual` Protection (`test_07`)

| Mutation Scenario | Dirty Units | Skipped Locked | Collision Rebuild? | Terrain Regrade? | Claude Foundation Handoff? | Invalidated Layers | Verdict |
|---|---:|---:|---|---|---|---|---|
| Edit `asphalt_material` on 1 unit | `1` | `0` | **NO** | **NO** | **NO** | `["visual_material_binding"]` | **PASS** |
| Edit `vegetation` on 1 unit | `1` | `0` | **NO** | **NO** | **NO** | `["roadside_anchors_vegetation_hism"]` | **PASS** |
| Edit `cross_section_profile` on 1 unit | `1` | `0` | **YES** | **YES** | **YES** | Local geometry + collision + terrain + nav + HLOD + Claude handoff | **PASS** |
| Mutate `locked_manual=true` unit (`force_unlock=False`) | **`0`** | **`1`** | **NO** | **NO** | **NO** | Locked unit preserved **byte-identically** | **PASS** |
| Mutate `locked_manual=true` unit (`force_unlock=True`) | `1` | `0` | **YES** | **YES** | **YES** | Explicit unlock honored | **PASS** |

---

## 4. Complete 8-Test Execution Summary

| # | Test Name | Safeguard / Deliverable Verified | Outcome |
|---|---|---|---|
| 1 | `test_01_schemas_and_16_class_classifier` | Versioned v3 schemas (`3.0.0`, UE 5.3.2), all 16 classes, named 7V/V8 overrides, target-only perf label | **PASS** |
| 2 | `test_02_bit_exact_determinism_two_clean_runs` | Safeguard #5: 100% SHA-256 bit-exact parity across 2 clean builds | **PASS** |
| 3 | `test_03_configurable_chunk_size_252m_vs_128m_and_4stream_separation` | Safeguards #6 & #7: `252 m` vs `128 m` chunking + strict 4-stream separation | **PASS** |
| 4 | `test_04_bridge_and_unsupported_structure_preservation` | Safeguard #2: Sukhna `7/7` + tunnel + steps, TerrainLab `4/4`, Sector 82A `6/6`, `0` silent drops | **PASS** |
| 5 | `test_05_curb_fillet_junctions_grading_and_portals` | Safeguard #1 + curb-fillet junctions (`415/415`, `0.0 m` seam, `0` buried verts, `0` kinks, `97/97` portals) | **PASS** |
| 6 | `test_06_claude_building_conflict_unblocking_zero_relocations` | Safeguard #8: `0` buildings relocated, `ovt_e42b9650` = `0.000 m²`, `6/9` pilot cleared, `6/7` fan cleared | **PASS** |
| 7 | `test_07_locked_manual_preservation_and_layer_invalidation` | Safeguards #4 & #9: `locked_manual` byte-exact preservation + dependency-aware invalidation | **PASS** |
| 8 | `test_08_safeguards_legacy_unmodified_and_change_registry` | Safeguards #3 & #10: Legacy code & `Compiled_v2 v1.2.0` untouched + valid `change_registry.jsonl` | **PASS** |
