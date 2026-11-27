# Sukhna Lake Level 2 — Geographical Realism & Environment Production

**Status:** **COMPLETE & ACCEPTED (15/15 Regression PASS · 13/13 Baseline Files Intact · 160.9 FPS Uncapped / 60.0 FPS Capped @ 1080p)**  
**Isolated UE 5.3.2 Map:** `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism`  
**Isolated UE Assets:** `/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/`  
**Isolated Compiled Data:** [chandigarh_sukhna_realism/](file:///D:/uegame/amityhorror/WorldCompiler/WorldData/Compiled/chandigarh_sukhna_realism)  
**Protected Baseline (Untouched):** `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab` (`13/13` SHA-256 verified)

---

## Documentation & Evidence Index

| Document | Contents |
| :--- | :--- |
| [01_LANDMARK_REGISTRY_AND_ASSETS.md](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/01_LANDMARK_REGISTRY_AND_ASSETS.md) | Baseline protection contract, 3 reference photo mapping, verified 18-landmark registry (`EPSG:32643`, `299.593 m` datum), UE 5.3.2 asset audit & custom procedural gap resolution |
| [02_VEGETATION_STREET_LANDMARK_PRODUCTION.md](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/02_VEGETATION_STREET_LANDMARK_PRODUCTION.md) | 10-zone deterministic vegetation engine (`42,848` inst), Chandigarh street-dressing factory (`4,173` compiled / `3,861` active props), single-permutation Landscape & PBR materials, 8 multi-material landmarks, 6 weather profiles & localized audio |
| [03_BENCHMARKS_REGRESSION_AND_ACCEPTANCE.md](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/03_BENCHMARKS_REGRESSION_AND_ACCEPTANCE.md) | Controlled Stage A–F 1080p benchmarks (capped & uncapped, Low/Med/High density, screenshot-overhead separated), Landscape shader & package delta, GPU culling cost (`0` vs `1`), 15-scenario regression table & 13/13 SHA-256 check |

## Visual Evidence Plates

- [plate01_reference_vs_stabilized_vs_realism.png](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/plate01_reference_vs_stabilized_vs_realism.png) — 3×3 Side-by-Side: **Real Sukhna Reference Photos 1–3** vs **Stabilized Baseline** vs **Level 2 Realism**
- [plate02_landmarks_and_pilot_views.png](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/plate02_landmarks_and_pilot_views.png) — Chef Lakeview Complex, Boating Jetties & Pedal Boats, Le Corbusier Lake Club, Garden of Silence, Aerial 300×300m Pilot Overview & Top-Down Map
- [plate03_6_weather_and_lighting_profiles.png](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/plate03_6_weather_and_lighting_profiles.png) — Morning, Afternoon, Soft Dusty-Gold Sunset, Winter Mist, Monsoon Rain & Night (Emissive Y-Streetlights)
- [plate04_ab_stages_and_gpucull_benchmarks.png](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/plate04_ab_stages_and_gpucull_benchmarks.png) — Stage A → F Progressive Benchmarks, Vegetation Density Tiers & GPU Landscape Culling Workaround Cost
- [plate05_regression_minimap_and_driving.png](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/plate05_regression_minimap_and_driving.png) — 15-Scenario Driving, Kerb, Roundabout, Monsoon, 120 km/h, Walking & Minimap Regression Proof
- [map01_topdown_placement_and_pilot.png](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/map01_topdown_placement_and_pilot.png) & [map02_vegetation_density_heatmap.png](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/map02_vegetation_density_heatmap.png) — Top-down placement & 10-zone vegetation density diagnostic maps

## Reproducible Pipeline Scripts & Data

- Offline Realism Compiler: [compile_sukhna_realism.py](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/scripts/compile_sukhna_realism.py)
- Custom Civic & PBR Texture Generator: [generate_sukhna_realism_textures.py](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/scripts/generate_sukhna_realism_textures.py)
- UE 5.3.2 Isolated Map & Asset Builder: [setup_sukhna_realism.py](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/scripts/setup_sukhna_realism.py)
- 1080p Standalone A–F, Views, Regression & Integrity Suite: [run_sukhna_realism_validation.py](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/scripts/run_sukhna_realism_validation.py)
- Evidence Plate Composer: [build_sukhna_realism_plates.py](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/scripts/build_sukhna_realism_plates.py)
- Verified JSON Telemetry: [landmark_registry.json](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/landmark_registry.json), [ab_and_gpucull_benchmarks.json](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/ab_and_gpucull_benchmarks.json), [ue_sukhna_realism_build_report.json](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/ue_sukhna_realism_build_report.json), [post_realism_integrity_check.json](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/data/post_realism_integrity_check.json)

---

> **Milestone Gate:** Validation is complete on the isolated `300 × 300 m` Main Entrance Pilot and 4 km × 4 km Sukhna basin. Production is **paused cleanly here** awaiting explicit approval before expanding to the 365 km² Tricity Master World.
