# Tasks 2 & 3 — Terrain, Road Corridor Grading, Building Foundation & Vegetation Stabilization

**Stabilized Isolated Compiled Data:** `WorldCompiler/WorldData/Compiled/chandigarh_sukhna_stab/`  
**Stabilized Isolated UE 5.3.2 Map:** `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab`  
**Stabilized Isolated Assets:** `/Game/Tricity_UT/Simulation/SukhnaLakeStabAssets/`  
**Compiler & Builder Scripts:**
- [compile_sukhna_stab.py](file:///d:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/scripts/compile_sukhna_stab.py)
- [setup_sukhna_stab.py](file:///d:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/scripts/setup_sukhna_stab.py)
- [polish_sukhna_stab_lod_and_props.py](file:///d:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/scripts/polish_sukhna_stab_lod_and_props.py)
- [test_sukhna_stabilization.py](file:///d:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/scripts/test_sukhna_stabilization.py)

---

## 1. Task 2 — Terrain, Water, Building Foundation & Vegetation Corrections

1. **Global Tricity Datum & Preserved Topography:**
   - Uses the approved Tricity vertical datum (`EPSG:32643`, `ORIGIN_ELEV_EGM2008_M = 299.593 m`, `ZScale = 200.0`, `1.5625 cm` height step, `2017 × 2017` @ `2.0 m` quad spacing = `4,032 × 4,032 m`).
   - Full Shivalik foothills topography (`z_min = 38.86 m` to `z_max = 160.81 m`) and Sukhna Lake bathymetry (`mean = 2.40 m`, `max = 4.90 m`, `4` protected islets) are preserved — **the region is NOT flattened**.
2. **Elimination of Runtime Landscape Invisibility & Shader Hitching:**
   - **Permanent UE 5.3.2 `LandscapeCulling` LWC Fix:** Disabled UE 5.3's buggy GPU Landscape Culling compute pass (`landscape.SupportGPUCulling=0` & `landscape.EnableGPUCulling=0` in [DefaultEngine.ini](file:///d:/uegame/amityhorror/Config/DefaultEngine.ini) `[SystemSettings]`, plus runtime `ECVF_SetByCode` enforcement in [AmityGraphicsSettings.cpp](file:///d:/uegame/amityhorror/Source/amityhorror/AmityGraphicsSettings.cpp) and [TricityEnvironmentSubsystem.cpp](file:///d:/uegame/amityhorror/Source/amityhorror/TricityEnvironmentSubsystem.cpp)), eliminating the Large World Coordinates tile-origin sign bug (`LandscapeCulling.cpp:682-689` + `LandscapeCulling.usf:72`) that frustum-culled near-camera LOD 0 Landscape components on `WindowsMedium`, `Low`, and `AndroidLow` presets (`32.42% → 0.02%` blue-void pixels).
   - Built isolated 4-layer single-permutation Landscape material `M_SukhnaLandscape_Stab` (`VS=131`, `PS=237`, `3` base samplers + Shared:Wrap 4-layer albedo/normal + live `MPC_TricityEnvironment` `RoadWetness`).
   - All `256` Landscape components register the exact same 4 canonical layers (`Grass`, `Soil`, `UrbanGround`, `RockShore`) → **`1` single `LandscapeMaterialInstanceConstant` permutation** (down from `15–23+` permutations / `3,984` shaders!) and **`bEnableEditLayers = False`** on the runtime Landscape.
   - Eliminates both the standalone `-game` blue-grey/white-grey fog void (`0` shader-compile frames, `0` culled LOD 0 tiles) AND the rectangular Landscape component texture seam seen in `TestB_water_off_V3`.
3. **Water Boundary & Shoreline Stabilization:**
   - Tightened lake mesh tuck to `1` pixel (`2.0 m`) strictly beneath engineered/natural shorelines (`0` water triangles visually flooding dry land `> 2 cm`).
   - Smoothed the Main Complex shoreline collar so dry terrain stays cleanly above `Z = 52.91 m` without `56°` shoreline cliffs.
4. **Post-Road Building Foundations & Exact Concave Polygon Extrusion:**
   - Corrected pipeline order: **Road Corridor Grading runs FIRST (`Pass 2A`)**, followed by **Building Foundation Grading (`Pass 2B`)** strictly protecting `road_surface_mask` and `water_mask`.
   - Recomputed every building's `z_floor_m` (`max_corner_z + 0.18 m`) and `z_plinth_bottom_m` (`min_corner_z - 0.85 m`) **after** `uint16` quantization across all polygon vertices, edge midpoints, and centroid → **`0` buried ground floors** (down from `114`!) and **`0` floating plinths**.
   - Replaced raw OBB Cube actors (`524` actors) with **ear-clipped exact concave polygon extrusions** merged into `71` `512 m` macro-tile StaticMeshes (`building_wall`, `building_roof`, `building_plinth` with clean concrete material `MI_Stab_bld_plinth`) → eliminates the Main Complex OBB overhang over roads (`+517.8 cm` centerline hit → **`0` overhangs**) and trees inside building roofs (`TestA_baseline_V3` → `AfterStab_Lit_V3`).
5. **Deterministic Grounded Vegetation & HISM Material Hygiene:**
   - Tightened slope caps (`≤ 18.0°` trees, `≤ 22.0°` shrubs), grounded tree trunks to `min(z_center, 4-corner 1.2 m ring) - sink_z`, and enforced full exclusions across roads + shoulders, promenade (`±12 m`), dam (`±14 m`), parking, buildings, and water (`0` floating instances, `0` in water across `21,254` instances).
   - Overrode unflagged third-party HISM prop materials with `M_Stab_SimplePBR` instances (`bUsedWithInstancedStaticMeshes = True`), eliminating all startup HISM fallback shader warnings.

---

## 2. Task 3 — Road Corridor Grading & Collision Stabilization Pipeline

1. **Bare-Earth Urban Road Reference (`build_road_ref_dem`):**
   - Applies a `20 m` Gaussian bare-earth filter strictly to road-reference sampling in gentle urban zones (`slope < 8°`), blending smoothly back to raw DEM on steep natural hills (`> 16°`) and engineered shorelines — removing `+3–6 m` Copernicus GLO-30 tree/roof DSM artifacts without flattening natural hills.
2. **Coupled Divided Carriageways, Planar Roundabouts & Strict Grade Enforcement:**
   - Added spatial-hash lateral coupling between road nodes within `18 m` (enforcing `≤ 2.5%` cross-slope across divided Chandigarh boulevards, eliminating the `2.95 m` twin-carriageway cliff!) + roundabout cluster flattening (`≤ 2.0%` tilt) + 250-pass exact pairwise edge projection + curvature smoothing.
   - **Result:** All `11,139` arterial road segments strictly satisfy **`max_grade = 6.85%`** (`p95 = 5.96%`, `p99 = 6.03%`); network-wide `p99.9` across all `43,715` segments is **`8.29%`**; abrupt grade kinks `> 5%` dropped from **`253` → `2`**!
3. **Full-Width Road-to-Terrain Grading & Exact Zero-Poke-Through Guard:**
   - Grades the **entire cross-section** (`asphalt` + `kerb` + `pavement` + `verge` + `10 m` cosine batter) using smooth weighted blending across overlapping corridors (`-11 cm` under asphalt tapering smoothly up to `-3 cm` / `+1 cm` at the verge).
   - Enforces a strict mathematical `2 × 2` bilinear DEM footprint ceiling (`<= z_asphalt - 0.065 m`) under every single asphalt & junction triangle vertex → **`0` asphalt poke-through vertices** (`min clearance = +5.72 cm`, down from `1,012` buried vertices / `-73.78 cm`!).
4. **Drivable Beveled Mountable Kerbs & Zero Overlapping Edge Collision Cliffs:**
   - Spatial-index overlap filter suppresses kerbs/pavements wherever they would clash with a neighboring carriageway (`AfterStab_Lit_V1` eliminates the Sarovar Path median wedge completely!).
   - Replaces sheer `+15 cm` vertical rigid kerb walls with a **smooth `11.3°` beveled mountable kerb (`+7 cm` rise over `35 cm`)** with `2.5 m` cosine end-tapers (zero vertical end cliffs!).
   - Strict non-overlapping collision policy: `asphalt`, `bridge_deck`, `kerb`, `pavement` have clean Complex-as-Simple collision; `visual_skirt`, `marking`, and `footpath` are strictly **`NO_COLLISION`** (eliminating vertical road-edge collision barriers and dual-surface snags).

---

## 3. Before vs After Quantitative Geometry & UE5 Raycast Validation

| Metric | Baseline (`Tricity_SukhnaLake`) | Stabilized (`Tricity_SukhnaLake_Stab`) | Status |
|---|---|---|---|
| **Unique Landscape Shader Combos** | `15` (`23+` missing SM6 MICs, `3,984` shaders) | **`1`** (`4` uniform layers, `EditLayers=False`) | **FIXED** |
| **Water Triangles Flooding Dry Land (`>2 cm`)** | `0` | **`0`** | **PASS** |
| **Arterial Max Longitudinal Grade** | `22.6–289.3%` (`2,337` segs `>8%`) | **`6.85%`** (`p99 = 6.03%`) | **FIXED** |
| **Abrupt Road Grade Kinks (`>5%`)** | `253` | **`2`** (99.2% reduction) | **FIXED** |
| **Asphalt Vertices Buried Below Terrain** | `1,012` (`min = -73.78 cm`) | **`0`** (`min = +5.72 cm`) | **FIXED** |
| **Buildings with Buried Ground Floors** | `114 / 262` (up to `272.7 cm` buried) | **`0 / 260`** | **FIXED** |
| **Buildings with Floating Plinths** | `0 / 262` (but `224` shifted `>15 cm`) | **`0 / 260`** (computed post-road & post-u16) | **FIXED** |
| **UE5 Landscape Collision vs `u16` Max Error** | `0.08 cm` (`239/239`) | **`0.08 cm`** (`240/240`, `0` misses) | **PASS** |
| **UE5 Raycast Road Centre Max Error** | **`+517.8 cm`** (OBB building overhanging road!) | **`3.88 cm`** (`p95 = 1.02 cm`, `0` overhangs, `0` LS pokes) | **FIXED** |
| **UE5 Raycast Road Edge Step (`p95` / `+` direction)** | `+15.0 cm` sheer vertical kerb cliffs (`min -31.4 cm`) | **`+2.93 cm`** (`p50 = -0.02 cm`, smooth `+7 cm` bevel) | **FIXED** |
| **UE5 Raycast Shoulder (`+2.5 m`) Step (`p05..p95`)** | `-19.35 cm .. +7.66 cm` (`min -74.6 cm`) | **`-10.71 cm .. +2.28 cm`** | **FIXED** |
| **Total Level Actors** | `957` (`524` building/plinth Cube actors) | **`539`** (`71` exact concave macro-tile building meshes) | **OPTIMIZED** |
| **Vegetation Floating / In Water** | `0` / `0` (but roof trees & `26°` slopes) | **`0` / `0`** (`21,254` instances, `≤ 18°` tree slopes) | **FIXED** |
