# 10 · Signboards and branding

## 1. Legal position (read first)

* CITCO (Chandigarh Industrial and Tourism Development Corporation), "Chef Lakeview", "Mermaid" and the Lake Club are real operators and names. Their **logos and trade dress were not obtained or reproduced** in this phase, and must not be traced from photos.
* Shipping real names or logos in a commercial game needs **written permission** from the owners. This matches the stance in `TRICITY_FOUNDATION.md` on the Amity logo and on avoiding "GTA".
* Default plan: **fictional but believable equivalents** in the shipped build, with real names used only in internal documentation. If permission is granted, swap textures. The sign meshes stay the same.
* Government civic signage (e.g. the Chandigarh Administration heritage-tree boards) carries official emblems. Reproduce the layout style only and omit emblems unless cleared.

## 2. Verified signage (exists; content and design to be surveyed)

| Sign | Evidence | Design known? |
|---|---|---|
| Entrance to the "Sukhna Lake Complex" | Commons file titles "Entrance – Sukhna Lake Complex" (2016) ×2 and "Entrance of Sukhna Lake Chandigarh 01" | No. Survey photos needed. |
| CITCO restaurant board | Commons "CITCO Restaurant – Sukhna Lake Complex" (2016) | No (2016, may have changed) |
| Heritage tree board (Peepal) | Commons "Board sign of Heritage Trees of Chandigarh 02" (1 Jul 2020, CC BY-SA 4.0) | Style is visible on Commons (not reproduced here) |
| Boating ticket counter | Chandigarh Tourism ("ticket counter"). OSM `shop=ticket` node/11897129643 (near the Bird Park). | No |
| Tourist information | OSM node/11918221159 `tourism=information` (office) | No |
| Le Corbusier sketch boards | Commons "Le Corbusiers Sketches – Sukhna Lake Complex" (2016) | Do not reproduce the sketches (third-party works) |
| Wildlife-sanctuary information panels | Chandigarh Tourism mentions information panels | No |
| Sukhna Museum / Interpretation Centre | Chandigarh Tourism. OSM node/11918222870 "Nature Interpretation center", hours We–Mo 06:30–17:00. | No |

## 3. Proposed signage set for the game

Each row is one sign mesh + material. "Text" is a proposal only, and real wording must come from the survey.

| ID | Type | Placement (OSM anchor) | Proposed content (game) | Languages |
|---|---|---|---|---|
| S01 | Entrance arch/board | Complex entrance (survey) | "Sukhna Lake" + opening hours 05:00–21:00 (verified hours) | English / Hindi / Punjabi (trilingual civic boards are common in Chandigarh, INFERRED, verify) |
| S02 | Site map board | Entrance plaza | Fictional-style map generated from OSM data (attribution: © OpenStreetMap contributors) | EN / HI |
| S03 | Directional fingerposts | Promenade junctions | Boating · Cafeteria · Garden of Silence · Bird Park · Toilets · Parking | EN / HI |
| S04 | Restaurant fascia | Chef Lakeview building | **Fictional name** (e.g. "Lakeview Kitchen") unless CITCO permits the real one | EN (+ HI) |
| S05 | Pub/restaurant fascia | Mermaid zone | **Fictional name** unless permitted | EN |
| S06 | Menu boards (indoor and outdoor) | Counter, entrance | Fictional menu: chole bhature, samosa, rolls, tea and coffee are listed by reviewers (Wanderlog), which makes them plausible items. Prices are fictional. | EN / HI |
| S07 | Boating ticket board | Jetty | Boat types (verified): 2-seat pedal, 4-seat pedal, Shikara, solar cruise. Prices fictional/blank. | EN / HI |
| S08 | Parking signs | Car parks | "P" + vehicle types. Bridge `uknkefiqx` mesh as a base. | EN / HI |
| S09 | No-parking / no-entry | Promenade ends (vehicles barred) | Standard Indian regulatory symbols | Symbol |
| S10 | Heritage-tree board | Peepal tree | Style reference: Commons 2020 board. Text from the survey. | EN / HI |
| S11 | Wildlife notices | North/east edge | "Do not feed birds", "Wildlife sanctuary" (proposed) | EN / HI |
| S12 | Toilet / drinking water / ATM pictograms | OSM nodes (`01_` §3) | Standard pictograms | Symbol + EN |
| S13 | Kiosk boards | Stalls | Fictional brand names | EN / HI |
| S14 | Safety signs | Water's edge | "No swimming", "Deep water" (proposed) | EN / HI / PA |

## 4. Production approach

* One sign mesh library (post, panel, fascia box, fingerpost, A-frame menu stand) with a **text material** driven by a texture atlas. Text atlases are authored in an image tool from data tables, so Devanagari and Gurmukhi render correctly with licensed fonts (e.g. Noto Sans Devanagari / Gurmukhi, OFL). Do not use AI image generation for text, because it garbles scripts.
* Lit signage: emissive mask in the atlas. Night brightness is tuned per sign.
* Ageing: decals (dust, rust streaks) from AutomotiveBridgeScene and ModularBuildingSet `Decals_Grunge`.
* Keep real-brand textures out of the repository until permission exists. Store any permission letters next to the assets.
