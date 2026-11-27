# 08 — Roadside Environment Grammar

## Verified today
- 61,468 corridor HISM props from RefKit `chainage_prop_rules` (lateral anchors: median_center, outer_shoulder, footpath_inner, outer_verge, kerb_gutter; spacing, jitter, skip probability). Mix dominated by bollards, generic bushes, low-poly palms/hedges; lamps 1,801; direction signs 1,710; **no** traffic signals, bus shelters, broadleaf avenue trees, utility poles, boundary walls.
- 8,341 wear/drain/dust decals.
- Context buildings = OBB grey/white boxes (M35 builder) → the strongest visual defect beside roads (seen in user screenshots).
- Available but unused on roads: Exchange `exp01_s04_chandigarh_vegetation` (12 silhouette assets: neem, peepal, gulmohar, amaltas, jamun, banyan, ashok avenue, bougainvillea, sector hedge, roadside shrubs, greenbelt cluster, park treeline), `exp01_m06_street_edge` (worn footpath concrete, painted Chandigarh kerb, divider concrete, roadside dirt, utility pole base, drain cover, parking-line decal), `exp01_s03_residential_components` (gates, railings, jaali, water tanks), `exp01_s05_distant_illusions` (skyline cards). Megascans: concrete curbs, traffic cone/barricade/delineator, stop/slow sign.

## Grammar model (per environment_id)
Layers placed by chainage + lateral anchor, deterministic per segment seed:
1. Trees: species mix by road type (V2 avenues: e.g. neem/peepal/gulmohar/amaltas — **to confirm per road from doc 02**), spacing, setback, canopy height; 3D near + silhouette/impostor far.
2. Median planting: hedge/shrub/flower species, trim height, gaps at crossings.
3. Lighting: twin-arm median lamps vs side lamps per class; spacing; mounting height.
4. Traffic control: signals at junction records, signs (direction boards before junctions, regulatory), delineators, crash barriers where required.
5. Furniture: bus shelters at bus-stop segments, benches, bins, bollards (reduce current over-use), drains/grates by gutter spacing.
6. Utilities: poles, transformers, cabinets (sparse, Mohali-heavier than Chandigarh).
7. Frontage: boundary walls, gates, setbacks, building row types (from sector grammar + EXP01 kit), market frontage at V4/V2 frontage.
8. Wear: patches, tyre wear, dust near edges, oil at signals, paint age.

## Asset priority (brief §8)
existing production assets → Exchange 157 assets → Megascans/Fab (licensed) → procedural → new generation only for verified gaps (doc 12).

## Risks
Species/colour claims need photographic verification; silhouette cards are 2D (doc 11 forbids using them as near substitutes); HISM counts grow fast — budget in doc 14.
