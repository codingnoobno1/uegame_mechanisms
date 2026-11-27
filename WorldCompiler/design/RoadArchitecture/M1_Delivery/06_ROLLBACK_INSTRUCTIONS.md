# 06 — Milestone M1 Rollback Instructions

**Scope Guarantee:** Milestone M1 is **100% additive and strictly isolated**. Zero existing production maps, C++ files, Unreal assets, legacy generators, `WorldData/Compiled/`, `WorldData/Compiled_v2/`, or Claude production files were modified.

---

## 1. Complete Inventory of Files Created in Milestone M1

1. **Versioned Schemas (new files only):**
   - `WorldCompiler/config/road_classification_schema_v3.json`
   - `WorldCompiler/config/road_profiles_v3.json`
2. **Canonical Road Solver V3 Modules (new files only):**
   - `WorldCompiler/tricity/road_classifier_v3.py`
   - `WorldCompiler/tricity/road_invalidation.py`
   - `WorldCompiler/tricity/road_solver_v3.py`
   - `WorldCompiler/compile_sector82a_v3_pilot.py`
3. **Automated Test Suite (new file only):**
   - `WorldCompiler/tests/test_road_solver_v3.py`
4. **Isolated Pilot Compilation Output (new directory only):**
   - `WorldCompiler/WorldData/Compiled_v3_pilot/` (`504` files across `mohali_82a_amity/`, `sector82a_pilot_south/`, `bridge_validation_sukhna/`, `bridge_validation_terrainlab/`)
5. **M1 Delivery Reports (new directory only):**
   - `WorldCompiler/design/RoadArchitecture/M1_Delivery/` (`01_`..`08_.md`)
6. **Shared Change Tracking Ledger (new directory — append-only):**
   - `WorldCompiler/ChangeTracking/change_registry.jsonl`
   - `WorldCompiler/ChangeTracking/README.md`

---

## 2. Exact Rollback Procedure (Zero Risk to Working State)

Because no existing file was overwritten, rolling back Milestone M1 completely takes under 5 seconds:

### Option A — Revert Pilot Output Only (Keep V3 Code & Schemas)
```powershell
Remove-Item -Recurse -Force "D:\uegame\amityhorror\WorldCompiler\WorldData\Compiled_v3_pilot"
```
All legacy data (`WorldData/Compiled/` and `WorldData/Compiled_v2/` including `road_grading_and_collision.json v1.2.0`) remains immediately usable without re-running anything.

### Option B — Full Rollback of All Milestone M1 Code, Outputs, and Reports
```powershell
# 1. Remove isolated pilot output & M1 delivery reports
Remove-Item -Recurse -Force "D:\uegame\amityhorror\WorldCompiler\WorldData\Compiled_v3_pilot"
Remove-Item -Recurse -Force "D:\uegame\amityhorror\WorldCompiler\design\RoadArchitecture\M1_Delivery"

# 2. Remove new M1 V3 modules, schemas, and tests (legacy files untouched!)
Remove-Item -Force `
  "D:\uegame\amityhorror\WorldCompiler\config\road_classification_schema_v3.json", `
  "D:\uegame\amityhorror\WorldCompiler\config\road_profiles_v3.json", `
  "D:\uegame\amityhorror\WorldCompiler\tricity\road_classifier_v3.py", `
  "D:\uegame\amityhorror\WorldCompiler\tricity\road_invalidation.py", `
  "D:\uegame\amityhorror\WorldCompiler\tricity\road_solver_v3.py", `
  "D:\uegame\amityhorror\WorldCompiler\compile_sector82a_v3_pilot.py", `
  "D:\uegame\amityhorror\WorldCompiler\tests\test_road_solver_v3.py"
```
*(Per Safeguard #10, retain `WorldCompiler/ChangeTracking/change_registry.jsonl` and append a `rollback_phase4b_m1` entry rather than truncating the shared audit log.)*

### Post-Rollback Verification Check
```powershell
# Confirm legacy pipelines remain 100% intact
Test-Path "D:\uegame\amityhorror\WorldCompiler\tricity\road_geometry.py"
Test-Path "D:\uegame\amityhorror\WorldCompiler\tricity\roads_3d.py"
Test-Path "D:\uegame\amityhorror\WorldCompiler\compile_sector82a_v2.py"
Test-Path "D:\uegame\amityhorror\WorldCompiler\WorldData\Compiled_v2\sector82a_pilot_south\road_grading_and_collision.json"
```
Every check returns `True`.
