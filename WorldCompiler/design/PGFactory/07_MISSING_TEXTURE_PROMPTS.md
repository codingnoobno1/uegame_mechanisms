# 07 · Missing textures: generation prompts

Only textures with **no suitable project asset** are listed (06 §1). For each one:
- **Generate the albedo** with Gemini, ChatGPT or Codex.
- **Derive normal, roughness and AO** from it with Materialize, Substance Sampler or the Unreal "Texture Graph" if available. Ask the generator only for what it can do reliably.
- **Global rules:**
  - Seamless where marked.
  - Orthographic, flat, even lighting.
  - **No baked shadows, no perspective, no vignetting, no text unless stated.**
  - Real-world scale stated per texture (UVs are 1 UV = 1 m).
- **File naming:** `T_PG_<ID>_<Name>_<Channel>.png` (channels `BaseColor`, `Normal`, `Roughness`, `AO`, `Height`).
- **Location after import:** `/Game/Tricity_UT/Buildings/PG/Textures/`.

## PG_T01 · Exterior textured paint (Indian "texture finish" plaster)
- **Purpose:** `ExtPaint_White` / `ExtPaint_Accent` (tint via MIC).
- **Reference:** typical Mohali house exterior; fine sand-faced acrylic texture paint over cement plaster.
- **Prompt:** "Seamless orthographic texture of fine sand-faced exterior acrylic texture paint over cement plaster on an Indian residential house wall, off-white colour, subtle trowel marks and very fine grain, flat even daylight, no shadows, no stains, no cracks, no windows, photographic, top-down, tileable."
- **Resolution and format:** 2048 × 2048, 1:1, seamless.
- **Scale:** 2 m × 2 m.
- **Channels:** BaseColor, Normal (fine), Roughness ≈ 0.85, AO.

## PG_T02 · Interior emulsion wall
- **Purpose:** `IntPaint`.
- **Prompt:** "Seamless orthographic texture of smooth interior emulsion painted wall with wall putty finish, very light warm white, extremely subtle roller texture, flat even lighting, no shadows, no marks, tileable."
- **Resolution and format:** 1024 × 1024, 1:1, seamless.
- **Scale:** 2 m.
- **Channels:** BaseColor, Normal (very subtle), Roughness ≈ 0.9.

## PG_T03 · Vitrified floor tiles 600 × 600
- **Purpose:** `FloorTile` (rooms, balconies).
- **Reference:** standard beige or ivory double-charged vitrified tiles, the common Indian PG and apartment floor.
- **Prompt:** "Seamless orthographic top-down texture of polished ivory beige double-charged vitrified floor tiles, 600 by 600 mm, 2 mm light grey grout lines, subtle stone-like veining, even flat lighting, no reflections of objects, no shadows, tileable, 4 by 4 tiles visible."
- **Resolution and format:** 2048 × 2048, 1:1, seamless.
- **Scale:** 2.4 m (4 × 4 tiles).
- **Channels:** BaseColor, Normal (grout), Roughness 0.15 tiles / 0.8 grout, AO.

## PG_T04 · Bathroom wall tile 300 × 450 (glossy)
- **Purpose:** `BathTile`.
- **Prompt:** "Seamless orthographic texture of glossy ceramic bathroom wall tiles, 300 mm wide by 450 mm tall, light blue-grey with very subtle marble pattern, thin white grout, flat even lighting, no shadows, no reflections, tileable, 6 tiles across by 4 tiles high."
- **Resolution and format:** 2048 × 2048, 1:1, seamless.
- **Scale:** 1.8 × 1.8 m.
- **Channels:** BaseColor, Normal (grout), Roughness 0.08 / 0.8.

## PG_T05 · Black granite (Indian "Black Galaxy" or "Absolute Black")
- **Purpose:** `Granite` (stair treads, plinth, sills, kitchen platform).
- **Prompt:** "Seamless orthographic texture of polished Indian black galaxy granite stone slab, deep black with small golden-bronze speckles, flat even lighting, no reflections of objects, no shadows, tileable."
- **Resolution and format:** 2048 × 2048, 1:1, seamless.
- **Scale:** 1 m.
- **Channels:** BaseColor, Roughness 0.1, Normal (very subtle).

## PG_T06 · Teak laminate (doors, cupboards)
- **Purpose:** `Wood` variant (flush doors with teak laminate, which is common in PGs).
- **Prompt:** "Seamless orthographic texture of teak wood veneer laminate sheet for doors, warm medium brown, straight vertical grain, satin finish, flat even lighting, no shadows, tileable vertically and horizontally."
- **Resolution and format:** 2048 × 2048, 1:1, seamless.
- **Scale:** 1 × 2 m (stretch vertically).
- **Channels:** BaseColor, Roughness 0.45, Normal (grain).

## PG_T07 · Terrace brick-bat coba / IPS finish
- **Purpose:** `TerraceFinish`.
- **Prompt:** "Seamless orthographic top-down texture of an Indian flat roof terrace finished with IPS cement topping over brick-bat coba, grey cement surface with faint 1 metre square groove lines, light weathering and dust, flat even lighting, no shadows, no objects, tileable."
- **Resolution and format:** 2048 × 2048, 1:1, seamless.
- **Scale:** 4 m.
- **Channels:** BaseColor, Normal, Roughness 0.9, AO.

## PG_T08 · PG signboard (fictional name)
- **Purpose:** `Signboard` (board 2.6 × 0.6 m on the canopy fascia).
- **Prompt:** "Flat front-on graphic design of a shop signboard for an Indian paying guest accommodation, white bold text 'TRICITY RESIDENCY PG' on a deep red background, second line in smaller yellow text 'Boys & Girls · AC Rooms · Wi-Fi · Meals', simple border, no phone number, no logo of any real brand, no perspective, no shadows."
- **Resolution and format:** 2600 × 600, about 13:3, not seamless.
- **Channels:** BaseColor (optionally Emissive for an LED board).
- **Note:** invented name; no real business is represented.

## PG_T09 · Kota stone floor (budget PG variant, staircase landings)
- **Purpose:** `FloorTile` variant.
- **Prompt:** "Seamless orthographic top-down texture of polished Kota stone flooring slabs from Rajasthan, blue-green grey limestone, 600 by 600 mm slabs with thin joints, natural tonal variation, flat even lighting, no shadows, tileable."
- **Resolution and format:** 2048 × 2048, 1:1, seamless.
- **Scale:** 2.4 m.
- **Channels:** BaseColor, Roughness 0.3, Normal (joints).

## PG_T10 · Rain-streak decal (under chajjas, parapets, AC units)
- **Purpose:** weathering decal on `ExtPaint_*` (deferred decal).
- **Prompt:** "Vertical grime and rain water streak stains running down from a ledge on a white plastered wall, dark grey-brown streaks fading downward, isolated on pure white background, front-on orthographic, no wall texture, no shadows."
- **Resolution and format:** 1024 × 2048, 1:2, not seamless (decal).
- **Channels:** BaseColor and Opacity (from luminance), Roughness.

## PG_T11 · AC drip and damp stain decal
- **Purpose:** wall stains below AC outdoor units and down-pipe shoes.
- **Prompt:** "Damp water stain patch with dark edges and faint algae green tint on an exterior plastered wall, irregular blotch shape, isolated on pure white background, front-on orthographic, no shadows."
- **Resolution and format:** 1024 × 1024, 1:1, not seamless (decal).
- **Channels:** BaseColor and Opacity, Roughness.

## Not requested (existing assets suffice)

Metals, glass, plastics, fabrics, rubber, concrete, pavers and brick (06 §1).
