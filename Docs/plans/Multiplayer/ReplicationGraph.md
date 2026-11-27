# Tricity Phase 3E — Large-World Network Optimization & Replication Graph (E10)

**Implementation:** [`TricityReplicationGraph.h`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Public/TricityReplicationGraph.h) / [`TricityReplicationGraph.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Private/TricityReplicationGraph.cpp)

## 1. Explicit Separation of Six Large-World Systems
1. **Geographical Macro-Tiles:** Offline `WorldCompiler` partitioning (`Compiled_v2/mohali_82a_amity/macro_tiles`).
2. **World Partition Runtime Cells:** Client/server world-streaming cell loading.
3. **Rendering LOD:** Per-mesh client triangle reduction.
4. **Rendering HLOD:** Distant merged client proxy geometry.
5. **Server Simulation Residency:** Server-side collision/physics actors loaded via `ServerWorldCompiler` packages.
6. **Network Replication Relevance (`UTricityReplicationGraph`):** Server-to-client actor visibility, update cadence, and dormancy.

## 2. UE 5.3.2 `UTricityReplicationGraph` Topology
- **`AlwaysRelevantNode` (`UReplicationGraphNode_ActorList`):** `AGameStateBase`, `APlayerState`, `ATricityMultiplayerGameState`, `ATricityMultiplayerPlayerState`.
- **`AlwaysRelevantForConnectionNodes` (`UReplicationGraphNode_AlwaysRelevant_ForConnection`):** Owner-only actors per `UNetConnection`.
- **`GridNode` (`UReplicationGraphNode_GridSpatialization2D`):** `CellSize = 10,000 cm` (`100 m`), `SpatialBias = (-500,000, -1,500,000)` spanning Amity Sector 82A through Chandigarh Sukhna Lake.
- **Experimental Benchmark Cadences (Initial Hypotheses):**
  - `ACharacter` (nearby players): `450 m` cull radius, `ReplicationPeriodFrame = 1` (`25–30 Hz`).
  - `AWheeledVehiclePawn` (nearby Chaos vehicles): `600 m` cull radius, `ReplicationPeriodFrame = 1` (`25–30 Hz`).
  - `ATricityWorldPickup` (dynamic interactive items): `150 m` cull radius, `ReplicationPeriodFrame = 3` (`~10 Hz`), routed via `AddActor_Dormancy`.
  - Static buildings & decorative world geometry: Non-replicated static actors (`bReplicates = false`) — zero per-frame replication overhead!
