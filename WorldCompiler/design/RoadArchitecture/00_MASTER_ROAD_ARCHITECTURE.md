# 00 — Tricity Phase 4B: Master Road Architecture

**Project:** `D:/uegame/amityhorror` · **Engine:** Unreal Engine 5.3.2 · **Mode:** Read-Only Research & Architecture Plan  
**World Footprint:** `360` Canonical `1,008 m` Macro-Tiles (`365.78 km²`, extensible to `~400 km²` only where geography warrants) covering Chandigarh, Mohali, Panchkula, Sukhna Lake, and Shivalik Foothills  
**Owner:** Antigravity (Roads, Highways, Junctions, Signals, Terrain Interfaces, Roadside Infrastructure, Vegetation, Streaming, Traffic) · **Co-Owner:** Claude Phase 4A (`EvolvableOpenWorld` Buildings, Footprints, Interiors)

---

## 1. Executive Objective

Phase 4B upgrades Tricity's road pipeline from a region-by-region flat/3D ribbon compiler into a **Geographically Intelligent Road Factory** capable of scaling across `~366–400 km²` at **60 FPS** (`<= 0.5 ms` road GPU, `<= 250` road draw calls, `<= 80 MB` road memory per Claude Phase 4A budget) while supporting **daily incremental upgrades of individual road segments, junctions, and streetscapes without rebuilding the world**.

This plan preserves 100% of the working geographical compiler (`tricity/geo.py`, `WorldFrame`, Copernicus GLO-30 DEM, stabilized road solver `compile_sukhna_stab.py`, `MPC_TricityEnvironment` wetness shader, Chaos Vehicles, and Claude Phase 4A interface contracts) while resolving the six concrete bottlenecks found in our read-only audit.

---

## 2. Architecture Overview

```mermaid
flowchart TD
    OSM["OSM Extracts + Overture Footprints + Copernicus GLO-30 DEM"] --> CLS["R4 Functional Road Classifier (16 Classes, 7V/V8 + Regional Context)"]
    CLS --> SG["R3 Chandigarh Sector Grammar + R12 Roadside View Rules"]
    CLS --> CS["R6 Modular Metric Cross-Sections & C1 Transitions"]
    SG --> SOLV["R7 Stabilized 3D Road & Bridge Profile Solver (<=6% Art, <=2.5% Cross-Slope)"]
    CS --> SOLV
    SOLV --> JUNC["R10 Junction & Roundabout Factory (LHT Clockwise, Exact Curb Arcs)"]
    SOLV --> MESH["252 m TerrainGrid Road Chunks (Chaos TriMesh Collision + RLOD0-RLOD4)"]
    JUNC --> SIG["R11 Single-Controller Traffic Signals & Data-Driven Sector Boards"]
    MESH --> HISM["R8/R9/R14 HISM Streetscape & Weather-Aware PBR Materials"]
    SOLV --> ZG["R17/R18 ZoneGraph + Lanes3D + Ped/Cycle/Parking Networks"]
    MESH --> STR["R16 Predictive Collision-First Streaming & R20 Chainage Upgrade Units"]
    MESH -.-> CLAUDE["R13/R25 Claude Phase 4A Building & Market Integration Contract"]
```

---

## 3. Six Evidence-Backed Findings Driving This Design

1. **Raw OSM Tags Cannot Drive Urban Classification (`05_ROAD_CLASSIFICATION_REGISTRY.md`):** Across `3,630` audited Tricity OSM ways, **`100%`** of ways in `mohali_82a_amity` (`401/401`) and `chandigarh_sukhna_stab` (`799/799`) lack explicit `width=` tags, and **`99.5%` / `96.6%`** lack `lanes=` tags. Worse, Chandigarh's flagship V2 ceremonial boulevards (**Madhya Marg, Jan Marg, Uttar Marg**) carry the exact same `highway=secondary` OSM tag as V3 sector-boundary roads (**Sarovar Path, Chandi Path, Udyog Path**). Functional named-corridor + regional context classification is mandatory.
2. **Stabilized Solver Fragmentation & Missing Bridges (`01_EXISTING_ROAD_SYSTEM_AUDIT.md`):** Production road stabilization (`build_road_ref_dem`, lateral coupling, beveled `+7 cm` Chaos kerbs, spatial overlap filter) lives inside `design/SukhnaStabilization/scripts/compile_sukhna_stab.py` and currently hardcodes `bridges = []` — dropping `roads_3d.py`'s bridge/flyover support needed across the `17.31 km` Amity → Sukhna corridor (`Purv Marg`, `Tribune Chowk`, `N-Choe`, `Sukhna Choe`).
3. **Actor Explosion & Chunk Granularity (`08_SPLINE_GEOMETRY_ARCHITECTURE.md`, `16_ROAD_LOD_HLOD_SYSTEM.md`):** Legacy `Tricity_Master` spawned **`625`** 128 m road meshes + **`1,400`** per-lane `USplineComponent` actors (`2,025` road actors for `4 km²`), driving `2,311–2,491` draw calls and `35–45 ms` `UWorld::AddToWorld` spikes. Aligning road StaticMesh chunks to the **`252 m` UE Landscape component / `TerrainGrid` quantum** and storing lanes as data (`ZoneGraph` / `lanes_3d`) cuts actor overhead by `>95%`.
4. **Non-Uniform Real Roundabouts (`11_JUNCTION_ROUNDABOUT_FACTORY.md`):** Empirical measurement of **`268` real OSM roundabouts** in the audited Tricity data shows radii spanning **`<10 m` to `45.2 m`** (`osm_way_375252539` on PR-7 Airport Rd). Every roundabout must synthesize from actual OSM ring geometry and class rules, never a fixed prefab radius.
5. **Road-vs-Building Conflict Root Cause (`14_MARKET_AND_BUILDING_INTEGRATION.md`, `24_CLAUDE_INTERFACE_HANDOFF.md`):** **`100%`** of the `134` Sector 82A road-vs-building overlaps occur on estimated class-default widths (`0` on surveyed widths), and `7` of `47` `road_width_review` flags come purely from `roads_v2`'s blanket `+1.0 m` junction fan over-expansion. Calibrated narrow-lane widths (`4.2–5.5 m`) + exact chamfered curb fillet arcs unblock Claude's Southern Pilot (`6 + 3` buildings including `ovt_e42b9650`).
6. **Stock UE 5.3.2 Compatibility Reality (`09_ROAD_ASSET_LIBRARY.md`, `18_TRAFFIC_SIMULATION.md`):** `ZoneGraph`, `MassEntity`, `MassAI`, `MassCrowd`, and `PCG` are present in stock UE 5.3.2, whereas **`MassTraffic` is NOT shipped in stock UE 5.3.2** (City Sample plugin only). Meanwhile `Content/Scene_RoadsideConstruction` (`458` assets) is UE 5.4+ (`UE5_v1012`) and strictly excluded.

---

## 4. Deliverables Index

- **Reports (`00`–`25`):** `00_MASTER_ROAD_ARCHITECTURE.md` through `25_IMPLEMENTATION_APPROVAL_GATE.md` in `WorldCompiler/design/RoadArchitecture/`.
- **16 Machine-Readable Registries:** `road_classification_registry.json`, `sector_grammar_registry.json`, `road_cross_section_schema.json`, `reference_road_registry.json`, `road_asset_registry.json`, `road_material_registry.json`, `spline_placement_policy.json`, `junction_schema.json`, `traffic_signal_schema.json`, `roadside_view_profiles.json`, `road_lod_policy.json`, `traffic_simulation_contract.json`, `road_streaming_policy.json`, `road_upgrade_manifest.json`, `road_quality_registry.json`, `road_building_dependency_graph.json`.
- **6 Data-Driven Geographical & Engineering Visualizations (`visualizations/`):**
  - `01_tricity_road_classes_map.png` — 3,630 real OSM ways classified across the 360-tile lattice.
  - `02_candidate_reference_roads_map.png` — All 10 Reference Road Factory sites with verified coordinates.
  - `03_chandigarh_sector_grammar_map.png` — Real Chandigarh V2/V3 sector grid vs reusable spatial grammar & unique overrides.
  - `04_roadside_view_and_junctions_map.png` — Roadside view profiles & 268-roundabout radius histogram.
  - `05_cross_tile_portals_and_upgrade_units_map.png` — 302 real macro-tile portals, RLOD0–RLOD4 tiers & chainage upgrade units.
  - `06_cross_section_engineering_diagrams.png` — Metric cross-sections & C1 taper geometry contract.

---

## 5. Stop Condition & Approval Gate

No Unreal launch, C++ compilation, road regeneration, or map rebuild was performed. Full answers to all 15 pre-implementation approval questions and the recommended smallest useful implementation milestone (Milestone M1) are consolidated in [`25_IMPLEMENTATION_APPROVAL_GATE.md`](25_IMPLEMENTATION_APPROVAL_GATE.md).
