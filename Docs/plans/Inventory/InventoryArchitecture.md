# Inventory — Component & Instance Architecture

- Separates immutable `UTricityItemDefinition` (asset) from mutable runtime `FTricityInventoryEntry` / `UTricityItemInstance` (GUID, `ItemId`, `Quantity`, `Durability`, `SlotIndex`, `DynamicTags`).
- Hosted on `UTricityInventoryComponent` (attachable to `APlayerState`, `ACharacter`, or container actors like PG lockers and shop shelves) with capacity limits (`MaxSlots = 32`, `MaxWeightKg = 35.0`).
- Zero circular dependencies: emits `OnInventoryChanged` & `Tricity.Event.Inventory.*` on `TricityCore`.
