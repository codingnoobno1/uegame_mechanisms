# Tricity Phase 3E — Hostable Local Listen Server & NetworkLab (E4)

## 1. Isolated Multiplayer Sandbox: `/Game/Tricity_UT/Simulation/Tricity_NetworkLab`
Built deterministically via [`WorldCompiler/tricity/build_network_lab.py`](file:///D:/uegame/amityhorror/WorldCompiler/tricity/build_network_lab.py) (build log: [`Build_NetworkLab_UE5.log`](file:///D:/uegame/amityhorror/docs/plans/Testing/compile_logs/Phase3E/Build_NetworkLab_UE5.log), exit code `0`, saved asset size `29,800 bytes`):
- **DefaultGameMode:** `/Script/TricityNetwork.TricityMultiplayerGameMode`
- **World Contents:** 200 m × 200 m flat collision-tested ground slab, 120 m paved asphalt road with North/South kerbs, representative Mohali 3-story PG block + target pillar, 2 rotated `APlayerStart` spawns (`PlayerStart_Host_01`, `PlayerStart_Client_02`), existing Chaos `SportsCar_Pawn` (`NL_SportsCar_01`), 4 authoritative `ATricityWorldPickup` actors (`Medkit x2`, `9mm Ammo x24`, `Water Bottle x3`, `Repair Kit x1`), golden-hour Chandigarh lighting (`DirectionalLight`, `SkyAtmosphere`, `SkyLight`, `ExponentialHeightFog`).

## 2. Portable Development Launch Scripts (`Scripts/Network/`)
All scripts resolve the project root dynamically relative to `$PSScriptRoot` and honor `$env:UE_53_ROOT` (no hardcoded user-profile paths):
- [`Scripts/Network/start_listen_host.ps1`](file:///D:/uegame/amityhorror/Scripts/Network/start_listen_host.ps1) — Starts Listen Server (`?listen?Port=7777`) on `Tricity_NetworkLab`.
- [`Scripts/Network/start_client_1.ps1`](file:///D:/uegame/amityhorror/Scripts/Network/start_client_1.ps1) — Connects Client 1 directly to `127.0.0.1:7777` (or LAN host IP).
- [`Scripts/Network/start_client_2.ps1`](file:///D:/uegame/amityhorror/Scripts/Network/start_client_2.ps1) — Connects Client 2 directly to `127.0.0.1:7777`.
- [`Scripts/Network/run_lan_tests.ps1`](file:///D:/uegame/amityhorror/Scripts/Network/run_lan_tests.ps1) — Portable multi-process LAN soak launcher.
- [`Scripts/Network/verify_multiplayer_e2e.ps1`](file:///D:/uegame/amityhorror/Scripts/Network/verify_multiplayer_e2e.ps1) — Full automated 2-player Host + Client + Reconnect E2E verification harness.

## 3. Session Features Verified Without Cloud Credentials
- Host local LAN session (`OnlineSubsystemNull` + `ServerTravel("?listen")`)
- LAN discovery (`FindLANSessions` / Server Browser UI)
- Direct IP join (`127.0.0.1:7777` via Main Menu Join Session or CLI URL)
- Authoritative disconnect save (`Logout()` -> `Saved/TricityPersistence/<PlayerId>.json`)
- Reconnection & restored inventory verified (`Client_Reconnect_And_Restore`: `NetMode=3`, `RestoredInvSlots=7`)
