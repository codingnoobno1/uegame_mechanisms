# UI — Asynchronous Loading Screen Architecture

- **Hard Level Transitions (`OpenLevel`):** Uses Unreal's native `IGameMoviePlayer` (`MoviePlayer` module, or MIT `truong-bui/AsyncLoadingScreen` `ue5.3` plugin) running on the Slate loading thread so rendering stays responsive during synchronous package loads.
- **Seamless Open-World Traversal:** Uses World Partition + `ATricityBuildingInterior` streaming readiness — **NEVER** shows a loading screen when crossing macro-tile boundaries (`MT_*`).
- **Honest Progress Only:** Displays real tracked async load progress (`GetAsyncLoadPercentage` / streaming readiness checks) when available; otherwise displays an indeterminate Tricity spinner (`T_UI_Spinner_Ring.png`). **Fake/invented loading percentages are strictly prohibited.**
- **Safe Initial Spawn Blocking:** Player input and pawn gravity remain locked until `Landscape` + road collision vertical raycast beneath spawn point returns a valid hit.
- **Memory Cleanup:** Loading artwork (`TSoftObjectPtr<UTexture2D>`) is explicitly unloaded immediately after transition fade-out.
