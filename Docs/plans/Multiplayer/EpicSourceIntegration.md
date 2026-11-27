# Tricity Phase 3E — Epic Source & Official Repository Integration

**Engine:** Unreal Engine 5.3.2 (Launcher Install at `C:\Program Files\Epic Games\UE_5.3`, `HAS_PREBUILT_SERVER=False`)  
**Final Compatibility Authority:** Locally installed UE 5.3.2 engine headers verified in [`ThirdPartyResearch/CompatibilityTests/ue532_header_verification.json`](file:///D:/uegame/amityhorror/ThirdPartyResearch/CompatibilityTests/ue532_header_verification.json).

## 1. Workstation Capacity & Policy Verification
- **Storage:** `C:` free `134.4 GB`, `D:` free `88.7 GB`
- **RAM:** `15.8 GB` total
- **Compiler Toolchain:** Visual Studio 2022 Community `17.14.29`, MSVC `14.44.35207` (`cl.exe`), `git`, `dotnet`, `flutter` installed; `go` and `docker` missing (not installed without user approval).
- **Full UE 5.3 Source Checkout Decision:** **NOT cloned.** Cloning and compiling `EpicGames/UnrealEngine` requires ~200+ GB disk, 32+ GB RAM, private Epic GitHub access, and explicit user approval.

## 2. Verified Engine Headers & Symbols (UE 5.3.2)
| Subsystem | Local UE 5.3.2 Header | Size | Verified Symbols |
|---|---|---|---|
| FastArray Replication | `Runtime/Net/Core/Classes/Net/Serialization/FastArraySerializer.h` | 73,483 B | `FFastArraySerializer`, `FFastArraySerializerItem`, `FastArrayDeltaSerialize` |
| Replication Graph | `Plugins/Runtime/ReplicationGraph/Source/Public/ReplicationGraph.h` | 68,618 B | `UReplicationGraphNode_GridSpatialization2D`, `UReplicationGraphNode_ActorList`, `InitGlobalActorClassSettings`, `RouteAddNetworkActorToNodes` |
| Online Sessions (LAN) | `Plugins/Online/OnlineSubsystem/Source/Public/Interfaces/OnlineSessionInterface.h` | 40,769 B | `CreateSession`, `FindSessions`, `JoinSession`, `DestroySession`, `GetResolvedConnectString` |
| Online Subsystem EOS | `Plugins/Online/OnlineSubsystemEOS/Source/OnlineSubsystemEOS/Public/EOSSettings.h` | Verified | `IOnlineSubsystemEOS`, `NetDriverEOS`, `SocketSubsystemEOS` |
| Chaos Vehicles (5.3) | `Plugins/Experimental/ChaosVehiclesPlugin/.../ChaosVehicleMovementComponent.h` | 42,774 B | `FVehicleReplicatedState`, `ServerUpdateState`, `FVehicleState` (no UE 5.4+ Modular Vehicles assumed) |
| MoviePlayer | `Runtime/MoviePlayer/Public/MoviePlayer.h` | 11,909 B | `FLoadingScreenAttributes`, `GetMoviePlayer`, `SetupLoadingScreen` |
| Character Movement | `Runtime/Engine/Classes/GameFramework/CharacterMovementComponent.h` | 177,395 B | Native client prediction, server correction & exponential smoothing |

## 3. Dependency & License Registry
Complete machine-readable dependency and license records are stored in:
- [`ThirdPartyResearch/DependencyRegistry/dependencies.json`](file:///D:/uegame/amityhorror/ThirdPartyResearch/DependencyRegistry/dependencies.json)
- [`ThirdPartyResearch/DependencyRegistry/implementation_registry.json`](file:///D:/uegame/amityhorror/ThirdPartyResearch/DependencyRegistry/implementation_registry.json)
- [`ThirdPartyResearch/Licenses/LICENSES.md`](file:///D:/uegame/amityhorror/ThirdPartyResearch/Licenses/LICENSES.md)
