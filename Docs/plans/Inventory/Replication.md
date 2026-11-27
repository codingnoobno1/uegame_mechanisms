# Inventory — Server Authority & `FFastArraySerializer` Delta Replication

- Uses Unreal's `FFastArraySerializer` (`FTricityInventoryFastArray`) with `COND_OwnerOnly` replication for private player bags and proximity replication for shared containers.
- All client mutations go through `Server_*` RPCs with validation (`Validate()` + rate checks + transaction nonce to reject duplicate RPC replays, negative counts, out-of-range slots, and unauthorized container transfers).
