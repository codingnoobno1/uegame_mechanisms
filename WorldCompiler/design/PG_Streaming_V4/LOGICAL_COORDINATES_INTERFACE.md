# Logical vs physical coordinates — shared interface (Phase 5)

**Problem (VERIFIED, run_v41_142803 screenshot):** inside the expanded interior the minimap shows `E:+2342m N:-520m`. That's the
physical position of the reserved interior location 2 km east, not the building's place in the world.

**Owner:** claude-ows (portal engine). **Consumers:** minimap / GPS (Antigravity, `AmityMinimap.*` — not modified by Claude),
missions, save games, vehicle return.

## API (`source/amityhorror/TricityPortal.h`)

```cpp
// C++
#include "TricityPortal.h"
const FTricityLogicalLocation L = UTricityPortalSubsystem::ResolveLogicalLocation(this, Pawn->GetActorLocation());
const FVector MapPos = L.LogicalLocation;          // use this for the minimap marker / GPS / mission distance
if (L.bInExpandedInterior) { /* e.g. show "Inside <L.BuildingId>" ; heading += L.LogicalYawOffset */ }
```
Blueprint: **Resolve Logical Location** (category Tricity|Portal, world-context node).

| Field | Meaning |
|---|---|
| `bInExpandedInterior` | Point lies inside a **remote** interior's occupancy bounds (more than 100 m from its exterior streaming source) |
| `BuildingId` | Stable building ID (e.g. `EXP_PG_001`) |
| `PhysicalLocation` | Raw Unreal position (unchanged input) |
| `LogicalLocation` | Building exterior location (X, Y) while inside, with the physical Z; otherwise equal to `PhysicalLocation` |
| `InteriorLocal` | Position in the interior's own frame (cm): room-level mission and save data |
| `LogicalYawOffset` | Add to a physical heading to get the heading in the exterior frame |

## Rules

- In-place (Mode A) interiors return `LogicalLocation == PhysicalLocation`, because their geometry is already at the real location.
- Expanded-interior physical coordinates must **never** be stored as geography (saves, GPS waypoints, mission triggers).
  Store `BuildingId` + `InteriorLocal` instead.
- The 2 km reserved offset is a **lab configuration**. Production placement of remote interiors must be agreed through a shared
  contract with the world layout owner (Antigravity), so that it never collides with future terrain.

## Status

Compiled with the portal module (pending: runtime check together with the Phase 2 run). The minimap hook-up is Antigravity's
decision; nothing in `AmityMinimap.*` was changed.
