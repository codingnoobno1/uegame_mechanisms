# 01 — Modular Plugin Architecture & Non-Circular Dependency Graph

## 1. Consolidated Plugin Layout (9 Plugins Total — Zero Cycles)

Rather than proliferating 12+ fragmented plugins with awkward cross-dependencies, Phase 3C consolidates gameplay into **8 clean new runtime plugins** (staged under `Staging/Phase3C_Plugins/` while Claude holds `UNREAL_EXCLUSIVE.lock`) alongside the **1 existing compiled plugin** (`Plugins/TricityVehicleInteraction/`):

```mermaid
flowchart TD
    Core["TricityCore (Root: Identity, Tags, Events, Interactable, Save Contracts, Geo/Item IDs)"]
    Render["TricityRendering (7 Profiles, 19 Settings, Hysteresis Adaptive Quality)"]
    UI["TricityUI (11 Layers, CommonUI/Slate Manager, Main Menu, Loading Screen)"]
    Map["TricityMap (Shared Tile/Vector Data, Full-Screen Map, Minimap, A* Router)"]
    Inv["TricityInventory (Lyra-style Definitions, Fragments, Instances, FastArray Replication)"]
    Wep["TricityWeapons (Fictional Equipment, Aim/Fire/Reload, Server Validation)"]
    Aud["TricityAudio (Native Mixer/MetaSound, 10-Surface Footsteps, Regional Ambience)"]
    Phn["TricityPhone (11 Phone Apps, Call Lifecycle State Machine, Gateway Client, AI Fallback)"]
    Veh["TricityVehicleInteraction (Existing Compiled Plugin: RHD Entry/Exit, IK, Motion Warping)"]

    Core --> Render
    Core --> UI
    Render --> UI
    Core --> Map
    UI --> Map
    Core --> Inv
    Core --> Wep
    Inv --> Wep
    Core --> Aud
    Core --> Phn
    UI --> Phn
    Core -.-> Veh
```

## 2. Hard Architectural Decoupling Rules

1. **Zero Concrete Cross-Coupling:** `TricityInventory`, `TricityMap`, `TricityPhone`, and `TricityAudio` **NEVER** `#include` each other. All cross-system communication occurs exclusively through `UTricityEventBusSubsystem` delegates, `FGameplayTag` events, and `ITricityInteractable` / data interfaces declared in `TricityCore`.
2. **Example Event Flow (Zero Circularity):**
   - `TricityInventory` picks up `item.medkit.firstaid` → broadcasts `OnGameplayEvent(Tricity.Event.Inventory.ItemAdded, Payload)` on `TricityCore`.
   - `TricityAudio` listens to `Tricity.Event.Inventory.*` and triggers pickup SFX without depending on `TricityInventory`.
   - `TricityUI` listens to `Tricity.Event.Notification` and displays a toast without depending on `TricityInventory` or `TricityPhone`.
   - `TricityPhone` opens the Map app by publishing `Tricity.Event.UI.RequestOpenLayer(FullScreenMap)` — zero header dependency on `TricityMap`.
3. **Strict Staging Safety:** New plugins reside in `Staging/Phase3C_Plugins/` until `D:/uegame/UNREAL_EXCLUSIVE.lock` is free, preventing UE 5.3 from prompting Claude's unattended batches to rebuild missing DLLs.
