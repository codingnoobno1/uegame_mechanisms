# 02 · Real-world references

Every source consulted in this session is listed with what it supports and a confidence level. Text sources are paraphrased.
**Google Maps / Street View were not used or scraped** (project policy, see `WorldCompiler/README.md`). No photograph was downloaded or copied into the project.

Confidence: **High** = primary or official, dated, specific. **Medium** = reputable secondary or dated news, which may be outdated. **Low** = aggregator or review site, or inferred.

## 1. Geographic data

| Source | Date | Licence | Supports | Confidence |
|---|---|---|---|---|
| OpenStreetMap API v0.6 map extract, bbox 76.797–76.842 E / 30.728–30.762 N (`data/osm_raw/*.json` + `.source.json` SHA-256) | Retrieved 2026-11-25 | ODbL 1.0 (attribution required) | Lake ring, islets, promenade, piers, buildings, parking, roads, amenities (`01_`) | High for geometry as mapped. Individual tags can be stale: only `way/156936966` carries a `check_date` (2025-02-07). |
| Nominatim resolution in `WorldData/places_resolved.json` (relation 8421510) | Earlier compiler run | ODbL | Lake centroid 30.7419776 N 76.8176747 E | High |
| Overture Maps buildings | Not yet extracted for this region | ODbL / CDLA (per theme) | Will add building footprints missing from OSM | — |

## 2. Text sources

| # | URL | Date shown | Facts used | Confidence |
|---|---|---|---|---|
| T1 | https://en.wikipedia.org/wiki/Sukhna_Lake | Last edited 16 Oct 2026 | 3 km² area. Average depth 2.4 m, max 4.9 m. Created 1958 by damming the Sukhna Choe. Le Corbusier and the Chief Engineer (named on the page as "L. Verma"). Motorboats banned and vehicles barred from the dam-top promenade. Lake Club amenities. Siltation reduced volume to 56%. Ramsar listing in 2026 (the page gives two dates). | Medium (some statements tagged "citation needed") |
| T2 | https://chandigarhtourism.gov.in/sukhna-lake | No date (© 2026) | 3 km². Open daily 05:00–21:00, free entry. Boating: 2- and 4-seat pedal boats, Shikara, solar cruise, ticket counter. Eating points "CITCO Cafeteria", "Chef Lakeview" and other shops. Portrait artists, amusement rides, souvenir shop, "Walk of Art" sculptures, Garden of Silence with seated Buddha, Sukhna Interpretation Centre, Sukhna Museum. Parking not mentioned. | High (official) |
| T3 | https://chandigarhtourism.gov.in/pages/page/lake | — | Page shows "Coming Soon" (no content) | n/a |
| T4 | https://www.tribuneindia.com/news/chandigarh/citco-plans-to-let-pvt-player-run-loss-making-mermaid-508763 | 18 May 2023 | Mermaid Restaurant and Pub is part of the Chef Lakeview complex at the lake. CITCO planned private operation on revenue sharing, and the union opposed it. | Medium (outcome unknown) |
| T5 | https://www.tribuneindia.com/news/chandigarh/citcos-sukhna-lake-restaurant-lifts-shutters-100105 | June 2020 (from search snippet) | Mermaid reopened after the lockdown with distanced seating | Medium |
| T6 | https://www.tribuneindia.com/news/chandigarh/ut-plans-more-tourist-attractions-at-sukhna-lake | 20 May 2025 | Five-year Integrated Management Plan. More solar boats planned. CITCO says the cafeteria area needs a makeover. National wetland since 1988. Wetland about 565 acres. | Medium–High |
| T7 | https://www.tribuneindia.com/news/chandigarh/chandigarh-dine-in-at-lake-sports-complex-eatery-soon-577386 | 2 Jan 2024 | "Lake Sports Complex" restaurant re-tendered. Facilities: tennis, squash, gym, water sports centre, pool. **The article does not state that the complex is at Sukhna Lake.** | Low for location |
| T8 | https://wanderlog.com/place/details/9654106/chef-lakeview | Undated aggregator | Plus code PRW6+434, Sector 1. Category "fast food restaurant". Open 07:00–23:00. Reviews describe open-air seating at the water's edge. | Low–Medium |
| T9 | https://wanderlog.com/place/details/11937380/l%C3%A0ska-kitchen--bar | Undated aggregator | LÀSKA at Plot 1, Kaimbwala Rd, near Sukhna Enclave, Kansal. Fine dining. **Not stated to be lakeside.** | Low–Medium |
| T10 | https://www.incredibleindia.gov.in/en/chandigarh/chandigarh/sukhna-lake (search snippet only) | — | Lake Club amenities (lawns, gym, pools, tennis) | Medium |

Searches that returned **no** evidence: "Waterfront Garden Bistro & Bar" Sukhna; "FROYO" Sukhna; "Potato Tornado" Sukhna (the only hit was a Vancouver food truck). These are treated as **unverified** (`07_`).

## 3. Photographic references (Wikimedia Commons)

Reference only. Do not ship these images or trace logos from them. Each licence requires attribution if any derived texture is ever made from a photo. Personality-rights warnings apply to images with people.

| File (https://commons.wikimedia.org/wiki/File:…) | Captured / uploaded | Author | Licence | Use for |
|---|---|---|---|---|
| `CITCO_Restaurant_-_Sukhna_Lake_Complex_-_Chandigarh_2016-08-07_9046.JPG` | 7 Aug 2016 | Biswarup Ganguly | CC BY 3.0 + GFDL | Cafeteria/restaurant exterior (2016, may predate renovations) |
| `CITCO_Restaurant_Counter_-_Sukhna_Lake_Complex_-_Chandigarh_2016-08-07_9045.JPG` | 2016 (title) | — | not checked | Counter design |
| `Commercial_Stalls_-_Sukhna_Lake_Complex_-_Chandigarh_2016-08-07_9047.JPG` | 7 Aug 2016 | Biswarup Ganguly | CC BY 3.0 + GFDL | Kiosks / stalls |
| `Entrance_-_Sukhna_Lake_Complex_-_Chandigarh_2016-08-07_8907.JPG`, `…_9049.JPG`, `Entrance_of_Sukhna_Lake_Chandigarh_01.jpg` | 2016 / not checked | Biswarup Ganguly / — | CC BY 3.0 / not checked | Entrance gate and plaza |
| `Le_Corbusiers_Sketches_-_Sukhna_Lake_Complex_-_Chandigarh_2016-08-07_9048.JPG` | 2016 (title) | — | not checked | Display boards. The sketches themselves are third-party works, so do not reproduce them. |
| `Boats_at_Sukhna_lake.JPG` | 30 Jun 2012 | Noopur28 | CC0 | Boat fleet |
| `Family_on_Pedalo_-_Sukhna_Lake_-_Chandigarh_2016-08-07_8935.JPG` | 7 Aug 2016 | Biswarup Ganguly | CC BY 3.0 + GFDL | Pedal-boat design |
| `Boating_in_Chandigarh_India_2.jpg` (+ `_4`, `_8`, plain) | 7 Aug 2016 / not checked | Fredericknoronha | CC BY 4.0 / not checked | Boating, jetty edge |
| `Choe_Dam_-_panoramio.jpg`, `Choe_Dam_Bridge_-_panoramio.jpg` | 2008 | ソキ (Panoramio) | CC BY-SA 3.0 | Dam / regulator structure (old) |
| `Garden_of_Silence,_Sukhna_Lake's_Walking_Way.jpg` | 22 Dec 2021 | Ahoun Xinjitsu | CC BY-SA 4.0 | Promenade near the regulator |
| `Board_sign_of_Heritage_Trees_of_Chandigarh_02.jpg` | 1 Jul 2020 | Harvinder Chandigarh | CC BY-SA 4.0 | Civic signboard style |
| `Heritage_Trees_of_Chandigarh_01.jpg`, `Heritage_tree_near_lake_Sukhna_01.jpg` (+ `_02`–`_04`) | 2020 / 7 May 2023 | Harvinder Chandigarh / Kritzolina | CC BY-SA 4.0 | Peepal heritage tree (the 2023 file page states about 150 years old and about 75 ft tall) |
| `Sukhna_Lake_Chandigarh_2025.jpg` | 17 Aug 2025 | Akankshasharma584 | CC BY-SA 4.0 | Recent general view |
| `Sukhna_Lake'_s_Fitness_Park_Zone.jpg`, `Lake_side_view.jpg`, `Lake_park_2016.jpg`, `The_Garden_of_Silence_during_the_day.jpg` | not checked | — | not checked | Park, fitness zone, landscaping |

Commons categories: `Category:Sukhna_Lake`, `Category:Sukhna_Lake_Park` (17 files), `Category:Sukhna_Wildlife_Sanctuary` (24 files), `Category:WikiConference_India_2016_-_Sukhna_Lake_excursion` (112 files, not reviewed yet). No category exists for Chef Lakeview, Mermaid, Lake Club, railings, lamps or parking.

## 4. Gaps that block accurate construction

| Gap | Why it matters | How to close |
|---|---|---|
| No current (2024+) photos of the cafeteria / Chef Lakeview / Mermaid exterior or interior | Hero building. The 2016 Commons photos may predate the makeover CITCO mentioned in 2025. | Site survey (P1): facade photos on all sides, interior with permission. |
| No measured dimensions of any structure | Footprints exist only as OSM outlines (±1–3 m). Heights are unknown. | Laser or tape measure, plus photogrammetry for the facade (RealityCapture is installed locally). |
| Railing, lamp, bench and bin designs | They define the promenade look | Photograph 3+ examples of each with a scale reference |
| Signboard text, fonts and colours | Branding/permission | Photograph them, then decide real vs fictional (`10_`) |
| Promenade width and surface pattern | Paving material | Measure in several places |
| Parking bay markings, barriers, ticketing | `09_` | Survey both lots nearest the complex |
| Terrain and lake depth | Water and embankment | Acquire a DEM. For depth, use only published average/max values. |

## 5. Attribution to carry into the game credits

* "Map data © OpenStreetMap contributors, ODbL 1.0", already required by the Tricity compiler.
* Any Commons photo used even as a texture basis must be credited with author, licence and link. Recommendation: use photos as **visual reference only** and build textures from Megascans or originals, which avoids share-alike obligations on game assets.
