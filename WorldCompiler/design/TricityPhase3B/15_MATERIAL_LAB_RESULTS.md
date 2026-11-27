# 15 — Material Laboratory Results (`Tricity_MaterialLab`)

- **UE Builder Script:** [`build_ue_materials_and_lab.py`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Scripts/build_ue_materials_and_lab.py) (`py_compile` verified; Slate post-tick clean exit)
- **Lock-Aware Runner:** [`run_phase3b_ue_validation.py`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Scripts/run_phase3b_ue_validation.py) (`--suite materiallab`)
- **Offline PBR Gate:** **`22 / 22 PASS`** ([`08_TEXTURE_QUALITY_VALIDATION.md`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/08_TEXTURE_QUALITY_VALIDATION.md), [`contact_sheet_batch1.png`](file:///D:/uegame/amityhorror/WorldCompiler/AssetPipeline/Previews/contact_sheet_batch1.png))
- **UE 5.3.2 In-Engine Execution Status:** **`DEFERRED_PENDING_CLAUDE_LOCK_RELEASE`**

## 1. Honest Execution Gate Status

At `2026-11-25T17:15:25Z`, `run_phase3b_ue_validation.py --suite all` was invoked and **safely refused** to launch Unreal Editor (`REFUSED_LOCK_BUSY`) because `D:\uegame\UNREAL_EXCLUSIVE.lock` is actively held by `claude-ows` (`pid: 49624`, `purpose: "batches rep6:FORCE=1 con4:FORCE=1 lodlab refstreet"`). Per strict cross-agent coordination rules, Claude's active Unreal execution was NOT interrupted or bypassed.

## 2. Ready-to-Execute MaterialLab Specification

All offline inputs (`22` approved PBR texture sets under `AssetPipeline/Approved/`, `pbr_material_registry.json`) and UE 5.3.2 scripts are built, syntax-checked, and pre-flagged (`bUsedWithInstancedStaticMeshes = True` on all non-decal masters):

- **Master Materials (`9`):** `M_Tricity_Surface`, `M_Tricity_Exterior`, `M_Tricity_Road`, `M_Tricity_Metal`, `M_Tricity_Foliage`, `M_Tricity_Decal`, `M_Tricity_Water` (`SingleLayerWater`), `M_Tricity_Landscape` (single-permutation 4-layer clone of verified `M_SukhnaLandscape_Realism`), `M_Tricity_MobileSurface` (`1` texture fetch).
- **Material Instances:** `22` desktop (`MI_Tricity_*`) + `21` mobile ES3.1 (`MI_Tricity_Mobile_*`).
- **Lab Layout (`/Game/Tricity_UT/Simulation/Tricity_MaterialLab`):**
  - `22` shaded spheres (`1.2 m` dia) + `22` vertical `2.2 × 2.2 m` panels.
  - `6` A/B comparison pairs (`Asphalt`, `Plaster`, `Brick`, `Kerb`, `Cobble`, `Shutter` — legacy greybox vs `MI_Tricity_*`).
  - Road test strip (`32 × 7 m`) + water test basin (`8 × 8 m`).
- **Automated `10`-Capture Protocol (`1920 × 1080` standalone `-game`):**
  - `5` Lighting Conditions: `ClearSummerDay`, `GoldenHourEvening`, `OvercastMonsoon`, `ActiveMonsoonRain` (`tricity.wetness 0.90 0.75`), `Night` (`tricity.time 21.5`).
  - `5` A/B Inspection Distances: `0.5 m`, `2 m`, `5 m`, `15 m`, `50 m`.

## 3. Single-Command Run Once Claude Releases Lock

```powershell
Set-Location D:\uegame\amityhorror\WorldCompiler
.\.venv\Scripts\python.exe AssetPipeline\Scripts\run_phase3b_ue_validation.py --suite materiallab
```
