# Tricity Phase 3E — Networked Character Simulation (E5)

**Implementation:** [`TricityMultiplayerCharacter.h`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Public/TricityMultiplayerCharacter.h) / [`TricityMultiplayerCharacter.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Private/TricityMultiplayerCharacter.cpp)

## 1. Native Movement Replication (Zero Custom Position REST Hacks)
- Uses Unreal's built-in `UCharacterMovementComponent` (`bReplicates=true`, `SetReplicateMovement(true)`, `NetUpdateFrequency=30.0f`, `MinNetUpdateFrequency=10.0f`, `NetCullDistanceSquared=450m^2`).
- Supports walking (`420 cm/s`), sprinting (`680 cm/s` via `Server_SetSprinting` + `OnRep_Sprinting`), jumping (`JumpZVelocity=520 cm/s`), crouching (`230 cm/s`, `bCanCrouch=true`), orientation-to-movement, client prediction, server correction, and remote proxy exponential smoothing (`ENetworkSmoothingMode::Exponential`).
- Loads existing `/Game/Characters/Mannequins/Meshes/SKM_Manny` cleanly on clients while skipping skeletal visual mesh loading on dedicated servers (`!IsRunningDedicatedServer()`).

## 2. Authoritative Interaction & Respawn
- All world interactions (`ATricityWorldPickup`, `AWheeledVehiclePawn`, `ITricityInteractable`) route through `Server_RequestInteractActor(AActor* TargetActor, bool bPreferPassengerSeat)` with strict server-side range enforcement (`<= 550 cm`). Out-of-range client requests are logged and rejected.
- Elimination (`UTricityHealthComponent::OnEliminated`) safely aborts any active vehicle transition and schedules authoritative server respawn.
