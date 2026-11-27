# 06 · Promenade and landscape

## 1. Verified layout (OSM)

| Element | OSM | Facts |
|---|---|---|
| Main promenade (dam top) | way/1024118089 | `highway=pedestrian`, `surface=paved`, **2,494.8 m**, 16 m average from the water, from the complex (local 6664, 11620) to the east end (8547, 10916) |
| Parallel footway A | way/544678270 | footway, 2,037.1 m, 26 m average from the water |
| Parallel footway B | way/1284688282 | footway, 2,042.1 m, 29 m average from the water |
| East-end footway | way/1284688291 | footway, `surface=compacted`, 394.6 m |
| Embankment stairs | ways 1284688284 / 1202222948 / 1284688285 ("Stair n°1/2/3") | 39.6 / 49.7 / 48.6 m |
| Park | way/129720810 | `leisure=park`, 11,086 m² |
| Wood | way/604087742 | `natural=wood`, broadleaved, 1,417 m² |
| Fitness station | node/11897115898 | point |
| Drinking water | nodes 11897108275, 11897105641, 11897122931 | 3 points near the complex and the Bird Park |
| Toilets | nodes 11897122930, 11897086148, 11898824954, 11898879316 | 4 points along the lake |
| Kissing gate | node/1846558867 | 30.7435675 N, 76.8105209 E |
| Garden of Silence | way/360443301 | 9,731 m², seated Buddha (`node/3649893943` "Buddha statue"; Chandigarh Tourism) |
| Heritage tree | Commons (2023) | A Peepal "on the bank" with a heritage-tree board. Exact position UNVERIFIED. |

Promenade **width, paving pattern, lamp spacing, bench type and railing type are all UNVERIFIED**. No source read in this session states them. Commons has a 2021 photo of the walking way near the regulator (`02_`), but its details were not examined.

## 2. Site-survey checklist (P1)

Measure and photograph each at the complex end, mid-promenade and the regulator end:

1. Promenade width (kerb to kerb) and the cross-section to the water: wall height, coping, steps.
2. Paving unit size, pattern and colour. Edging bands.
3. Railing: present or not, height, post spacing, material, colour.
4. Street lamps: pole height, spacing, luminaire type, colour temperature at night.
5. Benches: dimensions, material, spacing, orientation.
6. Bins, signboards, drinking-water and toilet blocks.
7. Trees: species (ask a botanist or use the Chandigarh heritage-tree boards), spacing, tree guards.
8. Distances to fixed points (GPS) so everything can be snapped to OSM geometry.

## 3. Modular kit plan (built after the survey; candidates shown)

| Component | Spec until surveyed | Candidate existing assets | Gap |
|---|---|---|---|
| Promenade paving | Tiled material on a generated deck mesh following `way/1024118089` | Bridge `vlxjbdd` Patterned Concrete Pavers, `ug4kbdus` Stone Pavement, `wfxjchj`/`wlrvaf3` Concrete Pavement, `wirkdfrn` Chip Seal. Megascans pavestone gray/red. | Exact pattern |
| Edging and kerb | Concrete kerb 0.30 m | Bridge/Megascans Concrete Curb ×4 (`vlmib*`). Automotive `MI_Curb_01–03`. | — |
| Retaining wall and coping | Concrete or stone, cast in segments | `uf0nbats` Concrete Facade, `ugsifevlw` Block Wall, Megascans `River_Stone_Wall`, `Curated_Stone_Facade` | Real profile |
| Railing | Posts + rails, modular 2–3 m | Venice `SM_canals_railing` (3 m) + pillars, forged railings ×10, `SM_terrace_balustrade`. Megascans Safety Rail Kit. Automotive `SM_RailTopSection`. | Actual design |
| Street lamp | Pole + luminaire, IES profile | Automotive `SM_Lamp` (2.35 m, park-scale). PBG `SM_Streetlight` (17 m, road-scale). Tokyo `SM_StreetLight01` (7.3 m, stylised). | Chandigarh civic lamp design |
| Bench | Concrete or metal | Automotive `SM_ConcreteBench` (1.83 m). Venice `SM_bench`. Tokyo `SM_Bench` (stylised). | Real design |
| Bins | Twin bins (wet/dry) are common in Indian cities (INFERRED) | Automotive `SM_Trashcan`, `MI_RecycleCan_01`. StarterBundle `SM_WasteBin`. | Indian twin-bin model + texture (`12_`) |
| Drinking water | Steel or concrete fountain | TMSports `SM_Waterfountain01/02`, `SM_WaterVendingMachine01` | Indian RO water-cooler style |
| Planters and tree guards | Brick or metal | TMBackyard `SM_Planter01–03`. Venice `SM_brick_fence_*`. | Metal tree guard |
| Shade | Kiosk umbrellas | TMBackyard `BP_Sunshade01–14` | — |
| Fitness station | Outdoor gym | TMSportsEquipmentPack2 (indoor gym, so restyle) | Outdoor gym set |
| Signage | See `10_` | Bridge parking-sign decals | Most boards |

## 4. Vegetation

**Species: UNVERIFIED** for the lake front. The heritage Peepal (*Ficus religiosa*) is verified by Commons file pages. Typical Chandigarh street and park trees (e.g. *Ficus*, *Alstonia*, *Cassia*, *Bauhinia*, neem) are a **planning assumption** to confirm in the survey.

| Layer | Existing asset (stand-in) | Note |
|---|---|---|
| Lawns | Bridge `wiljearqx` Kikuyu Grass, PlantsPack grass A–C, PN_OpenWorldFoliage grass | Kikuyu is a plausible lawn grass (INFERRED) |
| Wild/dry margins | Bridge `xjfgdhaqx` Xeric Grass, `vlkhcbxia` Wild Grass, `xdkgfgtqx` Leptadenia | Natural north/east edges |
| Flower beds | PlantsPack `SM_L_FlowerA–C`, PN flowers | Seasonal beds |
| Large trees | EuropeanBeech (stand-in only, 8K and up to 439k tris), Venice `SM_maple_tree`, PBG `SM_Aspen_Tree_01` | **Gap:** Peepal, banyan, neem, Alstonia. Needs SpeedTree or Megascans trees. |
| Hedges | StarterContent `SM_Bush`, Tokyo `SM_Bush01` | Gap: clipped hedges (Murraya/Duranta style, INFERRED) |
| Reeds | none | Gap |

Rendering: HISM/foliage with distance culling. Windows: WPO wind ≤ 60 m. Android: no WPO, and impostor billboards beyond 50 m.

## 5. Lighting scenarios

| Scenario | Notes |
|---|---|
| Day | Sky atmosphere + volumetric clouds. Haze is typical of the region in winter (INFERRED). |
| Sunset | From the complex (local 6631, 11588 m), the lake centroid (7369, 11230 m) lies to the east-south-east (computed from OSM). A visitor at the complex looking over the water therefore has the evening sun behind or to the right. **Verify** with survey photos at sunset. |
| Night | Lamp IES profiles, emissive signage, water reflections. The lake closes at 21:00 (Chandigarh Tourism), so for gameplay decide whether night access is allowed and whether gates/closing are modelled. |
