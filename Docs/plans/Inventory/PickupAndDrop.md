# Inventory — World Pickup & Drop

- World pickup actors implement `ITricityInteractable` (`TricityCore`) with interaction prompt `"Pick up <DisplayName>"`.
- Server validates distance (`<= 250 cm`), checks stack/weight capacity, atomically transfers ownership (consuming world pickup only on confirmed `AddItem` success — preventing duplication!), and spawns a grounded drop actor on `DropItem`.
