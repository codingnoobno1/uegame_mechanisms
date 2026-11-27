# PG — Room Ownership & Key Validation

- Locks/unlocks PG room doors by querying `UTricityInventoryComponent::HasItem("item.key.pg_room_101")` (zero hard coupling between doors and inventory UI).
