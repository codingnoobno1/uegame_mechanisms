# M3.6 Geography record: Purv Marg pilot (PURV_MARG_PILOT_A)

| Item | Value | Confidence |
|---|---|---|
| Road | Purv Marg (V2), Chandigarh, divided, one OSM way chain per carriageway | A (OSM) |
| OSM snapshot | Overpass fetch 2026-11-25T16:56:09Z, ODbL | A |
| Carriageway A (NE-bound) | ways 1214989895, 1215608319, 129441957, 576152301, 1215011328, 1215033748, 1214989894; `highway=trunk`, `lanes=2` | A |
| Carriageway B (SW-bound) | ways 1215094081, 575483944, 1215040819, 1215040818, 1215033749, 576150984; `highway=trunk`, `lanes=2` | A |
| Window | centre (4360.17, 6642.76) local m, 220 m per carriageway (A 220.000 m, B 219.998 m) | A |
| Global chainage | A starts at s0 = 2139.874 m, B at s0 = 183.155 m (chainage measured along the whole OSM chain, so dash phase and UVs are reproducible) | A |
| Junctions in window | none (checked: no OSM node of degree ≥ 3 inside the window) | A |
| Alignment | max lateral shift between OSM polyline and smoothed v4 reference line: A 0.003 m, B 0.028 m | A |
| Elevation | 110/110 stations per carriageway from v3 collision asphalt (same Z the existing corridor drives on); z 27.8–29.7 m | B (v3 DEM-derived) |
| Median width | 3.8–4.4 m measured between the two OSM centrelines minus the paved widths | B (OSM geometry) |
| Lane width / paved width | 3.5 m × 2 + 0.3 m marginal strip = 7.3 m (CHD_V2_BOULEVARD profile) | C (profile default, not surveyed) |
| Cross-fall | 2.5 % unidirectional to the outer edge (IRC:86 urban bituminous range) | C |
| Kerb paint | black-white 500 mm on the median kerb (UTTIPEC practice); press reports yellow-black at rotaries | C |
| Marking section | carriageway B: last 120 m set to the LM12 warning pattern, approaching the real crossing behind the window (IRC:35 Table 4.1, 120 m for ≤ 50 km/h) | C (speed not surveyed) |
| World frame | EPSG:32643, origin Amity 82A (`config/tricity_regions.json`); Unreal X = east, Y = −north, 1 m = 100 uu | A |

Second segment (reusability proof): Himalaya Marg, window centre (298.1, 7634.2), 200 m, junction-free one-way pair, same profile; Z from the terrain DEM because it lies outside v3 collision coverage.
