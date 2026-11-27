# 14 — Continuous Open-World Streaming Interface & Distance Rings

- **Shared Interface Contract:** [`rendering_interface_schema.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityMasterArchitecture/rendering_interface_schema.json) (`v1.2.0`)
- **Two-Tile Runtime Pilot Spec:** [`build_two_tile_pilot_ue.py`](file:///D:/uegame/amityhorror/WorldCompiler/tricity/build_two_tile_pilot_ue.py) (`MT_m001_m001` + `MT_p000_m001`)
- **Ownership Boundary:** Antigravity publishes geographical tile ownership, collision-ready terrain/road meshes, and shared environmental materials; **Claude exclusively owns Unreal World Partition runtime grid cell sizes, loading ranges, HLOD layers, building LOD0–3 chains, and interior streaming** (`WorldCompiler/design/OpenWorldStreaming/`).

## 1. GTA-Style Representation Separation Across Distance Rings (Experimental Policy)

All distance thresholds below are **experimental baseline targets** subject to calibration against Claude's Phase 3A WP/HLOD profiling and our Two-Tile Streaming Pilot telemetry (`16_TWO_TILE_RUNTIME_VALIDATION.md`):

| Distance Ring | Terrain & Roads (Antigravity) | Vegetation & Props (Antigravity) | Architecture & Interiors (Claude) | Collision State |
|---|---|---|---|---|
| **Ring 0: `0 – 50 m`** (Near / Interactive) | Full `2.0 m` Landscape LOD0 + colliding `asphalt`/`kerb`/`pavement` TriMesh + full 2K PBR (`BaseColor` + `Normal` + `ORM`) | Full HISM shrubs/flowers/benches/lamps; trees non-colliding canopy (per M13 fix) | LOD0 architectural kit + active doorway portals & ground-floor interiors | **Full Chaos physics active** |
| **Ring 1: `50 – 200 m`** (Street / Mid-Near) | Landscape LOD0–1 + colliding road meshes + full HISM streetlamps | Shrubs fade out (`180–220 m`); full tree HISM canopy maintained | LOD1 facades (`78,910` pilot tris in Claude's Phase 3A kit) | **Pre-loaded ahead of `120 km/h` vehicle** |
| **Ring 2: `200 – 500 m`** (Block / Mid-Far) | Landscape LOD1–2 + simplified road ribbons; small markings culled | Small ground cover culled; avenue tree HISM maintained (`end_cull = 1500–2200 m`) | LOD2 simplified architectural volumes (`25,026` pilot tris) | Terrain + arterial roads ready; non-essential props uncollided |
| **Ring 3: `500 – 1,500 m`** (District Horizon) | Landscape LOD2–3 (`landscape.EnableGPUCulling=0` protects against LWC voiding) | Major tree clusters / forest silhouettes only | LOD3 / HLOD merged sector shells (`2,352` pilot tris) | Visual proxy only |
| **Ring 4: `1,500 – 5,000 m`** (Tricity Skyline & Foothills) | Coarse terrain / Shivalik hills backdrop | Culled (`0` small foliage draws) | Distant landmark silhouettes (Amity, Elante, CP67, Shivalik ridge) | Visual proxy only |

## 2. Collision-Ready-Before-Arrival Contract (`120 km/h` / `33.3 m/s`)

To prevent vehicle fall-through or collision pop-in when crossing macro-tile boundaries (`MT_m001_m001 ↔ MT_p000_m001` at `X = 0.0 m`):
1. **Bitwise Height Continuity:** Adjacent `1,008 m` macro-tiles share identical `uint16` border samples (`0` step error = `0.00 cm`) from the `128 m` compilation halo.
2. **Pre-Arrival Lead Distance:** At `120 km/h` (`33.3 m/s`), a `5-second` physics streaming safety margin requires colliding Landscape + road TriMeshes to be resident **`>= 167 m`** ahead of the vehicle (`>= 250 m` recommended predictive margin on HDD/NVMe streaming).
3. **Zero Dual-Surface Seam Snags:** Road tile meshes split cleanly on macro-tile/subtile ownership with `0.00 cm` junction seams (`road_grading_registry.json`), while `marking`, `footpath`, and `visual_skirt` layers remain strictly `NO_COLLISION`.

## 3. Texture Streaming & Mip Policy (Desktop RTX 4060 vs Future Android ES3.1)

- **Shared Linear Packing:** Packing `AO` (`R`), `Roughness` (`G`), and `Metallic` (`B`) into a single `TC_Masks` texture cuts PBR texture fetches from `5` to **`3` per desktop material** (`BaseColor` + `Normal` + `ORM`), and `M_Tricity_MobileSurface` drops to **`1` texture fetch** (`BaseColor` only + scalar Roughness/Metallic).
- **Resolution Tiering (Selective, Never Blind 4K):**
  - `2048 × 2048` (`BC7` / `BC5` desktop, capped `1024` via LOD bias on `AndroidLow`): Hero ground-level roads, kerbs, pavements, masonry, plaster, signage sheets.
  - `1024 × 1024` (`512` mobile): Secondary bark, hedge foliage, lake ripple normals.
  - `4096 × 4096`: **Forbidden by default** unless an explicit MaterialLab A/B test demonstrates visible improvement over `2048` within VRAM headroom (`<= 2.8 GB` desktop target).
- **Mip Continuity:** All Batch-1 textures verified at `64 × 64` reduced-mip preview (`Panel 7` of each QA sheet) to ensure zero high-frequency moiré or seam darkening when streaming mip levels in/out.
- **No Uncontrolled Static Switches:** All `9` master materials (`M_Tricity_*`) use runtime scalar/vector parameters and `MPC_TricityEnvironment` (including single-permutation 4-layer `M_Tricity_Landscape`), preventing runtime PSO/shader-compilation hitches (`0` shader-compile frames verified on Sukhna Realism).
