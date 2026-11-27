# 12 · Custom texture generation prompts

Only for gaps that **no existing local asset covers** (`03_`, `11_`). Check this list again after the site survey: survey photos may change colours and patterns, and some gaps may turn out to be covered by Megascans on Fab.

Rules for every prompt:

* **No real logos, brand names, people, readable text or copyrighted designs.** Signboards are produced as **blank panels**. Text is added later from data tables with licensed fonts (`10_`), because AI generators garble Devanagari and Gurmukhi.
* Tileable surfaces: request "seamless, tileable, orthographic top-down (or front-on), even diffuse lighting, no shadows, no perspective". Then derive normal, roughness and AO with a PBR map tool, or a material-generation tool that outputs full PBR sets.
* State the physical size so texel density can be set: Windows ≈ 1,024 px/m near the player, Android 256–512 px/m.
* Record the generator, model version, date and licence terms next to each output. Confirm commercial-use terms before shipping.
* Generated textures are **proposals for unverified designs**. Replace them if the survey shows different real materials.

## T01 Painted cement plaster wall (Indian exterior)

Gap: no plaster facade material exists. Used for cafeteria walls and kiosks.

> Seamless tileable texture, orthographic front view of an exterior cement-plastered wall painted in off-white / light cream emulsion paint, typical of North Indian public buildings. Fine sand-faced plaster grain, subtle trowel marks, faint water-stain streaks and dust accumulation near the bottom, a few hairline cracks, slight sun fading. Even overcast lighting, no shadows, no objects, no text. Physical size 2 m × 2 m, 4096 × 4096 px, photorealistic PBR albedo.

Variants: `B` pale yellow, `C` light terracotta, `D` grey. Same prompt, change the colour phrase.

## T02 Kota stone flooring

Gap: a classic Indian stone floor is missing.

> Seamless tileable top-down texture of polished Kota stone floor tiles, blue-grey to green-grey limestone with subtle natural veining and small mineral spots, 600 × 600 mm square tiles laid in a straight grid with thin 2 mm cement grout joints, light everyday wear and slight polish sheen variation. Even diffuse lighting, no reflections of objects, no shadows, no text. Physical size 2.4 m × 2.4 m (4 × 4 tiles), 4096 × 4096 px, photorealistic albedo.

## T03 Granite counter top (black and tan)

Gap: commercial counters.

> Seamless tileable top-down texture of polished granite slab used for Indian restaurant counter tops. Variant A: Indian black granite (dark, fine speckles). Variant B: tan brown granite (brown and black crystals). Uniform, natural crystal grain, no seams, no reflections, even lighting, no text. Physical size 1 m × 1 m, 2048 × 2048 px.

## T04 White ceramic wall tiles (kitchen and washroom)

> Seamless tileable front-on texture of glossy white ceramic wall tiles, 300 × 450 mm, laid in a straight stacked pattern with light grey grout lines 3 mm wide, slight grout discolouration, very subtle tile-to-tile tone variation. Even lighting, no reflections, no objects, no text. Physical size 1.8 m × 1.8 m, 2048 × 2048 px.

## T05 Painted steel railing (blue-grey enamel, weathered)

Used to retexture the Venice/Megascans railing meshes. Colour is **unverified**, so a survey colour overrides this.

> Seamless tileable texture of enamel-painted mild steel as used on public railings in Indian cities, smooth satin paint with minor chipping at edges revealing rust-brown metal, faint dust, light rust bloom spots, slight brush marks. Front-on, even lighting, no text. Physical size 0.5 m × 0.5 m, 1024 × 1024 px. Provide a grey-scale chipping mask variant.

## T06 Yellow-black kerb paint

> Seamless tileable texture of a concrete road kerb face painted with alternating black and yellow vertical bands, each band 500 mm wide, typical of Indian city kerbs. Weathered paint, scuffs from tyres, concrete showing through worn patches, dust in the texture. Front-on orthographic, even lighting, no text. Physical size 2 m × 0.3 m, 2048 × 512 px.

## T07 Blank Indian civic signboard panel (base, no text)

For S01–S03, S10–S11 (`10_`). Text is added later.

> Front-on orthographic texture of a blank rectangular municipal information signboard, flat painted aluminium panel with a 40 mm darker border, slight sun fading, faint dust and a few small rust spots at the rivet holes, no text, no symbols, no emblem, no logo. Colour variant A: dark green with white border. Variant B: brown with cream border. Variant C: blue with white border. Even lighting. 2048 × 1024 px.

## T08 Blank shop fascia board (backlit, no text)

For S04, S05, S13. Fictional brands are added later.

> Front-on orthographic texture of a blank backlit acrylic shop fascia board in an aluminium frame, as used for small Indian restaurants and kiosks, glossy surface with slight internal light falloff toward the edges, no text, no logo, no image. Colour variants: warm white, red, deep blue. 4096 × 1024 px, plus a separate grey-scale emissive mask.

## T09 Menu board background (no text)

> Front-on texture of a blank restaurant menu board background, matte dark slate-grey panel with a thin wooden frame, subtle chalk-dust smudges, no text, no food images. 2048 × 2048 px.

## T10 Twin waste bins (wet/dry) texture set

Gap: Indian twin-bin model. The mesh is to be modelled (two 60 L bins on a steel post frame).

> Texture atlas for a pair of outdoor public waste bins: one green and one blue moulded plastic body, matte with light scratches, dust and sun fading, mounted on a galvanised steel frame. Include blank rectangular label areas (no text, no symbols). Front-on and side views laid out as a UV-friendly atlas on a neutral grey background, even lighting. 2048 × 2048 px.

## T11 Moulded plastic café chair (white) texture

> Seamless texture of white injection-moulded polypropylene plastic as used for outdoor café chairs in India, slightly glossy, faint scuffs, light grey dirt in fine grooves, minor sun yellowing. Even lighting, no text. 1 m × 1 m, 1024 × 1024 px.

## T12 Stainless-steel kitchen surface (brushed)

> Seamless tileable texture of brushed stainless steel commercial kitchen work surface, fine linear brushing, light smudges and water spots, small scratches. Even lighting, no reflections of objects, no text. 1 m × 1 m, 2048 × 2048 px.

## T13 Pedal-boat hull plastic (fibreglass, faded)

Gap: boats. Colours are **unverified**, so match survey photos (Commons 2012–2016 boat photos show fleets, but colours were not examined).

> Seamless texture of faded fibreglass boat hull gelcoat, slightly chalky from sun exposure, light green-brown waterline staining, small scratches and chips. Colour variant A: white. B: sky blue. C: yellow. Even lighting, no text, no numbers. 1 m × 1 m, 2048 × 2048 px.

## T14 Lake water surface reference normal (calm wind ripples)

Optional: Megascans/water packs may already cover this.

> Seamless tileable top-down height map of a calm freshwater lake surface with small wind ripples and capillary waves, grey-scale, no reflections, no objects, no foam. 8 m × 8 m, 2048 × 2048 px, suitable for normal-map conversion.

## T15 Reed and aquatic grass atlas (North Indian wetland)

Gap: no native reeds. Species are **unverified**, so confirm with the survey.

> Alpha-cut foliage atlas of tall green-brown reed and cattail-like wetland grasses typical of North Indian lake margins, individual blades and seed heads isolated on transparent background, side view, even lighting, multiple height variants (0.5–2 m). 4096 × 4096 px with a separate opacity mask.

## Not generated (deliberately)

* Logos, brand names, menu text, government emblems, Le Corbusier sketches. Legal and accuracy reasons, see `10_`.
* Facade photos of the real Chef Lakeview / Mermaid building. Use survey photos or photogrammetry instead.
* Anything already covered: concrete, asphalt, pavers, marble, wood, sand, gravel, road markings, parking decals, glass, metal sheets (`11_`).
