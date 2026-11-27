# 08 · Restaurant interiors

**Nothing about the real interiors of Chef Lakeview, Mermaid or the CITCO cafeteria was verified in this session.** The only interior evidence is the title of a 2016 Commons photo ("CITCO Restaurant Counter – Sukhna Lake Complex"), which was not examined. Wanderlog reviews mention open-air seating at the water's edge.

The layout below is therefore a **proposed, accessible game layout**. It must be replaced by surveyed layouts where permission allows.

## 1. Proposed zones (fit inside the 34.1 × 31.5 m OSM footprint of way/156936967; adapt after survey)

| Zone | Area (proposed) | Notes |
|---|---|---|
| Entrance and waiting | 30 m² | Glass doors, menu board, hand-wash basin (common in Indian eateries, INFERRED) |
| Self-service counter + billing (cafeteria) | 60 m² | Token/billing counter, display counters (bain-marie, sweets case), tea/coffee station, beverage fridge |
| Indoor dining (cafeteria) | 250 m² | 4-seat and 2-seat tables. Aisles ≥ 1.2 m for accessibility. |
| Restaurant dining (Mermaid zone) | 200 m² | Higher-spec finish, separable by a partition or level change |
| Bar counter (if the pub is kept in game) | 30 m² | Content rating decision required |
| Kitchen | 120 m² | Hot line, tandoor, prep, dishwash, cold store, staff door to the service yard |
| Stores and staff | 40 m² | Dry store, staff room |
| Washrooms | 50 m² | Male, female and accessible unisex. OSM has toilets ~15 m away (`node/11897122930`), which may be a separate public block (UNVERIFIED). |
| Outdoor terrace at the water | Outside the footprint | Verified as an observation in reviews; extent UNVERIFIED |

Accessibility: step-free entrance (ramp ≤ 1:12), 900 mm minimum clear door width, accessible WC, lowered counter section. These are design standards, not survey data.

## 2. Interior kit: existing vs missing

| Item | Existing candidate | Fit | Gap / action |
|---|---|---|---|
| Floors | Bridge marbles (Patterned Marble Tiles ×3, Travertino Giallo, Arabescato, Verde), Old Ceramic Tiles, Stained Patterned Floor, wooden floors and planks | Good (marble and ceramic are common in Indian commercial interiors, INFERRED) | Kota stone / granite flooring (`12_`) |
| Walls | Megascans/Bridge concrete, plaster gap | Partial | Painted plaster, wall tiles for kitchen/WC (`12_`) |
| Ceilings | — | — | Gypsum false ceiling with cut-outs, panel lights |
| Dining chairs and tables | FreeFurniturePack (residential). StarterBundle stools. TMBackyard tables/deck chairs (outdoor). | Partial | Steel/laminate cafeteria tables, moulded plastic chairs, restaurant chairs |
| Counters | StarterBundle desks/cabinets (sci-fi) | Poor | Commercial counter with granite top, display cases |
| Kitchen equipment | none | — | Tandoor, burners, chimney hood, steel worktops, racks, fridges, dish trolley |
| Lighting | FreeFurniturePack lamps (residential). StarterBundle `MI_LampLight`. | Partial | Panel LEDs, pendant lights, signage lightboxes |
| Glass | StarterBundle `SM_GlassDoor_A/B`, `SM_GlassDivider`, `SM_DoorwayGlass` | Good, with retexture | — |
| Washroom fixtures | FreeFurniturePack `SM_Bathtub` (residential only) | Poor | WC, urinals, wash basins, cubicle partitions, hand dryer |
| Props | StarterBundle `SM_GlassCup`, crates. TMSports water bottles. | Partial | Steel thali/plates, glasses, napkin holders, menu cards, tissue boxes, chai cups |
| Menu boards | — | — | Fictional menu boards (`10_`, `12_`) |

## 3. Technical approach

* Interior as a separate **Level Instance** inside the hero exclusion zone, streamed with World Partition (or a Data Layer that loads when the player is within 60 m).
* Lighting: Lumen on Windows. Android uses baked lightmaps, so give interior meshes lightmap UVs (resolution 64–256).
* Draw-call budget: ≤ 1,500 for the visible interior on Windows and ≤ 400 on Android. Instance tables and chairs (ISM), and merge kitchen clutter per counter.
* Collision: simple boxes for furniture and walkable floors only.
* NPC slots: counter staff, cook, waiters, diners. NPC system is a later track.
