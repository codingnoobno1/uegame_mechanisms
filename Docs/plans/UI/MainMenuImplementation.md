# Tricity Phase 3E — Main Menu Implementation (E15)

**Implementation:** `STricityMainMenuLayer` in [`TricityUI_MainMenuAndHud.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Private/TricityUI_MainMenuAndHud.cpp), mounted on `ETricityUILayer::PauseMenu`.

## 1. Visual Identity & Layout (Derived from User Reference 1)
- **Backdrop:** Fullscreen 16:9 original Tricity key art from `Content/Tricity_UT/UI/ProductionArt/Artworks/` (`T_ProdArt_01_sector82a_golden_hour_1080p.png` first) with zero menu text or buttons baked into the artwork.
- **Wordmark:** Bold-italic `TRICITY` + slanted tricolor `///` + gold `O P E N  W O R L D  P R O T O T Y P E` subtitle.
- **Left Navigation Rail:** Obsidian translucent slabs with Chandigarh Gold (`#F4B800`) active highlight & `>` chevron, bottom tagline `"Build the city. Explore the tricity."`, bottom-right `ALPHA · PHASE 3E` tag.

## 2. Implemented Functional Screens (11/11)
| Menu Item | Status | Implementation |
|---|---|---|
| **Continue** | Functional | Resumes gameplay or saved profile via `UTricityPersistenceSubsystem` |
| **Story Mode** | Clearly Disabled (`LOCKED`) | Visually muted & disabled until campaign content is authored |
| **Free Roam** | Functional | Launches `Tricity_NetworkLab`, `Tricity_SukhnaLake_Realism`, `Tricity_SukhnaLake_Stab`, `Tricity_VehicleLab` via `UTricityUIManagerSubsystem::BeginAsyncLevelLoad()` |
| **Online** | Functional Diagnostic | Displays real `UTricitySessionSubsystem::GetOnlineBackendDiagnostic()` (`LAN READY | EOS BLOCKED_NEEDS_EPIC_PORTAL_CREDENTIALS`) |
| **Host Session** | Functional | Calls `UTricitySessionSubsystem::HostLANSession()` (`?listen` on UDP `7777`) |
| **Join Session** | Functional | Direct IP input (default `127.0.0.1:7777`) calling `UTricitySessionSubsystem::JoinDirectIP()` |
| **Server Browser** | Functional | Queries `FindLANSessions()` and renders clickable session rows with ping and slots |
| **Load Game** | Functional | Displays `Saved/TricityPersistence/` save directory and resumes saved session |
| **Settings** | Functional | Applies `UTricityGraphicsOrchestratorSubsystem` profiles (`Windows Low/Medium/High/Epic`) preserving `landscape.SupportGPUCulling=0` |
| **Credits** | Functional | Displays Tricity credits and OSM/Overture/Copernicus/UE5.3 attributions |
| **Exit** | Functional | Clean `UKismetSystemLibrary::QuitGame` |
