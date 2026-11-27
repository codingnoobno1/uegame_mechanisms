# 05 · Architectural finishing factory

Extends `arch_kit.py` (does not replace it). Every module is a pure function of (building record, contract, profile, seed) → geometry
or placement data; same inputs → same bytes (deterministic seed = hash(building_id, module, profile version)).

| Module | Package | Inputs | Outputs | Assets used | Validation |
|---|---|---|---|---|---|
| FaçadeFactory | A | wall frames, openings, profile façade palette | cladding panels (stone/laminate), deep slab projections, bands | M_Arch_Stone/Laminate/Plaster | panels within footprint + 0.6 m projection limit; no aperture overlap |
| BalconyFactory | A | balcony bays | slab, glass balustrade or MS rail, SS top rail | M_Arch_Glass/Metal | rail height ≥ 1.0 m; collision present |
| DoorAssemblyFactory | A (exterior), B/D (interior) | contract `assembly` | frame, leaf (kit), handle, threshold | PG kit doors | leaf fits opening ± 10 mm; swing clear |
| WindowAssemblyFactory | A + C | apertures | frame, glazing, grill (profile), inner sill/trim | PG kit window | no coplanar with wall lining |
| CeilingFactory | C | room polygon + function + profile | flat / layered / round cove false ceiling, cove light slots | M_Arch_Plaster | clear height ≥ 2.6 m |
| FloorFinishFactory | C | room polygons | tile layer (+10 mm), skirting loops, thresholds | M_Arch_Tile/Stone | no gaps at doorways; UV scale = tile size |
| KitchenFactory | D | kitchen room, wall segments, window positions | base/wall cabinets, counter, backsplash, sink, appliance slots | M_Arch_Laminate/Stone; PG kit kitchen | clearance ≥ 0.9 m; not blocking doors/windows |
| BathroomFactory | C + D | wet rooms | wall/floor tile zones, accent zone, niche, WC/basin/shower/geyser/exhaust | PG kit + FFP toilet | door swing, fixture clearances |
| WardrobeFactory | D | bedroom wall segments | floor-to-ceiling wardrobe + dresser/mirror | M_Arch_Laminate | not across windows/doors |
| StaircaseFinishFactory | C | stair links | granite treads/risers, SS tube railings, stair windows | M_Arch_Stone/Metal | railing continuous, collision on flights |
| ElectricalFixtureFactory | D | rooms | switch boards near doors, fans, AC indoor units | PG kit | heights from kit |
| LightingProfileFactory | E | rooms + function + ceiling type | per-room rig (downlights, cove LED rect lights, task) + exposure volume | — | target illuminance per function (doc 10) |
| RooftopUtilityFactory | A | roof, mumty | tanks on mumty, solar, antenna, parapet rail | PG kit roof | within roof polygon |
| NeighbourhoodFactory | H | plot strip, contract portals, Road Solver V3 driveway | boundary wall, slat gate, paving + inlays, planters | PG kit gate, M_Arch_Paving | no change to road meshes (Antigravity owns roads) |

## Runtime batching
Factories emit **one finishing mesh per building** (`SM_INTF_<short>`, sections per material) plus HISM placements for repeated kit
meshes (downlights, switch boards, fixtures). No per-fixture levels or actors.
