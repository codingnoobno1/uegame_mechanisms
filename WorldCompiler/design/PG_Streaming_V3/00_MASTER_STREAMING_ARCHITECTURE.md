# 00 · Master streaming architecture — one continuous world, in-place interiors (V3)

**Principle:** one persistent World Partition world owns geography, terrain, roads, exteriors, HLOD, vegetation, traffic, weather,
sun/sky. Each enterable building adds its interior *in place* (`L_INT_<id>` as a level instance at the building origin from its
aperture contract). No OpenLevel, no teleport, no underground interiors, no fake window images.

```mermaid
graph TD
  W[Persistent WP world: WorldFrame, terrain, Road Solver V3 roads + collision, exteriors A, neighbourhood H, HLOD G, traffic, weather, sun/sky] -->|same coordinates| B[Building actor: BuildingID, origin = contract local_origin]
  B --> S[ATricityBuildingInterior V3 state machine]
  S -->|LoadLevelInstance at building origin| L[L_INT_id: structure B + finishing C + furniture D + lighting E]
  S -->|hide when Ready| P[window proxies on exterior glazing]
  S -->|barrier until CollisionReady| D[entrance barrier]
  M[Mission level F] -->|AddRetainRequest| S
  PC[players: local camera / server pawns] -->|demand + occupancy| S
```
Status (2026-11-26):
| Part | Status |
|---|---|
| In-place loading at the building origin | VERIFIED existing (`LoadLevelInstanceBySoftObjectPtr` at actor transform; interior authored at origin) |
| Wall ownership fix (inner faces / reveals / clear glass) | code done (`arch_kit` `wall_ownership: v2`, opt-in), Unreal build pending |
| State machine + policy + barrier + occupancy + MP demand | code done (`TricityBuildingInterior.h/.cpp`), compile pending (Unreal lock) |
| Policy data | `registry/streaming/interior_policy_v1.json` |
| Premium streaming lab, window tests A–H, performance | pending (lock) — doc 17 gate |
| Shipping patch install, V5 HLOD | queued behind the lock |
Docs 01–17 detail each part; PG_Architecture_V2 docs 00–18 remain valid for visual/finishing scope.
