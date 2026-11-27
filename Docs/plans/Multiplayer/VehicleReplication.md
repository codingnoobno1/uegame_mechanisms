# Tricity Phase 3E — Networked Chaos Vehicle System (E6)

**Reused Core Plugin:** [`Plugins/TricityVehicleInteraction/`](file:///D:/uegame/amityhorror/Plugins/TricityVehicleInteraction/Source/TricityVehicleInteraction/Public/TricityVehicleInteractionComponent.h)  
**Multiplayer Bridge:** [`TricityNetworkedVehicleComponent.h`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Public/TricityNetworkedVehicleComponent.h) / [`TricityNetworkedVehicleComponent.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Private/TricityNetworkedVehicleComponent.cpp)

## 1. UE 5.3.2 Chaos Compatibility & Single Ownership Model
- Reuses existing `/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn` (`AWheeledVehiclePawn` + UE 5.3.2 `UChaosWheeledVehicleMovementComponent` with `FVehicleReplicatedState` and `ServerUpdateState` — zero UE 5.4+ Modular Vehicles assumptions).
- Reuses `UTricityVehicleInteractionComponent` (`FastArray` seat/door replication, Indian Right-Hand Drive default profile, clearance sweeps, Chaos handbrake/parking) + `UTricityVehicleOccupantComponent` on `ATricityMultiplayerCharacter`.
- Single-player `TricityVehicleEnterExitSubsystem` is disabled in multiplayer runs (`-NoTricityEnterExit`) so there is strictly ONE authoritative seat-ownership path.

## 2. Authoritative Vehicle Rules
- **Driver-Seat Exclusivity:** `ServerRequestDriverEntry()` checks `Interact->GetSeatOccupant(0)`. If occupied by another character, the server explicitly rejects entry with `ETricityVehicleEntryRejectReason::AlreadyOccupied` and replicates `LastVehicleRejectReason` to the requester.
- **Passenger Interface:** `ServerRequestPassengerEntry()` routes to `TryEnterVehicle(Interact, /*bPreferPassenger=*/true)` for seat `1+`.
- **Disconnect-While-Driving Guard:** `ATricityMultiplayerGameMode::Logout()` calls `UTricityNetworkedVehicleComponent::ServerHandleOccupantDisconnected()` which aborts any transition, releases seat `0`, resets Chaos throttle/steer, stops the engine, and engages the park brake.
- **Damage, Repair & Recovery:** `ServerApplyVehicleDamage()`, `ServerRepairVehicle()` (consumes `item.vehicle.repair_kit` from repairer's authoritative inventory), and `ServerRecoverVehicle()` (upright physics reset).
- **Client UI Isolation:** `UTricityUIManagerSubsystem::SetGameplayContext(bDriving, bCameraLab)` ensures `STricityVehicleHudLayer` cannot change ownership and never renders on foot.
