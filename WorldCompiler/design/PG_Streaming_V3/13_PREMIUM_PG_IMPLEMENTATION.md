# 13 · Premium PG implementation — `LV_PremiumPG_StreamingLab`

Isolated lab (not a production map): WorldFrame coordinates of the pilot PG `ovt_749b7532…`, ~300 × 300 m around it (existing ground
tiles, Roads V2 meshes and existing pilot exteriors — no rebuild of other buildings), RoadLab 128 m grid pair (doc 02), converted to WP.
Premium PG assets in `/Game/Tricity_UT/PG_Premium/` (same footprint, contract v1) — production pilot assets untouched.
| Step | Content | Status |
|---|---|---|
| 1 | exterior A with `wall_ownership: v2` (primer inner faces, split reveals, clear glass) + façade factory (cladding panels, glass balustrades, projections) | wall ownership done (code); façade modules pending |
| 2 | interior structure B (`SM_INTS`) + finishing C (`SM_INTF`: linings, tiles, skirting, false ceilings + coves) | pending |
| 3 | furniture/fixtures D: bedrooms (modern bed, wardrobe, desk, curtains, AC), kitchen, bathroom, washing area | pending |
| 4 | lighting E: per-room profiles + bounded interior PPV | pending |
| 5 | neighbourhood H: boundary wall, slat gate, paving, parking spot for the Chaos vehicle | pending |
| 6 | V3 streamer (policy v1) + window proxies + entrance barrier | code done; compile + placement pending |
| 7 | vehicle PlayerStart via overlap probe (as EOW_Lab, VERIFIED working in Shipping B1) | reuse |
Reference inputs received: `samplepg1.mp4` (analysed, PG_Architecture_V2 doc 01). **Not received:** the premium bathroom, furnished
bedroom, air-conditioned bedroom and modular kitchen photographs named in the plan — design uses the video frames until they are provided.
