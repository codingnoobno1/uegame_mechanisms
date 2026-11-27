# 13 — Roadside View Grammar (R12)

**Visual Reference:** [`visualizations/04_roadside_view_and_junctions_map.png`](visualizations/04_roadside_view_and_junctions_map.png)  
**Machine-Readable Profiles:** [`roadside_view_profiles.json`](roadside_view_profiles.json)

---

## 1. Left/Right Independent Environment Policy

The **left side and right side of the same road frequently belong to different land uses** (e.g., Uttar Marg has Sukhna Lake / Capitol Park on the north and residential Sector 4/5 on the south; Mohali PR-7 has corporate IT City towers on one side and open developing plots on the other).

Phase 4B evaluates **Left Roadside View (`Side = -1`)** and **Right Roadside View (`Side = +1`)** *independently* every `25 m` along chainage by querying:
1. Actual OSM `landuse` / `leisure` / `natural` polygons (`park`, `garden`, `forest`, `water`, `industrial`, `commercial`, `construction`).
2. Claude Phase 4A's **M1 verified building footprints** (`building_spatial_eligibility.json`) — strictly preserving real open gaps!
3. Local terrain slope & elevation (`Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif`) for skyline / Shivalik sightline preservation.

**Hard Anti-Fabrication Rule:** The Roadside View Grammar **NEVER** spawns buildings outside valid geographical footprints without an explicitly approved fictional-placement tag. Empty plots in Mohali Sector 82A and green belts in Chandigarh stay authentic unpaved soil/grass or manicured parkland—never invented filler houses!

---

## 2. Ten Regional Roadside View Profiles

| Profile ID | Building Frontage & Setback | Boundary Wall Policy | Vegetation Layer | Parking & Commercial Activity | Skyline & Open-Gap Policy |
|---|---|---|---|---|---|
| `RV01_ChandigarhMatureBoulevard` | Deep civic/institutional setbacks (`12–20 m`) behind service roads | Low brick + trimmed hedge | Double-row tall broadleaf shade canopy (`Neem/Arjun/Amaltas`) | Structured parallel/service-lane bays | Preserve NE Shivalik horizon sightlines |
| `RV02_ChandigarhSectorBoundary` | **Zero direct frontage** (`10–16 m` rear setback) | Continuous acoustic plastered/brick sector boundary wall | Dense V3 shade trees flanking V8 cycle track | **Prohibited** along main V3 carriageway | Green belt breaks align with NE–SW V7 corridors |
| `RV03_ChandigarhResidential` | Plotted 2–3 storey houses (`4–8 m` front yard) | Individual plastered/brick walls + steel gates | Mature avenue trees + private garden canopies | Driveway + clean verge bays | Strict residential calm; zero commercial billboards |
| `RV04_ChandigarhSCOMarket` | Modular 3–4 storey SCO colonnades (`6–12 m` plaza/parking setback) | None (open pedestrian verandah) | Selective plaza shade trees in brick/concrete rings | High-capacity angled surface parking lots | High shopfront signage & pedestrian life (coordinated w/ Claude) |
| `RV05_MohaliDevelopingResidential` | Mixed 3-storey stucco houses, student PGs & brick construction (`3–7 m`) | Incomplete compound walls, corrugated tin site fences | Sparse young saplings in guards, wild dry grass | Scooters/motorcycles outside PGs, unpaved shoulder bays | **Preserve vacant plots & active construction gaps authentically** |
| `RV06_MohaliModernCommercial` | Modern glass IT City / Aerocity towers (`10–22 m` paved plaza) | Low landscaped curb walls | Trimmed ornamental planters + selective palms | Structured frontage drop-off & surface parking | Wide open sky & modern corporate skyline |
| `RV07_Industrial` | Industrial sheds, warehouses (`8–15 m` freight apron) | High concrete/brick compound walls + heavy sliding gates | Minimal hardy dusty scrub | Heavy truck laybys & loading aprons | Zero residential/PG props |
| `RV08_PanchkulaResidential` | Planned HSVP kothis (`5–10 m` setback) | Uniform plastered compound walls | Lush foothill broadleaf + `>=30 m` seasonal *choe* greens | Calm internal verge parking | Shivalik foothills visible directly northeast |
| `RV09_SukhnaRecreational` | Zero residential buildings (`15–60 m` park setback) | Low sandstone lake parapet / park railing | Mature lakefront lawns, reed edges, shade trees | Dedicated external parking lots off promenade | Unobstructed lake + Shivalik panorama |
| `RV10_ShivalikForest` | Zero buildings (`0 m` urban edge) | PCC Forest Dept boundary pillars & wire fence at transition | Continuous `STF` Sal/Khair/Pine woodland slopes | None (occasional scenic gravel laybys only) | Full hillside relief & natural forest horizon |

---

## 3. Anti-Symmetry & Anti-Repetition Enforcement

- Left and right prop placement streams use **independent hash seeds** (`hash(road_id, side, chainage_bucket)`) so trees, benches, drains, and wall wear never mirror artificially across the centerline.
- Building facade diversity remains 100% owned by Claude Phase 4A (`EvolvableOpenWorld`); Antigravity's Roadside View Grammar outputs only the road-side envelope (curb-to-setback zone) and passes exact pad elevation + frontage azimuth cleanly across the shared handoff contract!
