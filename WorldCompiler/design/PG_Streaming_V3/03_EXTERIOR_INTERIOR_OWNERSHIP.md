# 03 · Exterior–interior ownership (V3)

Packages A–H are defined in `PG_Architecture_V2/03_EXTERIOR_INTERIOR_SEPARATION.md`; V3 adds an explicit **aperture & interaction
assembly** package:
| Package | Owns | Runtime home |
|---|---|---|
| A exterior shell | outer wall faces, outer reveals, roof, balconies, façade, window opening geometry, exterior collision | WP exterior actor |
| B interior structure | partitions, upper slabs, stairs/landings, corridors, interior collision | `L_INT_<id>` |
| C interior finish | inner wall linings (paint), floor tiles, skirting, false ceilings, panels, trims | `L_INT_<id>` |
| D furniture & fixtures | beds, wardrobes, kitchen, bathroom, curtains, AC, electrical | `L_INT_<id>` (HISM) |
| **AP aperture & interaction assemblies** | window frames + glass (exterior windows: in A's mesh; room doors: in `L_INT`), door frames/leaves/handles, **one authoritative open/closed state per aperture ID**, entrance interaction, portal transforms | state: world (server); visuals: A or L_INT by aperture side |
| E lighting | fixtures, interior light sources, room profiles, local exposure | `L_INT_<id>` |
| H neighbourhood | boundary wall, gates, parking, driveway, garden, paving | WP actor |
| F mission | NPCs, events, special lights, horror FX, objectives | own level, retain request |
| G HLOD | exterior-only distant representations | WP HLOD |
HLOD sources: A and H only (interior levels are not WP actors, so they can never enter HLOD — by construction).
