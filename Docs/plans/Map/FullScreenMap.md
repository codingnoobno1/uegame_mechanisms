# Map — Full-Screen Geographical World Map (Milestone C6)

- **Real Data Source:** Generated directly from `WorldCompiler` OSM roads, Overture building footprints, `Compiled_v2` bounds, `corridor_coverage_registry.json`, and `landmark_coordinate_registry.json` — **NEVER AI-generated map images**.
- **Zoom Levels (`Content/Tricity_UT/UI/MapTiles/`):**
  - `Zoom 0` (Regional Tricity): Chandigarh, Mohali, Panchkula, Sukhna Lake, main arterials (`Airport Rd`, `Purv Marg`, `Chandi Path`, `Sarovar Path`), major landmarks, shaded uncompiled/unavailable boundary overlay.
  - `Zoom 1` (Neighbourhood): Local streets, building footprints, PGs, shops, parks, construction zones, accessible interiors.
  - `Zoom 2` (Street): Detailed road widths, player & vehicle live blips, entrances, custom waypoints, active A* route polyline.
- **Controls:** Smooth pan, wheel/pinch/shoulder zoom, North-Up vs rotate toggle, player centering (`Space`), category filters (`PG`, `Shop`, `Landmark`, `Vehicle`, `Mission`), POI search, click-to-set waypoint.
