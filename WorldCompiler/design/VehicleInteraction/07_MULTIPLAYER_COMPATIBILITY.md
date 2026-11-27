# 07 — Multiplayer Compatibility (`TricityNetworking` Integration)

This specification aligns `UTricityVehicleInteractionComponent` with Antigravity's isolated `TricityNetworking` plugin (`D:\uegame\amityhorror-mp-worktree\Plugins\TricityNetworking\`, branch `feature/multiplayer-foundation`, **VERIFIED** read-only in this session). Zero files in the multiplayer worktree were modified.

---

## 1. Existing `TricityNetworking` Contracts Inspected — **VERIFIED**

| Existing Class / File | Verified Capabilities Already Built | How Vehicle Interaction Plugs In |
|---|---|---|
| `ITricityInteractableInterface` (`Public/Interaction/TricityInteractableInterface.h`) | `GetMaxInteractionDistance()`, `GetInteractionCooldown()`, `GetRequiredInventoryItemId()`, `GetInteractionPrompt(APawn*)`, `CanAcceptInteraction(AController*, APawn*)`, `ExecuteServerInteraction(AController*, APawn*)` | `UTricityVehicleInteractionComponent` / Vehicle Pawn implements `ITricityInteractableInterface` directly — zero changes to `ATricityPlayerController::ServerRequestInteract`! |
| `UTricityInteractionComponent` (`Public/Interaction/TricityInteractionComponent.h`) | Attached to `ATricityPlayerController`; enforces authority, liveness, streaming readiness, distance validation, cooldowns, and atomic race-condition locks (`GlobalActiveInteractionLocks`) | Guarantees **two players pressing `E` at the same car door on the same tick cannot both claim Seat 0!** |
| `ATricityVehicleBase` & `FTricityVehicleSeat` (`Public/Interaction/TricityVehicleBase.h/.cpp`) | Replicated `TArray<FTricityVehicleSeat> Seats` (`OccupantPawn`, `OccupantPlayerId`), `NetPriority = 4.0f`, `NetUpdateFrequency = 30.0f`, `MinNetUpdateFrequency = 5.0f`, `NetCullDistanceSquared = (200 m)^2`, India RHD default offsets (`Driver Y=+45`, `Passenger Y=-45`) | Prototype `ATricityVehicleBase` (cube chassis + instant attach) upgrades cleanly to `AWheeledVehiclePawn` + `UTricityVehicleInteractionComponent` keeping the exact same replication priority and RHD layout! |
| `ATricityPlayerController` (`Public/Core/TricityPlayerController.h`) | `ServerRequestInteract(AActor*)` (Reliable, WithValidation), `ClientReceiveInteractionResult(...)`, `StreamingSourceComponent` (`UWorldPartitionStreamingSourceComponent`) | Drives interaction requests and maintains World Partition cell streaming around moving vehicles! |
| `ATricityCharacter` (`Public/Core/TricityCharacter.h`) | `UTricityCharacterMovementComponent` (client correction telemetry), `bMovementLockedForStreaming`, `HandleAliveStateChanged(bool)` | Binds `HandleAliveStateChanged(false)` -> auto-ejects/ragdolls dead occupant out of seat on server! |

---

## 2. Server-Authoritative Replicated Seat & Door Model

### 2.1 Upgraded Replicated Structs (Delta-Compressed via `FFastArraySerializer`)
Instead of replicating raw transforms or firing unreliable multicast RPCs for every bone frame, replicate only **compact authoritative state**:

```cpp
UENUM(BlueprintType)
enum class ETricitySeatPhase : uint8
{
    Empty,
    ReservedApproaching,
    Entering,
    Seated,
    Shuffling,
    Exiting
};

UENUM(BlueprintType)
enum class ETricityDoorState : uint8
{
    Closed,
    Opening,
    Open,
    Closing,
    Detached // future crash damage
};

USTRUCT()
struct FTricityVehicleSeatRepItem : public FFastArraySerializerItem
{
    GENERATED_BODY()

    UPROPERTY() uint8 SeatIndex = 0;
    UPROPERTY() TObjectPtr<ACharacter> Occupant = nullptr;
    UPROPERTY() FString OccupantPlayerId;
    UPROPERTY() ETricitySeatPhase Phase = ETricitySeatPhase::Empty;
    UPROPERTY() float ServerPhaseStartTime = 0.0f; // allows late-joiners to compute elapsed montage offset!
    UPROPERTY() uint8 MontageVariantIndex = 0;      // 0=normal, 1=mirrored, 2=shuffle
};

USTRUCT()
struct FTricityDoorRepItem : public FFastArraySerializerItem
{
    GENERATED_BODY()

    UPROPERTY() uint8 DoorIndex = 0;
    UPROPERTY() ETricityDoorState State = ETricityDoorState::Closed;
    UPROPERTY() uint8 ClampedMaxAngleByte = 65; // quantized 0..90 deg from blocked-door sweep
};
```

### 2.2 Authority & RPC Flow (Zero Client Trust)
1. **Entry Request:**
   - Client presses `E` -> `ATricityPlayerController::ServerRequestInteract(VehicleActor)` (existing Reliable RPC).
   - Server `UTricityInteractionComponent::ServerValidateAndExecute` checks: alive, streaming ready, distance `<= MaxInteractDistanceCm + LatencyMargin`, cooldown, and `GlobalActiveInteractionLocks`.
   - Server `UTricityVehicleInteractionComponent::ServerTryReserveSeat(Controller, Character, PreferredSeat)`:
     - Validates vehicle speed `<= MaxEntrySpeedCmPerSec`, door clearance sweep, and unoccupied seat.
     - Atomically writes `Seats[Idx].Occupant = Character`, `Seats[Idx].Phase = ReservedApproaching`, `ServerPhaseStartTime = GameState->GetServerWorldTimeSeconds()`.
     - Marks `FastArray` dirty -> `OnRep_Seats` fires on owning client and all simulated proxies!
2. **Montage & Door Sync (No Extra Multicast Spam):**
   - When `Seats[Idx].Phase` transitions to `Entering` or `Exiting`, `OnRep_Seats` triggers the matching montage locally on **Server, Owning Client, and Simulated Proxies** (seeking to `Elapsed = ServerWorldTime - ServerPhaseStartTime` if `Elapsed > 0.1f`!).
   - Door angle interpolation (`0° <-> ClampedMaxAngleDeg`) runs locally from `Doors[D].State` + `OpenSwingCurve` / `CloseSwingCurve` — **0 bytes/sec of continuous door-angle traffic!**
3. **Steering Wheel Angle Replication:**
   - Already replicated implicitly for the driver via Chaos Vehicle's `ReplicatedState.SteeringInput` (`UChaosVehicleMovementComponent`)!
   - Simulated proxies read `VMC->GetSteeringInput()` (or a 1-byte quantized `int8 ReplicatedSteeringByte` on `UTricityVehicleInteractionComponent` updated at `10 Hz` when changed) to drive both `steering_wheel` bone rotation AND the driver's two-hand Steering IK smoothly on every remote client!

---

## 3. Driver Possession vs Passenger Attachment in Multiplayer

| Role | `AController::Possess` Target | `bReplicateMovement` on Character | Movement Mode | Who Owns Vehicle NetConnection? |
|---|---|---|---|---|
| **Driver (`Seat 0`)** | **Vehicle Pawn** (`PC->Possess(Vehicle)` on Server at `Notify_SeatAttach`) | `false` while attached to `Seat_<ID>` (vehicle replicates the whole assembly!) | `MOVE_None` | Driver's `APlayerController` (`Vehicle->SetOwner(DriverPC)`) |
| **Passengers (`Seats 1..3`)** | **Own `ACharacter`** (stays possessed!) | `false` while attached to `Seat_<ID>` (attachment replication keeps them locked cleanly with zero rubber-banding!) | `MOVE_None` | Driver's `APlayerController` (or Server if no driver) |

### Why Disabling Character Movement Replication While Seated Is Essential
In Unreal Engine, if a seated `ACharacter` attached to a moving `AWheeledVehiclePawn` leaves `bReplicateMovement = true` and `MOVE_Walking`, `UCharacterMovementComponent` fights the parent Chaos vehicle's physics transform every tick — causing severe **seat jitter / character trailing 50 cm behind the car** at 80 km/h under 100 ms latency!
- Setting `Character->SetReplicateMovement(false)` and `CharMove->SetMovementMode(MOVE_None)` upon attachment to `Seat_<ID>`, then restoring `SetReplicateMovement(true)` and `MOVE_Walking` on detach, guarantees **rock-solid 0-jitter seated visuals** even at 120 km/h and 200 ms RTT!

---

## 4. Late-Joiner & Disconnect State Restoration

### 4.1 Late Joiners & World Partition Relevancy Entry
When a new client connects or drives within the `200 m` vehicle `NetCullDistance`:
- `Seats[]` and `Doors[]` replicate via `FFastArraySerializer::PostReplicatedAdd`:
  - If `Seat.Phase == Seated`: immediately attach `Seat.Occupant` to `Seat_<ID>`, disable capsule collision & movement, snap AnimInstance into `SeatedIdleAnim` + Steering IK (**do NOT replay the entry montage!**).
  - If `Seat.Phase == Entering` or `Exiting`: compute `Elapsed = ServerTime - ServerPhaseStartTime`; if `< MontageLength - 0.15s`, start montage seeked to `Elapsed`; otherwise snap directly to end state.
  - If `Door.State == Open`: snap door hinge bone to `ClampedMaxAngleDeg` immediately.

### 4.2 Graceful Disconnect, Death & World Partition Streaming
- **Driver Disconnects Mid-Drive:** `ATricityGameMode::Logout` calls `VehicleIntComp->ServerHandleOccupantDisconnected(Controller)` -> zeroes throttle/steering, engages `SetParked(true)` (or gentle deceleration braking so passengers aren't thrown off a cliff!), clears Seat 0, saves last known vehicle/player state via `ITricityPersistenceInterface`, and allows a co-op passenger to shuffle into the Driver seat!
- **Occupant Dies Inside Vehicle:** Bound to `ATricityPlayerState::OnAliveStateChanged(false)` -> server sets phase to `Empty`, either plays slumped-in-seat death pose or ejects ragdoll outside the door cleanly.
- **World Partition Cell Streaming:** Because `ATricityPlayerController` owns a `UWorldPartitionStreamingSourceComponent`, driving at 100 km/h automatically streams Sector 82A/Mohali/Chandigarh cells ahead of the vehicle (`UTricityWorldPartitionBridge`); if a cell is not ready, `ServerSetMovementLockedForStreaming` gently limits vehicle throttle rather than falling through unloaded road tiles!

---

## 5. Cross-Platform & Android Mobile Network Budgets

| Metric | Target Budget (Per Vehicle, 8-Player Session) | Enforcement |
|---|---|---|
| Seat & Door State Bandwidth | **< 200 B/sec** idle; **< 1.2 KB/sec** during enter/exit burst | `FFastArraySerializer` delta replication + zero per-frame door RPCs |
| Vehicle `NetUpdateFrequency` | `30 Hz` when driven (desktop), `15–20 Hz` on Android / distant (`> 80 m`), `2 Hz` dormant when parked & empty | Dynamic update rate via `UTricityInterestManagerSubsystem` |
| Remote Proxy IK Cutoff | Steering/Handle Control Rig active `< 35 m`; static seated pose `35–100 m`; culled `> 100 m` | `USkeletalMeshComponent::VisibilityBasedAnimTickOption` + distance gate |
| High Latency (`150–250 ms` RTT, `5%` loss) | Client predicts local `ApproachingDoor` UI feedback; server confirms seat lock within 1 RTT before opening door; watchdog timeout `5.5 s` handles dropped notifies | No client-side authoritative possession; server reconciles cleanly |
