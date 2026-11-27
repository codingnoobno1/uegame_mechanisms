# 20 · Save-game, world-state and multiplayer compatibility (W22, W32)

## Today (VERIFIED read of TricityCore)
`UTricitySaveGame`: `SchemaVersion = 1`, `PlayerIdentity`, `ActiveRegionId`, `PlayerLocationEnuM` (ENU metres — good: not tied to actor names),
`PlayerYawDeg`, inventory slots (`InstanceUid`, `ItemId`), `DiscoveredLandmarks`, `WorldFlags` (string map). No building, room or ownership records.

## Proposed additions (TricityCore is Antigravity-owned; this is a request)
| Record | Key | Example |
|---|---|---|
| room ownership | `<building_id>/F<nn>/R<nn>` | player rents PG room 02 on floor 1 |
| persistent interactable state | aperture/entity ID | door locked, light on |
| resident relationships | `<building_id>/NPC<nn>` | |
| placed player items | room ID + local transform | |
| world schema versions | `architecture_schema`, `gameplay_schema` (independent) | |
Never store mesh/actor names (`OWS_shop_499b775d`, label strings) as identities.

## Migration policy after an update
| Change | Policy |
|---|---|
| furniture changed/removed | player items keep room + local transform; if blocked → nearest free spot in the same room |
| room layout changed (same room IDs) | ownership kept; items re-validated |
| room removed / renamed | **mapping table** in the interior release (`old_room → new_room`); otherwise refund/relocate to the building's storage |
| entrance moved | saved position inside → recovery to the building's entry transform from the contract |
| interior replaced | room IDs must be preserved or mapped (release check) |
| building demolished / construction progressed | ownership converts to a WorldFlag + compensation; position → nearest road-side safe point |
| reconnect after update | server validates saved ENU position: inside loaded collision and not inside geometry, else the safe recovery point (last entry transform → nearest road node) |

## Multiplayer
- Server uses gameplay representations only (doc 16); client graphics profile never changes collision.
- **Network compatibility**: a release that changes collision, entrances, door IDs or room IDs bumps the network version (clients and server must match);
  purely cosmetic exterior/interior releases may keep it, only if flagged in the release.
- Network relevance of interior actors follows interior residency (only occupied buildings are relevant on the server).
- Door interactions, room access, mission state and ownership are keyed by contract IDs — stable across exterior/interior versions.
