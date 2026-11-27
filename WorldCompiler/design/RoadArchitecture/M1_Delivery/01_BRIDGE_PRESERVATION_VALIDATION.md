# 01 — Bridge Preservation & Special Structure Validation Report (Milestone M1)

**Solver:** [`tricity/road_solver_v3.py`](file:///d:/uegame/amityhorror/WorldCompiler/tricity/road_solver_v3.py) (`road_solver_v3.0.0`)  
**Classifier:** [`tricity/road_classifier_v3.py`](file:///d:/uegame/amityhorror/WorldCompiler/tricity/road_classifier_v3.py) (`schema_version: 3.0.0`)  
**Engine Target:** Unreal Engine 5.3.2 (offline compilation only; zero UE 5.4+ dependencies)  
**Safeguard #2 Verification:** **0 bridges or unsupported road structures silently discarded across all 3 real Tricity validation corpora.**

---

## 1. Unified Bridge Engine Architecture (Gen 2 + Gen 3 Merger)

Gen 3 (`compile_sukhna_stab.py`) stabilized terrain grading and kerbs but hardcoded `e["bridges"] = []`, discarding all bridge spans. Road Solver V3 unifies Gen 3 stabilization with Gen 2 (`tricity/roads_3d.py`) structural bridges and extends support to **all three real Tricity bridge sources**:

1. **Hydrology Waterway Crossings (`crossings_internal`):** Detects river/choe crossings from `hydrology_compiler`, sets `z_deck = max(z_water + min_soffit_clearance + 0.65 m, max(z_bank) + 0.30 m)`, builds `0.65 m` structural soffit box, `0.90 × 0.35 m` safety parapets, abutments, mid-span piers (`span > 24 m`), and smooth outward vertical-curve approach ramps (`<= 8.0%` grade, `0` kinks `> 5%`).
2. **Explicit OSM Vehicular Bridges (`bridge=yes` / `layer > 0`):** Elevates span cleanly (`+1.60 m` minimum clearance above ground/channel), emits `bridge_deck`, `bridge_parapet`, and `bridge_pier`, and protects underlying terrain pixels from Pass 2A corridor grading.
3. **Explicit OSM Pedestrian & Cycle Footbridges (`footway`/`path`/`pedestrian`/`cycleway` with `bridge=yes` or `layer > 0`):** Emits elevated `bridge_deck`, `0.35 m` structural soffit slab, `1.05 m` pedestrian safety handrails (`bridge_parapet`), and bank abutments (`bridge_pier`) instead of draping flat onto water or terrain.
4. **Unsupported / Special Structure Audit (`0` silent discards):** Every OSM `tunnel=yes`, `layer < 0`, `ford=yes`, `covered=yes`, `highway=steps`, and unrecognized `highway` tag is explicitly recorded in `bridge_and_structure_manifest.json` with exact coordinates, macro-tile, and disposition.
5. **High-Fill Retaining Walls:** Automatically emits `0.30 m` concrete `retaining_wall` box beams wherever non-bridge road embankment drop exceeds `1.80 m`.

---

## 2. Corpus A — Mohali Sector 82A Pilot (`WorldData/Compiled_v3_pilot/mohali_82a_amity/`)

**Machine-Readable Manifest:** [`bridge_and_structure_manifest.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_pilot/mohali_82a_amity/bridge_and_structure_manifest.json)

| Bridge ID | Source | OSM Way | Class | Center ENU (m) | Span (m) | Deck Z (m) | Water Z (m) | Clearance (m) |
|---|---|---|---|---|---:|---:|---:|---:|
| `BR_HYDRO_osm_way_1363419999:10063954119-10088297541_0` | Waterway Crossing | `osm_way_1363419999` | `RC11` | `[-333.34, 528.92]` | `22.48` | `-3.187` | `-6.037` | `2.850` |
| `BR_HYDRO_osm_way_1363419999:10063954119-10088297541_1` | Waterway Crossing | `osm_way_1363419999` | `RC11` | `[-975.85, 69.81]` | `22.16` | `-5.719` | `-8.963` | `3.243` |
| `BR_HYDRO_osm_way_1363419999:10088297533-12624191169_0` | Waterway Crossing | `osm_way_1363419999` | `RC11` | `[-964.23, 60.39]` | `22.99` | `-5.960` | `-8.955` | `2.995` |
| `BR_HYDRO_osm_way_1363419999:12624191170-10088743865_0` | Waterway Crossing | `osm_way_1363419999` | `RC11` | `[-323.02, 518.57]` | `22.11` | `-3.195` | `-6.045` | `2.850` |
| `BR_HYDRO_osm_way_1363420000:8617432011-12624191169_0` | Waterway Crossing | `osm_way_1363420000` | `RC13` | `[-326.67, 465.35]` | `23.15` | `-3.225` | `-6.075` | `2.850` |
| `BR_HYDRO_osm_way_1363794471:12624191170-8617432024_0` | Waterway Crossing | `osm_way_1363794471` | `RC13` | `[-317.87, 480.03]` | `23.81` | `-3.216` | `-6.066` | `2.850` |

- **Emitted Geometry:** `84` `bridge_deck` tris (`799.4 m²`), `1,008` `bridge_parapet` tris (`1,357.3 m²`), `648` `bridge_pier` tris (`3,882.5 m²`), plus **`18` retaining wall segments** (`216` tris, `427.5 m²`).
- **Approach Smoothness:** `local_max_grade = 8.00%`, `arterial_max_grade = 6.00%`, **`0` abrupt kinks `> 5%`**.
- **Silently Discarded Structures:** **`0`**.

---

## 3. Corpus B — Real Chandigarh Sukhna OSM Dataset (`WorldData/Compiled_v3_pilot/bridge_validation_sukhna/`)

**Machine-Readable Report:** [`sukhna_bridge_validation.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_pilot/bridge_validation_sukhna/sukhna_bridge_validation.json)  
**Comparison vs Gen 3:** Gen 3 (`compile_sukhna_stab.py`) discarded all `7` Sukhna bridge spans (`bridges = []`) and ignored `tunnel=yes`. Road Solver V3 preserves **all `7 / 7` real OSM bridges** and explicitly audits all `15` special structures:

| Bridge ID | Kind | OSM Way | Center ENU (m) | Span (m) | Deck Z (m) | Bed Z (m) | Clearance (m) |
|---|---|---|---|---:|---:|---:|---:|
| `BR_OSM_298803366_0` | Vehicular OSM Bridge | `osm_way_298803366` | `[8006.14, 10412.47]` | `21.90` | `45.680` | `43.017` | `2.662` |
| `BR_OSM_PED_129779652` | Pedestrian Footbridge | `osm_way_129779652` | `[6134.21, 12328.99]` | `10.65` | `65.498` | `64.398` | `1.100` |
| `BR_OSM_PED_360443306` | Pedestrian Footbridge | `osm_way_360443306` | `[8599.24, 10941.46]` | `80.22` | `58.214` | `54.145` | `4.069` |
| `BR_OSM_PED_1106769852` | Pedestrian Footbridge | `osm_way_1106769852` | `[9660.94, 11879.57]` | `47.78` | `60.566` | `59.180` | `1.386` |
| `BR_OSM_PED_1283105632` | Pedestrian Footbridge | `osm_way_1283105632` | `[5983.61, 12932.87]` | `40.98` | `70.238` | `69.138` | `1.100` |
| `BR_OSM_PED_1284450703` | Pedestrian Footbridge | `osm_way_1284450703` | `[6891.67, 12297.23]` | `19.86` | `63.563` | `62.463` | `1.100` |
| `BR_OSM_PED_1284688294` | Pedestrian Footbridge | `osm_way_1284688294` | `[7108.11, 11925.16]` | `10.91` | `67.183` | `66.083` | `1.100` |

- **Emitted Bridge Geometry:** `156` `bridge_deck` tris, `1,872` `bridge_parapet` tris, `1,104` `bridge_pier` tris, plus `4` retaining wall segments.
- **Audited Non-Bridge Special Structures (`0` silently discarded):**
  - `1` real OSM underpass tunnel (`osm_way_129722904`, `highway=service`, `tunnel=yes`, `layer=-1`) → `preserved_as_portal_placeholder_flagged_m2`
  - `7` real OSM `highway=steps` ways → `preserved_as_stepped_footpath`

---

## 4. Corpus C — TerrainLab Real Waterway Crossings (`WorldData/Compiled_v3_pilot/bridge_validation_terrainlab/`)

**Machine-Readable Report:** [`terrainlab_bridge_validation.json`](file:///d:/uegame/amityhorror/WorldCompiler/WorldData/Compiled_v3_pilot/bridge_validation_terrainlab/terrainlab_bridge_validation.json)

| Bridge ID | OSM Way | Center ENU (m) | Span (m) | Deck Z (m) | Water Z (m) | Clearance (m) |
|---|---|---|---:|---:|---:|---:|
| `BR_HYDRO_osm_way_1363419999:10063954119-12624191169_0` | `osm_way_1363419999` | `[-333.34, 528.92]` | `22.48` | `-3.997` | `-6.847` | `2.850` |
| `BR_HYDRO_osm_way_1363419999:12624191170-10088743865_0` | `osm_way_1363419999` | `[-323.02, 518.57]` | `22.11` | `-4.005` | `-6.855` | `2.850` |
| `BR_HYDRO_osm_way_1363420000:8617432011-12624191169_0` | `osm_way_1363420000` | `[-326.67, 465.35]` | `23.15` | `-4.035` | `-6.885` | `2.850` |
| `BR_HYDRO_osm_way_1363794471:12624191170-8617432024_0` | `osm_way_1363794471` | `[-317.87, 480.03]` | `23.81` | `-4.026` | `-6.876` | `2.850` |

- **Emitted Geometry:** **`4 / 4` bridges preserved** (`56` `bridge_deck` tris, `672` `bridge_parapet` tris, `432` `bridge_pier` tris) + `12` retaining wall segments, with terrain corridor grading strictly excluded underneath all 4 bridge spans.
- **Automated Test Status:** Verified in `test_04_bridge_and_unsupported_structure_preservation` (**PASS**).
