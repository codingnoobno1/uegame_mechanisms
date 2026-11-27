# Map — Cross-Tile A* Navigation Service

- Consumes compiled `Content/Tricity_UT/UI/MapTiles/navigation_graph.json` built from real OSM/Compiled_v2 road topology.
- **A* Cost Model:** Supports `ETricityNavMode::Vehicle` (honors `oneway` flags, arterial speed weights, forbids footpaths) and `ETricityNavMode::Walking` (bidirectional sidewalks/footpaths/promenade, avoids highways where blocked).
- **Playable-Region Guard:** Every graph edge carries `playable: bool` computed against compiled region bounds (`mohali_82a_amity`, `chandigarh_sukhna_stab`). Routes **NEVER** enter uncompiled terrain; requests to uncompiled or disconnected regions return `ETricityRouteStatus::UnreachableOrUncompiled` cleanly with clear UI indication.
- **Dynamic Rerouting:** Triggers incremental recalculation when player deviates `> 25 m` from active route polyline.
