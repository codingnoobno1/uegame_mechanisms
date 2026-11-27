# 22 · World quality progression registry (W25)

Data: `contracts/building_quality_registry.json` (`quality.exterior / interior / gameplay`) · map: `visualizations/fig04_sector82a_exterior_quality.png`.

| Q | Meaning (development maturity — not render LOD) | Evidence required to claim it |
|---|---|---|
| Q0 | geographic placeholder | registry entry |
| Q1 | basic silhouette | massing/HLOD present |
| Q2 | believable exterior | parametric exterior built |
| Q3 | textured, detailed exterior | LOD chain **validated after reload** + LOD lab screenshots |
| Q4 | playable | collision, entrances, walk/drive tests pass |
| Q5 | furnished, polished | interior furnished, lighting, clearance rules pass |
| Q6 | population + gameplay | residents/shop logic, interactions |
| Q7 | mission/landmark quality | bespoke design, mission content |

## Sector 82A today (generated from evidence, 2026-11-26)
| Exterior | Buildings | Basis |
|---|---|---|
| `Q_manual_unaudited` | 101 | Amity campus zone — the user's hand-built assets; not yet matched footprint-by-footprint, so no Q level is claimed |
| Q4 | 3 | enterable PG, house, shop: validated shell + separate interior level + walk-in test PASS (2026-11-26) |
| Q3 | 7 | rest of the representative set: validated LOD chain (run `ows-20261126-005753`) |
| Q2 | 96 | remaining Phase 3A pilot + construction exteriors (built, not individually validated) |
| Q0 | 1,163 | registry only |
Interior: Q2 for the 3 enterable pilot buildings (generic rooms, no furniture yet — now in their own levels, so Q5 furnishing is an interior-only update); Q0 elsewhere.
Gameplay: Q1 for those 3.

Exterior, interior and gameplay are tracked independently, so `PG_A: Ext Q4 / Int Q2 / Gameplay Q1` and `Office_B: Ext Q6 / Int Q0` coexist with the same geographic ownership.
The registry is the to-do list: every Q upgrade is one or more daily improvement units (doc 23).
