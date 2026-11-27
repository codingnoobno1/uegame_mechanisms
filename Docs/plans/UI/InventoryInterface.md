# Tricity Phase 3E — Production Inventory Interface (E17)

**Implementation:** `STricityInventoryOverlayLayer` in [`TricityUI_MapAndInventory.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Private/TricityUI_MapAndInventory.cpp)  
**Backend Component:** `UTricityInventoryComponent` (`COND_OwnerOnly` `FFastArraySerializer` delta replication)

## Features Implemented (Matches User Reference Image 2 Right Panel)
- **Header & Capacity:** `INVENTORY & WEAPONS` with live slot & weight capacity readout (`Capacity X/24 · Y/60 kg`) in Chandigarh Gold.
- **Category Filter Tabs:** `All`, `Weapons`, `Consumables`, `Key Items`, `Tools` with gold active tab highlight.
- **Equipped Loadout Cards:** Quick-equip `[1] VEKTOR P9 · RARE` (live reserve ammo) and `[2] TACTICAL MACHETE · UNCOMMON (INF)`.
- **Authoritative Backpack List:** Rarity-coded badges (`COMMON`, `UNCOMMON`, `RARE`, `EPIC`, `KEY`), live quantities, click-to-inspect details, and server-validated action buttons (`Equip / Use`, `Split Stack`, `Drop (1)`, `Transfer Nearby`) dispatching `Server_RequestEquip`, `Server_RequestConsume`, `Server_RequestSplit`, `Server_RequestDrop`, and `Server_TransferItemToNearestPlayer`.
- **Input & Performance:** Opens/closes cleanly on `[I]` or `[Tab]` with `FInputModeGameAndUI`, refreshes via `0.5 s` active timer (no per-frame property binding bloat).
