# 15 — Deterministic Variation System (R14)

---

## 1. Preserving Chandigarh's Intentional Order Without Toy-Set Repetition

Chandigarh's architecture contains genuine, deliberate repetition (uniform twin-arm lamps along a Marg, matched tree avenues per sector, consistent B&W kerbs). The mistake made by naive procedural generators is either:
- **Zero variation** (identical tree scale/rotation every `12.00 m` → immediately reads as artificial CG), OR
- **Hyper-random street noise** (mixing 5 incompatible lamppost styles and 6 random tree species every 20 metres → destroys Chandigarh's real urban planning dignity!).

Phase 4B solves this through **Hierarchical Deterministic Seeded Variation**:

$$\text{Seed}_{\text{prop}} = \text{SHA256\_u64}\!\left(\text{SectorID} \;\|\; \text{RoadID} \;\|\; \text{Side} \;\|\; \text{Channel} \;\|\; \lfloor s / \Delta s \rfloor\right)$$

---

## 2. Two-Tier Coherence Rules (Corridor-Consistent vs Micro-Varied)

| Parameter | Coherence Scope | Deterministic Variation Rule |
|---|---|---|
| **Streetlight Pole Family** | **Whole Road / Sector** | One consistent fixture family per corridor (e.g., all twin-arm `SM_Realism_TwinArmLamp` along Madhya Marg); micro-vary only subtle weathering tint (`CustomPrimitiveData` rust/dust `0.0–0.25`) and occasional burnt-out bulb (`3%` in Mohali 82A, `<1%` in Chandigarh V2). |
| **Avenue Tree Species** | **Whole Corridor / Sector** (mirrors Chandigarh's real single-species Marg planting!) | Sector seed picks 1 primary + 1 secondary species (`75% / 25%`, e.g., Amaltas + Neem); per-instance seed varies **age/scale (`0.78–1.18×`)**, **yaw (`0–360°`)**, **slight trunk lean (`<= 3°`)**, spacing jitter (`±1.5 m`), and intentional `10–15%` natural gaps. |
| **Kerb & Pavement Condition** | **Chainage Upgrade Unit (`100–250 m`)** | Shared material instance varies paint wear, dust height, and joint moss smoothly via world-position macro noise (`35 m` / `120 m`); Mohali 82A gets higher chip/dust parameter than Sector 17/Madhya Marg. |
| **Road Repair Patches & Cracks** | **Regional Class Weighted** | Deterministic burst clusters (never uniform spacing): `0–1` patch per `250 m` on Chandigarh V2/PR-7; `3–6` patches + crack decals per `250 m` in Mohali 82A & Industrial Area (`RC12`/`RC13`). |
| **Boundary Wall Material** | **Per Plot (`PLOT_<id>`)** | V3 sector walls stay cohesive plaster/brick along a sector face; V6 residential plots vary plaster tint, brick exposure, and gate variant per individual plot seed. |
| **Park Furniture & Kiosks** | **Per Park / Plaza Polygon** | Clustered near entrances, shade canopies, and path intersections (never isolated randomly in mid-field). |
| **Construction State (`Mohali 82A`)** | **Per Construction Plot** | Seeded stage (`excavation`, `brick_shell`, `plaster_scaffold`) using Claude's `SM_OWS_*` construction props & unpaved shoulder dirt (`RV05`). |

---

## 3. Hard Functional Exclusion Zones (Zero Placement Violations)

Every organic/decorative placement (trees, shrubs, benches, bins, kiosks, utility poles, decals) passes a **mandatory 5-layer spatial mask** before emission:
1. **Carriageway & Shoulder Clearance:** `>= 1.2 m` outside carriageway kerb line (zero trunk intrusion into traffic or V8 cycle lanes).
2. **Driveway & Plot Gate Clearance:** `±3.5 m` exclusion around every Claude building entrance / driveway drop.
3. **Pedestrian Crossing & Bus Bay Clearance:** `±5.0 m` clear around every zebra crossing and bus shelter approach.
4. **Junction Visibility Sight-Triangles:** Clear `15 m` (residential) to `30 m` (arterial) sightlines from every intersection stop-line and roundabout entry so foliage NEVER blinds approaching drivers or hides traffic signals/sector boards!
5. **Strict Zero-Collision Vegetation:** Every placed tree, sapling, hedge, and grass instance compiles into `NO_COLLISION` HISM components (preventing the Sukhna free-roam Chaos launch defect permanently).
