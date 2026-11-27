# Tricity Phase 3E — Runtime Verification & Multiplayer Benchmarks (E18)

All results below are **actual executed measurements** captured on `2026-11-25/26` on the target Windows workstation (`15.8 GB` RAM, UE `5.3.2`, MSVC `14.36.32532` + Win10 SDK `10.0.26100.0`). **No 100-player capacity is extrapolated from 2-player tests.**

## 1. Native UBT / UHT Compilation Logs (`9 / 9` Plugins Passing)
| Incremental Batch | Plugins | Result | Archived Log |
|---|---|---|---|
| Batch 1 | `TricityCore`, `TricityRendering`, `TricityUI` | **PASS** (0 errors) | [`Batch1_CoreRenderingUI_UBT.log`](file:///D:/uegame/amityhorror/docs/plans/Testing/compile_logs/Phase3E/Batch1_CoreRenderingUI_UBT.log) |
| Batch 2 | `TricityMap`, `TricityAudio`, `TricityPhone` | **PASS** (0 errors) | [`Batch2_MapAudioPhone_UBT.log`](file:///D:/uegame/amityhorror/docs/plans/Testing/compile_logs/Phase3E/Batch2_MapAudioPhone_UBT.log) |
| Batch 3 | `TricityInventory`, `TricityWeapons` | **PASS** (0 errors) | [`Batch3_InvWeapons_UBT.log`](file:///D:/uegame/amityhorror/docs/plans/Testing/compile_logs/Phase3E/Batch3_InvWeapons_UBT.log) |
| Batch 4 | `TricityNetwork` + `amityhorror` | **PASS** (0 errors) | [`Batch4_TricityNetwork_UBT.log`](file:///D:/uegame/amityhorror/docs/plans/Testing/compile_logs/Phase3E/Batch4_TricityNetwork_UBT.log) |

## 2. Test Suites Executed (`11 / 11` Passing)
- **Standalone C++17 Domain Kernel (`tricity_domain_tests.exe`):** **`4 / 4` PASS** (`InventoryAcceptanceC74`, `WeaponAuthorityC8`, `AdaptiveQualityHysteresisC23`, `CallLifecycleAndHandoffC13`).
- **Native UE 5.3.2 Automation Tests (`UE5_AutomationTests_Tricity_Full.log`, exit code `0`):** **`7 / 7` PASS**:
  1. `Tricity.Inventory.AuthorityAndAntiDupe` — **Success**
  2. `Tricity.Map.RealTileGraphAndCorridorGuard` — **Success** (verified 6,101-node graph, connected Sector 82A route, and Amity→Sukhna `DisconnectedRegions`)
  3. `Tricity.Phone.CallLifecycleAndHandoffRollback` — **Success**
  4. `Tricity.VehicleInteraction.SeatProfileRHDAndLHD` — **Success**
  5. `Tricity.VehicleInteraction.SeatRaceAndSpeedGate` — **Success**
  6. `Tricity.VehicleInteraction.StateMachineEntryDriveExit` — **Success**
  7. `Tricity.Weapons.AuthorityAmmoAndDamage` — **Success**

## 3. Live 2-Player LAN Listen Server + Separate Client E2E Verification (`16 / 16` Steps PASS)
Two separate `UnrealEditor.exe -game` processes communicating over real UDP `127.0.0.1:7777` (`1280×720` windowed; hardware RAM `15.8 GB` limits concurrent real client instances on a single workstation to 2–3 simultaneous editors):

### 3A. Baseline LAN Profile (`Net PktLag=0, PktLoss=0`) — [`LAN_Baseline`](file:///D:/uegame/amityhorror/Saved/TricityNetTelemetry/LAN_Baseline/host_verification_report.json)
- **Host (`ListenServer`, `plr_host_01`):** `10 / 10` PASS — `58.26 FPS` avg, `17.16 ms` avg frame, `P95 = 16.67 ms`, `P99 = 16.69 ms`, Server Tick `60.0 Hz`, `RAM = 1,854 MB`, `ConnectedPlayers = 2`, `ClientConnections = 1`, `ReplicatedActors = 14`.
  - Verified: Main Menu (`0` legacy HUD overlap), Listen Server active, 2 players in same world, pickup + `Vektor P9` equip/fire/reload (`ReserveAmmo 53->52`), Inventory UI & peer transfer, Full-Screen Map (real tiles), Phone overlay, Multiplayer Roster (both players live), Chaos `SportsCar_Pawn` driver entry (`Entered=1`), Vehicle Possession + Vehicle HUD (`VehicleHUD=1, PossessedCar=1`).
- **Client (`NM_Client`, `plr_tricity_02`):** `5 / 5` PASS — `56.77 FPS` avg, `17.62 ms` avg frame, `P95 = 16.67 ms`, `P99 = 16.68 ms`, `Ping = 15.0 ms`, `RAM = 1,843 MB`.
  - Verified: Joined & observing both characters (`VisibleChars=2`), independent movement + `Tactical Machete` equip/swing, **Driver-Seat Exclusivity Enforced (`StillOnFoot=1, LastRejectReason=3 [AlreadyOccupied]`)** confirmed in server log (`Vehicle veh_sports_01 REJECTED driver entry for TricityMultiplayerCharacter_1: seat 0 occupied by TricityMultiplayerCharacter_0`), Full-Screen Map opened, clean disconnect + save (`Saved/TricityPersistence/plr_tricity_02.json`).
- **Client Reconnect Pass (`ClientReconnect`):** `1 / 1` PASS — `50.08 FPS` avg, `NetMode=3`, `HasChar=1`, `RestoredInvSlots=7`.

### 3B. Simulated Latency & Packet-Loss Profile (`Net PktLag=60 ms, Net PktLoss=3%`) — [`LAN_Lag60ms_Loss3pct`](file:///D:/uegame/amityhorror/Saved/TricityNetTelemetry/LAN_Lag60ms_Loss3pct/client_telemetry.json)
- **Measured Client RTT:** `147.96 ms` (reflecting `60 ms` simulated one-way + stack/frame tick under `3%` UDP loss).
- **Stability:** Host `58.64 FPS` (`P95 = 16.67 ms`, `P99 = 16.69 ms`), Client `56.99 FPS` (`P95 = 16.67 ms`, `P99 = 16.68 ms`), zero disconnects, authoritative pickup/reload/map/reconnect all completed cleanly.

## 4. Real Bugs Discovered & Resolved During Testing
1. **Staged `TricityMapDataSubsystem.cpp`:** Missing `#include "Algo/Reverse.h"` — fixed before UBT compile.
2. **Staged `TricityWeapons`:** `TryReloadFromInventory` computed `Consumed` without deducting reserve ammo from `UTricityInventoryComponent`, and had zero replication/RPCs — upgraded to full server authority & verified live (`53 -> 52`).
3. **Character-vs-Chaos Vehicle Entry Kick:** `UCharacterMovementComponent` default `bEnablePhysicsInteraction = true` + `ECC_Vehicle = ECR_Block` caused `TickApproachingDoor`'s non-swept move to impart `> 180 cm/s` physics impulse into stationary `SportsCar_Pawn`, aborting entry on frame 19 — fixed cleanly in `ATricityMultiplayerCharacter` and `UTricityNetworkedVehicleComponent` (restored `ECR_Block` on exit).
4. **Go Gateway Syntax Error:** Unescaped literal newline inside SSE string in `Servers/TricityGateway/cmd/server/main.go` lines 239–241 — fixed.

## 5. Known Blockers (Reported Honestly)
- **Dedicated Server Packaging (Stage 4/5):** Blocked because installed Launcher UE 5.3.2 has `HAS_PREBUILT_SERVER=False` (`UnrealServer.target` absent) and workstation has `15.8 GB` RAM / `88.7 GB` free on `D:`. Target rules, server-safe plugin gating, cook profile, and scripts are prepared in `Source/amityhorrorServer.Target.cs` and `Servers/TricitySimulation/`.
- **Epic Online Services Cloud Login/Relay (Stage 3):** Blocked pending authorized Epic Developer Portal `ProductId`, `SandboxId`, `DeploymentId`, and `ClientCredentials`. Code & template ready in `TricitySessionSubsystem` and `Config/EOS/DefaultEngine_EOS_DevTemplate.ini`.
- **Go Gateway Execution (`go build` / `go test`):** **UNEXECUTED** because `go` and `docker` are not installed on this workstation (not installed without user approval).
- **4+ / 8+ / 16+ Real Simultaneous Clients:** Workstation has `15.8 GB` RAM (each full `UnrealEditor -game` consumes `~1.8 GB`); 2 simultaneous real clients + reconnect verified cleanly within memory headroom.
