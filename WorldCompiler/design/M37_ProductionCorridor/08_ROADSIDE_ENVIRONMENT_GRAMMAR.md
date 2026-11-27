# 08 — Roadside environment grammar (median, verge, furniture)

All elements are generated from the V4 roadside anchors (`roadside.json`), the median centreline/width stored in the V4 chunks, and the M3.7 vegetation profile. Nothing is hand-placed.

## Environment bands (measured from the paved envelope; `vegetation_profile.environment_bands_m`)
0–15 m infrastructure (road, kerbs, footpath, verge, lamps, avenue trees) · 15–40 m detailed grass/vegetation · 40–100 m detailed building exteriors + mid-tier tussocks/shrubs · 100–300 m simplified (grove trees, buildings with cull) · 300–1,000 m distant · > 1 km skyline (not generated in M3.7).

## Median (V4 median soil, 3.8–4.4 m between the median kerbs)
| Element | Rule (profile `median`) |
|---|---|
| Trimmed hedge | continuous along the median centreline: box **core** pieces (2 m, 0.95 × 0.78 m, foliage-tinted material — no see-through gaps) wrapped by two staggered rows of real-foliage **shell** instances (STF bush, every 0.55 m, flattened Z 0.62–0.72, random yaw) → trimmed-hedge silhouette with leafy surface |
| Gaps | ±1.2 m around every median lamp base; no hedge where median width < hedge width + 0.6 m |
| Junction sightlines | hedge stops 12 m before each window end (junction approach) |
| Median openings | none exist inside the V4 windows (junction-free by construction); kept legacy junctions keep their v3 medians |
| Flowering groups | 2 shrubs every 36 m (phase 7 m), set into the hedge top (STF nettle yellow-flowering stand-in) |
| Ground cover | maintained grass + clover + occasional weeds on both sides of the hedge, kept ≥ hedge half-width + 0.12 m from the centreline and ≥ 0.1–0.2 m from the median kerbs |
| Lamps | V4 anchors every 33 m (phase 10 m), twin-arm mesh, 2 shadowless spots per lamp + emissive head cards (night factor from MPC time of day) |
| Visibility / collision envelopes | hedge ≤ 0.85 m (below driver eye ~1.2 m), entirely inside the median kerbs (validated: 0 hedge instances within 0.3 m of any paving); no collision on planting; the V4 median kerb collision is unchanged |
Spacing variation comes from the hashed jitter, stagger and per-instance scale/yaw; groupings from the flowering cadence. Slice: 190 m of core hedge, 761 shell instances, 10 flowering; corridor: 676 m, 2,677, see 15.

## Verge and roadside
Avenue trees on the V4 verge anchors (9 m, jitter ±1 m, 8 % skip), 8–11 m, ≥ 1.2 m from the footpath edge; maintained grass 0–3 m; unmaintained grass, weeds, wildflowers, tussocks, shrubs and groves by band (04/05). Drain grates on the V4 gutter anchors (every 15 m).

## Street furniture (existing assets, rule-placed)
| Item | Asset | Rule | Scale | Collision |
|---|---|---|---|---|
| Median streetlight | SukhnaRealism TwinArmLamp (10.6 m) | median centre, 33 m | 1.05 Z | yes (HISM BlockAll) |
| Lamp heads (night) | engine cube + `MI_M37_LampHead` emissive | 2 per lamp at the arm ends | 0.55 × 0.22 × 0.04 m | none |
| Drain grate | SukhnaRealism DrainGrate | gutter centre, 15 m | 1.0 | none |
| Kept legacy props (signals, bollards, signs, lamps at junctions) | RefKit/legacy meshes | outside V4 windows + 9 m, foliage props dropped (the M3.7 grammar owns vegetation) | as compiled | as compiled |
Not generated (no verified data or no suitable asset): bus stops, utility boxes, boundary railings, benches, footpath paving variants, access points/driveways, signage beyond the legacy set. Nothing is placed in lanes or on footpaths (lamps sit in the median soil, grates in the gutter channel).
