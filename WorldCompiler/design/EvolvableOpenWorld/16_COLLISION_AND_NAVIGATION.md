# 16 · Independent collision and navigation (W18)

## Ownership
| Collision / nav | Owner | Representation | Loaded by |
|---|---|---|---|
| terrain collision | Antigravity terrain | landscape collision | TerrainGrid |
| road collision | Antigravity infrastructure | road meshes (mountable kerbs per `road_grading_and_collision.json`) | TerrainGrid |
| exterior building collision | Claude architecture | simple hull (all) + complex inner faces (enterable) | MainGrid |
| interior collision | Claude architecture | partitions, stairs, furniture | interior level |
| doors | gameplay (TricityCore interactables) | door actor collision by aperture ID | interior level |
| navigation | shared | runtime navmesh generation around active players; interior nav built on interior load | invokers |
| vehicle accessibility | infrastructure | road graph (TricityMap) | data |

## Rules
1. **Graphics profiles never change collision.** TricityRendering's 7 profiles may change LOD bias, HLOD distance, foliage — not collision assets or ranges.
2. HLOD/R0–R3 representations carry **no collision** (HLOD actors are visual only).
3. A player/vehicle may not enter a cell or interior whose collision is not Activated (doc 14 fallbacks).
4. Exterior hull and interior collision meet at the inner wall face from the aperture contract — no overlap.

## Server (authoritative multiplayer)
- UE 5.3 default: **server World Partition streaming disabled** — `wp.Runtime.EnableServerStreaming = 0` [ENG `WorldPartition.cpp`], i.e. the
  server loads all cells. Fine for the 2 km Sector 82A map; not for the whole Tricity world.
- Proposal: enable server streaming (`=1`, set at startup — the cvar is read-only at runtime [ENG]) with streaming sources at each player
  and vehicle; `EnableServerStreamingOut` only after testing. Server needs TerrainGrid + MainGrid collision actors and interior levels of
  occupied buildings — never HLOD, R0/R1, foliage, audio or cinematic assets.
- Dedicated-server cooking should exclude visual-only chunks (proxies, HLOD textures) where the build supports it (UNVERIFIED for this project; Antigravity owns server builds).
