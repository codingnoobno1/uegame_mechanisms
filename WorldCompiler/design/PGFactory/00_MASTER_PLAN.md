# PG Factory: master plan and status (PG_001)

**Goal.** Build one master Indian paying-guest (PG) building, PG_001. It must:
- be correct and reusable, with accessible interiors and modular architecture;
- render efficiently at a distance;
- be the base for later variants.

Building many PGs is explicitly **not** started. That waits until PG_001 passes geometry, visual and performance validation.

Labels used in all PGFactory docs:
- **VERIFIED:** checked in Unreal or on disk this session.
- **INFERRED:** derived from references or rules, not measured.
- **PENDING:** not done yet; the reason is given.

## 1. Status (2026-11-25)

| Area | Status | Evidence |
|---|---|---|
| Existing-asset discovery | **VERIFIED** | `02_EXISTING_ASSET_AUDIT.md`, `manifests/existing_asset_candidates.json` |
| PG_001 spec | **VERIFIED** | G+2 house on a 10 × 20 m plot with an 8 × 14 m footprint and 3.1 m floor-to-floor. `03`, `04`, `pg_factory/pg_001.py` |
| Untextured geometry in Unreal | **VERIFIED** | Real wall thickness, openings, slabs with stair holes, functional dog-leg stairs, balconies, mumty and tanks. 42 kit meshes + 3 LOD-chained group meshes + 28 interactive leaves. |
| Clay renders (editor, SceneCapture) | **VERIFIED** | 13 views: 4 elevations, rooftop, aerial, street, GF interior, bedroom, bathroom, staircase, corridor, balcony. Manny and Quinn are in the scene for scale. `Saved/TricityCaptures/PGFactory/clay/` |
| LOD tiers: exterior LOD0–LOD3, site LOD0–2 | **VERIFIED** (geometry, screen sizes) | 28,588 / 11,068 / 1,788 / 708 triangles. Editor distance series 5 m–1 km in `images/distance_contact_sheet.png`. |
| Interior streaming (`ATricityBuildingInterior`) and furniture HISM (`ATricityPropInstancer`) | **PENDING compile** | C++ is written. UE 5.3's `UnrealBuildTool.dll` is missing while the Epic launcher applies the Android target-platform install the user started (engine folder changed at 10:16). Nothing in the engine was touched. |
| In-game distance tests and 10/50/100-instance scale tests | **PENDING compile** | Runner and harness views mode are written: `pg_factory/run_pg_tests.ps1`. |
| PBR material assignment | **PLANNED** | Slot map to existing project materials: `06`. Missing textures: `07`. |

## 2. Pipeline (reproducible, no hand-placed geometry)

```
pg_factory/pg_geom.py        pure-Python mesh accumulator (metres, flat normals, 1 UV = 1 m box projection)
pg_factory/pg_001.py         PG_001 spec as data: walls + openings, rooms, stairs, kit pieces, LOD builders,
                             existing-asset furniture placements, door leaves, lights, scale figures, floor plans
pg_factory/preview_pg.py     offline layout check (PNG previews + SVG floor plans), no Unreal needed
pg_factory/build_pg_001_ue.py   Unreal: temp materials -> kit meshes -> group meshes with LODs -> maps -> manifests
pg_factory/capture_pg_ue.py  editor clay renders + distance series (SceneCapture2D)
pg_factory/pg_views.py + run_pg_tests.ps1 + pg_report.py   in-game views/perf runs (after compile)
```

Commands:

```powershell
"C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "D:\uegame\amityhorror\amityhorror.uproject" -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/pg_factory/build_pg_001_ue.py" -unattended -nosplash -nullrhi -noxgeshadercompile
"C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "D:\uegame\amityhorror\amityhorror.uproject" "-ExecCmds=py D:/uegame/amityhorror/WorldCompiler/pg_factory/capture_pg_ue.py" -unattended -nosplash -noxgeshadercompile
powershell -ExecutionPolicy Bypass -File D:\uegame\amityhorror\WorldCompiler\pg_factory\run_pg_tests.ps1 -Run run_01
```

- The capture script must run through `-ExecCmds="py …"`. With `-ExecutePythonScript` the editor quits right after the script returns (VERIFIED by a tick test), which kills timed captures.
- Build options: set `PG_STEPS=materials,kit,groups,maps,scale,manifest`. The scale maps need the compiled C++.

## 3. Unreal content (all under `/Game/Tricity_UT/Buildings/PG`, nothing else touched)

| Path | Content |
|---|---|
| `Materials/` | `M_PG_Temp` + 26 `MI_PG_<slot>` temporary colour instances |
| `Kit/<Category>/SM_PG_*` | 42 reusable kit meshes (LOD chains where listed). `Kit/*/Leaves/`: door and gate leaf meshes |
| `PG_001/SM_PG001_Exterior` | LOD0–3 |
| `PG_001/SM_PG001_Site` | LOD0–2 |
| `PG_001/SM_PG001_Interior` | Interior mesh |
| `PG_001/LODSrc/` | LOD source meshes |
| `Lab/SM_PG_LabGround` | Lab ground |
| `Maps/Tricity_PGLab` | Hero lab |
| `Maps/PG001_Interior` | Streamed interior level |
| `Maps/Tricity_PGScale_010/050/100` | Created after compile |

## 4. Rules followed

- **Untouched:**
  - Tricity_Master
  - terrain, Chaos Vehicles, multiplayer and vehicle-interaction work
  - the Android installation
  - marketplace assets (none moved or edited; they are only referenced)
- **No pack imported:** the 4 named packs (Twinmotion, Vista, Realistic Rendering, Soul: City) are not on this PC.
- **Not copied:** phone numbers, private details or exact private layouts from the listings.
- **Merged geometry:** repetitive decoration is merged into the group meshes. Only interactive doors and gates are separate actors. Furniture goes to HISM batches once the C++ is compiled. Until then it falls back to plain actors, and the build log flags this.

## 5. Open decisions for the user

1. **Room width.** An 8 m footprint can't hold two 3.3 m rooms plus a 1.5 m corridor. I kept the 1.5 m corridor; rooms are 2.905 m wide and 4.0–4.67 m deep. See `03`.
2. **Bed style.** Rooms now use single steel beds (`SM_Military_Bed_2`). The bunk version (`SM_Military_Bed`) is available for budget PG variants.
3. **Missing textures.** Approve the generation list in `07` (10 textures, mainly Indian textured exterior paint, Kota stone, vitrified tiles, granite and the PG signboard).
