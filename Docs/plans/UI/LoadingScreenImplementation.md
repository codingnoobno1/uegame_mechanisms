# Tricity Phase 3E — Async Loading Screen Implementation (E15)

**Implementation:** `UTricityUIManagerSubsystem::BeginAsyncLevelLoad()` & `BuildLoadingScreenSlateWidget()` in [`TricityUIManagerSubsystem.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityUI/Source/TricityUI/Private/TricityUIManagerSubsystem.cpp)

## 1. UE 5.3.2 Native MoviePlayer Integration
- Uses UE 5.3.2's verified built-in `MoviePlayer` (`FLoadingScreenAttributes`, `GetMoviePlayer()->SetupLoadingScreen(Attrs)`) guarded cleanly behind `#if !UE_SERVER` and `!IsRunningDedicatedServer()`.
- Avoids external binary plugin version drift while delivering non-blocking Slate rendering during map transitions.
- **World Partition Rule Preserved:** Triggered **ONLY** on full map transitions (`BeginAsyncLevelLoad`). Ordinary World Partition cell streaming NEVER triggers a loading screen.

## 2. Visual & Functional Features (Derived from User Reference 3)
- Rotating 16:9 Tricity original artwork (`DiscoverBackdropArtworkPaths()` prioritizes `ProductionArt/Artworks/*_1080p.png` -> `InEngine/*.png` -> fallback concepts).
- Centered `TRICITY/// OPEN WORLD PROTOTYPE` emblem.
- Bottom translucent obsidian slab featuring region name (`LOADING <REGION> · <STATUS>`), `ALPHA 0.3E` version badge, Chandigarh Gold `#F4B800` loading indicator bar, and rotating `(i) Tip:` gameplay guidance.
- Safe dismissal via `bAutoCompleteWhenLoadingCompletes = true` + `NotifySpawnCollisionReady()`.
