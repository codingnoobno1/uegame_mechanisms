# Tricity Phase 3E — Authoritative Server Architecture (E3)

**Primary Module:** [`Staging/Phase3C_Plugins/TricityNetwork/`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/TricityNetwork.uplugin) (installed into `Plugins/TricityNetwork/` upon compilation)

## 1. Responsibility Separation
| Layer | Authoritative Owner | Implementation |
|---|---|---|
| Active World Simulation & Physics | Unreal Server (`NM_ListenServer` / `NM_DedicatedServer`) | Native `UCharacterMovementComponent` + UE 5.3.2 Chaos Vehicles + `ATricityMultiplayerGameMode` |
| Client Prediction & Smoothing | Owning Client + Simulated Proxies | Native `UCharacterMovementComponent` (`ENetworkSmoothingMode::Exponential`) + Chaos `FVehicleReplicatedState` |
| Gameplay Rules Kernel | Shared Pure C++17 (Server-Enforced) | [`TricityDomainKernel.h`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityCore/Source/TricityCore/Public/TricityDomainKernel.h) (`4/4` standalone tests passing) |
| Replicated Presentation | Server -> Relevant Clients | `ATricityMultiplayerGameState`, `ATricityMultiplayerPlayerState`, `FTricityVisibleEquipmentSummary`, `UTricityEquipmentManagerComponent` |
| Local UI & Input | Owning Client Only (`#if !UE_SERVER`) | `UTricityUIManagerSubsystem` + `UTricityProductionUIHostSubsystem` (7 independent Slate layers) |
| Persistent Snapshots | Unreal Server -> Local JSON/`USaveGame` + Optional Go Gateway | `UTricityPersistenceSubsystem` -> `Saved/TricityPersistence/<PlayerId>.json` & `PUT /v1/players/{id}/snapshot` |

## 2. Core Class Architecture
- **`UTricityGameInstance`** + **`UTricitySessionSubsystem`** + **`UTricityPersistenceSubsystem`** (`UGameInstanceSubsystem`s so they attach seamlessly on both `UTricityGameInstance` and legacy maps).
- **`ATricityMultiplayerGameMode`**: Authoritative `APlayerStart` rotation, persistent `TricityPlayerId` assignment, automatic vehicle component binding, disconnect-while-driving handbrake/seat release, and reconnect inventory restore.
- **`ATricityMultiplayerGameState`**: Replicates session metadata, player count, server tick Hz, server frame time ms, and active replicated actor count.
- **`ATricityMultiplayerPlayerState`**: Replicates `TricityPlayerId`, `DisplayHandle`, level, INR currency, reputation, driving status, equipped weapon label, and health.
- **`ATricityMultiplayerPlayerController`**: Input routing, server interaction/weapon/transfer RPC dispatch, local UI layer focus management, and automated telemetry export (`TricityDumpTelemetry`).
- **`ATricityMultiplayerCharacter`**: Native `ACharacter` combining `UTricityVehicleOccupantComponent`, `UTricityInventoryComponent`, `UTricityEquipmentManagerComponent`, and `UTricityHealthComponent`.
