# Tricity Phase 3E — Full-Screen Geographical Map & Shared Minimap (E16)

**Shared Data Core:** [`TricityMapDataSubsystem.h`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityMap/Source/TricityMap/Public/TricityMapDataSubsystem.h) / [`TricityMapDataSubsystem.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityMap/Source/TricityMap/Private/TricityMapDataSubsystem.cpp)  
**Full-Screen Map Widget:** `STricityFullScreenMapLayer` + `STricityGeoMapCanvas` in [`TricityUI_MapAndInventory.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Private/TricityUI_MapAndInventory.cpp)

## 1. Real Geographical Coverage (Zero Imaginary AI Maps, Zero Continuous SceneCapture2D)
- Both the bottom-left HUD minimap and the `[M]` Full-Screen Map consume the **same compiled WorldCompiler dataset** in `Content/Tricity_UT/UI/MapTiles/`:
  - `map_manifest.json` (`tiles_z0/tile_0_0.png`, `tiles_z1/tile_82a.png`, `tiles_z1/tile_sukhna.png`, `tiles_z2/tile_82a_pilot.png`) cached ONCE via `FTricityRuntimeTextureCache`.
  - `playable_bounds.json` (`mohali_82a_amity` & `chandigarh_sukhna_stab`).
  - `navigation_graph.json` (`6,101` road nodes, `13,522` edges, real A* vehicle & walking routing).
  - `pois.json` (`9` real Tricity landmarks: Amity University, Sukhna Lake, Mohali Citi Center, Marbella Grand, Falcon View, Plaksha, ISB Mohali, CP67, Elante).

## 2. Interactive Controls & Corridor Availability Guard
- **Zoom & Pan:** Mouse wheel zoom, `Zoom +` / `Zoom -` buttons, right-click drag pan, quick-jump presets (`Tricity Overview`, `Sector 82A`, `Sukhna Lake`), and `Center Player`.
- **Live Multiplayer Markers:** Local player (`YOU`, gold), authorized remote multiplayer characters (`PLAYER`, green), Chaos vehicles (`VEHICLE`, blue), and POIs (color-coded playable vs locked).
- **Waypoint & Route Guidance:** Left-click inside playable coverage sets custom waypoint & draws golden A* road route polyline. Clicking uncompiled terrain is cleanly rejected.
- **Explicit Corridor Notice:** Prominent top amber banner states: **`AMITY-TO-SUKHNA CORRIDOR UNAVAILABLE: Playable coverage includes Mohali Sector 82A & Chandigarh Sukhna Lake. Corridor routing remains locked until Unreal integration is verified.`**
