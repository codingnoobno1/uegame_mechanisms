# Sukhna Lake, Chandigarh: master plan

Status: **analysis and documentation only** (2026-11-25). No level, asset or world data has been built or changed for Sukhna Lake.

Every factual statement in this folder is labelled as one of:

| Label | Meaning |
|---|---|
| **VERIFIED** | Read from a named primary source in this session: OpenStreetMap (ODbL), the official Chandigarh Tourism site, Wikipedia, a dated Tribune article, a Commons file page, or the asset registry of a local Unreal project. |
| **INFERRED** | Derived from verified data, with the derivation stated, e.g. "OSM building nearest to the Mermaid node". |
| **UNVERIFIED** | Not confirmed. Needs a site visit, a licensed photograph or an owner's confirmation before it is built. |

Nothing has been invented to fill a gap. Gaps are listed as gaps.

## 1. Objective

Build Sukhna Lake as a detailed, explorable Indian landmark inside the Tricity open world. It must use the same geography and coordinate frame as `Tricity_Master` (UTM 43N, Amity origin, 1 m = 100 uu, X = East, Y = South). It should look like Chandigarh, not like a generic Western waterfront.

Hero scope (phase 1 of production):

* South-west lake front, the "Sukhna Lake Complex": entrance plaza, CITCO cafeteria / **Chef Lakeview** complex (which contains the **Mermaid** restaurant and pub), boating jetty and pedal-boat fleet, viewpoint, information office, toilets, ATM, drinking water, bicycle parking, park.
* The dam-top promenade, OSM `way/1024118089` (2.49 km, paved, pedestrian), plus the two parallel footways.
* Car and two-wheeler parking nearest the complex.
* Lake water body with islets, shoreline and a depth gradient.

Secondary scope (later phases): Lake Club (members' club, exterior only at first), the Bird Park edge, the Garden of Silence at the east end, the Sukhna Wildlife Sanctuary edge as a far-field backdrop, and the road network linking to Sectors 1, 5, 6 and 7.

## 2. Key verified facts

| Item | Value | Source |
|---|---|---|
| Lake water polygon | OSM relation 8421510 (`natural=water`, `water=lake`) with 4 inner islets | OSM |
| Mapped water area / perimeter | **1.368 km² / 8.46 km**, extent about 2.22 × 1.29 km | Computed from OSM ring (`data/sukhna_lake_outline.json`) |
| Published lake area | 3 km² | Wikipedia, Chandigarh Tourism |
| Wetland area | about 565 acres (about 2.29 km²) | Tribune, 20 May 2025 |
| Depth | average 2.4 m, maximum 4.9 m | Wikipedia (no bathymetry available) |
| Created | 1958, by damming the Sukhna Choe | Wikipedia, Chandigarh Tourism |
| Open | daily 05:00–21:00, free entry | Chandigarh Tourism |
| Eating points | "CITCO Cafeteria", "Chef Lakeview" and other eating shops | Chandigarh Tourism |
| Mermaid | Restaurant and pub inside the Chef Lakeview complex. CITCO planned private operation (May 2023), and the outcome is unknown. | Tribune, 18 May 2023 |
| Boating | 2-seat and 4-seat pedal boats, Shikara, "solar cruise", ticket counter | Chandigarh Tourism |
| Promenade | `way/1024118089`, `highway=pedestrian`, `surface=paved`, 2,494.8 m | OSM |
| Vehicles on dam top | Barred | Wikipedia |
| Centroid (resolved by compiler) | 30.7419776 N, 76.8176747 E. Local (7369.49, 11230.03) m, Unreal (736949, −1123003) cm, 13.43 km from origin. | `WorldData/places_resolved.json` |

The area discrepancy (1.37 vs 2.29 vs 3 km²) is real. The OSM polygon traces today's mapped open water, while the published figures are the design/wetland extents. **Use the OSM polygon for the water mesh**, and keep the published figures as documentation only.

## 3. Quality targets

| Target | Windows (RTX 4060 class) | Android (mid-range) |
|---|---|---|
| Frame rate | 60 fps at 1080p (the project already caps at 60) | 30 fps |
| Hero building textures | 4K for the main facade and signage trims. 2K tiling materials. | 1K, mobile LOD material |
| Water | Single Layer Water shading, screen-space or Lumen reflections, depth colour, shoreline foam | Opaque or translucent mobile water, cubemap reflection, vertex-colour depth |
| Lighting | Lumen GI. Day, golden hour, night with emissive signage. | Baked lightmaps or static sky, no Lumen |
| Geometry | Nanite for static hero meshes and rocks | Nanite is unavailable, so authored LODs and HISM are mandatory |
| Interiors | Hero interior (Chef Lakeview dining + counter) fully enterable | Simplified interior or a portal-culled cell |

## 4. Development phases

| Phase | Output | Depends on |
|---|---|---|
| **P0 (this phase)** Audit and plan | These 13 documents and the `data/` inventories | — |
| **P1** Site survey | Geotagged photo set, tape measurements of the cafeteria complex, jetty, railings, lamps, benches and signboards. Written permission questions for CITCO branding. | P0. Best done in person: the site is about 13 km from Amity. |
| **P2** World-compiler region | New region `chandigarh_sukhna` in `config/tricity_regions.json`, with OSM + Overture extraction and compilation into 128 m tiles. Lake outline, promenade, parking and road meshes go through the same Roads V2 / tile pipeline. | P0 data. The vehicle-lab milestone should finish first, since it is paused (see `WorldCompiler/VEHICLE_LAB_STATUS.md`). |
| **P3** Terrain and water | Lake mesh from the OSM ring, a depth field, shoreline strip, embankment profile and DEM-based terrain | P2 and a DEM source (SRTM/ALOS, not yet acquired) |
| **P4** Promenade and landscape kit | Paving, railings, lamps, benches, bins, planters and trees (`06_PROMENADE_AND_LANDSCAPE.md`) | P1 measurements |
| **P5** Hero architecture | Chef Lakeview complex exterior, with modular kit + custom trims | P1 photos and dimensions |
| **P6** Interiors | Dining hall, counter, kitchen, washrooms (`08_`) | P5 |
| **P7** Parking and traffic | Bays, barriers, two-wheeler stands, signage; integrates with Roads V2 and the future traffic subsystem | P2, vehicle lab |
| **P8** Life | NPCs, boats moving on splines, ambient audio, birds | Multiplayer / NPC work (separate tracks) |
| **P9** Optimisation | HLOD, ISM/HISM conversion, Android LODs and materials, perf captures | All |

## 5. Dependencies and blockers

1. **Coordinate coverage:** `Tricity_Master` currently contains only the 2 × 2 km Sector 82A region. Sukhna is 13.4 km away and needs its own compiled region. It stays in the same frame, so no re-origin is needed. Large World Coordinates cover the distance.
2. **No DEM yet:** the compiler sets elevation to 0 everywhere. The lake, dam and the slope towards the Shivaliks need real terrain heights, so a DEM must be acquired and licensed.
3. **No bathymetry:** only average and maximum depth are published, so depth will be an approximation and is marked as such.
4. **Branding rights:** CITCO, Chef Lakeview and Mermaid are real operators. Shipping their names and logos needs permission, or fictionalised equivalents (`10_SIGNBOARDS_AND_BRANDING.md`).
5. **Incompatible content:** `Scene_RoadsideConstruction` is saved by UE 5.4 and cannot load in UE 5.3.2 (`04_ASSET_COMPATIBILITY.md`).
6. **Scaling issues from the Antigravity audit:** per-actor lanes and buildings, and thousands of external actors. Sukhna must be built with HISM/ISM and data-driven tiles from the start, and must not repeat the per-actor greybox pattern.

## 6. Acceptance criteria for the finished landmark

* Every placed real-world feature traces back to a verified source in `02_REAL_WORLD_REFERENCES.md` or to a site-survey record. Unverified features are flagged in the level as placeholders (`TRC_Unverified_*`).
* Lake outline matches OSM relation 8421510 within 1 m in the shared frame. Promenade, piers and car parks match their OSM ways within 1 m.
* Windows: 60 fps at 1080p on an RTX 4060 class GPU, with p95 frame time ≤ 16.7 ms on the promenade and the cafeteria interior, measured with the vehicle-lab style harness.
* Android: 30 fps on the target device class with the mobile material set, and no Nanite dependence.
* The car can drive every public road and car park in the region with no road-contact failures, tested with the existing drive-test harness.
* Real branding ships only with written permission. Otherwise fictionalised boards ship, and the decision is recorded.
* All third-party assets are listed with source and licence in `03_` / `04_`, and none use UE 5.4+ packages.

## 7. Document map

| File | Contents |
|---|---|
| `01_GEOGRAPHICAL_ANALYSIS.md` | Boundaries, coordinates, roads, lake geometry, promenade, parking |
| `02_REAL_WORLD_REFERENCES.md` | Every source with URL, date, licence and confidence |
| `03_EXISTING_ASSET_INVENTORY.md` | What exists on disk, with filesystem and Unreal paths |
| `04_ASSET_COMPATIBILITY.md` | UE 5.3.2 compatibility, extraction, platform suitability |
| `05_LAKE_AND_WATER_SYSTEM.md` | Water rendering, shoreline, depth, performance |
| `06_PROMENADE_AND_LANDSCAPE.md` | Paving, railings, lighting, benches, trees, bins |
| `07_RESTAURANT_ARCHITECTURE.md` | Verified establishments, buildings, construction strategy |
| `08_RESTAURANT_INTERIORS.md` | Dining, kitchen, counters, washrooms |
| `09_PARKING_AND_TRAFFIC.md` | Car parks, two-wheelers, roads, crossings, signs |
| `10_SIGNBOARDS_AND_BRANDING.md` | Verified vs proposed signage |
| `11_MATERIAL_AND_TEXTURE_INVENTORY.md` | Reusable materials by purpose, scale and runtime resolution |
| `12_CUSTOM_TEXTURE_GENERATION_PROMPTS.md` | Prompts for genuinely missing textures |
| `data/` | Raw OSM extract, lake outline, key-feature footprints, asset-registry audits, inventories (CSV/JSON) |
| `sukhna_osm_extract.py`, `analyse_audit.py`, `../../asset_audit.py` | Reproducible scripts that produced `data/` |
