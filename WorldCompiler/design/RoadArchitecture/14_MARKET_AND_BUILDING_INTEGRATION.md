# 14 — Sector Market & Building Architecture Integration (R13)

**Machine-Readable Dependency Graph:** [`road_building_dependency_graph.json`](road_building_dependency_graph.json)  
**Coordinated Reference:** Claude Phase 4A (`WorldCompiler/design/EvolvableOpenWorld/`, `ArchitectureCapacity/`, `rendering_interface_schema.json v1.2.0`)

---

## 1. Clean Component Separation on a Market Street (V4 / SCO / Commercial)

A Chandigarh Sector 22/35 SCO market street or Mohali Sector 82A shuttered commercial row is NEVER authored as a fused "street + buildings" mesh. Instead, **11 independent layers** assemble cleanly via shared geographical coordinates (`WorldFrame`, UTM 43N / EGM2008):

| Layer | Owner | Update Scope |
|---|---|---|
| 1. Road Carriageway, Kerbs & Markings | **Antigravity** | `252 m` road mesh chunk (`RD_OSM_*`) |
| 2. Parking Apron & Angled Bays | **Shared** (Antigravity paved apron + slot graph; Claude lot tie-in) | Parking polygon / HISM markings |
| 3. Pedestrian Sidewalk & Crossings | **Antigravity** | Road pavement + pedestrian graph (`R18`) |
| 4. Building Footprint & Plot Boundary (`PLOT_<bldg_id>`) | **Claude** (from verified M1 footprints) | `building_spatial_eligibility.json` |
| 5. Exterior SCO Facades & Colonnade Verandahs (`/EXT`) | **Claude** | Modular SCO architectural kit |
| 6. Shop & PG Interiors (`/INT`, `ATricityBuildingInterior`) | **Claude** | Dynamic level (`45 m` load / `60 m` unload) |
| 7. Commercial Shopfront Signage | **Claude** (building fascia) / **Antigravity** (roadside directional boards) | Independent MI / TextRender |
| 8. Street Furniture (lamps, benches, bins, kiosks, boom barriers) | **Antigravity** | Per-`252 m`-cell HISM |
| 9. Roadside & Plaza Vegetation | **Antigravity** | Per-`252 m`-cell HISM (`NO_COLLISION`) |
| 10. Pedestrians & Sidewalk Agents | **Antigravity** (routing) + **Shared** (shop entry doors) | Pedestrian graph + door portal hooks |
| 11. Moving & Parked Vehicles | **Antigravity** | Traffic sim + parking slot registry |

---

## 2. Hard Decoupling Invariants

1. **Zero Building-to-Road Mesh Fusion:** Complete buildings, shop verandahs, and sign fascias are NEVER attached to road StaticMeshes.
2. **Stable Cross-Agent Building IDs:** All driveway drops, pedestrian door-access nodes, and pad elevations reference Claude's immutable IDs (`osm_way_*`, `ovt_*`, `LM_*`, `PLOT_<id>`).
3. **One-Way Non-Cascading Updates:**
   - Upgrading a shop interior (`/INT`) or SCO exterior facade (`/EXT`) **NEVER** triggers road geometry regeneration.
   - Resurfacing asphalt, adding weathered decals, upgrading lamps, or refreshing median trees **NEVER** triggers adjacent building rebuilds.
   - **ONLY** changing a road's horizontal alignment, carriageway width, or vertical elevation emits an invalidation notice (`road_grading_and_collision.json` version bump) affecting adjacent plots within `corridor_half_width + 10 m`.

---

## 3. Resolving the Audited Sector 82A Road-vs-Building Conflict (Claude Request #2)

Our read-only audit of `ArchitectureCapacity/03_CONFLICT_RESOLUTION.md` and `building_spatial_eligibility.json` uncovered the **exact root cause** of all `134` road-vs-building overlaps in Sector 82A:
- **`100%` (`134/134`)** occur on roads with **estimated** class-default widths (`6.0 m` blanket residential default); **`0`** occur on surveyed OSM widths.
- **`7` of `47` `road_width_review` flags** are caused *purely* by legacy `roads_v2`'s blanket `+1.0 m` junction fan radius over-expansion.
- **`6` `road_width_review` + `3` quarantined buildings** inside Claude's Southern Pilot (specifically including **`ovt_e42b9650`**, overlapping the road by `0.553 m` at the R1/R4 turn) remain an open blocker.

**Phase 4B Resolution Protocol (Zero Fake Moving of Real Buildings):**
1. Reclassify narrow internal Sector 82A lanes to `RC11_NarrowResidentialLane` (`4.2 m` carriageway, consistent with real developing Mohali service lanes) where `width_source == "class_profile_estimate"` AND an M1 verified building sits within `3.0 m` of centerline.
2. Replace `+1.0 m` junction fan patches with **exact chamfered curb-fillet arcs** (`11_JUNCTION_ROUNDABOUT_FACTORY.md`), clearing all `7` fan-only overlaps immediately.
3. Re-export `road_grading_and_collision.json` (`interface v1.3.0`) so Claude can re-run spatial eligibility and recover valid pilot buildings cleanly without shifting real footprints!
