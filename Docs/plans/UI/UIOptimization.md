# UI — Performance Optimization & Measurement Protocol

- **Event-Driven Updates Only:** Zero UMG property-binding lambdas polled every frame; subscribe to `TricityCore` event bus delegates.
- **Controlled Update Frequencies:** Speedometer/RPM updates throttled to `15 Hz` (`66 ms`); minimap dynamic actor blip scan `4 Hz`; compass/navigation heading `20 Hz`.
- **Virtualized Lists:** Inventory grids, phone contacts, messages, and map POI search use `SListView` / `STileView` / `UCommonListView` recycling widgets.
- **No Unmeasured Retainer Boxes:** Retainer boxes are disabled by default and enabled only if Slate `stat slate` / Unreal Insights proves a net frame-time win without VRAM overhead.
- **Target Budget:** Ordinary gameplay HUD (`GameplayHUD` + `Minimap` + `InteractionPrompt`) **`<= 1.0 ms`** combined CPU + GPU on RTX 4060 at 1080p, measured via `stat slate` and `stat unit`.
