# 07 · Restaurant and commercial architecture

## 1. Verification of candidate establishments

| Candidate | Exists? | At the lake? | Evidence | Decision |
|---|---|---|---|---|
| **CITCO Chef Lakeview complex** | **VERIFIED** | **Yes** | Chandigarh Tourism lists "Chef Lakeview" as an eating point. Tribune (18 May 2023) describes it as a complex at the lake. Wanderlog: plus code PRW6+434, Sector 1, open 07:00–23:00, open-air seating at the water's edge. | **Primary hero building** |
| **Mermaid Restaurant (and pub)** | **VERIFIED** (2020, 2023 reports) | Yes, **inside the Chef Lakeview complex** | Tribune 2023. OSM `node/5850303488` "Marmeid Restaurant" (sic) at 30.745318 N, 76.8102542 E. | Same structure as Chef Lakeview, so do not build a separate building. Current operator/status after the 2023 privatisation plan is **UNVERIFIED**. |
| **CITCO self-service cafeteria** | **VERIFIED** ("CITCO Cafeteria" on Chandigarh Tourism; Tribune 2025 says CITCO wants a cafeteria makeover) | Yes | Official listing | Whether it is a separate building or part of the Chef Lakeview complex is **UNVERIFIED**. OSM has a `food_court` (way/1284688264) 25 m from the main commercial building, a candidate (INFERRED). |
| Chandigarh **Lake Club** | **VERIFIED** (Wikipedia; OSM building way/156936968 "Lake Club") | Adjacent (west shore) | Members' club with lawns, gym, pools, tennis, restaurant | Secondary. Exterior only at first. Members-only interior is a gameplay decision. |
| "Lake Sports Complex" restaurant | VERIFIED exists (Tribune Jan 2024) | **UNVERIFIED** | The article gives no location. It may be the Lake Club tennis complex (OSM `way/156936966`), but that is not confirmed. | Hold |
| **LÀSKA Kitchen & Bar** | VERIFIED exists (Wanderlog, 1,571 reviews) | **No**: Kaimbwala Rd near Sukhna Enclave, Kansal, about 1 km north-east of Chef Lakeview (by listed coordinates) | — | Surrounding-area restaurant. Out of hero scope. |
| Woods cafe | OSM `node/11897107938` only | Near the Bird Park, about 680 m north of the complex | Single source | Low confidence. Survey. |
| "Circo Cafe" (CITCO) | OSM `node/4239105393` | **No**: near the Rock Garden | — | Out of scope |
| Waterfront Garden Bistro & Bar | **NOT VERIFIED** (no search results) | — | — | **Exclude** |
| FROYO | **NOT VERIFIED** | — | — | **Exclude** (re-check in the survey) |
| Potato Tornado | **NOT VERIFIED** (only a Vancouver food truck was found) | — | — | **Exclude** (re-check in the survey; spiral potato stalls are common at Indian fairs, but this one is unconfirmed) |
| Commercial stalls | **VERIFIED** (Commons "Commercial Stalls – Sukhna Lake Complex", 2016; Chandigarh Tourism "other eating shops", souvenir shop, portrait artists) | Yes | — | Modular kiosk kit (names fictional unless verified) |

## 2. Hero building: Chef Lakeview complex

### 2.1 What is verified

* Location: south-west corner of the lake, Sector 1. OSM elements within 40 m of each other:

| Element | OSM | Footprint |
|---|---|---|
| Main commercial building (contains the "Marmeid" node, INFERRED to be the Chef Lakeview / Mermaid building) | way/156936967 | 832 m², minimum rectangle 34.1 × 31.5 m, local centroid (6631.2, 11588.5) m, Unreal (663119, −1158850) cm |
| Food court | way/1284688264 | 259 m², 21.5 × 12.1 m |
| Small commercial unit | way/1284688268 | 130 m², 18.8 × 6.9 m |
| Toilets, information office, ATM, drinking water | nodes (see `01_` §3) | points within 15 m of the main building |

* Wanderlog reviews describe open-air seating at the water's edge (Low–Medium confidence).
* A 2016 Commons photo exists of "CITCO Restaurant – Sukhna Lake Complex", plus a counter photo. These are 2016 references and may predate the makeover CITCO requested in 2025.

### 2.2 What is NOT verified (do not model as fact)

Number of storeys, building height, roof form, structural system, facade material, window type, entrance position, nameboard design, logo, interior layout, kitchen location, seating capacity. **None of these were confirmed by any source read in this session.**

### 2.3 Construction strategy

1. **Greybox (now):** extrude the OSM footprints (way/156936967, 1284688264, 1284688268) to a placeholder height of 4 m (assumed single storey, labelled `TRC_Unverified_Height`).
2. **Survey (P1):** photograph all facades and roof, measure overall dimensions, storey heights, column grid, openings, and the signboard size. Ask CITCO for permission to photograph the interior and to use the brand. If the survey allows, photogrammetry with RealityCapture (installed locally) gives a scale-accurate shell.
3. **Kit approach:**
   * Structure: concrete frame columns and beams. Candidates: Bridge `ujkgddqva` Concrete Pillar, `ukmifdmva` Concrete Ceiling Beam, Megascans `Modular_Pillar`, `Stained_Concrete_Pillar`.
   * Walls and facade: `uf0nbats` Concrete Facade, `ugsifevlw` Block Wall, `ufoqbe2g` Brick Facade, painted plaster (gap, see `12_`).
   * Glazing: `M_Glass_Master` (`11_`) with mullions from ModularBuildingSet `beam_metal_window_divider_*` and StarterBundle `SM_GlassDoor_A/B`, `SM_GlassDivider`.
   * Canopies/awnings: Venice store-front awning, TMBackyard sunshades for outdoor seating.
   * Railings at the water's edge: see `06_`.
4. **Hero texture budget:** one 4K trim sheet for the facade (cornices, bands, sign frame), one 4K signboard texture, and 2K tiling for walls and floors.
5. **Exclusion zone:** register the complex footprint plus 30 m as an override zone so regeneration never replaces it.

## 3. Lake Club (secondary)

* OSM building way/156936968: 1,443 m², 74.1 × 25.4 m, local (6611.3, 11661.4). The tennis complex way/156936966 is 9,546 m² (14 tennis pitches, 2 badminton, pool 374 m²). Other unnamed buildings nearby: ways 156936969 (472 m²), 156936970 (287 m²), 156936971 (1,074 m²).
* Facilities (Wikipedia, Incredible India): lawns, gym, indoor games, pools, grass and synthetic tennis courts, restaurant.
* Strategy: exterior shell from footprints plus survey photos taken from public areas only. Interior is out of scope unless the club gives permission. Treat it as a members-only gated area in gameplay.

## 4. Commercial stalls and kiosks

* Verified to exist (Commons 2016; Chandigarh Tourism). Number, sizes and products are **UNVERIFIED**.
* Plan: a modular kiosk kit (2.4 × 2.4 m and 3.0 × 2.4 m modules, roller shutter, counter, awning, overhead board). Names are fictional unless permission and verification exist. Use the ModularBuildingSet `store_front_*` for frames and the TMBackyard sunshades.

## 5. Missing custom assets

Signboard frames (Indian style), roller shutters, commercial kitchen equipment (tandoor, bain-marie, chai counter, steel worktops), menu-board frames, steel tables and plastic chairs typical of Indian cafeterias (INFERRED), RO water cooler, twin bins. Texture prompts are in `12_`. Meshes need modelling or purchase (your decision).
