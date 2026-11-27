# 07 — Junction & Roundabout Architecture

## Verified today
- Solver v3: analytical curb-fillet leg trims, junction family classifier, LHT clockwise roundabouts at OSM radius, planarised roundabout surfaces (max tilt 2 %), give-way blocks at roundabout entries.
- Corridor manifest `junction_count = 0` → junction records (`junctions_v3`) are not exported; route doc lists junctions/roundabouts for GPS.
- RK07 lab chowk: island planting, signal masts, approach signs — synthetic.
- Schemas: `junction_schema.json`, `traffic_signal_schema.json` (data only).

## Proposed junction record
`JN_<osm_node>`: type (roundabout / signalised / priority / merge-diverge / sector entrance), legs (segment id, bearing, lane endpoints, entry/exit width), geometry (fillet radii per leg pair, island polygons, splitter islands, central island radius, apron), control (signal phases ref, give-way/stop), pedestrian crossings (zebra positions from ped graph), markings rule set, props (signals, signs, lights), collision (planar surface + kerb islands), lane connectivity (turn movements).

## Factory behaviour
1. Trim legs to the junction boundary (existing).
2. Build junction surface as its own patch with continuous edges to each leg's swept surface (shared vertices on the boundary — no T-junction cracks, no overlapping asphalt).
3. Islands and kerbs from the kerb catalogue; splitter islands on roundabout legs; aprons.
4. Markings from doc 06 (stop/give-way/zebra/arrows/circulating lanes).
5. Lane connectivity → nav graph.
6. Environment: signals/signage/lighting from roadside grammar (doc 08).

## Chandigarh specifics to verify (doc 02)
Chowk central island diameters, kerb paint (B&W vs yellow-black), signalised vs free roundabouts, light-point junctions (signal-controlled crossings like "Transport light point").

## Risks
Mixing planar junction patches with cambered legs (needs transition band); OSM node clusters at complex junctions; Tribune Chowk geometry quality in OSM must be checked before the pilot.
