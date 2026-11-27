# 08 · Sukhna Lake Read-Only Verification & Global Lattice Integration Audit

**Audited Map (Untouched):** `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake` (`45,054,425` bytes)  
**Source Artifacts Verified:** [sukhna_summary.json](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled/chandigarh_sukhna/sukhna_summary.json), [ue_sukhna_build_report.json](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled/chandigarh_sukhna/ue_sukhna_build_report.json), [sukhna_drive_summary.json](file:///d:/uegame/amityhorror/Saved/TricityCaptures/SukhnaLakeDrive/sukhna_drive_summary.json), [gpu_capture_diagnostics.json](file:///d:/uegame/amityhorror/Saved/TricityCaptures/SukhnaLakeViews/gpu_capture_diagnostics.json), `Saved/TricityCaptures/SukhnaLakeDrive/drive_test.log`  
**Status:** Read-only audit complete — **existing `Tricity_SukhnaLake.umap` was NOT modified.**

---

## 1. Independent Verification of Reported Sukhna Lake Metrics

| Metric | Reported Value | Verified Source Value | Status |
|---|---|---|---|
| **Spatial Extent** | `4,032 × 4,032 m` | `X ∈ [5,700.0 .. 9,732.0] m`, `Y ∈ [9,600.0 .. 13,632.0] m` (`2,017 × 2,017` verts @ `2.0 m/quad`, `16 × 16` components) | **VERIFIED** |
| **Buildings** | `262` | `262` buildings (`262` with foundations) — spawned as `262` greybox `Cube` actors + `262` `Cube` plinths (`524` actors total in `setup_sukhna_lake.py` lines 767–793) | **VERIFIED (Greybox Cubes)** |
| **Vegetation Instances** | `20,413` | `20,413` HISM instances across `8` species & `981` tiles (`0` water violations, `0` exclusion violations) | **VERIFIED** |
| **Props** | `1,001` | `1,001` HISM instances (`561` railings, `96` lamps, `73` benches, `48` trashcans, `220` rocks/boulders, `3` fountains) across `67` tiles | **VERIFIED** |
| **Road Junctions & Network** | `746` junctions | `799` roads, `4,393` segments, `746` junctions, `2,676` lanes, `5,001` lane connections, `max_junction_seam_m = 0.0` | **VERIFIED** |
| **Water Geometry & Bathymetry** | `1.36 km²` lake | `1,360,464 m²` open water (`113` lake tiles + `40` siltation tiles), surface `Z = 52.91 m` local (`352.50 m` EGM2008), synthetic bed down to `48.016 m` (`4.894 m` max / `2.4 m` mean depth), `4` islets (`7,328 m²`, Shoe Island `+2.572 m` above water) | **VERIFIED (Synthetic Depth)** |
| **Terrain Geometry & Collision** | Shivalik DEM | `Z ∈ [38.86, 160.81] m` local, `200/200` asphalt trace hits (`0` landscape poke-throughs, max error `6.19 cm`), `80/80` lakebed hits, `50/50` promenade hits, `max_active_layers_per_vertex = 4` | **VERIFIED** |
| **Water Shaders** | SLW + Watermills | `gpu_capture_diagnostics.json` confirms compiled DX12 SM6 shaders (`M_SukhnaLake_SLW`: `142 VS / 864 PS`, `MI_SukhnaLake_Watermills`: `479 VS / 565 PS`, `MI_SukhnaLake_Mobile`: `182 VS / 343 PS`). *(Note: `ue_sukhna_build_report.json` logged `0/0` because stats were queried prior to GPU render capture.)* | **VERIFIED** |
| **Visual Screenshot Audit** | `6` GPU views | Inspected [01_complex_shivalik_panorama.png](file:///d:/uegame/amityhorror/Saved/TricityCaptures/SukhnaLakeViews/01_complex_shivalik_panorama.png) & [06_topdown_sukhna_basin.png](file:///d:/uegame/amityhorror/Saved/TricityCaptures/SukhnaLakeViews/06_topdown_sukhna_basin.png): lake outline, Shoe Island, embankment bund, Sarovar Path lane markings, Shivalik foothills, and water shading match OSM/DEM geography cleanly; buildings are currently greybox boxes. | **VERIFIED** |

---

## 2. Benchmark Forensics — Why "~58 FPS" Does NOT Apply to `Tricity_Master_WP`

Inspecting `Saved/TricityCaptures/SukhnaLakeDrive/drive_test.log` and `sukhna_drive_summary.json` reveals the **exact benchmark conditions** — proving why these numbers CANNOT be extrapolated to a full Tricity Master World:

| Benchmark Parameter | Verified Value from `drive_test.log` | Implication for Master World |
|---|---|---|
| **Execution Mode** | `UnrealEditor.exe ... /Game/Tricity_UT/Simulation/Tricity_SukhnaLake -game` (**standalone `-game` process**, NOT PIE and NOT packaged Shipping) | Includes editor-runtime overhead & shader compile stalls |
| **Resolution** | **`1280 × 720` Windowed** (`-ResX=1280 -ResY=720 -Windowed`) | **Only 44.4% the pixel count of 1080p** (`0.92 MP` vs `2.07 MP`) |
| **Hardware** | Windows 11 (25H2), **Intel Core i7-14700F (20 cores)**, **16 GB RAM**, **NVIDIA GeForce RTX 4060 (7,957 MB VRAM)**, DX12 | Desktop mid-range RTX GPU; does NOT validate Android/mobile |
| **Graphics Profile** | **`WindowsMedium`** (`fps_cap = 60`, `BP_TricityLabGameMode_C`) | Medium scalability, not High/Epic |
| **`SK1_sarovar_path_sunny`** | **Avg `40.81 fps`**, `p95 = 57.86 ms`, `p99 = 129.56 ms`, `max = 555.7 ms`, **`110` hitches > 33 ms**, `804` shader-compile frames | **NOT 58 FPS!** Heavy cold-start shader/streaming hitches |
| **`SK2_lakefront_monsoon_rain`** | Avg `58.18 fps`, `p95 = 16.67 ms`, `p99 = 41.63 ms`, `985k` tris, `783` draw calls, `2,631 MB` VRAM | Isolated 4×4 km lakefront with only `262` greybox cubes |
| **`SK3_golden_hour_lake_approach`** | Avg `58.79 fps`, `p95 = 16.67 ms`, `p99 = 16.70 ms`, `874k` tris, `928` draw calls, `2,630 MB` VRAM | Zero Sector 82A / Chandigarh urban density, zero interiors |

**Hand-off to Claude:** Full-world 1080p & Android performance budgets, shader PSO pre-caching, LOD/HLOD transitions, and streaming cell tuning belong strictly to **Claude (`OpenWorldStreaming`)**.

---

## 3. Exact Geographical Changes Required to Conform Sukhna to the Global Lattice

To integrate `chandigarh_sukhna` into the unified `Tricity_Master_WP` without modifying the existing isolated `Tricity_SukhnaLake.umap` regression map:
1. **Re-Snap Bounds to the `1,008 m` Global Lattice:**
   - Current off-lattice bounds: `X ∈ [5,700 .. 9,732] m`, `Y ∈ [9,600 .. 13,632] m` (`5700 / 252 = 22.619`, `9600 / 252 = 38.095` — misaligned by `96 m` / `24 m`).
   - **Recommended Snapped Lattice Box:** `X ∈ [5,040 .. 10,080] m`, `Y ∈ [9,072 .. 14,112] m` (`5 × 5 = 25` macro-tiles: `MT_p005_p009` through `MT_p009_p013`, `5,040 × 5,040 m`), which cleanly captures the entire Sukhna Lake basin **plus Rock Garden and Sector 1 edge** with zero partial components!
2. **Extract Perimeter OSM Edge Bands:** Acquire cached OSM tiles for the narrow perimeter expansion strips (`X ∈ [5,040..5,700]`, `Y ∈ [9,072..9,600]`, `X ∈ [9,732..10,080]`, `Y ∈ [13,632..14,112]`) + `128 m` halo so roads and buildings stitch seamlessly into `corridor_amity_to_sukhna` and Panchkula.
3. **Run Shared-Halo Terrain & Hydrology Carving:** Compile the `25` macro-tiles using the unified `128 m` halo pipeline (`04_TERRAIN_DATUM_AND_SEAMS.md`) so the `Z = 52.91 m` water datum and Shivalik slopes match adjacent tiles to `0` `uint16` steps.
4. **Upgrade 262 Cube Buildings & Tag All Actors:** Replace per-actor `Cube` + plinth spawns with M1 exact polygon extrusions (or Claude-assigned archetypes) and apply mandatory `region:chandigarh_sukhna` + `tile:MT_*` ownership tags via `sync_tricity_master.py`.
