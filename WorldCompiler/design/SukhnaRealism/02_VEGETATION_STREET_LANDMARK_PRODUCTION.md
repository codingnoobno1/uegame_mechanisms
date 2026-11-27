# Sukhna Lake Level 2 — Vegetation Engine, Street-Dressing Factory, Materials & Landmarks

## 1. 10-Zone Geographical Vegetation Engine (`42,793` Deterministic Instances)

Uniform random foliage placement was replaced by a deterministic 10-zone geographical vegetation compiler ([compile_sukhna_realism.py](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/scripts/compile_sukhna_realism.py)) driven directly by verified OSM landuse/water/road/promenade/building footprints, Copernicus DEM slope & elevation, and strict `TerrainElevationProvider` grounding (4-point minimum-Z sampling minus species root-sink `0.03–0.28 m` so zero trunks float on slopes):

| Zone ID | Geographical Role | Verified Instance Count | Species & Density Policy |
| :--- | :--- | ---: | :--- |
| `Z01_major_road_avenues` | Chandigarh Boulevard Tree Avenues (Sarovar Path, Uttar Marg, Madhya Marg) | `1,215` | Paired overhanging mature rows (`SM_green-tree01/02`, `SM_Oaktree`, `SM_EuropeanBeech_Forest_08`) every `11.5 m` + staggered double-row green wall along Sarovar Path & Uttar Marg (Photo 2) |
| `Z02_lakeside_palms` | Ornamental Lakeside Palm Clusters along Promenade & Entrance | `115` | Custom slender arched `SM_Realism_Palm_01/02` along the landward promenade lawn verge (`+5.4–8.6 m` from promenade centerline, Photo 1) |
| `Z03_dense_forest` | NE Sukhna Wildlife Sanctuary & Northern Wooded Belt | `17,013` | Multi-species deciduous + Shivalik Chir Pine (`SM_pine01..05`, `SM_green-tree01/02`, `SM_EuropeanBeech_Sapling_01`) with `7.8 m` canopy spacing & age/scale variation (`0.90–1.45×`) |
| `Z04_mature_shade_trees` | Park Shade Trees, Promenade Tree Wall, Heritage Grove & 6 Plaza Planters | `628` | Monumental heritage anchor trees (`1.60–1.85×`) behind Entrance Plaza (`6654, 11534`) & Heritage Grove (`6668, 11506`), 6 compact manicured trees seated inside circular cobble planters (`+0.30 m` soil Z, Photo 3), plus dense tree backdrop behind lakeside palms (Photo 1) |
| `Z05_maintained_park_grass` | Terraced Promenade Embankment & Maintained Parks | `2,303` | Lush lawn grass & subtle park flowers (`openWorld_grass_01`, `openWorld_flower_01`, culled at `65 m`) |
| `Z06_natural_grass` | Natural Open Meadows & Shoreline Reeds | `1,890` | Medium wild grass (`openWorld_grass_02`), `SM_GrassGroup01`, shoreline reeds (`SM_WeathGroup01` within `5 m` of water) |
| `Z07_scrubland` | Open Green-Belt Scrub | `2,032` | Low scrub shrubs (`SM_grass_bush01/02`) and open green-belt trees |
| `Z08_forest_floor` | Forest Floor Ferns, Clover & Understory | `12,697` | `SM_FarnGroup01`, `SM_clover01`, understory scrub strictly culled at `55–180 m` |
| `Z09_hill_vegetation` | Shivalik Foothills (`Z > 74 m` or slope `> 10°`) | `3,130` | Hardier slope-adapted Shivalik pines, oaks & saplings |
| `Z10_residential_vegetation` | Chandigarh Sector 4/5/6/7/8 Residential Green Belt | `1,770` | Residential shade trees & manicured perimeter shrubs inferred around urban residential blocks |
| **TOTAL** | **All 10 Geographical Zones (`12` Tree, `8` Shrub, `6` Grass Forms)** | **`42,793`** | **Density Tiers:** Tier 0 (`8,707` Low), Tier 0+1 (`30,178` Med), Tier 0+1+2 (`42,793` High) |

### Strict Exclusion & Performance Hygiene
- **Zero intrusion** into water, asphalt carriageways, parking aprons, building footprints, entrance plaza slabs, or promenade walking surface.
- **Asset Size Optimization:** An initial editor audit caught that `SM_EuropeanBeech_Field_01` (`221 MB`, `3.04M` tris, 8K textures) and `Forest_01..04` (`63–161 MB` each) were Nanite-only cinematic meshes inappropriate for 17,000-instance 60 FPS open-world streaming, and `Scene_RoadsideConstruction` assets failed to load in UE 5.3.2 (`empty engine version`). Replacing them with lean native UE 5.3.2 `STF` conifers/broadleafs (`0.2–5.5 MB`), `SM_EuropeanBeech_Forest_08` (`9.9 MB`) & `Sapling_01` (`5.2 MB`), plus native GeometryScript Chandigarh props eliminated ~700 MB of VRAM overhead and 100% of load warnings.
- **Top-Down Diagnostic Maps:** [map01_topdown_placement_and_pilot.png](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/map01_topdown_placement_and_pilot.png) and [map02_vegetation_density_heatmap.png](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/visuals/map02_vegetation_density_heatmap.png).

---

## 2. Procedural Chandigarh Street-Dressing Factory (`4,173` Props, Zero Collision Conflicts)

Generated deterministically from the verified stabilized road graph (`roads.json` + `intersections`) and OSM areas, grouped into `512 m` HISM macro-tiles (`RealismStreet` tag):

| Prop Type | Count | Placement Rule & Visual Match | Collision |
| :--- | ---: | :--- | :--- |
| `median_hedge_a` / `b` | `2,886` | Continuous manicured dark-green + coral-flowering central median hedge between parallel opposite-direction arterial carriageways (`8.5–20.5 m` separation, e.g., Sarovar Path, Photo 2) + roundabout inner rings | `NO_COLLISION` |
| `twin_arm_lamp` | `375` | Slender `10.5 m` galvanized twin-arm Y-streetlights every `27–28 m` down divided medians + roundabout centers with emissive LED luminaires (Photo 2 & Night) | `NO_COLLISION` |
| `street_lamp` | `32` | Single-arm verge streetlights along non-divided Uttar Marg (`+hw + 3.4 m`) | `NO_COLLISION` |
| `traffic_signal` | `19` | Black-and-white striped cantilevered junction signals at verified arterial `degree >= 3` intersections outside roundabouts | `NO_COLLISION` |
| `chandigarh_map_sign` | `17` | Emerald-green Chandigarh Tourist Map boards on twin white posts along approach verges + Sarovar Path hero approach (`6190, 11068`, Photo 2) | `NO_COLLISION` |
| `direction_sign` | `15` | Indian IRC reflective blue-and-white directional boards | `NO_COLLISION` |
| `drain_grate` | `475` | Flush cast-iron kerbside storm drains along arterial gutters every `~42 m` | `NO_COLLISION` |
| `ped_bollard` | `50` | Black-and-yellow steel pedestrian separation bollards dividing Entrance Plaza & Promenade from Parking & Vehicle Roads | `BlockAll` |
| `prom_bench` | `144` | Landward promenade & entrance plaza visitor benches facing the lake | `BlockAll` |
| `prom_lamp` | `84` | Pedestrian promenade & parking perimeter lamps | `NO_COLLISION` |
| `prom_trashcan` | `52` | Pedestrian promenade & plaza waste bins | `NO_COLLISION` |
| `parking_sign` | `4` | Visitor parking P-signage around `way/1155242709` | `NO_COLLISION` |
| `entrance_monolith` | `1` | Hero vertical weathered dark-corten **Sukhna Lake** directory monolith at `(6649, 11544)` (Photo 3, original civic crest — no copied third-party brand logo) | `BlockAll` |
| `heritage_plaque` | `1` | Bronze/stone Sukhna Heritage Tree Grove plaque at `(6666, 11510)` | `NO_COLLISION` |
| `pedal_boat` / `row_boat` | `18` | `11` tourist pedal boats + `7` Lake Club rowing skiffs moored along the timber boarding jetties at `Z = 52.95 m` | `NO_COLLISION` |

- **Alternating Black-and-White Chandigarh Painted Kerbs (Photo 2):** Applied `MI_Realism_Kerb_BW` (`T_Realism_Kerb_BW`) directly to all `roads_v2_3d` `kerb` StaticMeshes using per-triangle longest-horizontal-edge UV projection, keeping 100% identical road/kerb collision geometry while rendering crisp alternating `0.55 m` black-and-white painted blocks on every straight boulevard, curve, and roundabout.

---

## 3. Refined Single-Permutation Terrain, Surface & Water Material System

- **Landscape Material (`M_SukhnaLandscape_Realism`):** Preserves the exact **4 canonical layers** (`Grass`, `Soil`, `UrbanGround`, `RockShore` → **1 unique shader permutation** across all `256` components, zero combinatorial explosion!). Upgraded with:
  1. **Distance-based anti-tiling dual-scale UV blending** (`PixelDepth` blend `18–88 m` between `1.0×` near 2K detail and `6.2×` macro scale — eliminates repeating ground grid patterns).
  2. **Macro world-aligned organic chlorophyll variation** (`WorldPosition.XY` low-frequency modulation `0.90–1.10×`).
  3. **Vivid Chandigarh emerald bund grass** (`010_Grass_Cut_oeecI0`) + **rich forest humus** (`06_Forest_Ground_pftlS0`) + **concrete urban verge** (`Concrete_Pavement_wfxjchj`) + **shoreline wet pebble darkening collar** below `Z = 53.65 m` (`+0.74 m` above `52.91 m` water).
  4. **Live `MPC_TricityEnvironment` `RoadWetness`** darkening & specular roughness modulation in Monsoon Rain.
- **Calm Lake Water (Desktop vs Android Evaluated Separately):**
  - **Desktop (`MI_SukhnaRealism_Water_Desktop`):** `SingleLayerWater` child of verified `MI_SukhnaLake_SLW` for calm low-amplitude Sukhna ripples & sky/sunset reflections on verified lake-only geometry (`tuck_px=1`, zero dry-land flooding).
  - **Android (`MI_SukhnaRealism_Water_Android`):** Separate mobile-safe opaque water instance parented to `MI_SukhnaLake_Mobile` (`MM_Water_Opaque`) saved cleanly alongside for Android builds.

---

## 4. Recognizable Multi-Material Landmark Architecture (7 Prioritized Landmarks)

All 4 upgraded OSM building footprints (`osm_way_156936967`, `osm_way_1284688264`, `osm_way_1284688268`, `osm_way_156936968`) were cleanly removed from the generic `buildings_3d_meshes` tiles (zero double-shell overlap) and replaced by detailed multi-material Chandigarh Modernist architecture (`RealismLandmark` tag):

1. **`LM01_MainEntrancePlaza` (`Photo 3`):** Raised brushed light-grey concrete slab deck with inset river-pebble cobblestone drainage channels (`MI_Realism_PlazaConcreteGrid`), **6 circular river-cobble seating planters** (`MI_Realism_RiverCobble` + `planter_soil`), **2 large heritage tree circular seating rings**, and the dark corten **Sukhna Lake directory monolith**.
2. **`LM05_07_ChefLakeview_Complex`:** Verified `832 m²` 2-story Main Commercial Complex (exposed red Chandigarh brick `T_Brick_Clay_Old`, architectural concrete plinth & colonnade pillars, recessed horizontal ribbon glazing, Le Corbusier cantilevered concrete sunshade eaves/brise-soleil), plus the `259 m²` Food Court pavilion and `130 m²` Entrance Kiosk row with terracotta café awnings.
3. **`LM12_LakeClub`:** Verified `1,443 m²` 2-story Le Corbusier Chandigarh Lake Club with rhythmic colonnade, cantilevered chajjas, brick & concrete facade, and ribbon glazing.
4. **`LM08_09_Boating_Jetties`:** Verified Boating Ticket Booth (`6698, 11525`) + **3 timber-planked boarding jetties** (`Wooden_Planks_wczjegqs`) on lakebed concrete pilings at `Z = 53.35 m` (`+0.44 m` above water) with 18 moored pedal & row boats.
5. **`LM10_Promenade_CobbleBund` (`Photo 1`):** `2.5 km` continuous `1.6 m`-wide raised Shivalik river-cobble sitting bench lip (`3,738` tris, `MI_Realism_RiverCobble`) lining the lakeside edge of the dark smooth promenade walking deck (`MI_Realism_PromenadeDeck`) above the vivid emerald terraced grass bund.
6. **`LM13_GardenOfSilence`:** Verified east-bund stepped 3-tier concentric circular meditative amphitheater, lotus pedestal, golden-bronze meditating Buddha sculpture, and 4-column modernist open canopy.
7. **`LM14_InterpretationCentre`:** Verified cylindrical exposed-brick Pierre Jeanneret water tower on the shallow lake edge with exterior helical concrete spiral ramp and connecting footbridge.
8. **`LM04_ParkingMarkings`:** `1,100` triangles of flush non-colliding painted parking stall lines inside `way/1155242709`.

---

## 5. Lighting, Weather Profiles & Localized Pilot Ambient Audio

- **6 Lighting & Weather Profiles** driven via `UTricityEnvironmentSubsystem` (with `GoldenHourEvening` explicitly tuned to `4650 K`, balanced cool-indigo sky fill `(0.84, 0.87, 0.96)`, and soft dusty-gold haze `(0.75, 0.67, 0.58)` so Sukhna sunset matches Photo 1 naturally rather than reading excessively orange): Morning (`07:48`), Afternoon (`14:30`), Sunset (`GoldenHourEvening`), Winter Mist (`WinterFog`), Monsoon Rain (`ActiveMonsoonRain` + wet asphalt/plaza reflections), and Night (`21:30` with emissive twin-arm Y-streetlights).
- **5 Spatialized `AmbientSound` Emitters (`RealismAudio` tag):** Gentle non-intrusive birdsong (`Starter_Birds01` at Heritage Grove & Approach Park), soft lakeside breeze (`Starter_Wind05` at Boating & Promenade), and subtle plaza background ambience (`Starter_Background_Cue` at Main Entrance Plaza) with smooth `110–180 m` attenuation falloff.

---

## 5. Realism Pass 2 Visual Polish & Verification (2026-11-25)

Independent Sukhna Lake realism polish pass targeting 6 visually verified improvements on `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism` (zero mutations to `Tricity_SukhnaLake_Stab`, `Tricity_SukhnaLake`, `Tricity_Master`, or Claude's Phase 3A assets):

1. **Populated Circular Plaza Planters & Heritage Trees (Photo 3 Match):** Replaced tiny/culled EuropeanBeech saplings with proven non-Nanite STF broadleaf trees (`SM_green-tree01`/`SM_green-tree02`) seated cleanly on the raised planter soil top (`max(z_terrain, z_pl_top) + 0.24 m`) plus 4 overflowing shrub/flower accents per planter across all 6 circular river-cobble planters, framed by towering heritage trees behind the Entrance Monolith.
2. **Paved Dark-Asphalt Visitor Parking Apron (`LM04_ParkingMarkings`):** Added a terrain-draped `528`-tri `parking_asphalt` slab (`ComplexAsSimple` drivable collision) + `440`-tri concrete perimeter wheel-stop kerbs across `way/1155242709` beneath the painted white stall lines (`Cam 6`).
3. **Promenade Landward Treeline & Charcoal Deck (Photo 1 Match):** Relaxed dam embankment backslope placement (`<= 29°`) to establish a continuous dark-green broadleaf treeline and landward shrub border directly behind the lakeside palm avenue, paired with a cool charcoal promenade deck material.
4. **Full-Width Boulevard Median Flowering Hedges & Avenue Canopy (Photo 2 Match):** Widened staggered twin-row `SM_bush01` / `SM_grass_bush02` median hedges (`1.75 m` spacing) with `1,404` flowering accents (`SM_FlowerGroup01`) and denser `9.2 m` double-row avenue trees along Sarovar Path & Uttar Marg.
5. **Waterfront Boating Framing (`Cam 5`) & Luminous Travertine Garden of Silence (`Cam 7`):** Re-positioned `Cam 5` onto the lakeside terrace to showcase timber jetties and moored pedal boats; upgraded `LM13_GardenOfSilence` to warm-cream Chandigarh travertine stone (`gardensilence_stone`) with a warm dusk canopy accent light (`3100K`, no shadows) and unobstructed amphitheater framing.
6. **Distinct 6-Weather Lighting Showcase (`Plate 3`):** Separated Early Golden Dawn (`06:15 IST`, low solar orb + long shadows) from Clear Summer Afternoon (`13:30 IST`, overhead crisp sky) across the lush Entrance Plaza vantage.

### Measured Pass 2 Telemetry (`1920 × 1080` Standalone GPU, `WindowsMedium`)

- **Compiled / Spawned Totals:** `43,440 / 43,440` vegetation instances, `5,340` street-dressing HISM instances, `25` landmark meshes, `727` total level actors, **`1` unique Landscape shader permutation** (`PS=239`, `1.753 s` compile).
- **UE 5.3 Physics Raycast Audit:** `0` landscape probe misses (`0.02 cm` p95 / `0.08 cm` max vs `uint16`), `0` road-centre landscape pokes, `0` building overhangs, `0.00 cm` median / `1.02 cm` p95 road-centre height accuracy.
- **8 Fixed Cameras + 6 Weather Profiles Performance:** **`173.9 – 235.2 FPS`** (`3.69 – 4.99 ms` GPU, `500.1 – 1,365.1` draw calls, `1,312.9 – 1,447.7 MB` DXGI VRAM).
- **Protected Baseline Integrity:** `13 / 13` byte-for-byte intact.

