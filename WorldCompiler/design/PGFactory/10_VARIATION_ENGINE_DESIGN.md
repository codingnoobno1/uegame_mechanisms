# 10 · Variation engine design (not started: PG_001 must pass validation first)

## 1. Principle

PG_001 is data, `pg_factory/pg_001.py`: plot, setbacks, levels, walls with openings, rooms, stair core, kit placements. A variant is a **different spec run through the same builders**. It is not hand-modelled and not a copy of a mesh.

Each variant produces:
- its own group meshes (`SM_PG<id>_Exterior/Site/Interior`, with the same LOD rules);
- an interior level;
- material instance variants for colour.

The kit stays shared.

## 2. Variation axes (all grounded in 01)

| Axis | Values | Constraint |
|---|---|---|
| Plot | 125 / 150 / 200 / 250 / 500 sq yd (Mohali range); 10 × 20 default | setbacks scale; front court ≥ 5 m if a car is parked inside |
| Height | G+2 (default), G+3, stilt + 3 / stilt + 4 | Punjab Unified Building Rules 2025: stilt + 3 ≤ 13 m in old areas, stilt + 4 ≤ 21 m in new areas, ≥ 250 sq yd (01). INFERRED compliance only. |
| Corridor / room grid | central corridor (default), side corridor, front-back rooms | 230 / 115 walls; rooms ≥ 11 m² for double sharing |
| Facade | balcony full-width / per-room / none; elevation frame on / off; fins; floor bands | balcony ≤ 1.219 m (GMADA) |
| Railing | MS lattice (default), MS horizontal bars (modern), SS + glass (premium), concrete jaali | kit parameter |
| Windows | aluminium sliding + grill (default), UPVC, wooden + grill (old house) | kit parameter |
| Roof clutter | 1–3 tanks, solar heater on/off, dish count, clotheslines, mobile tower (rare) | seeded |
| Palette | white / cream / beige / pastel (MIC tint per slot), weathering amount | MIC only |
| Ground floor | PG office + mess (default), owner residence, shop front (mixed use), stilt parking | |
| Signage | PG name board variants (fictional names), "To-Let" boards | never real business names or phone numbers |

## 3. Determinism and identity

- **Stable IDs:** variant parameters come from a seed derived from the **stable plot ID** of the geographic data (WorldCompiler OSM IDs), which honours "preserve stable geographical IDs". The same plot always gets the same building.
- **Recorded output:** the spec is written to the manifest (`pg_<id>_spec.json`) next to the mesh and material manifests, so any building can be rebuilt bit-for-bit.

## 4. Pipeline

```
plot polygon + ID -> choose template (PG / house / shop) -> sample axes with seed -> validate (dims, bye-law envelope,
circulation: every room reachable, stair clear width) -> build groups + LODs -> interior level -> register in manifest
```

**Validation gates** (same as PG_001):
1. Offline preview and plans.
2. Editor clay renders.
3. In-game distance / perf views.
4. Only then placement in Tricity_Master, through the world builder, never by hand.

## 5. Rendering at city scale

| Concern | Approach |
|---|---|
| Many copies of the **same** variant | HISM through `ATricityPropInstancer` (one draw per section per LOD). Interiors through `ATricityBuildingInterior`, one shared interior level per variant. |
| Many **different** variants | per-building static mesh actors in World Partition with `HLOD0_Urban` merging them into baked-atlas proxies per 256 m cell (08 §3) |
| Variant count | keep the number of distinct variants per sector moderate (for example 8–12), so the HISM batching stays effective |
