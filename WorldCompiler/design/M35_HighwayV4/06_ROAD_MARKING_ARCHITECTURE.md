# 06 — Road Marking Architecture

## Why current markings look poor (VERIFIED)
- v3: one universal rhythm (3.0 m dash / 4.5 m gap, 0.12 m) for every class and speed; no curve/approach rhythm; no yellow; no double lines; no zebra/arrows/channelisation/parking/bus/merge markings; flat ribbons with the generic MI_Env_RoadMarking (no wear, no retro-reflection).
- EXP01 sector roads: hand-placed 0.12 × 3 m dashes and parking ticks only — no edge or stop lines.
- RefKit lab: better (3.5/6.5 × 0.16 m, edge lines) but only on synthetic lab bays.

## Standard basis
IRC:35 (current 2015 edition). **Values must be read from the scanned 2015 PDF before M3.6** (no text layer — OCR or manual). Until then, secondary figures for the 1997 edition (lane line 100 mm, 1.5 m dash / 3.0 m gap, 1.5 m gap on curves/approaches; 2-lane centre line 150 mm yellow 3.0/4.5; edge line continuous ~150 mm) are placeholders and marked UNVERIFIED in the rule tables. Real Chandigarh practice (doc 02 photos) overrides where it visibly differs, recorded per corridor.

## Rule model
Marking rule set = f(road class, speed, lane layout, segment context). Emitted elements:
broken lane line · continuous edge line · centre line (single/double, yellow/white) · no-overtaking solid zones (curves, approaches) · stop line · give-way (roundabout entry) · zebra crossing · directional arrows (count by approach length/speed) · turn-lane markings · channelising hatch/chevrons (median noses, splits) · parking bays (perpendicular/angled/parallel) · bus-stop box · merge/diverge tapers · roundabout circulating/entry/exit markings.
Placement is driven by the **lane graph + junction records** (not by mesh edges): arrows from lane turn permissions, stop lines from junction control, zebra from pedestrian graph crossings.

## Technique comparison (UE 5.3)
| Technique | Z-fight | Draw calls | Texture quality / AA | Distance | Night / wet | Memory | Notes |
|---|---|---|---|---|---|---|---|
| Road-material masks (UV/world texture) | none | 0 extra | limited by mask resolution; aliasing on thin lines at distance | good | shares road shader (wet ok) | low | hard for junction-specific shapes |
| Mesh ribbons (current) | none if offset (+2 cm) | merged per chunk = low | geometric, crisp, mip-free; subpixel shimmer at distance | good with LOD | needs its own material for retro/wet | low | follows camber if swept on surface |
| Deferred decals | none | 1 per decal (expensive in thousands) | high-detail worn paint | fade/cull needed | DBuffer works with wet if material set up | medium | best for small symbols (arrows, wear) |
| Runtime Virtual Texture | none | low (baked into RVT) | high, uniform blending with asphalt | depends on RVT res/streaming | single shader | RVT memory + update cost | strong but adds RVT pipeline complexity |
| **Hybrid (recommended)** | none | low | crisp lines + detailed symbols | good | good | low–medium | — |

**Recommendation:** swept **mesh ribbons** for all linear markings (lane/edge/centre/stop/zebra/hatch — geometry-exact, follow camber and junction boundaries, merged per chunk, no z-fight at +1.5–2 cm), a **dedicated marking master material** (paint with chipping mask, retro-reflective response, wetness from the existing weather MPC), and **deferred decals only for symbols and wear** (arrows, bus/stop text, tyre scuff, paint wear) with distance culling. RVT kept as the evaluated alternative if decal counts or aliasing fail benchmarks.

## Acceptance (feeds doc 16)
No z-fight at 1–500 m · no visible shimmer at 1080p TAA/TSR at 100 km/h · arrows readable at 40 m · night legibility with headlights · wet appearance consistent · draw-call delta ≤ +5 % vs ribbons-only.

## Risks
Ribbon density on long roads (mitigate: merge per chunk, LOD drop of dashes beyond 300 m); decal counts at junction-dense areas; standard values not yet verified.
