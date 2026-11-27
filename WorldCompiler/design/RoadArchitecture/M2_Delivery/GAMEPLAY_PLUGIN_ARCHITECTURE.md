# Consolidated Gameplay Plugin Architecture (Tracks B, C & D)

**Project:** Tricity (`D:/uegame/amityhorror`)  
**Engine Target:** Unreal Engine **5.3.2** (Locked)  
**Architectural Principle:** **Extend existing compiled plugins rather than fragmenting into redundant modules.** Tricity already ships **10 compiled runtime C++ plugins** under `Plugins/Tricity*`; we retain all 10, keep `Source/amityhorror/` protected for legacy Amity/Lab systems, and propose **at most two clean additive runtime plugins** across future milestones (`TricityAnimation` in G1, `TricityMissions` in G5+).

---

## 1. Existing Compiled Plugins vs. Planned Extensions

| Plugin (`Plugins/`) | Current Status | Existing Verified Classes | Planned Extension (Post-Approval G1–G5) |
|---|---|---|---|
| **`TricityCore`** | **Compiled** | `TricityDomainKernel.h` (pure C++17), `UTricityEventBusSubsystem`, `ITricityInteractable`, `UTricitySaveGame`, `TricityCoreTypes.h` | Add shared GameplayTags (`Tricity.Equip.State.*`, `Tricity.State.Vehicle.*`), `ITricityStreamingVehicleTelemetry` read-only interface, and mission event topic structs |
| **`TricityVehicleInteraction`** | **Compiled** | `UTricityVehicleInteractionComponent` (FastArray seats/doors + sweeps), `UTricityVehicleOccupantComponent` (13-state FSM + IK + Warp), `UTricityVehicleSeatProfile` (RHD default), `UTricityVehicleAnimInstance`, `URootMotionModifier_TricityVehicleWarp`, 5 AnimNotifies | Add `ATricityVehicleBase`, `UTricityVehicleDefinition` (8 categories), `UTricityVehicleCameraComponent`, Foot/Pedal IK transforms, longitudinal lean, vehicle lights/indicators |
| **`TricityInventory`** | **Compiled** | `UTricityItemDefinition` + `UTricityItemFragment`, `UTricityInventoryComponent` (`FFastArraySerializer` `COND_OwnerOnly` + `FTricityVisibleEquipmentSummary` `COND_None`), `ATricityWorldPickup` | Add PlayerState persistence bridge (`ExportSaveData`/`ImportSaveData` synced on `ATricityMultiplayerPlayerState` so respawn never loses inventory) |
| **`TricityWeapons`** | **Compiled** | `UTricityWeaponDefinition`, `UTricityEquipmentManagerComponent` (Server RPCs + Multicast cues), `UTricityHealthComponent` | Add `ATricityWeaponBase` (skeletal mesh + standardized 5 sockets, replacing `/Engine/BasicShapes/Cube`), `UTricityEquipmentDefinition` (8 categories), `FTricityRecoilProfile`, directional hit-reaction event, equip/holster/reload/consume AnimNotifies |
| **`TricityNetwork`** | **Compiled** | `ATricityMultiplayerCharacter`, `ATricityMultiplayerPlayerController`, `ATricityMultiplayerPlayerState`, `ATricityMultiplayerGameMode`, `UTricityNetworkedVehicleComponent`, `UTricityReplicationGraph` | Bind `ABP_TricityCharacter` + `UMotionWarpingComponent` onto `ATricityMultiplayerCharacter`; migrate `ATricityMultiplayerPlayerController` from raw `BindKey`/`IsInputKeyDown` to unified Enhanced Input IMCs (`IMC_Common`, `IMC_OnFoot`, `IMC_Combat`, `IMC_Driving`, `IMC_Passenger`, `IMC_Inventory`, `IMC_UI`) |
| **`TricityUI`**, **`TricityAudio`**, **`TricityMap`**, **`TricityRendering`**, **`TricityPhone`** | **Compiled** | `UTricityUIManagerSubsystem` (11 UI layers + `SetGameplayContext`), audio/map/rendering/phone subsystems | Bind HUD equipment reticle/speedometer gating cleanly to `UTricityEquipmentManagerComponent` & `UTricityVehicleOccupantComponent` delegates |
| **`TricityAnimation`** *(Proposed New — G1)* | Proposed | None yet | Houses `UTricityCharacterAnimInstance`, `UTricityCombatAnimationInstance`, Linked Anim Layer interfaces (`ALI_TricityLocomotion`, `ALI_TricityCombat`, `ALI_TricityVehicle`), `CR_TricityVehicleIK`, `CR_TricityWeaponIK`, `MDT_UE5Mannequin` (RHD mirror table) |
| **`TricityMissions`** *(Proposed New — G5+)* | Proposed | None yet (0 Mission C++ classes exist) | Consumes `UTricityEventBusSubsystem`, parking/building/road contracts, and `TricityInventory` without ever owning or mutating world/road geometry |

---

## 2. Clean Plugin Dependency DAG (Zero Circular Dependencies)

```mermaid
flowchart TD
    CORE["TricityCore\n(DomainKernel, EventBus, ITricityInteractable,\nGameplayTags, ITricityStreamingVehicleTelemetry)"]
    INV["TricityInventory\n(ItemDef, FastArray Inventory, WorldPickup)"]
    WEP["TricityWeapons\n(EquipmentManager, WeaponBase, Health)"]
    VEH["TricityVehicleInteraction\n(VehicleBase, SeatProfile RHD, Interaction/Occupant,\nVehicleAnimInstance, Warp)"]
    ANIM["TricityAnimation (Proposed G1)\n(CharacterAnimInstance, ALI_Locomotion/Combat/Vehicle,\nCR_VehicleIK, CR_WeaponIK)"]
    NET["TricityNetwork\n(MP Character/PC/PS/GM, NetworkedVehicle,\nReplicationGraph, Unified Enhanced Input)"]
    UI["TricityUI & TricityAudio\n(Layered HUD, Contextual Reticle/Speedo, SFX)"]
    MSN["TricityMissions (Proposed G5+)\n(Server-Authoritative Objectives & Triggers)"]
    WORLD["Protected World & Environment Layer (Read-Only Contracts)\nWorld Partition (MainGrid + CollisionGrid) |\nUTricityEnvironmentSubsystem (Traction/Weather) |\nATricityBuildingInterior (45m/60m) | Road Solver V3"]

    CORE --> INV
    CORE --> ANIM
    CORE --> VEH
    CORE --> UI
    INV --> WEP
    ANIM --> WEP
    ANIM --> VEH
    WEP --> NET
    VEH --> NET
    INV --> NET
    UI --> NET
    CORE --> MSN
    INV -.-> MSN
    VEH -.-> MSN
    NET -. "Read-Only Telemetry & Contracts" .-> WORLD
```

---

## 3. Protected System Boundaries & Multiplayer Authority Rules

1. **Zero Ownership Overlap with WorldCompiler / OWS:** Neither `TricityVehicleInteraction`, `TricityWeapons`, `TricityAnimation`, nor `TricityMissions` may modify World Partition cell rules, `Road Solver V3` meshes, `Tricity_Master`, `SportsCar_Pawn`, or Claude's building generators. Cross-domain interaction occurs strictly through the Track D JSON/C++ interface contracts (`SHARED_GAMEPLAY_CONTRACTS.md`).
2. **Server Authority & Replication Bandwidth:**
   - Inventory slots replicate `COND_OwnerOnly` via `FFastArraySerializer`; nearby players receive only `FTricityVisibleEquipmentSummary` (`COND_None`).
   - Vehicle seat reservations, door states, weapon ammo/cooldowns, and damage run strictly on authority; passengers remain attached (`MOVE_None`, `bReplicateMovement=false`) rather than taking vehicle possession.
   - `UTricityReplicationGraph` culls distant multicast combat/vehicle cosmetic cues cleanly.
3. **UE 5.3.2 Launcher Dedicated Server Constraint:** Epic Launcher UE 5.3.2 lacks prebuilt Dedicated Server binaries (`HAS_PREBUILT_SERVER=False`); all G1–G6 multiplayer validation runs cleanly on **Listen Server + 2 PIE Clients**, while `amityhorrorServer.Target.cs` remains ready for future UE 5.3.2 source-engine dedicated builds.
