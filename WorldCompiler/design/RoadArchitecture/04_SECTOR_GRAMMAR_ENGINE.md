# 04 — Chandigarh Sector Grammar Engine (R3)

**Visual Reference:** [`visualizations/03_chandigarh_sector_grammar_map.png`](visualizations/03_chandigarh_sector_grammar_map.png)  
**Machine-Readable Schema:** [`sector_grammar_registry.json`](sector_grammar_registry.json)

---

## 1. Core Architectural Principle: Spatial Rules, Never Cloned Sectors

Chandigarh's iconic urban legibility comes from **repeating spatial grammar** applied over a `~800 × 1,200 m` sector lattice — yet **no two real sectors are identical**. Cloning a complete 3D sector prefab across the city would destroy geographical authenticity, misalign real OSM intersections, and erase landmarks like Sector 17 Plaza, Rose Garden, Panjab University, Industrial Area, and Sukhna Lake.

Instead, the **Sector Grammar Engine** operates as a **rule-assignment pass** over **real extracted sector polygons, real OSM road alignments, and real land-use/footprint registries**:

```
Real OSM Sector Perimeter + Internal Ways + Landuse Polygons + Claude M1 Footprints
        │
        ▼
[1. Sector Archetype Classifier] ──► Assigns 1 of 7 Grammar Archetypes (or Unique Override)
        │
        ▼
[2. Internal Functional Tagging] ──► Tags perimeter V2/V3, V4 market spine, V5 loop, V6 cul-de-sacs, V7 green belt, V8 cycle track
        │
        ▼
[3. Context-Driven Rule Emission] ─► Outputs per-road cross-section, kerb/wall policy, tree species seed, signage, parking bays
```

---

## 2. Reusable Spatial Elements vs Unique Non-Reusable Overrides

| Element | Reusable Grammar Rule? | How Real Geography Controls It |
|---|---|---|
| **800 × 1,200 m Perimeter V2/V3 Frame** | **YES (Rule)** | Real OSM V2/V3 centerline geometry is preserved; grammar applies B&W kerbs, V8 cycle track, twin-arm lamps, and **zero-driveway perimeter boundary wall** along residential sides. |
| **Corner Roundabouts (Chowks)** | **YES (Parametric Factory)** | Uses real OSM circular ring radius (`<10 m` to `45.2 m`) and exact leg angles; shares Chandigarh manicured island + B&W kerb + green sign board family. |
| **V4 Shaded Market Spine** | **YES (Rule)** | Triggered only where real OSM landuse/commercial tags or named `Market Road` / `V4` ways exist; adds angled parking bays, dropped pedestrian kerbs, and coordinates SCO facade frontages with Claude Phase 4A. |
| **V5 Loop & V6 Access Lanes** | **YES (Rule)** | Applied to real internal OSM residential ways; reduces carriageway to `5.5–6.0 m` (`4.2 m` narrow lanes) to prevent building overlaps and keep traffic calm. |
| **NE–SW Continuous V7 Green Belt** | **YES (Rule)** | Anchored strictly to real OSM `leisure=park` / `garden` polygons (`844` parks + `49` gardens already extracted in corridor OSM!), never cutting across residential footprints. |
| **Sector Entrance Signage** | **YES (Data-Driven Template)** | Placed at every V3→V4/V5 sector entry point; board text is generated dynamically from the actual sector polygon ID and adjacent road names. |
| **Sector 17 (City Centre)** | **NO — UNIQUE OVERRIDE** | Flagged `SG_CHD_CBD_SECTOR17`: pedestrian concrete plaza, central fountain axis, zero residential V6 lanes, perimeter multi-level & surface parking only. |
| **Sector 22 & Sector 35 Commercial Hubs** | **PARTIAL (SCO Hub Grammar)** | Flagged `SG_CHD_SCO_MARKET_HUB`: dense multi-row SCO parking lots, service alleys, heavy pedestrian crossings. |
| **Sector 1 / Capitol / Sukhna Lake** | **NO — UNIQUE OVERRIDE** | Flagged `SG_CHD_SUKHNA_HERITAGE`: ceremonial Uttar Marg buffer, lakefront cobble bund, boat docks, strict height/view protection. |
| **Industrial Area Ph 1 & 2 / Mohali JLPL** | **SPECIALIZED OVERRIDE** | Flagged `SG_CHD_INDUSTRIAL`: heavy freight service roads (`RC12`), `12–15 m` turning fillets, warehouse setbacks — **never** treated as PG or residential neighbourhoods. |
| **Mohali Sector 82A / 83A / IT City** | **DEVELOPING GRAMMAR** | Flagged `SG_MOH_DEVELOPING_82A`: preserves open vacant plots, active brick construction zones, unpaved dusty shoulders, and PG parking aprons rather than forcing mature Chandigarh symmetry. |
| **Panchkula Sectors & Shivalik Edge** | **HSVP + FOOTHILL GRAMMAR** | Flagged `SG_PKL_HSVP_FOOTHILL`: `60 m` M2 dividers, `10 m` HSVP internal streets, `>=30 m` seasonal *choe* green channels, and PCC Forest Dept boundary transition. |

---

## 3. Sector Grammar Validation Invariants

1. **Zero Cloned Geometries:** Two adjacent residential sectors (e.g., Sector 18 and Sector 19) share the same `SG_CHD_RESIDENTIAL_800x1200` rulebook, but their road vertices, park outlines, junction coordinates, and building plots remain 100% true to OSM/Overture geography.
2. **Deterministic Sector Seeds:** Each sector receives a stable seed `hash(sector_id)` so streetlight models, tree species ratios (e.g., Amaltas vs Neem vs Arjun corridors — mirroring Chandigarh's real tree-lined avenue botanical scheme!), and pavement weathering stay coherent *within* one street while differing naturally *between* sectors (`15_DETERMINISTIC_VARIATION.md`).
3. **Open-Gap & Park Protection:** The grammar engine explicitly masks out OSM `park`, `garden`, `forest`, `water`, and `construction` polygons so neither roads nor roadside props intrude on protected green space or erase developing Mohali vacant land.
