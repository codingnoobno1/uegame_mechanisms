# Phase M3.4 — Reference Road Quality Laboratory (`Tricity_RefRoadLab`)

**Project:** `D:\uegame\amityhorror` (Tricity Phase M3)  
**Engine:** Unreal Engine **5.3.2** (strictly locked; zero UE 5.4+ or `Scene_RoadsideConstruction` dependencies)  
**Hardware:** Intel Core i7-14700F | NVIDIA GeForce RTX 4060 (Driver 610.88) | 16 GB RAM | `1920×1080` D3D12  
**Isolated Lab Map:** `/Game/Tricity_UT/RoadLab/Maps/Tricity_RefRoadLab`  
**Generator & Builder:** [refkit_road_factory.py](file:///d:/uegame/amityhorror/WorldCompiler/refkit_road_factory.py) → [setup_ref_road_lab_ue.py](file:///d:/uegame/amityhorror/WorldCompiler/setup_ref_road_lab_ue.py)

---

## 1. Architectural Shift — From Modular Box Blocks to Continuous `RefKitSpec` Corridor Factory

To prevent rigid, stamped tile-block roads across Chandigarh, Mohali, and Panchkula, M3.4 introduces a schema-driven **`RefKitSpec` Reference Road Factory** that builds continuous chainage- and curvature-adaptive road sections directly from real OSM/V3 road alignments:

- **Continuous Road Geometry:** Swept cross-section surfaces (carriageway asphalt, paved concrete shoulders, raised black-and-white Chandigarh painted median kerbs, median cap, concrete slab footpaths, red-brick V8 cycle tracks, dashed/edge/stop/parking markings, Sukhna water edge) generated along curved spine chainage with independent visual (`NoCollision`) and physical (`BlockAll` `CTF_USE_COMPLEX_AS_SIMPLE`) meshes.
- **Deterministic Parametric Street-Furniture & Foliage Channels:** Serialized `UHierarchicalInstancedStaticMeshComponent` (`tricity.ue_hism_helper`) channels driven by chainage spacing, jitter, lateral anchor (`median_center`, `outer_shoulder`, `footpath_inner`, `outer_verge`, `kerb_gutter`), skip probability, and `RefKitSpec` asset tables.
- **Verified Local UE 5.3.2 Assets ONLY:** Uses exclusively verified UE 5.3.2 assets from `Tricity_UT/Environment`, `SukhnaLakeRealismAssets`, `Megascans`, `STF`, `PN_OpenWorldFoliage`, and `AutomotiveBridgeScene`. All `Scene_RoadsideConstruction` UE 5.4 packages (package version 1012 vs UE 5.3.2 version 1009) are explicitly excluded.

---

## 2. Four Priority Reference Road Kits Built & Verified Live

| RefKit ID | Corridor Role | Visual / Collision Meshes | Serialized HISM Props | Road Decals | Key Elements Verified Visually |
|---|---|---|---:|---:|---|
| **`RK05`** | PR-7 Airport Road (`RC03`) | `SM_RefKit_RK05_Visual` / `_Collision` | `177` | `30` | Gentle S-curve dual 3-lane carriageway, Chandigarh B&W raised median kerbs, double-arm streetlights, palm avenue, concrete shoulders, waist-high Jersey barriers (scaled `0.28` Z after visual audit caught `3.5 m` raw blocker height), Megascans weathered asphalt patch decals, wet monsoon specular reflections + puddle sheen. |
| **`RK01`** | Chandigarh V2 Boulevard (`RC04`) | `SM_RefKit_RK01_Visual` / `_Collision` | `161` | `19` | Divided 2×3-lane boulevard, B&W median kerb + central palm/shrub strip, concrete tile footpath, red-brick V8 cycle track, black-and-yellow pedestrian bollards, blue overhead directional signs, manhole cover decals, double-arm streetlights. |
| **`RK07`** | Chandigarh Chowk Roundabout (`RC16`) | `SM_RefKit_RK07_Visual` / `_Collision` | `33` | `8` | 4-arm circular carriageway with central landscaped palm/shrub island, concentric dashed circulating lanes, 4 signal masts, 4 directional approach signs, oil/wear decals. |
| **`RK10`** | Sukhna Lake Arrival Parking & Promenade (`RC08`/`RC12`) | `SM_RefKit_RK10_Visual` / `_Collision` | `52` | `2` | Angled parking bays with painted stalls, Sukhna map board, entrance monolith, lake promenade benches, heritage lake lamps, bollards, palm line, turquoise Sukhna water plane. |
| **Total** | **4 Priority Reference Kits** | **8 Static Meshes** | **`423`** | **`59`** | **12/12 1080p dry + active monsoon rain captures verified (`exit 0`).** |

---

## 3. Live RTX 4060 `1920×1080` D3D12 Runtime Measurements

Source: [RefRoadLab_M34/raw_results.json](file:///d:/uegame/amityhorror/Saved/TricityCaptures/RefRoadLab_M34/raw_results.json) (uncapped `r.VSync 0, t.MaxFPS 0`, `423` active HISM instances, `120–121` level actors).

| Captured View | Weather Mode | Avg FPS | Frame Avg / P99 (ms) | GPU Avg (ms) | Game Avg (ms) | Render Avg (ms) | Draw Calls Avg | VRAM Used (MB) |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| `rk05_driver_eye_dry` | `ClearSummerDay` | `286.66` | `3.49 / 5.76` | `3.05` | `1.85` | `2.78` | `166.5` | `761.9` |
| `rk05_aerial_overview_dry` | `ClearSummerDay` | `275.27` | `3.64 / 5.83` | `3.08` | `1.83` | `3.21` | `176.4` | `761.9` |
| `rk05_driver_eye_wet_monsoon` | `ActiveMonsoonRain` | `278.20` | `3.60 / 5.42` | `3.19` | `1.78` | `2.84` | `166.5` | `825.9` |
| `rk01_driver_eye_dry` | `ClearSummerDay` | `290.41` | `3.44 / 5.33` | `2.99` | `1.71` | `2.70` | `174.4` | `826.3` |
| `rk01_aerial_overview_dry` | `ClearSummerDay` | `292.09` | `3.42 / 5.20` | `3.00` | `1.85` | `2.86` | `138.8` | `826.3` |
| `rk01_driver_eye_wet_monsoon` | `ActiveMonsoonRain` | `281.80` | `3.55 / 5.64` | `3.14` | `1.84` | `2.76` | `181.4` | `826.3` |
| `rk07_approach_eye_dry` | `ClearSummerDay` | `290.86` | `3.44 / 4.97` | `2.93` | `1.96` | `2.79` | `103.5` | `826.3` |
| `rk07_aerial_overview_dry` | `ClearSummerDay` | `292.78` | `3.41 / 5.33` | `2.95` | `1.85` | `3.06` | `119.4` | `826.9` |
| `rk07_approach_eye_wet_monsoon` | `ActiveMonsoonRain` | `284.31` | `3.52 / 5.45` | `3.10` | `1.85` | `2.86` | `109.5` | `826.7` |
| `rk10_arrival_eye_dry` | `ClearSummerDay` | `273.29` | `3.66 / 5.45` | `3.21` | `1.93` | `3.03` | `89.5` | `826.9` |
| `rk10_aerial_overview_dry` | `ClearSummerDay` | `272.14` | `3.67 / 5.49` | `3.23` | `1.83` | `3.11` | `88.8` | `826.9` |
| `rk10_arrival_eye_wet_monsoon` | `ActiveMonsoonRain` | `262.38` | `3.81 / 5.90` | `3.28` | `2.15` | `3.11` | `92.5` | `827.3` |

**Key Performance Findings:**
- Active monsoon rain + dynamic wet-road specular puddles adds only **`+0.07 to +0.15 ms` GPU** (`~8–11 FPS` delta at `262–284 FPS`), keeping `Tricity_RefRoadLab` more than **4× above the 60 FPS target**.
- Serialized HISM instancing holds draw calls under **`183` max** across all `423` street-furniture and foliage props.

---

## 4. Honest Visual Quality Audit (No Premature Commercial Sign-Off)

Visual inspection of all 12 captured screenshots ([Saved/TricityCaptures/RefRoadLab_M34/shots/](file:///d:/uegame/amityhorror/Saved/TricityCaptures/RefRoadLab_M34/shots/)) confirms the **structural grammar and performance pipeline are working cleanly**, while **commercial AAA visual quality is NOT yet declared** for the following concrete reasons:

1. **Stylized Local Foliage & Shrubs:** Median `SM_Realism_Bougainvillea` and palm meshes from `SukhnaLakeRealismAssets` read as low-poly placeholder foliage up close; replacing them with Megascans/SpeedTree Indian bougainvillea, gulmohar, amaltas, and neem assets (1-line path swap in `VERIFIED_ASSETS_UE53` inside `refkit_road_factory.py`) is required before final commercial sign-off.
2. **Asphalt Macro-Variation & Tire-Track Layering:** While dry aggregate grain and monsoon wet specular puddles read strongly, longer corridor straightaways still benefit from multi-scale world-aligned tar seams, oil streaks, curb dust gradients, and painted zebra crossings/arrow markings at roundabouts.
3. **Barrier Asset Specialization:** Scaling `SM_straightRoadBlocker` to `0.28` Z fixed the `3.5 m` wall bug caught during inspection, but a dedicated sloped New Jersey concrete crash barrier mesh + reflective chevron bollards will further elevate PR-7 Airport Road realism.
4. **Evidence Links:**
   - [view_00_rk05_driver_eye_dry.png](file:///d:/uegame/amityhorror/Saved/TricityCaptures/RefRoadLab_M34/shots/view_00_rk05_driver_eye_dry.png) & [view_02_rk05_driver_eye_wet_monsoon.png](file:///d:/uegame/amityhorror/Saved/TricityCaptures/RefRoadLab_M34/shots/view_02_rk05_driver_eye_wet_monsoon.png)
   - [view_03_rk01_driver_eye_dry.png](file:///d:/uegame/amityhorror/Saved/TricityCaptures/RefRoadLab_M34/shots/view_03_rk01_driver_eye_dry.png) & [view_05_rk01_driver_eye_wet_monsoon.png](file:///d:/uegame/amityhorror/Saved/TricityCaptures/RefRoadLab_M34/shots/view_05_rk01_driver_eye_wet_monsoon.png)
   - [view_07_rk07_aerial_overview_dry.png](file:///d:/uegame/amityhorror/Saved/TricityCaptures/RefRoadLab_M34/shots/view_07_rk07_aerial_overview_dry.png) & [view_09_rk10_arrival_eye_dry.png](file:///d:/uegame/amityhorror/Saved/TricityCaptures/RefRoadLab_M34/shots/view_09_rk10_arrival_eye_dry.png)
   - Build manifest: [m34_refkit_lab_ue_build_report.json](file:///d:/uegame/amityhorror/WorldCompiler/design/RoadArchitecture/M3_Delivery/data/m34_refkit_lab_ue_build_report.json)
