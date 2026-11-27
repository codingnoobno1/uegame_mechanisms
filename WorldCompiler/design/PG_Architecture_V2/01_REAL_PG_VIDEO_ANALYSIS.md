# 01 · Real PG walkthrough analysis (`samplepg1.mp4`)

Source: `C:/Users/Tushar Yadav/Downloads/samplepg1.mp4` — 210.7 s, 25 fps, 576 × 1024 portrait, phone gimbal walkthrough of a newly
finished G+2 residential property with on-screen room labels. Frames extracted with PyAV (no re-encode):
`reference_frames/ref_<t>s_<subject>.jpg` (28 full-resolution frames) and three contact sheets (36 frames, every 5.85 s).

**Rules:** observations are labelled **OBSERVED** (visible in a frame) or **INFERRED** (likely, not directly visible). No dimension is
measured from video; sizes below are relative ("full-height", "large-format") — real sizes must come from the existing footprint,
aperture contract and kit dimensions. The property is a real, identifiable house: it is used only as a *style reference*;
Tricity buildings stay fictional on verified footprints (no copy of this house's facade layout onto a real address).

## 1. Timestamped reference index
| t (s) | Frame | Subject (OBSERVED) |
|---|---|---|
| 0.0 | `ref_000.0s_exterior_front.jpg` | G+2 + stair head room (mumty); white plaster; deep cantilever slab projections at every floor; wood-laminate vertical strip; dark stone feature panel; glass balustrade with steel top rail |
| 5.9 | `ref_005.9s_facade_projections_balconies.jpg` | layered horizontal fins/canopies; balcony glass; recessed window bays with wood-tone frames |
| 11.7 | `ref_011.7s_street_context.jpg` | unpaved residential lane, parked cars, neighbouring G+2/G+3 houses of the same style, overhead wires |
| 17.6 | `ref_017.6s_entrance_paving_external_stair_main_door.jpg` | black granite paving with light inlay strips; 2–3 granite stoop steps; dark wooden main door with steel handle; **external cantilever staircase** (white soffit, stainless-steel railing) to the upper floor; large ground-floor picture window with canopy |
| 23.4 | `ref_023.4s_side_passage_gate_cladding.jpg` | side passage, black paving, black vertical-slat metal gate, wooden louvred panel, black stone wall cladding |
| 29.3 – 46.8 | `ref_029.3s…`, `ref_035.1s…`, `ref_046.8s…` | **drawing room**: glossy large-format vitrified floor tiles; cream walls; layered gypsum false ceiling with concealed warm LED cove + recessed downlights; TV wall = wood-laminate backing + marble-look slab + white floating console; dark wooden door/window frames; glazed wooden door to the front |
| 52.7 – 64.4 | `ref_052.7s_kitchen_modular.jpg`, `ref_058.6s…` | **modular kitchen**: L/U layout, green high-gloss base shutters, white gloss wall cabinets, white marble-look counter + backsplash, window over sink, tall unit |
| 70.2 – 76.1 | `ref_070.2s_bedroom1_round_false_ceiling.jpg` | **bedroom 1**: circular cove false ceiling with LED, downlights, large window (wood frame) to balcony, switch boards, skirting |
| 82.0 | `ref_082.0s_bathroom1_tiles.jpg` | **bathroom**: full-height large marble-look wall tiles; black/white geometric niche; dark floor; wall-mounted fittings; exhaust |
| 87.8 – 105.4 | `ref_087.8s_bedroom2_cove_led.jpg`, `ref_105.4s_bedroom2_wardrobe.jpg` | **bedroom 2**: linear LED slot ceiling; floor-to-ceiling sage-green laminate wardrobe with dresser + mirror; wood TV/study panel with floating shelf; dark wooden door frames to attached bath |
| 111.2 | `ref_111.2s_bathroom2.jpg` | dark diagonal accent tiles in the shower zone, white marble-look walls |
| 122.9 – 128.8 | `ref_122.9s_washing_area_open_court.jpg`, `ref_128.8s…` | **washing area**: open-to-sky court, grill/railing above, stone floor with drain, utility door + window, exposed conduit |
| 134.6 | `ref_134.6s_granite_counter.jpg` | black granite counter, wooden-framed mirror, small wall cabinet |
| 140.5 – 163.9 | `ref_140.5s…` … `ref_163.9s…` | **first floor** repeats: kitchen, bedrooms 3/4 (stone-texture laminate wardrobe, carved door panel), dark blue/grey large-tile bathroom |
| 175.6 – 181.4 | `ref_175.6s_staircase_window.jpg`, `ref_181.4s…` | **internal stair**: black granite treads, stainless-steel tube railing, double-height stairwell with tall wood-framed windows |
| 187.3 – 199.0 | `ref_187.3s_terrace.jpg`, `ref_193.2s_terrace_mumty_water_tanks.jpg` | **terrace**: grey tile/stone floor, parapet with steel rail, mumty with two water tanks on top, antennae, rebar stubs |
| 204.8 | `ref_204.8s_exterior_final.jpg` | front elevation again (gate closed) |
INFERRED: ceiling light fixtures are not yet installed (hanging wires in most rooms) — the finished look comes from false ceilings,
coves and downlights, not decorative lamps.

## 2. Current Tricity PG (same categories)
Evidence: `current_state/` — the user's gameplay recording (`user_gameplay_recording_frames.webp`), Shipping B1 screenshots
(`B1_shipping_*.png`), editor captures (`view_0*_furnished_F1_room*.png`).
| Category | Reference (OBSERVED) | Current PG (OBSERVED in screenshots) | Gap |
|---|---|---|---|
| Façade | white plaster + dark stone + wood-laminate panels, deep slab projections | single plaster colour (palette vertex colour), shallow chajjas, flat bands | contrasting cladding panels, deep projections, material variety |
| Balconies | glass balustrade + steel top rail | MS bar railing (kit) | glass balustrade variant |
| External stair | cantilever stair with SS railing on the front | none | new exterior stair module (optional per profile) |
| Gates / paving | black vertical-slat sliding + pedestrian gates, black granite paving with inlays | kit gate exists (`SM_PG_Gate_*`); plot ground = generic ground | paving module + gate style variant |
| Exterior light | warm daylight; no coloured light | **red mission point light washes the façade** (`L_MIS_…_v1`) | mission light must be a marker, not a façade light |
| Doors | dark wooden frames + leaves, handles, glazed front door | **open doorways, no frames/leaves** | door assemblies (kit leaves exist) |
| Floors | glossy large-format vitrified tiles, granite stair/treads | flat grey `Floor` | tile + granite materials, skirting |
| Walls | cream paint, laminate/marble feature panels | flat white `Interior`; **outer-wall inner faces use exterior plaster colour** (red in the B1 corridor) | inner-face ownership + interior paint + feature panels |
| Ceilings | layered gypsum false ceilings, LED coves, downlights | flat slab underside | ceiling module + LED cove lights |
| Kitchen | modular L/U kitchen, gloss shutters, counter, backsplash | none | kitchen module |
| Bedrooms | double bed / wardrobe floor-to-ceiling, dresser, study panel | military bed, classic cupboard, old table/chair — **checkerboard-looking surfaces** on cupboard/table/chair (cause UNVERIFIED: the pack has 52 materials + 92 textures on disk; check the assigned material slots in the editor) | furniture set + fix broken furniture materials |
| Bathrooms | full-height tiles, accent zone, fittings | none (rooms only) | bathroom module (kit: wash basin, shower set, geyser, exhaust fan; FFP toilet) |
| Washing area | open court, drain, utility window | none | washing-area module |
| Stairs | granite treads, SS tube railing, tall stair windows | box stairs, no railing, single material | stair finish module |
| Terrace | tiled, parapet rail, mumty + water tanks | terrace cap + kit tanks/solar | rail + tile + mumty detail |
| Lighting | warm, even, cove + downlights; daylight from windows | **corridor blown out (near white), bedrooms nearly black** | room-specific light rigs + exposure |
| Camera | n/a | **camera/character inside walls in the corridor** (user frames 4.8–5.5 s, 13.3–16.2 s show wall-filling white planes) | corridor camera profile + collision probe |
INFERRED causes (to verify in implementation): fixed auto-exposure 1.0 in the lab PPV (`setup_template_level`) set for outdoor sun;
uniform 1500 lm point lights placed only at room-record positions; narrow corridor < spring-arm clearance; FreeFurniturePack material
slots (to be inspected in the editor before choosing replacements).

## 3. Answer to "is the exterior/interior separation complete?"
- **Complete and verified (package level):** exterior shell and interior level are separate assets/levels; aperture contract v1/v2 with
  archive; furniture, lighting and mission are separate versioned packages; each change touched only its predicted cooked packages
  (104 KB / 716 KB / 110 KB raw changed files); deterministic shader archives; walk-in tests pass.
- **Not complete:** (1) interior *structure* and *finishing* are one mesh (`SM_INT_<id>`, one material); (2) **inner faces of exterior
  walls are owned by the exterior and painted with the exterior palette** — the red corridor; (3) the boundary wall/gate is inside the
  exterior mesh (`_boundary_wall`) instead of a neighbourhood package; (4) no door assemblies; (5) streaming is radius-only (no
  occupied/mission hold, no hysteresis state machine); (6) V5 HLOD independence not yet measured; (7) real downloadable patch size
  not yet measured (raw changed-file sizes only — doc 14).
