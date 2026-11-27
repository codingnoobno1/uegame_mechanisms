# 13 · Component dependency graph

Nodes are per building ID (`<id>/EXT`, `<id>/INTS`, `<id>/INTF`, `<id>/FURN`, `<id>/LIGHT`, `<id>/MIS/<m>`, `<id>/NBH`, `<id>/CONTRACT`)
plus shared nodes (`KIT/<asset>`, `MAT/<mi>`, `HLOD/<layer>/<cell>`). Edges point from a source to what must be revalidated or rebuilt.

```mermaid
graph LR
  CONTRACT[aperture contract] --> EXT[A exterior]
  CONTRACT --> INTS[B interior structure]
  CONTRACT --> INTF[C finishing]
  CONTRACT --> FURN[D furniture/fixtures]
  CONTRACT --> LIGHT[E lighting]
  CONTRACT --> NBH[H neighbourhood: gate/path to entrance]
  INTS --> INTF
  INTS --> FURN
  INTF --> LIGHT
  EXT --> HLOD1[G HLOD L1 cluster]
  NBH --> HLOD1
  HLOD1 --> HLOD2[G HLOD L2 region]
  HLOD2 --> SKY[skyline proxy if V3 landmark]
  MAT[shared material instance] --> EXT
  MAT --> INTF
  KIT[shared kit mesh] --> FURN
  KIT --> EXT
  MIS[F mission] -.reads IDs only.-> CONTRACT
```
Mission (F) reads stable room/entry IDs from the contract but no geometry depends on it. Interior packages (B–E) never feed HLOD.

## Change → affected components (expected; verified per test in doc 14)
| Change | Rebuilt / revalidated | Must stay byte-identical (cooked) |
|---|---|---|
| bedroom furniture | D (furniture package → `L_INT` actors) | EXT, INTS, INTF, HLOD, contract |
| floor material | C (`SM_INTF`) — or only the MI if the change is a parameter | EXT, INTS, D, E, HLOD |
| ceiling design | C (+ E when ceiling fixtures/coves move) | EXT, INTS, HLOD |
| interior lighting | E (`L_INT` light actors) | EXT, INTS, INTF, D, HLOD |
| exterior paint | A (+ HLOD clusters that bake that building's colour) | INTS, INTF, D, E, contract |
| balcony geometry | A + affected HLOD | interior packages (unless a balcony door aperture changes → contract) |
| rooftop water tanks | A + affected HLOD | interior packages, contract |
| mission event | F | everything else |
| boundary gate | H (+ HLOD if the gate is an HLOD source) | A, interior packages |
| doorway position | contract (new version, old archived) → A openings, B frames, C trims, D clearance check, E unchanged unless rooms change, H path | other buildings |
| HLOD optimisation | G only | all source packages |
Rules: an invalidation is never suppressed to make a patch smaller; unrelated buildings are never regenerated; a shared material change
fans out to every building using it and is reported as such (expected, not a violation).

## Enforcement
`v5_report.py` (HLOD steps) and the planned `component_diff.py` compare source and cooked hashes per step against this table; any file
outside the expected set is a **violation** in the report. The registry (`change_registry.jsonl`) records the dirty set of every change.
