# 07 · Room Capacity Solver

**Engine Script:** `scripts/m3_m4_capacity_engine.py`  
**Machine-Readable Output:** [room_capacity_registry.json](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/room_capacity_registry.json)

---

## 1. Deterministic Room Capacity Solving Architecture

Rather than estimating room capacity by dividing gross area by player area (explicitly forbidden in Phase 1), the Phase 2 Room Capacity Solver operates strictly on **M3 post-deduction net usable area** (`usable_g_only_m2`, `usable_upper_m2`) and **M1 wing geometry** (`wings: W0, W1, ...`):

### Stage 1 — Structural & Stair Gate
1. Check interior gross area `A_int_gross` after exact `inset(P, t_ext)`:
   - If `A_int_gross < 6.0 m²`: non-habitable utility shed / guard cabin (`0` habitable rooms).
2. Check multi-storey stair feasibility via exact Minkowski containment (`rect_fits`):
   - `297` buildings fail stair containment → locked to **`1` floor (`G_only`)** (`est_pg_single_rooms_per_upper_floor = 0`, `est_pg_double_rooms_per_upper_floor = 0`).
   - `1,073` buildings pass stair containment → eligible for hypothetical upper-floor room solving.

### Stage 2 — Rectangular Archetype Containment Gate (Unstretched)
For each building `P`, every rectangular variant `(vw, vd)` in the 11-family archetype matrix is tested for:
- **Scale Fidelity:** `0.45 ≤ (vw × vd) / Area(P) ≤ 1.00` (prevents placing tiny kiosks inside giant halls).
- **Exact Polygon Containment:** `rect_fits(P, vw, vd, [yaw, yaw+90])` — proves the architectural footprint fits strictly inside the corrected building polygon without stretching or overhanging.

### Stage 3 — Net-Usable Room Module Calculation
For every building, upper-floor and ground-floor capacity ceilings are computed strictly from **remaining net usable area** using M5-validated room modules (which already include full door-sweep + `r = 0.34 m` Manny/Quinn walkable clearances!):

| Room Module | Validated Minimum Clear Size | Net Area Module (incl. Bath Allocation) | Floor Eligibility Condition |
|---|---:|---:|---|
| **PG Single Room** (validated `PG_Single_Bedroom_11.7m2`) | `2.93 × 4.00 m` (`11.72 m²`) | `13.5 m²` *(11.7 m² room + 1.8 m² bath share)* | `stair_feasible` & `usable_upper ≥ 25 m²` |
| **PG Double Room** (validated `PG_Double_Bedroom_13.7m2` / `15.5m2`) | `2.93 × 4.67 m` (`13.68 m²`) | `17.5 m²` *(14.5 m² room + 3.0 m² bath share)* | `stair_feasible` & `usable_upper ≥ 32 m²` |
| **Office Workstation** (`1.40 × 0.70 m` desk + `1.0 m` chair pull + aisle) | `2.2 × 2.5 m` bay | `6.5 m² / workstation` *(incl. meeting/pantry share)* | `usable_g_only ≥ 18 m²` |

### Stage 4 — Multi-Wing Solver for Irregular Polygon Buildings (`257` Footprints)
For every footprint with `wing_count ≥ 2` or `rectangularity < 0.85` (`175` two-wing L-shapes + `82` multi-wing U/T/complexes):
1. **Wing Qualification:** Each decomposed wing `W_k` from M1 is classified by its clear width `w_clear = width_m − 2·t_ext`:
   - `w_clear ≥ 7.0 m`: Double-loaded wing (central `1.50–1.80 m` corridor + rooms both sides).
   - `4.2 m ≤ w_clear < 7.0 m`: Single-loaded wing (`1.25 m` side corridor + single row of rooms `2.95–5.5 m` deep).
   - `3.0 m ≤ w_clear < 4.2 m` & `area ≥ 14 m²`: Linear utility / office cabin / single-bay wing (no internal corridor).
   - `w_clear < 3.0 m` or `area < 14 m²`: Porch, balcony return, shaft, or architectural alcove (`0` primary rooms).
2. **Knuckle / Junction Allocation:** Wing intersection corners (e.g., the elbow of an L-shape, which lacks exterior light on two sides) are assigned to **vertical circulation (dog-leg stair core + lift lobby)** and **wet utility cores**, preserving outer wing extremities for naturally daylit bedrooms, offices, or retail fronts.

---

## 2. Sector 82A Solved Capacity Snapshot (`n = 1,370` Corrected Footprints)

- **`1,048 / 1,370`** footprints have ≥ 1 validated unstretched archetype layout assigned in `room_capacity_registry.json`.
- **`257`** irregular/multi-wing buildings have per-wing habitable wing counts (`multi_wing_feasible_wings`) recorded alongside their exact `wing_decomposition` polygons.
- All per-building room capacity estimates remain explicitly tagged as **geometric capacity ceilings** (not claims of real-world occupancy or verified floor counts).
