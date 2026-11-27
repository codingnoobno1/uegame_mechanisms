# 09 · Hypothetical Gross Floor Capacity & Property Plot Limitations

**Machine-Readable Sources:** [building_dimension_registry.csv](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/building_dimension_registry.csv), [building_capacity_candidates.json](file:///d:/uegame/amityhorror/WorldCompiler/design/SpatialMathematics/building_capacity_candidates.json)

---

## 1. Strictly Hypothetical Gross Floor Area (GFA) Scenarios

Using the identity $\text{GFA} = \sum_{k=1}^{F} A_{\text{floor}, k}$ (assuming uniform full-footprint stacking per floor, with **no** deductions for setbacks on upper floors, terraces, walls, stairs, or unusable cores), the table below reports **hypothetical** gross floor area across four floor-count scenarios:

> [!CAUTION]
> **All multi-floor totals below are strictly HYPOTHETICAL.** Zero buildings in `mohali_82a_amity` have verified floor counts or heights, and structural, zoning, and bylaw feasibility (e.g., Punjab Municipal Building Byelaws / GMADA FAR and height limits) cannot be assumed across all footprints — especially `< 25 m²` sheds/kiosks (`279` structures) or unverified large complexes.

| Scenario | Floors | All 1,370 Footprints (m²) | All 1,370 (ft²) | All 1,370 (yd²) | Excl. Amity Zone (`1,269` bldgs, m²) | Currently Built in UE (`1,250` bldgs, m²) | Status |
|---|---:|---:|---:|---:|---:|---:|---|
| **Ground floor only (`G`)** | `1` | **`224,833.5`** | `2,420,087` | `268,898.6` | `206,201.3` | `205,853.8` | Measured footprint sum (1-floor baseline) |
| **Ground + 1 (`G+1`)** | `2` | **`449,667.0`** | `4,840,175` | `537,797.2` | `412,402.7` | `411,707.7` | **HYPOTHETICAL** |
| **Ground + 2 (`G+2`)** | `3` | **`674,500.4`** | `7,260,262` | `806,695.8` | `618,604.0` | `617,561.5` | **HYPOTHETICAL** |
| **Ground + 3 (`G+3`)** | `4` | **`899,333.9`** | `9,680,350` | `1,075,594.4` | `824,805.3` | `823,415.4` | **HYPOTHETICAL** |

### Hypothetical GFA by Area Band (All 1,370 Footprints)

| Area Category (m²) | Count | `G` (1 floor, m²) | `G+1` (hyp., m²) | `G+2` (hyp., m²) | `G+3` (hyp., m²) |
|---|---:|---:|---:|---:|---:|
| `< 25` *(likely 1F sheds/kiosks)* | `279` | `4,595.3` | `9,190.6` | `13,785.9` | `18,381.2` |
| `25–50` | `247` | `9,050.8` | `18,101.6` | `27,152.4` | `36,203.2` |
| `50–75` | `131` | `8,132.2` | `16,264.4` | `24,396.6` | `32,528.8` |
| `75–100` | `93` | `8,082.6` | `16,165.2` | `24,247.8` | `32,330.4` |
| `100–125` | `66` | `7,511.0` | `15,022.0` | `22,533.0` | `30,044.0` |
| `125–150` | `93` | `12,895.5` | `25,791.0` | `38,686.5` | `51,582.0` |
| `150–200` | `108` | `18,878.2` | `37,756.4` | `56,634.6` | `75,512.8` |
| `200–300` | `154` | `37,583.0` | `75,166.0` | `112,749.0` | `150,332.0` |
| `300–500` | `146` | `54,412.4` | `108,824.8` | `163,237.2` | `217,649.6` |
| `500–1000` | `38` | `25,881.7` | `51,763.4` | `77,645.1` | `103,526.8` |
| `> 1000` | `15` | `37,810.9` | `75,621.8` | `113,432.7` | `151,243.6` |

*(Per-building hypothetical GFA for all 1,370 buildings is stored in `building_dimension_registry.csv` and `building_capacity_candidates.json`.)*

---

## 2. Height Evidence Audit & Plausible Floor-Count Ranges

### Known Heights vs Estimated Heights (Kept Strictly Separate)

| Data Source | Features Audited | Features with Verified `height` | Features with Verified `levels` / `num_floors` | Evidence Status |
|---|---:|---:|---:|---|
| Raw OSM (`osm_merged.json`) | `22` building ways (`20` in region) | **`0`** | **`0`** | No height/floor evidence |
| Raw Overture (`buildings.geojson`) | `1,786` features (`1,350` merged) | **`0`** | **`0`** | No height/floor evidence |
| Compiled `buildings.json` / `Tricity_Master` | `1,370` compiled (`1,250` built) | **`0` verified** (`1,370` seeded) | **`0` verified** (`1,370` seeded) | 100% deterministic hash estimate (`LEVEL_RANGE × 3.2 m`) |

### Implied Floor-Count Sensitivity on Currently Generated Unreal Boxes *(Estimated Only)*
Because `0` real heights exist, floor ranges cannot be derived from verified heights (`floor_range_from_known_height = null` for all 1,370 buildings). For reference against the **currently spawned Unreal greybox heights** (`3.2 m`, `6.4 m`, `9.6 m`; `n = 1,250`), applying three configurable floor-to-floor height assumptions yields:

| Assumed Floor-to-Floor Height | Implied Floors (`3.2 / 6.4 / 9.6 m` boxes) | Mean Implied Floors (`n = 1,250`) | Implied GFA across 1,250 Built Boxes (m²) | Note |
|---|---:|---:|---:|---|
| **`3.0 m`** (compact residential) | `1.07 / 2.13 / 3.20` | `1.86` | `423,443.9` | **ESTIMATED** (derived from seeded box heights) |
| **`3.2 m`** (`generate_buildings.py` default; `PG_001` = `3.10 m`) | `1.00 / 2.00 / 3.00` | `1.74` | `396,978.6` | Exact inverse of compiler seeding |
| **`3.5 m`** (commercial / high-ceiling ground floor) | `0.91 / 1.83 / 2.74` | `1.60` | `362,951.9` | **ESTIMATED** |

---

## 3. Property Plot Boundaries & Ground Coverage Limitations

Ground coverage is defined strictly as:
$$\text{GroundCoverage (\%)} = \frac{\text{BuildingFootprintArea}}{\text{PlotArea}} \times 100$$

**Audit Result for `mohali_82a_amity`:**
- **Known legal / cadastral plot boundaries:** **`0 / 1,370`** (neither OSM, Overture, nor any compiled regional dataset contains parcel boundaries).
- Consequently, across all `1,370` records:
  - `plot_area_m2` is explicitly recorded as **`unknown`** (`null` in JSON).
  - `ground_coverage_pct` is explicitly left **uncalculated (`null` / blank)** — verified in `test_15_missing_property_boundary_data`.
  - `estimated_property_plot` is kept strictly separate and left `null` in Phase 1.
- **Hard architectural constraint for Phase 2:** Adjacent unclassified space surrounding a footprint (`73.56%` of the map) **cannot** be assumed to belong to that building's plot. Boundary walls, entry gates, front parking courts, gardens, or building extensions cannot be assumed to fit around an arbitrary footprint without either (a) actual parcel/layout maps (e.g., GMADA Sector 82A plot layout), or (b) explicit spatial clearance verification against roads and neighbouring footprints (as demonstrated hypothetically for `PG_001` in Report `10`).
