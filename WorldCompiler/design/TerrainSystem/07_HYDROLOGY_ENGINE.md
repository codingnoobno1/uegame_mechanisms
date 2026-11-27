# 07 · Hydrology Engine & UE 5.3 Water Evaluation (Phase 5)

This document audits available OSM hydrological data across Tricity, evaluates UE 5.3.2's Water plugin against World Partition and Android constraints, and specifies the reusable `HydrologyCompiler` architecture.

---

## 1. Verified OSM Hydrology Audit

Direct inspection of both cached OSM datasets (`mohali_82a_amity` and `SukhnaLake`) establishes exact real-world data availability:

| Feature Class | `mohali_82a_amity` Raw OSM (Verified) | `SukhnaLake` Raw OSM (Verified) | Currently Compiled? | Currently Built in UE? |
|---|---|---|---:|---:|
| Rivers (`waterway=river`) | **`1`** (`way/323889771`, `2,852.2 m` in region, `23` tiles) | `1` (`water=river` area `way/1284688287`) | Yes (line only) | **NO (Ignored)** |
| Streams (`waterway=stream`) | `0` | **`2`** (`way/1284688293`, etc.) | Partial | **NO** |
| Canals (`waterway=canal`) | `0` | **`3`** (`way/129573752`, etc.) | Partial | **NO** |
| Drains / Ditches / Nalas | `0` | `0` (`drain`/`nala` supported in `generate_landuse.py`; `ditch` missing!) | Partial | **NO** |
| Lakes (`relation` multipolygon) | `0` | **`1`** (`relation/8421510` Sukhna Lake, `1.368 km²`, 4 islets) | **NO (`relations` ignored!)** | **NO** |
| Ponds / Reservoirs (`natural=water`) | `0` | **`12`** `natural=water` (`8` ponds, `1` reservoir) | Closed ways only | Coarse OBB only |
| Wetlands (`natural=wetland`) | `0` | **`2`** (`way/1284688297`, etc.) | **NO (Not in `LANDUSE_CLASSES`)** | **NO** |
| Dams / Weirs (`waterway=dam`) | `0` | **`1`** (`way/1284688290`, 260 m) | **NO** | **NO** |
| Bridges (`bridge=yes`) | `0` tagged (`6` untagged geometric river crossings!) | **`7`** (`way/129779652`, etc.) | Flagged only | **NO** |
| Culverts / Tunnels (`tunnel=yes`/`culvert`) | `0` | **`2`** (`way/129722904`, etc.) | **NO** | **NO** |
| Fords (`ford=yes`) | `1` (`node/10081129415` on `way/323889771`, outside region) | `0` | **NO** | **NO** |

### Required OSM Parser Upgrades (`validate_geodata.py` & `generate_landuse.py`)
1. **Multipolygon Relation Assembly:** Parse `type=multipolygon` relations (`outer` + `inner` ring stitching) so lakes with islands (Sukhna Lake `relation/8421510`) and riverbanks compile natively.
2. **Expanded Hydrology Taxonomy:** Extract `waterway ∈ {river, stream, canal, drain, ditch, nala, dam, weir, riverbank}`, `natural ∈ {water, wetland}`, `water ∈ {lake, pond, reservoir, river, basin, canal}`, `tunnel=culvert`, `intermittent=*`, `seasonal=*`, `width=*`.
3. **Crossing Detector:** Automatically detect geometric intersections between roads/footpaths and waterways, classifying each crossing as `verified_bridge` (OSM `bridge=yes`), `verified_culvert` (OSM `tunnel=culvert`), `verified_ford` (OSM `ford=yes`), or `inferred_crossing` (geometric intersection without OSM bridge tag — e.g., the 6 Sector 82A crossings!).

---

## 2. UE 5.3.2 Water Plugin Technical Evaluation

Direct inspection of `C:\Program Files\Epic Games\UE_5.3\Engine\Plugins\Experimental\Water\Water.uplugin` and UE 5.3 documentation confirms:
- **Status in UE 5.3.2:** `IsExperimentalVersion: true`, `VersionName: "0.1"`, `EnabledByDefault: false`. Currently **NOT enabled** in `amityhorror.uproject`. Depends on 4 plugins (`Landmass`, `Niagara`, `GeometryProcessing`, `BlueprintMaterialTextureNodes`).
- **Critical Production Issues in UE 5.3.2 for Tricity:**
  1. **World Partition Streaming & Bounds Conflict:** Long `AWaterBodyRiver` splines spanning multiple World Partition cells create massive actor bounds and Landscape Edit Layer brush references that can force Landscape Streaming Proxies to stay always-loaded, defeating World Partition streaming.
  2. **Non-Deterministic Landscape Brush Coupling:** Automatic `WaterBrushManager` sculpting on Landscape Edit Layers interferes with offline deterministic heightmap builds and incremental component rebuilds.
  3. **Android / Mobile Incompatibility:** Default Water plugin materials rely on `Single Layer Water` refraction, dynamic Gerstner wave vertex meshes, and screen-space depth/underwater post-process passes that are unsupported or severely bottlenecked on Android Mobile Forward ES3.1/Vulkan (consistent with `design/SukhnaLake/05_LAKE_AND_WATER_SYSTEM.md §2`).

### Architectural Verdict: Hybrid Deterministic `HydrologyCompiler` + Dual Rendering Path
- **Single Source of Truth = Offline `HydrologyCompiler`** (pure deterministic Python, emits `waterbody_registry.json` + carved height deltas in `TRC_Hydro_Carve` + tiled water surface meshes + depth/flow textures + collision/gameplay volumes).
- **Primary Production Runtime (Windows + Android):** Tiled deterministic water surface meshes (`SM_Water_<tile>_<id>`, spatially loaded in World Partition, aligned cleanly with `128 m` tiles and `SukhnaLake/05_LAKE_AND_WATER_SYSTEM.md`), driven by:
  - **Windows (`WindowsMedium/High/Cinematic`):** `M_TricityWater_SLW` (`Single Layer Water` shading model, depth-texture absorption, dual-layer panning normals driven by flow vector & `MPC_TricityEnvironment` wind/rain ripples, shore foam from baked SDF).
  - **Android (`AndroidLow`):** `M_TricityWater_Mobile` (`Default Lit`, opaque/masked, vertex-baked shallow/deep color lerp, single panning normal map, static cubemap reflection + Fresnel, zero refraction, zero Gerstner WPO, zero underwater post-process).
- **Optional Native UE 5.3 Water Plugin Adapter (`WaterBodyLake` / `WaterBodyRiver`):** Because `HydrologyCompiler` outputs clean 3D splines, closed boundary rings, and carved `TRC_Hydro_Carve` beds, an **optional editor adapter** can also spawn native `AWaterBodyLake` / `AWaterBodyRiver` actors **with `bAffectsLandscape = false`** (disabling experimental brush carving so it never corrupts deterministic terrain!) ONLY if a specific Windows-only hero scene later needs Epic's Water Plugin buoyancy/wave solver. **Do NOT enable the Experimental Water plugin in `.uproject` until explicitly approved for a Windows hero test.**

---

## 3. Verified Data vs. Procedurally Estimated Hydrology Separation

Every waterbody entry in `waterbody_registry.json` explicitly tags every geometric and hydraulic field with its provenance (`VERIFIED_OSM`, `VERIFIED_PUBLISHED`, `MANUAL_OVERRIDE`, or `SYNTHETIC_ESTIMATE`):

| Parameter | Verified Source (When Present) | Deterministic Procedural Estimate (Flagged `SYNTHETIC_ESTIMATE`) |
|---|---|---|
| Centerline / Lake outline | OSM `way` / `relation` (`VERIFIED_OSM`) | Never fabricated; only OSM/override geometries are built |
| Channel top width | OSM `width=*` tag | Defaults by class: `river = 14.0 m`, `canal = 8.0 m`, `stream = 4.0 m`, `drain/nala = 3.0 m`, `ditch = 1.5 m` |
| Water surface elevation $z_w(s)$ | Surveyed benchmark or `terrain_override_registry.json` | Derived from conditioned bare-earth DEM along channel minus bank freeboard (`1.2 m` river, `0.8 m` stream/drain), enforced **monotonically non-increasing downstream** via isotonic regression! |
| Riverbed depth $D_{\max}$ | Published survey (e.g. Sukhna mean `2.4 m` / max `4.9 m`) | Parabolic/trapezoidal cross-section: `river = 1.8 m`, `canal = 1.5 m` (concrete trapezoidal), `stream = 0.7 m`, `drain/nala = 0.9 m` |
| Riverbank slope | Surveyed/engineered retaining wall | Natural earth bank `1:3` to `1:5` (`11°–18°`), engineered canal/promenade `1:1` to vertical wall |
| Flow velocity & direction | Flow direction = OSM way node order validated against DEM downhill slope! | Manning's equation estimate from local bed slope $S = -dz_w/ds$ (`0.2–1.5 m/s`), exported as normalized 2D UV flow vector `(fx, fy)` for shader panning |

---

## 4. `HydrologyCompiler` Processing Stages

1. **Downhill Validation & Monotonic Profile Solver:** Sample bare-earth DEM along every river/stream polyline. Confirm OSM node order goes downhill (reverse flow direction tag if reversed in OSM, flagging `flow_reversed_from_osm: true`). Apply isotonic regression so $z_w(s_{i+1}) \le z_w(s_i)$ everywhere (no uphill waterfalls!).
2. **Landscape Carving (`TRC_Hydro_Carve` Edit Layer):**
   - For rivers/streams/canals: carve trapezoidal/parabolic channel cross-section to bed elevation $z_{\text{bed}}(s) = z_w(s) - D(r)$, rising smoothly along bank slopes `W_bank = max(3.5 m, 3.0 × bank_height)` into surrounding terrain.
   - For lakes/ponds: carve synthetic bathymetry $D(d) = D_{\max} \cdot \text{smoothstep}(0, R_{\text{shelf}}, d)$ from shoreline signed distance $d$ (exempting inner islets!).
   - **Never carve above existing DEM** (`Δz <= 0` except where engineered levees/bunds are explicitly authored in `terrain_override_registry.json`).
3. **Weightmap & Riparian Mask Generation:**
   - Submerged bed (`z < z_w - 0.15 m`): `RiverbedSediment` = `1.0`.
   - Wet shoreline transition (`z_w - 0.15 m <= z <= z_w + 0.60 m`): `WetSoil` + `Sand` / `Gravel` blend.
   - Riparian vegetation band (`0.5 m` to `12.0 m` outside shoreline, slope `< 30°`): exported as `riparian_zone` polygon mask consumed by `VegetationCompiler` for reeds, sedges, shrubs, and riverbank trees!
4. **Water Surface Mesh & Depth/SDF Texture Baking:**
   - Generate clean, non-overlapping water ribbon/polygon meshes (`4 m` longitudinal spacing on rivers, constrained Delaunay `8–40 m` edges on lakes), split into `128 m` tiles with shared edge vertices.
   - Bake vertex colors (`R = normalized depth`, `G = distance to shore`, `B = flow_u`, `A = flow_v`) so **Android Mobile shaders need ZERO depth-texture fetches**, while Windows also receives an optional `1 px/m` `R16F` depth+SDF tile texture for crisp foam and optical absorption!
5. **Collision, Gameplay & Vehicle Safety Volumes:**
   - Water surface mesh has `NoCollision` for pawns/vehicles (allowing wheels to touch the carved Landscape riverbed underneath!).
   - Emit lightweight per-waterbody **overlap trigger volumes** (`ATricityWaterVolume`) tagged with `water_id`, `water_surface_z_cm`, and `max_depth_m`:
     - `depth < 0.35 m` (shallow ford/edge): splash VFX + audio + mild drag (drivable!).
     - `depth >= 0.55 m` (deep channel/lake): triggers Chaos vehicle hydro-stall + player swim/wade or safe bank respawn (preventing vehicles from driving indefinitely underwater across the riverbed!).
     - Optional invisible `Pawn`/`Vehicle` blocking barrier along steep engineered retaining walls (e.g., Sukhna promenade wall) where swimming is disallowed.
6. **Culvert & Bridge Coordination:**
   - At `verified_culvert` crossings, `HydrologyCompiler` terminates water carving `2 m` short of the road embankment and spawns concrete culvert headwalls at inlet/outlet while road grading remains continuous across the top.
   - At `verified_bridge` / `inferred_crossing` (bridge) locations, riverbed carving passes continuously beneath the span while `RoadCompiler` elevates the bridge deck cleanly above `z_w + 2.0 m`.

---

## 5. Available Local Water Texture Assets (Verified)

No third-party water plugins need to be bought or downloaded to begin:
- `/Game/Watermills/Materials/` (`MM_River`, `MM_Lake`, `MM_PondScum`, `MM_Caustics`, `MM_WaterSplash`, `MM_Riverbank`) — harvest normal maps, caustics, and scum textures only (old UE 4.26 masters).
- `/Game/STF/Pack03-LandscapePro/Environment/Landscape/Water/` (`M_water_panarReflection`, `M_ocean_shader_new`) — harvest normal maps only (do NOT use planar reflection on Android!).
- `/Game/TMBackyardPack2/` (`M_Water`) and `MyProject7/ProceduralBuildingGenerator` (`M_Water_Foam`, `M_SplashFoam`, `M_WaterDrop_SubUV`) — foam and splash texture sources.
- All production water shaders will be built fresh as **100% LWC-safe native UE 5.3 materials** (`M_TricityWater_SLW` + `M_TricityWater_Mobile`) bound directly to `MPC_TricityEnvironment` (wind, rain ripples, sun color).
