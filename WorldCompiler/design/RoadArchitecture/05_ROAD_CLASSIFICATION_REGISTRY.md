# 05 — Global Road Classification Registry (R4)

**Visual Reference:** [`visualizations/01_tricity_road_classes_map.png`](visualizations/01_tricity_road_classes_map.png)  
**Machine-Readable Registry:** [`road_classification_registry.json`](road_classification_registry.json) (`3,630` deduplicated audited real OSM ways)

---

## 1. Why Raw OSM Tags Fail in Tricity (Empirical Proof)

Auditing `3,630` unique OSM ways across `osm_corridor_arterials_landuse.json`, `mohali_82a_amity`, and `chandigarh_sukhna` proved two critical failures of naive OSM-tag classification:

1. **Missing Physical Dimensions:** **`401/401` (100%)** of Mohali 82A ways and **`799/799` (100%)** of Sukhna ways have **no `width=` tag** in OSM; **`399/401` (99.5%)** and **`772/799` (96.6%)** have **no `lanes=` tag**.
2. **Severe Class Collisions Under `highway=secondary` & `highway=primary`:**
   - **Madhya Marg** (`37` ways, Chandigarh flagship V2 ceremonial boulevard) is tagged `highway=secondary`.
   - **Jan Marg** (`42` ways, Capitol Complex V2 ceremonial boulevard) is tagged `highway=secondary`.
   - **Uttar Marg** (`4` ways, V2 heritage boulevard) is tagged `highway=secondary`.
   - **Sarovar Path (`46`), Chandi Path (`44`), Udyog Path (`47`), Sukhna Path (`38`), Vigyan Path (`14`)** — all **V3 sector-boundary roads** — are *also* tagged `highway=secondary`!
   - Meanwhile **Purv Marg (`43`)** and **Dakshin Marg (`76`)** are tagged `highway=trunk`, **Himalaya Marg (`70`)** is `highway=primary`, and **Airport Rd (`PR-7`)** is `highway=primary`.

Therefore, **classification MUST follow a 4-stage priority resolver:**  
`Named Corridor / 7V-V8 Registry` $\rightarrow$ `Explicit OSM Infrastructure Tags (cycleway/construction/motorway)` $\rightarrow$ `Regional & Sector Grammar Context` $\rightarrow$ `OSM Highway Fallback`.

---

## 2. Finalized 16-Class Taxonomy (Refined From 18 Proposals)

The 18 initial proposals were rigorously reconciled against the audited Tricity data into **16 non-overlapping classes** (merging redundant *Undivided Highway* into `RC02`/`RC05`, merging *Pedestrian Shopping Plaza* + *Lakeside Walkway* into `RC15` parameterized by surface/view profile, merging *Forest* + *Foothill* into `RC14`, and promoting **Chandigarh V8 Dedicated Cycle Track** into its own explicit `RC16` class because it has unique geometry, green buffer, and bicycle-graph routing):

| Class ID | Name | Nominal ROW / CW (m) | Lanes (Total) | Speed (km/h) | Median | Footpath / V8 Cycle | Audited Ways | Audited km |
|---|---|---:|---:|---:|---|---|---:|---:|
| `RC01` | Expressway / Controlled Highway (V1) | `60 / 21.0` | `6` | `100` | Raised barrier `4.0 m` | No / No | `5` | `2.3` |
| `RC02` | Divided Regional Highway (V1) | `45 / 14.0` | `4` | `80` | Curbed `3.0 m` | No / No | `123` | `24.4` |
| `RC03` | Mohali PR-7 / Urban Highway + Service | `61 / 21.0` | `6` | `80` | Landscaped `4.5–7.0 m` | Yes / No | `34` | `36.5` |
| `RC04` | Chandigarh V2 Ceremonial Boulevard | `54 / 21.0` | `6` | `60` | Wide planted `4.0 m` | Yes / **Yes** | `422` | `116.5` |
| `RC05` | Urban Arterial (Mohali / Panchkula) | `36 / 14.0` | `4` | `60` | Curbed shrub `2.0 m` | Yes / No | `303` | `101.6` |
| `RC06` | Chandigarh V3 Sector Boundary Road | `32 / 14.0` | `4` | `50` | Curbed `1.8 m` | Yes / **Yes** | `662` | `111.5` |
| `RC07` | Traditional Sector Market Street (V4/SCO) | `24 / 7.5` | `2` | `30` | None / ped island | Yes / No | `9` | `2.1` |
| `RC08` | Modern Commercial / IT City Avenue | `30 / 14.0` | `4` | `50` | Curbed `1.5 m` | Yes / No | `58` | `32.2` |
| `RC09` | Neighbourhood Collector / V5 Loop | `15 / 7.5` | `2` | `40` | None | Yes / No | `765` | `237.0` |
| `RC10` | Standard Residential Street (V6) | `11 / 6.0` | `2` | `30` | None | Yes / No | `492` | `101.7` |
| `RC11` | Narrow Residential Access / Cul-de-sac | `7.5 / 4.2` | `1` | `20` | None | No / No | `148` | `20.2` |
| `RC12` | Industrial Service Road (Chd Ind / JLPL) | `18 / 9.0` | `2` | `40` | None | No / No | `45` | `14.7` |
| `RC13` | Developing Sector / Construction Road | `16 / 7.0` | `2` | `30` | None / barricade | No / No | `286` | `65.7` |
| `RC14` | Shivalik Foothill / Forest Approach Road | `12 / 6.5` | `2` | `40` | None | No / No | `39` | `13.7` |
| `RC15` | Lakeside Promenade / V7 Green Pedestrian | `8 / 4.5` | `0` | `10` | None | Yes / No | `233` | `39.7` |
| `RC16` | Chandigarh V8 Dedicated Cycle Track | `4.5 / 2.5` | `2` (bike) | `20` | Green buffer from V2/V3 | No / **Yes** | `6` | `3.8` |
| **TOTAL** | **16 Classes** | — | — | — | — | — | **`3,630`** | **`923.6 km`** |

---

## 3. Mandatory Per-Road Metadata Record Schema

Every entry in `road_classification_registry.json` preserves **all 18 required attributes**:
`road_id` (`RD_OSM_<wid>`), `osm_way_id`, `road_name`, `regional_profile`, `sector`, `road_class`, `lanes` (+ `lanes_source`), `traffic_direction` (`oneway_lht` / `bidirectional_lht`), `carriageway_width_m` (+ `width_source`), `median_type`, `shoulder_type`, `footpath_available`, `cycle_track_available`, `speed_limit_kph`, `roadside_environment`, `owning_macro_tile`, `elevation_source`, and `evidence_confidence` (`high_chandigarh_7v_named`, `high_named_corridor`, `medium_*`, `low_*`).

**Honesty Guarantee:** Every road whose lane count or carriageway width came from class defaults instead of an explicit OSM survey tag is permanently marked `*_source: "class_profile_estimate"` so downstream conflict resolvers (`14_MARKET_AND_BUILDING_INTEGRATION.md`) know when width narrowing is geographically permissible!
