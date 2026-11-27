# 05 · Lake and water system

## 1. Inputs

| Input | Status | Value |
|---|---|---|
| Water outline | **VERIFIED** (OSM relation 8421510) | 217-vertex ring, 1.368 km², plus 4 islets. `data/sukhna_lake_outline.json` |
| Islets | **VERIFIED** (members 1284688298/299/300, 360445772 "Shoe island") | Shoe island 6,752 m², with a 13.2 m square watch tower beside it (`way/360812794`) |
| Mean / max depth | **VERIFIED published** (Wikipedia) | 2.4 m / 4.9 m |
| Bathymetry | **UNAVAILABLE** | Approximated, see §3 |
| Water level vs. promenade | **UNVERIFIED** | Site survey: measure promenade-to-water height at 5+ points |
| Siltation | VERIFIED (Wikipedia) | Volume reduced to 56% of original, which implies shallow margins (INFERRED) |
| Activities on the water | VERIFIED (Chandigarh Tourism) | 2- and 4-seat pedal boats, Shikara, solar cruise. Motorboats banned (Wikipedia). |

## 2. Geometry pipeline (offline, in the world compiler)

Same philosophy as Roads V2: generated deterministically from data, never hand-placed.

1. **Lake surface mesh:** triangulate the OSM ring minus the islets (constrained Delaunay, max edge 8 m near shore and 40 m offshore), split into 128 m tiles with shared edge vertices. Z = water level (constant, from the survey). UVs come from world XY, so tiling is seamless.
2. **Lake bed mesh:** same triangulation, with Z = level − depth(d), where d = distance to the shoreline:
   `depth(d) = Dmax · smoothstep(0, R, d)`, with Dmax = 4.9 m and R chosen so the area-weighted mean depth ≈ 2.4 m (solved numerically at compile time).
   This is an **approximation**, labelled `bathymetry: synthetic` in the tile manifest so it can be replaced if survey data appears.
3. **Shoreline strip:** a 0–6 m band along the ring with two profiles:
   * *Engineered edge* along the promenade (`way/1024118089` within 30 m): vertical or stepped retaining wall. The profile and material are **UNVERIFIED** until surveyed. Default: a 1.0 m concrete/stone wall with a coping stone.
   * *Natural edge* (north/east): gentle 1:6 slope, mud → reeds → grass.
4. **Depth texture:** bake a 1 px/m signed-distance plus depth texture per tile (R16F) for the water shader (colour absorption, foam, shoreline fade).
5. **Islets:** extruded terrain with 1:4 slopes, trees, and the watch tower as a placeholder until surveyed.

Why not the UE Water plugin's Lake body? It is experimental in 5.3 and drives landscape edits. It would break the deterministic, tile-based compiler and the separation between World Partition cells. A custom mesh plus shader gives full control on both platforms.

## 3. Shading (Windows)

`M_Water_Lake` (Single Layer Water shading model):

| Feature | Implementation |
|---|---|
| Colour and absorption | Scattering/absorption coefficients for green-brown, sediment-laden lake water. Tune the values to survey photos at noon, golden hour and night. |
| Depth | Depth texture (§2.4) drives colour, opacity and foam |
| Normals | Two panning tiling normal maps (8 m and 1.5 m wavelength) + macro variation. Wind direction is a material parameter. |
| Reflections | Lumen reflections (high quality on, translucency off) with SSR fallback |
| Shoreline | Foam band from distance-to-shore, plus a wet-darkening decal on the promenade wall at the water line |
| Ripples | Boats: a render-target ripple sim (64 m window following the player), with boats writing impulses. Off at distance. |
| Floating debris | Niagara spawn of leaves and plastic near the edges (low density; also a clutter hint for siltation realism) |
| Birds | Separate track (P8) |

Underwater (only if swimming or a dropped camera is allowed): post-process volume below the water plane with a murky fog colour and 3–5 m visibility. Swimming is **not** recommended (motorboats are banned and swimming is not a public activity there), so a cheap fallback is enough.

## 4. Shading (Android)

`M_Water_Lake_Mobile` (Default Lit, opaque):

* Base colour lerps between shallow and deep colours using the vertex-colour depth baked into the lake mesh (no depth texture lookup).
* One panning normal map, a static cubemap reflection captured per area (day/sunset/night), Fresnel.
* No refraction and no translucency. The shoreline fade comes from vertex alpha into an opaque foam band mesh.
* The ripple render target is disabled.

## 5. Performance strategy

| Item | Budget / approach |
|---|---|
| Lake mesh | About 1.37 km² at 8–40 m edges → roughly 6–10k triangles total. Tiled, World Partition streamed with HLOD = a single flat quad per cell. |
| Shader cost (Win) | Single Layer Water ≈ 1–1.5 ms at 1080p on an RTX 4060 (estimate, **to be measured** with the drive-test perf harness) |
| Reflections | Lumen reflections on. On "Low" quality fall back to SSR + sky. |
| Boats | Pedal boats are skeletal or static, with ≤ 5k tris each and a pooled 30–50 visible (count UNVERIFIED, from survey). Movement on splines. Buoyancy via a simple height sample, not physics. |
| Android | Mobile material plus static cubemap. Target ≤ 0.5 ms. |

## 6. Assets that can help (from `03_`)

| Need | Existing asset | Use |
|---|---|---|
| Water normal maps | Watermills (`MI_Riverbank_Pond`, `MI_PondScum`), STF `M_water_panarReflection`, TMBackyard `M_Water`, Venice `M_Water`, PBG `M_Water_Foam`, `M_SplashFoam`, `M_WaveSplash_*` | Harvest normals and foam textures only |
| Pond scum / algae | Watermills `MI_PondScum` | Near-shore algae patches in siltation zones |
| Splash VFX | ProceduralBuildingGenerator `M_ParticleWater_MASTER` (+ `_Mobile`), `M_WaterDrop_SubUV` | Boat splashes (re-author in Niagara) |
| Shore rocks | Megascans_4K/2K granite rocks, Bridge `we1jdig` Beach Rock Formation | Natural edges |
| Sand and mud | Bridge Dry Sand (`xflsfcd`, `xfgpdii`), Megascans_4K soils (clay, mud) | Lake bed and margin |
| Placeholder | `/Game/Tricity_UT/Shared/Materials/MI_Greybox_Water` | Greybox phase |

Missing: reeds and aquatic plants native to North India, and a pedal boat, Shikara and solar-cruise boat. These need modelling, or textures via `12_`.
