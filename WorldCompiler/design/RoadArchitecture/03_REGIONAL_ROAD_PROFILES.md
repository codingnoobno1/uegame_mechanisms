# 03 — Regional Road Profiles: Chandigarh, Mohali & Panchkula (R2)

Tricity is **not** a visually uniform city. Driving 17.3 km from Amity University Punjab (Mohali Sector 82A) across Purv Marg to Sukhna Lake (Chandigarh Sector 1) and east into Panchkula's Shivalik foothills crosses **three distinct urban planning authorities and eras**:

1. **Chandigarh Administration** (1950s–1970s Le Corbusier 7V/V8 heritage grid + CMP 2031)
2. **GMADA — Greater Mohali Area Development Authority** (2000s–2020s rapid-growth `200 ft` arterial corridors, IT City, Aerocity, Sector 82A PGs & active construction)
3. **HSVP / HUDA — Panchkula** (1970s–2010s planned sectors curving against the Ghaggar River, seasonal *choes*, and Reserved Shivalik Forests)

---

## 1. Regional Comparison Matrix

| Attribute | Chandigarh Mature Sectors (Ph 1 & 2) | Mohali Developing (Sector 82A, Aerocity, IT City) | Mohali Established (Phases / Sectors 66–71) | Panchkula Planned & Shivalik Foothills |
|---|---|---|---|---|
| **Planning Authority** | Chandigarh Admin (CMP 2031) | GMADA (SAS Nagar Master Plan) | GMADA / PUDA | HSVP (formerly HUDA) + Haryana Forest Dept |
| **Grid Geometry** | Orthogonal NE–SW rotated `800 × 1,200 m` sectors | Large `200 ft` (`61 m`) PR-7 spine + rectangular developing sub-sectors | Orthogonal blocks continuing Chandigarh's grid southwest | Sectors 1–15 + MDC + Sectors 20–28 across Ghaggar River; organic edge against hills |
| **Primary Arterial ROW** | `45–60 m` (V2 Margs) | `61 m` (`200 ft` PR-7 Airport Rd) | `36–45 m` | `60 m` (`M2` dividing roads) → tapers to `12–18 m` on MDR-118 Morni hill road |
| **Secondary / Perimeter** | `30–45 m` (V3 Paths, zero building frontage) | `24–30 m` (partial construction, open edges) | `24–30 m` | `18–24.4 m` (HSVP V3) |
| **Residential Street** | `9–12 m` ROW (`5.5–6.0 m` carriageway) | `10–16 m` ROW (`6.0–7.0 m` patched asphalt + wide dusty unpaved shoulders) | `10–12 m` ROW | `10.0 m` standard HSVP internal default |
| **Kerb & Shoulder Style** | Continuous B&W painted kerbs + concrete footpaths + V8 cycle tracks | Broken/intermittent kerbs, sandy/dusty verges, construction rubble & brick stacks | Standard concrete kerbs + interlocking pavers | Concrete kerbs in sectors; natural earth ditches + PCC forest pillars at foothills |
| **Vegetation Maturity** | Dense 40–60 yr broadleaf shade canopy forming green tunnels | Sparse young saplings (often in tree guards), open vacant grass/dirt plots | Medium-mature avenue trees | Lush suburban broadleaf transitioning into Sal/Khair/Pine Shivalik forest |
| **Roadside Frontage** | Strict boundary walls on V3; shaded SCO markets on V4; exposed concrete/brick | 3-storey stucco houses, student PGs, shuttered corner shops, exposed-brick construction, glass IT towers | Established residential kothis & phase markets | Clean plastered kothis, sector SCO markets, green choe belts (`>= 30 m`) |
| **Lighting & Signals** | Twin-arm galvanized poles, countdown ATCS lights, landscaped chowks | Modern high-mast LEDs along PR-7; sparse poles + overhead utility wires inside 82A | Standard single/twin-arm streetlamps | HSVP sector lamps fading to zero streetlighting on foothill forest roads |

---

## 2. Sub-Regional Corridor Deep Dives

### 2.1 Chandigarh Special Sub-Regions
- **Civic & Heritage North (`Sector 1`, `Uttar Marg`, `Sukhna Lake`):** Wide ceremonial proportions, minimal commercial signage, stone/cobble promenade, strict sightline preservation toward Shivalik hills.
- **Commercial Heart (`Sector 17`, `Sector 22`, `Sector 35`):** High parking-to-road ratio, SCO architectural rhythm, pedestrian priority crossings, dedicated service lanes behind commercial rows.
- **Industrial Area Phase 1 & 2 (`Purv Marg`, `Dakshin Marg`, `Elante` vicinity):** Heavy truck geometry (`9.0 m` service carriageways, `12–15 m` curb return radii), oil/tire wear decals, concrete freight aprons, corrugated warehouse gates.

### 2.2 Mohali Sub-Regions
- **Airport Road (`PR-7`, `200 ft` ROW):** High-speed 6-lane divided corridor (`80 km/h` design speed) flanked by `4 m` landscaped buffers and `7 m` parallel service roads; large-radius roundabouts (including audited `45.2 m` radius rotary `osm_way_375252539` near Sector 82A/Aerocity junction).
- **Sector 82A & Sector 83A (Amity / PG Belt):** Authentic transitional Indian urbanism — freshly laid asphalt next to dusty unpaved plots, active exposed-brick residential construction, parked scooters outside student PGs, utility poles, and intermittent kerbs.
- **Aerocity, IT City & JLPL Industrial:** Wider modern concrete-edged avenues with corporate glass setbacks (IT City) contrasting sharply against industrial freight service lanes in JLPL Sector 82.

### 2.3 Panchkula & Shivalik Foothills
- **Planned HSVP Sectors (`Sectors 5, 10, 17, 20`):** Calm, leafy planned sectors with wide `60 m` M2 dividers, `18–24.4 m` sector perimeters, and `10 m` internal streets.
- **Choe Crossings & Eco-Sensitive Transition (`Mansa Devi Complex`, `Nada Sahib`, `Morni Approach`):** Seasonal hill torrents (*Nada Choe*, *Ghaggar*) impose `>= 30 m` green drainage belts and bridges/culverts. Beyond the HSVP urban edge, PCC Forest Department boundary pillars and barbed fencing mark an abrupt shift to winding `6.5 m` foothill roads with guardrails, rock cuttings, and continuous woodland canopy.

---

## 3. Data Evidence Summary From Audited OSM Regions

From `road_classification_registry.json` (`3,630` audited real OSM ways):
- `chandigarh_mature`: `1,687` ways (dominated by V2 Margs, V3 Paths, and Sukhna-adjacent sectors)
- `mohali_established`: `494` ways · `mohali_developing_82a`: `475` ways · `mohali_corridor`: `304` ways
- `chandigarh_sukhna`: `371` ways · `chandigarh_industrial`: `87` ways · `chandigarh_cbd`: `47` ways
- `panchkula_urban`: `90` ways · `panchkula_foothills`: `75` ways *(corridor OSM extract covers western Panchkula; full eastern Panchkula tiles `MT_p009..p015` will extract during Phase 4B execution)*.
