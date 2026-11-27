# 01 — Existing Road Generation System Audit (R1)

**Audit Scope:** Strict read-only inspection of `WorldCompiler/`, `Source/amityhorror/`, `Plugins/`, `Content/Tricity_UT/`, and `Saved/`. Zero files outside `RoadArchitecture/` modified; zero Unreal runs executed.

---

## 1. End-to-End Pipeline Architecture (As Built Today)

Tricity's current geographical road compiler consists of **three evolutionary generations** coexisting on disk:

| Generation | Entry Scripts & Modules | Where Deployed | Key Traits & Known Gaps |
|---|---|---|---|
| **Gen 1 — Flat Roads V2** | `extract_map.py` → `tricity/classify_features.py` → `generate_roads.py` → `road_geometry.py` → `build_ue_world.py` | Live `Tricity_Master` (`Compiled/mohali_82a_amity`) | Flat Z-stacked layers (`asphalt=0.03m`, `marking=0.05m`, `pavement=0.15m`, `kerb=0.18m`). `625` 128 m meshes + `1,400` per-lane `USplineComponent` actors (`2,025` road actors!). Blanket `+1.0 m` junction fan radius causes building overlaps. |
| **Gen 2 — Initial 3D Roads** | `tricity/roads_3d.py` + `tricity/terrain_compiler.py` → `compile_terrain_lab.py` & baseline `compile_sukhna_lake.py` | `Tricity_TerrainLab`, legacy `Tricity_SukhnaLake` | Added 3D elevation profiles, bridges (`deck 0.65m`, `parapet 0.90m`, `approach 24m`), and retaining walls (`drop > 1.8m`). **Defects found in Sukhna Task 1:** up to `289.3%` end-segment grade spikes (`253` kinks `>5%`), `1,012` buried asphalt verts, sheer `+15 cm` vertical kerb walls launching Chaos cars, and unsuppressed median kerb clashes. |
| **Gen 3 — Stabilized 3D Roads (Current Best)** | `design/SukhnaStabilization/scripts/compile_sukhna_stab.py` (imported by `compile_sector82a_v2.py` & Sukhna Stab/Realism) + `tricity/build_two_tile_pilot_ue.py` | Live `Tricity_SukhnaLake_Stab`, `Tricity_SukhnaLake_Realism`; offline `Compiled_v2/mohali_82a_amity` | `sigma=20 m` bare-earth `build_road_ref_dem()`, lateral twin-carriageway coupling (`<=2.5%`), roundabout planarization (`<=2.0%`), `6%` arterial / `8%` local / `3.5%` roundabout caps, Pass 2A full-corridor grading + `2×2` bilinear DEM ceiling (`<= Z_asphalt - 7 cm`), **drivable `+7 cm / 35 cm` (`11.31°`) beveled kerbs**, spatial kerb-overlap suppression, non-colliding `visual_skirt`. **Gap:** `compile_sukhna_stab.py:637` hardcodes `bridges = []` (bridge solver temporarily dropped). |

---

## 2. Exact Reconciliation of Historical vs Current Production Counts

The historical report numbers (`702` road pieces, `413` junction surfaces, `~1,400` lanes) reconcile **to the exact integer** against legacy `WorldData/Compiled/mohali_82a_amity/manifest.json` and expand across newer stabilized datasets:

| Metric | Legacy Flat `Compiled/mohali_82a_amity` (`[-1000,1000]`) | Latest 3D `Compiled_v2/mohali_82a_amity` (`[-1008,1008]`) | Legacy 3D `chandigarh_sukhna` | Latest `chandigarh_sukhna_stab` & `_realism` | `tricity_terrainlab_82a` |
|---|---:|---:|---:|---:|---:|
| Raw OSM Ways (road / foot) | `401` (`321`/`80`) | `401` (halo) | `799` (`662`/`137`) | `799` (`662`/`137`) | `18` (`15`/`3`) |
| Graph Segments (`roads.json`) | `1,503` (`78.25 km`) | *(from halo)* | `4,393` | `4,393` | `47` |
| Intersections (`deg >= 2`) | `578` | *(from halo)* | `981` | `981` | `22` |
| Roundabout / Bridge Ways | `3` / `0` | `3` / `0` | `33` / `7` | `33` / `7` | `0` / `0` (`4` synth) |
| **Compiled Road Edges** | **`702`** *(historical)* | **`707`** (+5) | `1,346` | **`1,346`** | `25` |
| **Junction Patch Surfaces** | **`413`** *(historical)* | **`416`** (+3) | `746` | **`746`** | `11` |
| **Lanes (`lanes*.json`)** | **`1,400`** *(historical)* | **`1,413`** (+13) | `2,676` | **`2,676`** | `50` |
| **Lane-to-Lane Connectors** | `2,784` | `2,820` | `5,001` | `5,008` | `82` |
| 128 m Tile×Layer Mesh Buckets | `625` (5 layers) | `881` (+211 skirts) | `2,005` | `2,195` (+575 skirts) | `37` (9 layers) |
| Total Road Triangles | `80,495` | `233,526` | `435,120` | `381,796` | `4,732` |
| UE `.uasset` Road Meshes | `625` (128 m) | *Pending UE import* | `280` (512 m) | **`321`** (512 m) | `37` (128 m) |
| Buried Asphalt Vertices | N/A (flat) | **`0`** (`+6.24 cm` min) | `1,012` (`-73.8 cm`) | **`0`** (`+5.72 cm` min) | `0` (`+3.02 cm`) |
| Max Junction Seam Error | `0.0 m` | **`0.0 m`** | `0.0 m` | **`0.0 m`** | `0.0 m` |
| Kerb Clashes Suppressed | `0` | `1,453` (`199` runs) | `0` | `4,183` (`245` runs) | `0` |

**Additional Audited Networks:**
- **Amity → Sukhna Corridor Extract (`osm_corridor_arterials_landuse.json`):** `2,382` arterial/collector ways (`181` trunk, `68` primary, `962` secondary, `850` tertiary, `321` links), `258` roundabouts inside corridor (`268` unique roundabouts total across all 3 OSM datasets).
- **Cross-Tile Macro Portals (`road_boundary_connections.json`):** **`97`** verified `1,008 m` boundary crossings in `mohali_82a_amity` (`546` 128 m crossings) + **`205`** verified `1,008 m` crossings in `chandigarh_sukhna` (`1,173` 128 m crossings) = **`302` verified portals**. *(Audit note: prose in `TricityMasterArchitecture/07_CROSS_TILE_ROAD_CONNECTIVITY.md` prints stale counts `428`/`674`/`746`; the machine-readable JSON is authoritative.)*
- **Runtime A\* Navigation Graph (`Content/Tricity_UT/UI/MapTiles/navigation_graph.json`):** `6,101` nodes, `13,522` directed edges loaded by `UTricityMapDataSubsystem`.
- **Spatial DB Audit:** Zero `.sqlite`/`.gpkg`/`.pbf` databases exist; all compiled truth is deterministic JSON/GeoJSON/GeoTIFF/`.r16`/`.f32`.

---

## 3. Proven UE 5.3.2 Runtime Invariants & Sukhna/VehicleLab Evidence

1. **Landscape LWC GPU Culling Fix:** `landscape.SupportGPUCulling=0` & `landscape.EnableGPUCulling=0` (enforced in `DefaultEngine.ini` + `AmityGraphicsSettings.cpp` + `TricityEnvironmentSubsystem.cpp`) eliminates UE 5.3.2's `±1,048 m` frustum-culling void bug at `<0.02 ms` cost.
2. **Chaos ComplexAsSimple Cook Toggle:** `build_two_tile_pilot_ue.py` proved GeometryScript meshes require `enable_section_collision(sm, False, 0, 0)` then `True` to cook Chaos TriMesh collision reliably.
3. **Collision Layer Separation:** `asphalt`, `kerb`, `pavement` collide (`ComplexAsSimple`); `marking`, `visual_skirt`, `footpath`, and ALL roadside tree/bush HISMs MUST be `NO_COLLISION` (Sukhna free-roam audit proved complex tree root collision launches Chaos cars).
4. **Verified Driving Stability (Sukhna Stabilization & Realism, 1080p RTX 4060):** `15/15` regression scenarios PASS up to `117.8 km/h`, `0` chassis hits, `0` shader-compile frames, `99.2–100%` wheel contact, beveled kerb climb max roll `4.70°`, Stage F full pilot (`42,848` veg + `3,861` props) runs at **`60.0 FPS` capped / `160.9 FPS` uncapped (`5.53 ms` GPU)**.
5. **Measured Braking & Wet Traction (`Tricity_EnvironmentLab`):** `50 → 0 km/h` dry = `5.94 m / 0.95 s`; damp = `9.64 m`; wet = `16.93 m`; standing water = `28.06 m`; visual rain + dry physics = exact `5.94 m` bit-exact decoupling.

---

## 4. What Must Be Preserved vs Upgraded

| Component | Decision | Rationale |
|---|---|---|
| `tricity/geo.py` (`WorldFrame` UTM 43N / EGM2008 / `1,008 m` lattice) | **PRESERVE 100%** | `0.0 mm` accuracy vs `pyproj`; shared contract with Claude Phase 4A. |
| `compile_sukhna_stab.py` core solver (`build_road_ref_dem`, lateral coupling, beveled kerb, Pass 2A grading, `2×2` DEM ceiling) | **PRESERVE & PROMOTE** | Move out of `design/SukhnaStabilization/scripts/` into `tricity/road_solver_v3.py`; re-integrate `roads_3d.py` bridges/flyovers/retaining walls; fix steep short local stub fallback (`15.7%`–`42.9%` edge case). |
| `tricity/classify_features.py` static `ROAD_DEFAULTS` | **UPGRADE** | Replace blanket OSM-tag widths (which caused `100%` of Sector 82A building overlaps) with Phase 4B 16-class functional classifier + regional cross-section schema. |
| `road_geometry.py` `+1.0 m` fan junction patches & `1,400` SplineComponent actors | **REPLACE** | Replace with exact chamfered junction polygons (`R10`), `252 m` TerrainGrid merged meshes (`R15`), and data-only `lanes_3d` / `ZoneGraph` (`R17`). |
| `MPC_TricityEnvironment` + `M_TricitySurface_Weather` + `SukhnaLakeRealismAssets` + Phase 3B offline PBR sets | **PRESERVE & EXTEND** | Proven `0` shader-hitch weathering pipeline (`+1.30 ms` worst monsoon GPU delta); import Phase 3B 22 sets and fill remaining 9 road material gaps (`R9`). |
| `road_boundary_connections.json` & `incremental_compiler.py` (lock/WAL/checksums) | **PRESERVE & EXTEND** | Extend midpoint ownership + portal `(x, y, z, yaw)` contract with chainage-based upgrade manifests (`R20`). |
