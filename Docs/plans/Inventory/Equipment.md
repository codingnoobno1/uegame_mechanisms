# Inventory — Equipment Slots & Bridge

- Supports `ETricityEquipmentSlot`: `PrimaryHand`, `SecondaryHand`, `Tool`, `ClothingOuter`, `QuickSlot1..4`.
- Equip/Unequip validates item ownership & slot compatibility on the server, marks the entry equipped, and broadcasts `OnEquipmentChanged` consumed by `TricityWeapons` and `TricityUI`.
