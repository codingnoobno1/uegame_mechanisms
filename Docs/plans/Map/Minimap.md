# Map — Unified Minimap Consuming Shared Map Service

- Shares a single process-wide `UTricityMapDataSubsystem` instance with `FullScreenMap` — opening or closing the full-screen map creates **zero duplicate road/building buffers or textures**.
- Zero `SceneCapture2D` overhead: renders nearby roads, active A* route, player heading, vehicle blip, POIs, and current sector title directly in Slate 2D (`<= 0.25 ms` CPU).
