# 04 — Shared Engine Contracts & Cross-Agent Boundaries

1. **Geographical Coordinate Contract (`tricity-geo-render-interface-v1` `v1.2.0`):**
   - Horizontal CRS `EPSG:32643` (UTM 43N), Amity Origin `30.641744° N, 76.738906° E`, Vertical Datum **`H0 = 299.593 m` EGM2008 (`EPSG:3855`)**, `UE = (x_enu*100, -y_enu*100, z_local*100)`.
   - Stable geographical identifiers: `MT_<x>_<y>` (`1,008 m` macro-tiles), `T_<x>_<y>` (`128 m` sub-tiles), Overture/OSM `building_id`, OSM `way_id`.
2. **Stable Item & Gameplay Tag Naming Contract:**
   - Primary Asset Type: `TricityItem`, stable ID format `item.<category>.<slug>` (e.g., `item.consumable.water_bottle`, `item.key.pg_room_101`, `item.weapon.fictional_pistol`).
   - Gameplay Tags root: `Tricity.*` (`Tricity.State.*`, `Tricity.Item.*`, `Tricity.Weapon.*`, `Tricity.UI.Layer.*`, `Tricity.Audio.Surface.*`, `Tricity.Region.*`, `Tricity.Event.*`).
3. **Shared Execution Lock (`D:/uegame/UNREAL_EXCLUSIVE.lock`):**
   - JSON atomic lock shared with Claude (`claude-ows`). Never launch Unreal or compile loaded project DLLs while locked by another owner.
4. **Save-Game & Persistence Schema (`v1`):**
   - Versioned JSON + `USaveGame` contract containing `SchemaVersion`, `PlayerIdentity`, `GeoTransformEnu`, `InventoryEntries`, `EquippedSlots`, `PhoneHistory`, `DiscoveredPOIs`, `AccommodationState`, `MissionFlags`.
5. **Multiplayer Authority Boundary:**
   - **Unreal Server (Listen/Dedicated):** Authoritative for pawn/vehicle transforms, inventory mutations, equipment/damage, NPC state, doors, pickups.
   - **Go `TricityGateway`:** Authoritative for accounts, device pairing, contacts, presence, call signaling, call handoff, messaging, and LiveKit voice room tokens.
