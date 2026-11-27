# 01 — Existing Road System Audit (M3.5, read-only, 2026-11-27)

Labels: **VERIFIED** = checked in source/data today · **CLAIM** = earlier report, re-checked or not · **INFERRED** = reasoning · **UNVERIFIED** = not checked.

## 1. Claims check

| Claim (M3.1–M3.4 reports) | Evidence checked | Result |
|---|---|---|
| 881 classified roads | `corridor_manifest.json` → `roads.classified_road_count = 881` | **VERIFIED** (count matches; class correctness not re-audited) |
| 565 visual chunks / 548 collision chunks | 565 / 548 JSON files in `Compiled_v3_corridor/corridor_82a_sukhna/{visual,collision}_chunks` | **VERIFIED** |
| ~61,000 roadside props | 235 foliage chunks, summed `props` = **61,468**; 8,341 decals | **VERIFIED**. Mix: bollards 15,974 · bush01 14,090 · palm_01 10,556 · median hedge B 10,491 · drain grate 4,616 · twin-arm lamp 1,801 · direction sign 1,710 · road blocker 1,164. No traffic signals, bus shelters or trees other than palms/bushes. |
| 4 RefKit profiles | `refkit_road_factory.py` REFKIT_SPECS RK05/RK01/RK07/RK10 | **VERIFIED** — but see §3: lab geometry is synthetic |
| RefKit lab 262–293 FPS | `Saved/TricityCaptures/RefRoadLab_M34/raw_results.json`, 12 views, map `Tricity_RefRoadLab` | **VERIFIED as measured**, NOT representative: lab has 88–183 draw calls, ~120 actors, no terrain-scale streaming |
| 105 junctions, 10 roundabouts on route | `compile_corridor_82a_sukhna_v3.py` docstring; manifest `roads.junction_count = 0` | **CONFLICT** — manifest reports 0 `junctions_v3` emitted; route doc lists junctions. Junction *meshes* come from the solver's curb-fillet trims, junction *records* are not exported. |
| 1,495 active edges, 165 bridges | manifest | VERIFIED (counts) |

## 2. road_solver_v3 (`tricity/road_solver_v3.py`, 2,532 lines) — the geometry that is actually in the corridor
VERIFIED from source:
- 16 functional classes (RC01–RC16) via `road_classifier_v3`; per-class widths in `config/road_profiles_v3.json` (carriageway, lane width 3.5, median, kerb 0.35, pavement 1.65, shoulder, cycle, verge, `crossfall_pct 2.0`, provenance).
- 4 output streams: visual chunks, collision chunks (asphalt/kerb/pavement/bridge_deck/median), navigation (lanes_3d, junctions_v3, ped/cycle graphs, parking slots), roadside anchors.
- Junctions: analytical curb-fillet leg trims (`_compute_junction_leg_trims`), junction family classifier, LHT clockwise roundabouts at OSM radius; divided-median caps.
- Grading: bare-earth road reference DEM (σ 20 m), grade caps (arterial 6 %, local 8 %, roundabout 3.5 %), bilinear asphalt ceiling, bridges/retaining walls.
- Kerbs: **mountable bevel, +7 cm over 35 cm (11.3°)** everywhere (`grading_and_kerb_contract`) — chosen for Chaos drivability, not realism.
- Markings (lines 2087–2127): edge lines at hw−0.3 m; lane/centre lines from `_lane_layout`; **one global rhythm DASH 3.0 / GAP 4.5, LINE_W 0.12 m** (`road_geometry.py:35–36`); solid centre if ≥4 lanes; stop lines 0.30 m; roundabout give-way as 0.6 m blocks. Ribbons +2 cm above asphalt (no z-fight). **No zebra, arrows, channelisation, bus-stop, parking, merge/diverge, yellow lines, double lines, curve/approach rhythm.**
- **Not implemented despite config:** `crossfall_pct` (no camber/crown in v3 surfaces; only `roads_3d.py:672` blends crossfall at junctions in the older generator), `transition_rules` taper (no tapers, turn pockets, bus bays, widenings found).
- UVs: world-aligned (`uv = world/4 m`) → texture grain/kerb stripes diagonal on non-axis roads (observed in EXP01; EXP01 re-UV'd its copies only).

## 3. RefKit Road Factory (`refkit_road_factory.py`, 1,013 lines)
VERIFIED:
- `REFKIT_SPECS` carry real OSM way ids (RK05 PR-7 1102518138, RK01 Madhya Marg 1030586415, RK07 chowk 129722903, RK10 Sukhna parking 1155242709), cross-section numbers and `chainage_prop_rules` (spacing, jitter, lateral anchor, skip probability).
- **The lab roads are synthetic**: `_compile_showcase_bay_rk05(origin_x, origin_y)` builds a 250 m sine-curve centreline at the lab origin; the same for RK01/RK07/RK10. Real OSM geometry is NOT swept.
- Better marking ribbons than v3 (lane dashes 3.5/6.5 × 0.16 m, edge 0.16 m), beveled kerb pairs (median 0.14 m, outer 0.08 m), median cap, footpath, service roads.
- **Corridor integration = props only**: `compile_corridor_82a_sukhna_v3.py:744` calls `propagate_refkit_props_for_edge` → the 61,468 HISM props. Geometry, kerbs and markings in the corridor are still v3.

## 4. Other systems
| System | Location | Status (VERIFIED unless noted) |
|---|---|---|
| Corridor nav graph | `corridor_nav_graph_v3.json` (schema m36): 2,593 nodes, 3,055 edges with lanes/oneway/class/speed, 4 destinations, verified route (junctions/roundabouts/portals) | Edge-level only; per-lane connectivity (`lanes_3d`) **not shipped** in the corridor build |
| GPS / route | UTricityMapDataSubsystem (Antigravity plugin) + M35 arrival zones | Working in packaged builds (M35) |
| Collision | separate collision chunks, complex-as-simple, CollisionGrid (block on slow streaming) | Working; seams between chunks not formally tested |
| World Partition | 4 grids: TerrainRoadGrid 252 m/1008 m, CollisionGrid 252/756, FoliageGrid 252/504, BuildingMainGrid 256/768 | Working; **HLOD layers exist as assets but grids set `HLODLayer=None`** (INFERRED: no HLOD built/used) |
| Predictive sector streaming | EXP01 `UTricitySectorStreamingSubsystem` + `ATricitySectorAnchor` + runtime data layers | Experimental, measured (avg latency 0.03 s, max 1.3 s, 0 inside-without-detail frames) |
| Sector grammar | `04_SECTOR_GRAMMAR_ENGINE.md` + `sector_grammar_registry.json` (generated by `design/RoadArchitecture/scripts/build_phase4b_artifacts.py`) | **Registry/data only — no runtime/generator consumes it** |
| Junction & roundabout factory | doc 11 + `junction_schema.json`; solver fillets/roundabouts | Partial: geometry trims exist; no channelisation, islands, signals, crossings |
| Traffic signals | `traffic_signal_schema.json`; RK07 lab signal masts as props | Schema + lab props only |
| Road materials | `M_TricitySurface_Weather` + MI_Env_* (asphalt, kerb, pavement, footpath, marking…) with weather/puddles | Working; world-UV |
| Assets | Megascans: 7 white + 2 yellow road-line decals, 1 asphalt patch, concrete curb ×4, traffic cone/barricade/delineator; Exchange: **157 validated assets** (81 EXP01 core + 76 later batches incl. street edge, Chandigarh vegetation silhouettes, distant illusions) | Available, mostly unused on roads |
| Maps | Tricity_Master, LV_Tricity_FreeRoam_Arcade, LV_Tricity_M35_Playable, LV_Tricity_82A_Sukhna_Corridor, Tricity_RefRoadLab, LV_EXP01_SectorStreaming | Must be preserved (doc 15) |
| Coordinates | `config/tricity_regions.json`: EPSG:32643, single world origin Amity 82A (30.641744, 76.738906), X=E, Y=S, Z up, 1 m = 100 uu | VERIFIED single source of truth |

## 5. Reuse matrix
| Component | Class | Action |
|---|---|---|
| OSM extraction, classifier (16 RC), coordinate contract | Production-ready | Reuse as geography layer |
| Road reference DEM, grading caps, bridges/retaining | Production-ready (partial QA) | Reuse |
| Chunking + 4-stream separation (visual/collision/nav/anchors) | Production-ready | Reuse; extend appearance layer |
| Collision chunks + CollisionGrid | Production-ready | Reuse; add seam test |
| Junction trims / roundabout radius | Partial | Extend (channelisation, islands, crossings) |
| Marking generator (v3) | Partial, low quality | **Replace** with class-driven marking engine (doc 06) |
| Kerb profile (single mountable bevel) | Partial | Replace with per-class kerb catalogue |
| Crossfall / transitions in config | Missing in code | Implement |
| RefKit specs + chainage prop rules | Partial (props production-usable) | Reuse as appearance/environment rules |
| RefKit lab showcase geometry | Experimental | Do not reuse as geometry; keep as visual target |
| Nav lanes_3d / junction export | Partial (produced, not shipped) | Ship + version |
| Sector grammar registry | Experimental (data only) | Consume in sector work (M3.9) |
| Signals, signs, bus stops | Missing (schema only) | Build in junction/roadside grammar |
| HLOD | Missing (assets unused) | Plan (doc 10) |
| EXP01 sector anchor/streaming subsystem | Experimental, measured | Reuse for sector connection (doc 09) |
| World-aligned road UVs | Defect | Replace with chainage UVs |
| Low-poly placeholder vegetation | Replace | Exchange vegetation + Megascans/Fab (doc 08/12) |
