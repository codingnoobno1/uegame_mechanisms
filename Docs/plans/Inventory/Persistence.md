# Inventory — Save & Load Serialization

- Serializes inventory state to `FTricityInventorySaveData` inside `UTricitySaveGame` using stable string `ItemId`s (`item.*`), `Quantity`, `Durability`, `SlotIndex`, and `EquippedSlot` — never raw memory pointers.
- Reload validates every `ItemId` against the registry, rejects negative/zero quantities, clamps durability `[0..1]`, and preserves slot layout.
