# 13 · Interior and gameplay streaming

## 1. Current implementation (VERIFIED, `source/amityhorror/TricityBuildingInterior.*`)
- One actor per building ticks at 0.2 s and measures distance from the **first player controller's camera** to `FocusPoint`.
- Load: `ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr` (asynchronous level instance) at < `LoadRadius`. The builder sets 25 m.
- Unload: `SetIsRequestingUnloadAndRemoval` at > `UnloadRadius` (builder sets 35 m). That 10 m gap is the hysteresis.
- Furniture: `ATricityPropInstancer` HISM, collision configurable, cull 20–30 m.
- **Measured** (PGFactory/11):
  - Interior loaded at 5–25 m, unloaded at ≥ 50 m.
  - Interior views cost 6.1–6.5 ms GPU and +200–400 MB VRAM; VRAM recovers after unload.
  - 100 PGs vs 10 PGs at street level: 729 vs 664 draws.

**Gaps:**
- No global budget; 2 interiors can load at street level.
- Camera-based, not pawn- or door-based.
- No state persistence; doors, objects and NPCs reset.
- New level-instance name per load (`LoadCount`).
- Not multiplayer-aware.
- Every building actor ticks.

## 2. Building classes (PROPOSED)
| Class | Content | Allocation categories |
|---|---|---|
| Exterior only | facade + window cards, no interior | most houses, utility, warehouse, neutral shells |
| Selectively enterable | ground floor or one unit | shops, kiosks, SCO ground floors, some houses |
| Fully enterable | all floors | chosen PGs in the pilot |
| Landmark | fictionalized lobby only, never a real layout | Amity (hand-built), Marbella (if confirmed) |
| Interior gameplay instance | separate level instance with its own data layer | missions |

## 3. Proposed `UTricityInteriorStreamingSubsystem`
- One world subsystem replaces per-building ticking.
- Buildings register entry points (doors).
- Priority = player-pawn distance to the nearest door × view factor.
- Budget: ≤ 2 concurrent loads, ≤ 3 resident (desktop); 1 / 1 (Android).
- State snapshot on unload (doors, picked items, NPC placement) into a save/replication store.
- Furniture is released on unload; no ticking of inactive rooms.
- Load rooms near the entry first (sub-levels per floor for fully enterable PGs).
- **No visibly empty interiors through windows:** exterior window cards (curtains, emissive at night) stay until the interior is **visible**, then fade.
- **Multiplayer (plan only):** server decides gameplay relevance; each client streams interiors for its own pawn; state lives on the server.

## 4. Nearby simulation
- Pedestrians and traffic are spawned per block from a pool around the player with significance tiers (full / reduced tick / culled). There is no global spawning.
- Mass is experimental per the City Sample docs page, so pooled actors first.
