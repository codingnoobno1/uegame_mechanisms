# Map — Hybrid Offline Raster + Cached Slate Vector Tile Renderer

- **Evaluation Result for UE 5.3.2:**
  - *Second 3D camera (`SceneCapture2D`):* **Rejected** (doubles scene draw calls and shadows).
  - *Pure vector at regional zoom:* Too many segments (`2,382+` arterial ways + `1,370+` buildings) if drawn unculled every frame.
  - **Selected Hybrid Architecture:** Offline pre-rendered `512 × 512` PNG raster base tiles per zoom level (`tiles_z0..z2/`, independently streamed on demand) + lightweight cached Slate vector overlays for dynamic routes, waypoints, player/vehicle blips, and active POI pins!
- Built offline by [`WorldCompiler/tricity/map_tile_builder.py`](file:///D:/uegame/amityhorror/WorldCompiler/tricity/map_tile_builder.py).
