# 11 — Junction and Roundabout Factory (R10)

**Visual Reference:** [`visualizations/04_roadside_view_and_junctions_map.png`](visualizations/04_roadside_view_and_junctions_map.png)  
**Machine-Readable Schema:** [`junction_schema.json`](junction_schema.json)

---

## 1. Junctions as First-Class Graph Nodes (Replacing Legacy `+1.0 m` Fan Patches)

In legacy `road_geometry.py`, junctions trimmed incoming edges by a blanket `radius = max(width)/2 + 1.0 m` and emitted a convex fan patch. Our audit proved this created **`7` false building overlaps** inside Sector 82A (`ArchitectureCapacity/03_CONFLICT_RESOLUTION.md`) and could not model median noses, splitter islands, pedestrian crossings, or variable-radius roundabouts.

Phase 4B treats every junction (`deg >= 3` or roundabout cluster) as an **independent graph node** owned by the single `1,008 m` Macro-Tile containing its centroid `(x, y)`, compiling its own exact geometry, lane connectors, traffic-control hooks, and collision patch.

---

## 2. Eight Reusable Junction Families

| Family ID | Description | Typical Tricity Locations | Geometry & Control Characteristics |
|---|---|---|---|
| `JF01_ThreeWay_T_Y` | Three-way T or Y intersection | V3→V4 sector entries, Mohali 82A T-junctions | Exact curb fillet arcs (`R = 4.5 m` residential, `9.0 m` arterial), give-way/stop markings on minor leg |
| `JF02_FourWay_Unsignalized` | Unsignalized four-way crossing | Internal V5/V6 intersections, developing Sector 82A | All-way give-way or minor-road stop lines, compact `4.5–6.0 m` curb fillets, zero signal clutter |
| `JF03_FourWay_Signalized` | Signalized four-way urban junction | Press Light Point, Sector 17/22/35 light points | 4-leg stop lines, zebra pedestrian crossings, right-turn storage pockets, 1 `AJunctionTrafficController` |
| `JF04_Small_Residential_V6` | Compact residential lane crossing / cul-de-sac | Sectors 2–47 inner pockets, Panchkula V4 | Tight `3.5–4.5 m` curb radii preserving adjacent residential plot walls & driveways |
| `JF05_MultiLane_Arterial_Divided` | Divided V2/PR-7 arterial junction | Madhya Marg, Dakshin Marg, PR-7 junctions | Median nose setbacks (`-6.0 m`), left slip-lanes with triangular splitter islands, overhead IRC:67 signs |
| `JF06_Chandigarh_Roundabout_Chowk` | Parametric multi-leg roundabout (chowk) | All `268` audited Tricity roundabouts (e.g., Matka Chowk, Sector Chowks, PR-7 rotaries) | **Strictly Left-Hand Traffic (LHT) clockwise circulation**, exact OSM ring radius, landscaped central island + B&W perimeter kerb, flared tangential entry/exit aprons, dashed give-way lines |
| `JF07_ServiceRoad_SlipMerge` | Arterial ↔ parallel service road merge | Madhya Marg, Dakshin Marg, Mohali PR-7 Airport Rd | `C1` taper merge nose (`>= 25 m`), one-way entry/exit splitter curb, zero reverse-entry lanes |
| `JF08_GradeSeparated_Flyover_Interchange` | Flyover / underpass interchange | Tribune Chowk (planned), Zirakpur/NH-5 flyovers, underpasses | Restored stabilized `roads_3d.py` bridge deck (`0.65 m`), `24 m` approaches, piers/abutments, decoupled upper/lower layer collision (`layer != 0`) |

---

## 3. Empirical Roundabout Evidence (`N = 268` Real OSM Rotaries)

Measuring all **`268`** real OSM roundabouts across our audited corridor + 82A + Sukhna datasets proves why uniform roundabout templates are invalid:

| Measured Radius Band | Real OSM Count | Representative Examples |
|---|---:|---|
| `< 10 m` (Mini / Compact urban rotary) | `145` | Inner sector / Mohali local rotaries |
| `10 – 15 m` (Standard V3 sector chowk) | `73` | Typical Chandigarh V3/V3 corners |
| `15 – 20 m` (Major V2/V3 chowk) | `27` | Arterial Chandigarh intersections |
| `20 – 25 m` (Large arterial chowk) | `17` | `osm_way_501611332` (`24.3 m`, 82A), `osm_way_1035053138` (`21.1 m`, Chd) |
| `25 – 35 m` (Major highway rotary) | `5` | `osm_way_501611328` (`27.6 m`), `osm_way_1216482063` (`27.2 m`) |
| `> 35 m` (Expressway / PR-7 mega-rotary) | `1` | `osm_way_375252539` (**`45.2 m` radius**, PR-7 Airport Rd) |

Every `JF06` roundabout extracts its **true inscribed ring radius $R_{\text{osm}}$** and exact approach leg angles directly from OSM, constrains plane tilt to `<= 2.0%` (proven in `compile_sukhna_stab.py`), synthesizes clockwise circulatory lanes (`2–3` lanes scaled by max incoming class), and generates a circular manicured turf/shrub island with beveled `+7 cm` B&W kerb.

---

## 4. Per-Junction Node Geometry & Topology Contract

Every compiled junction record in `junction_schema.json` emits:
- `incoming_road_ids` & `outgoing_road_ids` sorted counter-clockwise by approach azimuth.
- **Exact Chamfered Curb Fillet Arcs:** Tangent-matched circular fillets between adjacent leg outer kerbs (replaces `+1.0 m` fan expansion, immediately resolving the `7` fan-only Sector 82A building overlaps).
- **LHT Lane Connectors (`Cubic Bezier`):** Maps each incoming lane to valid outgoing lanes (kerb lane `0` → left/straight; inner lane → straight/right; prohibited U-turns except marked median breaks), directly feeding `ZoneGraph` and `lanes_3d.json`.
- **Stop Lines, Pedestrian Zebra Crossings & Median Setbacks:** Computed back from the exact curb-fillet tangent point (`stop_line = tangent - 3.5 m`; `zebra_width = 3.0 m`; `median_nose = tangent - 4.5 m`).
- **Single Collision Owner:** Each junction patch belongs atomically to the `252 m` `CollisionGrid` chunk containing its center `(x, y)`—zero duplicate overlapping collision triangles across legs!
