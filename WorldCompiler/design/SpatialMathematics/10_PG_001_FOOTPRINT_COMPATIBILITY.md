# 10 · PG_001 Footprint and Hypothetical Property Compatibility

**Machine-Readable Source:** [pg_001_compatible_footprints.csv](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/pg_001_compatible_footprints.csv)  
**Visualization:** [13_pg_001_compatibility.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/13_pg_001_compatibility.png), [15_frontage_depth_scatter.png](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/visualizations/15_frontage_depth_scatter.png)

*(Read-only comparison only: `PG_001` was NOT stretched, redesigned, repaired, or placed into `Tricity_Master`.)*

---

## 1. Independent Asset Verification of `PG_001`

Reported design spec (`WorldCompiler/design/PGFactory/03_PG_001_DIMENSIONS.md`): Plot `10 × 20 m`, Building `8 × 14 m`, Footprint `112 m²`, 3 habitable floors (`G + 2 + terrace`).

Direct vertex-level inspection of the compiled Unreal static meshes (`SM_PG001_Exterior`, `SM_PG001_Interior`, `SM_PG001_Site` under `/Game/Tricity_UT/Buildings/PG/PG_001/`, via read-only GeometryScript dump in `raw/ue_dump_pass2.json`):

| Component / Measurement | Reported Spec | Actual Vertex-Measured Asset Geometry | Discrepancy / Engineering Finding |
|---|---:|---:|---|
| **Structural Wall-Line Footprint** | `8.00 × 14.00 m` (`112.0 m²`) | `8.00 × 14.00 m` (`112.0 m²`) — inner face `7.54 × 13.54 m` + `2 × 0.23 m` walls, origin `(1.00, 5.00) m` | **Exact match** (`0.00 m` error) |
| **Plinth Band Envelope (`0–60 cm` Z)** | `8.00 × 14.00 m` | `8.35 × 15.335 m` (`x: 0.825..9.175`, `y: 3.840..19.175`) | `+0.35 m` width, `+1.335 m` depth (steps & plinth ledges) |
| **Full Exterior Mesh Envelope (`SM_PG001_Exterior`)** | `8.00 × 14.00 m` | **`8.90 × 15.61 m`** (`x: 0.55..9.45`, `y: 3.84..19.45`) × **`14.20 m` H** (`z: 0.014..14.210 m`) | Balconies (`1.1 m` front projection) + chajjas (`0.45 m` side/rear overhang) widen true clearance envelope by **`+0.90 m` width** and **`+1.61 m` depth** (stays inside `10 × 20 m` plot with `0.55 m` side clearance) |
| **Floor Levels & Heights** | G `0.45`, F1 `3.55`, F2 `6.65`, Terrace `9.75`, Parapet `10.75`, Tank top `~14.2 m` | Parapet top `10.79 m`, overall top `14.21 m` (`58,672` verts, 4 LODs) | Matches spec; design GFA = `3 × 112 = 336.0 m²` (`3,616.7 ft²`); design ground coverage = `112 / 200 = 56.0%` |
| **Site Mesh Envelope (`SM_PG001_Site`)** | `10.00 × 20.00 m` (`200.0 m²`) | **`13.70 × 21.34 m`** (`x: -3.60..+10.10`, `y: -1.34..+20.00`, `z: 0..9.00 m`) | **CRITICAL OVERSHOOT:** extends **`3.60 m` left beyond plot (`x = -3.60 m`)** for the open sliding-gate track, **`0.10 m` right**, and **`1.34 m` road-ward (`y = -1.34 m`)** for the 9 m street electric pole + service drop! |

---

## 2. Building Fit vs Hypothetical Complete Property Fit (`n = 1,370` Footprints)

Building fit (whether an unstretched `8.0 × 14.0 m` rectangle fits strictly inside the geographical source polygon) and complete property fit (whether the full `10.0 × 20.0 m` plot with its `5.0 m` front parking court and `1.0 m` side/rear setbacks clears roads and neighbouring buildings) are fundamentally different tests and are strictly separated below.

| Compatibility Criterion | All 1,370 Footprints | % of Total | Outside Amity Exclusion Zone (`n = 1,269`) | Method / Notes |
|---|---:|---:|---:|---|
| **1. Footprint area ≥ `112.0 m²`** | `596` | `43.50%` | — | Necessary area scalar only |
| **2. Frontage ≥ `8.0 m`** | `798` | `58.25%` | — | Road-facing MRR dimension |
| **3. Depth ≥ `14.0 m`** | `488` | `35.62%` | — | Perpendicular MRR dimension |
| **4. Rectangularity ≥ `0.85`** | `1,240` | `90.51%` | — | Shape regularity screen |
| **5. All 4 scalar criteria simultaneously** | `373` | `27.23%` | — | Scalar filter only (ignores exact polygon containment) |
| **6. MRR ≥ `8.0 × 14.0 m` (either orientation)** | `517` | `37.74%` | — | Bounding box check (over-estimates concave polygons) |
| **7. Exact Building Containment — Frontage-Aligned** | **`420`** | **`30.66%`** | **`377`** | Minkowski erosion test: `8 × 14 m` fits strictly inside polygon facing road |
| **8. Exact Building Containment — Any Rotation (2° sweep)** | **`483`** | **`35.26%`** | **`436`** | Includes **`63`** footprints where `PG_001` fits **only after rotating** away from the road-facing axis |
| **9. MRR fits but true polygon CANNOT contain `8 × 14 m`** | `34` | `2.48%` | — | `517 − 483`: L-shaped/notched polygons that fail true containment |
| **10. Hypothetical Complete Property Fit (`10 × 20 m` plot clear)** | **`287`** | **`20.95%`** | **`259`** | Evaluated on the `420` frontage-aligned building fits; clear of carriageways & neighbouring footprints (`≤ 0.5 m²` overlap) — **HYPOTHETICAL ONLY (real plots unknown)** |

### Breakdown of Property-Level Failures Among the `420` Frontage-Aligned Building Fits

| Property Failure Mode (`n = 420` tested) | Failing Count | % of 420 | Explanation |
|---|---:|---:|---|
| **Total failing hypothetical `10 × 20 m` plot clearance** | **`133`** | **`31.67%`** | Overlaps road carriageway and/or neighbouring building footprint (`> 0.5 m²`) |
| — Overlaps road carriageway | `72` | `17.14%` | Existing building sits `< 5.0 m` from carriageway (front court spills into street) |
| — Overlaps neighbouring building footprint | `71` | `16.90%` | Tight party-wall / row packing (`1.0 m` side/rear setbacks hit neighbour) |
| — *(Overlap overlap: hits BOTH road and neighbour)* | `10` | `2.38%` | Tight corner or dense row plots |
| **Insufficient space for `5.0 m` front parking court** | **`123`** | **`29.29%`** | `10 × 5 m` front court hits road and/or adjacent building |
| **Insufficient space for `1.0 m` side/rear boundary strips** | **`127`** | **`30.24%`** | Side/rear boundary walls collide with neighbours or streets |
| **Additional sliding-gate track overshoot (`-3.60 m` left) conflict** | **`73`** | **`17.38%`** | `SM_PG001_Site`'s external sliding-gate track intrudes into neighbouring footprints or streets |

---

## 3. Critical Architectural Takeaways for Phase 2 (No Redesign Done Here)

1. **`PG_001` does NOT fit most of Sector 82A:** Only **`30.7%`** (`420 / 1,370`) of footprints can hold an unstretched frontage-aligned `8 × 14 m` building, and **`31.7%`** of *those* (`133 / 420`) lack clearance for its `10 × 20 m` site/parking court — leaving at most **`287`** hypothetical sites (`259` outside Amity zone), and even those remain unverified until real parcel boundaries exist.
2. **Row-house / SCO incompatibility is visible directly in `13_pg_001_compatibility.png`:** All `20` uniform OSM footprints (`9.1 × 16.0 m`, `145.8 m²`) comfortably contain the `8 × 14 m` building, yet **every single one fails** the `10 × 20 m` complete property test because they are attached row units with zero side setbacks (`0 m` gap to neighbours), so `PG_001`'s `1 m` side setbacks and `5 m` parking court immediately collide with neighbouring buildings and the street!
3. **Oversized footprints (`> 250 m²`) dominate the 287 passing sites:** Many of the `287` footprints where `8 × 14 m` + `10 × 20 m` fits are actually much larger footprints (`250–1,000+ m²`) where a `112 m²` PG would under-fill the existing structure unless larger PG / multi-unit archetypes are also designed in Phase 2.
4. **Site-mesh overshoot (`SM_PG001_Site`):** In future phases, the `3.60 m` left-extending gate track and `1.34 m` street electric pole should be decoupled from the plot mesh so adjacent plots never suffer cross-boundary collisions.
