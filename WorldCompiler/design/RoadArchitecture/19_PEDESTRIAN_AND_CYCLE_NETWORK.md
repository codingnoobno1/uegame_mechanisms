# 19 — Pedestrian, Bicycle and Parking Networks (R18)

---

## 1. Five Independent Multi-Modal Graphs

Rather than cramming pedestrians, cyclists, parked vehicles, and fast traffic onto one undifferentiated road graph, WorldCompiler compiles **five coupled but independent topological networks** sharing exact junction & crossing anchor nodes:

| Graph | Primary Geometry Source | Routing / Runtime Usage | Hard Exclusion Rule |
|---|---|---|---|
| **1. Vehicle Graph (`lanes_3d` / `ZoneGraph`)** | `RC01–RC14` carriageways & junction Bezier connectors | AI traffic (`R17`), `UTricityMapDataSubsystem` vehicle A\* | Strictly excluded from `RC15` (Sukhna/V7) & `RC16` (V8 cycle tracks) |
| **2. Pedestrian Graph (`ped_graph.json`)** | `pavements`, `RC15` V7 green belts, Sukhna bund, Sector 17 Plaza, park paths, SCO verandahs, shop door portals | Ambient pedestrians, mission NPCs, `UTricityMapDataSubsystem` walking A\* | **NEVER routes through building footprints or across solid V3 sector boundary walls!** |
| **3. Bicycle Graph (`cycle_graph.json`)** | `RC16` Chandigarh V8 dedicated cycle tracks (`2.5 m`) + low-speed `RC09–RC11` V5/V6 internal streets + park approaches | Cyclist AI & future player bicycle traversal | Excluded from `RC01–RC03` high-speed expressways (routes to parallel service lane or V8 track) |
| **4. Crossing Connectors (`crossings.json`)** | Zebra crossings at `JF03`/`JF05` signalized junctions, mid-block V4 market tabletops, and V7/V8 green-belt underpasses/crossings | Synchronized with `AJunctionTrafficController` pedestrian walk phases | Pedestrians wait at kerb nodes when orthogonal vehicle phase is Green |
| **5. Parking Network (`parking_slots.json`)** | V4 SCO angled bays (`5.0 m`), Sector 17/22/35 surface lots, Sukhna external parking lot, Mohali PG verge aprons, V6 residential driveways | Parked vehicle HISM/actor placement & AI destination parking | **Strictly outside live moving carriageway polygons (`0.0 m` lane intrusion)!** |

---

## 2. Chandigarh Green-Belt & Sector Connectivity

A signature real-world feature of Chandigarh is that a resident can walk or cycle **kilometres from Sector 1 to Sector 47 without ever walking along a busy road**, via the continuous NE–SW **V7 green belts** and **V8 cycle tracks**:
- **Residential-to-Market Walking:** V6 cul-de-sacs connect into V5 sidewalks and cross V7 park corridors straight into each sector's V4 shaded market verandah and Claude's shop entry door portals (`PLOT_<id>/E_door_01`).
- **Bus Stop & Public Transit Links:** Every `RF_CTU_Bus_Shelter_Modern` bus bay along V2/V3 corridors registers a dedicated sidewalk wait-zone node linked to the nearest pedestrian crossing.
- **V3 Boundary Wall Respect:** Along all `RC06` V3 sector boundaries (`Sarovar Path`, `Chandi Path`, etc.), the pedestrian graph runs cleanly along the outer V3 sidewalk and V8 track and enters the interior sector **only** through mapped OSM breaks/gateways—eliminating "ghost walking through walls."

---

## 3. Simplified Distant Simulation & Budget Discipline

- **0–90 m:** Full skeletal-mesh pedestrian & cyclist agents (`MassCrowd` / lightweight AnimInstance LODs) obeying crossings, shop doors, and Sukhna promenade loops.
- **90–220 m:** Low-poly VAT (Vertex Animation Texture) or aggressively throttled tick-rate HISM walkers along busy hubs (Sector 17, Sector 22, Sukhna Promenade).
- **`>220 m`:** Zero rendered pedestrians; statistical footfall counters only.
- **Parked Vehicles:** Rendered via per-`252 m`-cell HISM parked-vehicle shells on V4 angled bays and Mohali PG aprons (promoting to Chaos physics only if hit or interacted with), achieving authentic Indian street density at `< 0.15 ms` GPU!
