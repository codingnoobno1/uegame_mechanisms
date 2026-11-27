# 06 — Reference Road Factory (R5)

**Visual Reference:** [`visualizations/02_candidate_reference_roads_map.png`](visualizations/02_candidate_reference_roads_map.png)  
**Machine-Readable Registry:** [`reference_road_registry.json`](reference_road_registry.json)

---

## 1. Feasibility & Architectural Concept

Hand-authoring 920+ km of road corridors across `365.78 km²` is impossible for a small team; pure uniform procedural extrusion looks artificial and repetitive. The **Reference Road Factory** bridges both worlds: we hand-craft and visually sign off **10 reference streetscape kits (`100–250 m` each)** anchored to real Tricity OSM locations, extract their **parametric construction rules** (cross-section stack, material bindings, chainage spacing bounds, junction setback offsets, decal density, variation seeds), and propagate those *rules*—**never blind identical static-mesh copies**—along every compatible geographical spline across the world.

---

## 2. Ten Verified Candidate Reference Sites (Zero Fabricated Coordinates)

Every candidate below is an actual OSM way verified inside our compiled/corridor geodata on disk:

| Ref ID | Segment Archetype | Real Candidate Way | OSM Way ID | Macro-Tile | Center WGS84 (Lat, Lon) | Center ENU (m) | Evidence Status |
|---|---|---|---|---|---|---:|---|
| `REF_01` | **200 m Chandigarh V2 Boulevard** | Madhya Marg (`751.5 m`) | `osm_way_1030586415` | `MT_p004_p011` | `30.745544°N, 76.786699°E` | `(4397, 11578)` | Verified OSM alignment; ROW/cross-section from CMP/IRC |
| `REF_02` | **150 m Sector Boundary Road (V3)** | Sarovar Path (`834.5 m`) | `osm_way_129142066` | `MT_p000_p006` | `30.699946°N, 76.741604°E` | `(159, 6455)` | Verified OSM alignment; CMP V3 zero-frontage rule |
| `REF_03` | **100 m Traditional Market (V4)** | Sector 34 Market Road (`609.9 m`) | `osm_way_575487373` | `MT_p002_p008` | `30.719962°N, 76.765550°E` | `(2417, 8710)` | Verified OSM alignment; SCO parking & verandah spec |
| `REF_04` | **100 m Established Residential (V6)** | Sector 1/6/7 residential (`1730.5 m`) | `osm_way_129585761` | `MT_p007_p010` | `30.735483°N, 76.821168°E` | `(7716, 10516)` | Verified OSM alignment (already in `chandigarh_sukhna`) |
| `REF_05` | **250 m Mohali PR-7 Airport Road** | Airport Road (`1564.7 m`) | `osm_way_1102518138` | `MT_m001_p001` | `30.657189°N, 76.738311°E` | `(-84, 1711)` | Verified OSM alignment; GMADA `200 ft` (`61 m`) ROW |
| `REF_06` | **100 m Developing Sector 82A Road** | Sector 82A construction (`2217.4 m`) | `osm_way_1363419999` | `MT_m001_p000` | `30.646294°N, 76.735332°E` | `(-350, 499)` | Verified OSM alignment (already in `mohali_82a_amity`) |
| `REF_07` | **Representative Roundabout (Chowk)** | Sector 1/Capitol rotary (`115.9 m`) | `osm_way_129722903` | `MT_p005_p012` | `30.758021°N, 76.802589°E` | `(5897, 12985)` | Verified OSM roundabout ring geometry |
| `REF_08` | **Signalized Multi-Lane Junction** | Tribune Chowk (`50.5 m` node leg) | `osm_way_129450481` | `MT_p004_p006` | `30.704262°N, 76.789739°E` | `(4762, 7006)` | Verified OSM trunk intersection node |
| `REF_09` | **100 m Foothill / Forest Road** | Panchkula foothill (`2119.0 m`) | `osm_way_177274342` | `MT_p009_p009` | `30.729400°N, 76.844407°E` | `(9952, 9878)` | Verified OSM alignment bordering Shivalik slopes |
| `REF_10` | **Sukhna Recreational Pathway** | Sukhna Lake bund (`3018.2 m`) | `osm_way_1047478849` | `MT_p008_p011` | `30.746810°N, 76.827065°E` | `(8260, 11780)` | Verified OSM alignment (live in `SukhnaLake_Realism`) |

---

## 3. How a Reference Kit Propagates Without Repetitive Cloning

Each Reference Road Kit exports a **Rule Bundle (`RefKitSpec`)**, NEVER a single frozen chunk mesh:

1. **Surface Stack:** Cross-section slice definition (`07_CROSS_SECTION_SYSTEM.md`), physical material, and weather-aware `MI_*` material bindings (`MPC_TricityEnvironment`).
2. **Functional Placement Channels (Chainage-Driven):**
   - *Strict Functional Rules:* Streetlamps every `28–34 m` (staggered or median twin-arm on V2/PR-7), drain grates every `35–45 m` at kerb low points, traffic signals strictly at junction stop-lines (`R11`), speed breakers strictly near V4 markets/schools.
   - *Deterministic Organic Channels (`15_DETERMINISTIC_VARIATION.md`):* Avenue tree spacing (`11–16 m` with `±1.5 m` jitter, `12%` intentional gap allowance, species weighted by sector seed, hard exclusion around driveways, crossings, sight-triangles, and underground utilities), selective decal bursts (patches/cracks/oil weighted by road age and industrial proximity).
3. **Environment Coupling:** Left and right verge policies are evaluated *independently* per chainage step against the Roadside View Grammar (`R12`) and Claude's building footprints (`R13`), so a boulevard with a park on the left and SCOs on the right naturally emits park railing + lawn on the left and service lane + parking bays on the right!
