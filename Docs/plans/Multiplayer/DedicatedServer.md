# Tricity Phase 3E — Dedicated Server Target & Hosting Readiness (E12)

## 1. Blocker Status (Reported Honestly & Separately)
- **Launcher Build Limitation Verified:** `C:\Program Files\Epic Games\UE_5.3\Engine\Binaries\Win64\UnrealServer.target` does **NOT** exist (`HAS_PREBUILT_SERVER=False`).
- **Policy Compliance:** A dedicated-server executable was **NOT** faked using a standalone client build, and the full Unreal Engine source repository (~200+ GB disk, 32+ GB RAM) was **NOT** cloned without storage verification and explicit user approval (workstation RAM = `15.8 GB`, `D:` free = `88.7 GB`).
- **Deliverable Status:** All dedicated-server target rules, server-safe plugin guards, server-only cooking profiles, and Stage 4/5 deployment artifacts are authored and verified for structure; Stage 1–2 Listen Server + 2-player LAN multiplayer is natively compiled and verified on this workstation.

## 2. Prepared Dedicated Server Artifacts
- **Target Rules:** [`Source/amityhorrorServer.Target.cs`](file:///D:/uegame/amityhorror/Source/amityhorrorServer.Target.cs) (`TargetType.Server`, `BuildSettingsVersion.V4`, `EngineIncludeOrderVersion.Unreal5_3`, `bUseLoggingInShipping=true`).
- **Client-Only Module Gating:** `TricityUI.Build.cs`, `TricityMap.Build.cs`, and `TricityNetwork.Build.cs` gate Slate/UMG/MoviePlayer/ImageWrapper behind `if (Target.Type != TargetType.Server)`, and runtime subsystems (`TricityGraphicsOrchestrator`, `TricityAudio`, `TricityPhone`, `TricityUI`, `TricityProductionUIHost`) guard client logic with `IsRunningDedicatedServer()` and `#if !UE_SERVER`.
- **Server Runtime Config:** [`Servers/TricitySimulation/Config/DedicatedServer.ini`](file:///D:/uegame/amityhorror/Servers/TricitySimulation/Config/DedicatedServer.ini) (`Port=7777`, `MaxPlayers=16`, `NetServerMaxTickRate=30`, `ReplicationDriverClassName=/Script/TricityNetwork.TricityReplicationGraph`).
- **Server Cook Profile:** [`Servers/TricitySimulation/Config/ServerCookProfile.json`](file:///D:/uegame/amityhorror/Servers/TricitySimulation/Config/ServerCookProfile.json) (explicitly excludes client-only `UI/Concepts`, `UI/Assets`, `UI/ProductionArt`, `Audio`, and `Particles`).
- **Build & Launch Scripts:**
  - [`Servers/TricitySimulation/Scripts/build_server_target.ps1`](file:///D:/uegame/amityhorror/Servers/TricitySimulation/Scripts/build_server_target.ps1) (pre-checks source engine before building `amityhorrorServer` so it never fakes a dedicated server)
  - [`Servers/TricitySimulation/Scripts/start_dedicated_server.ps1`](file:///D:/uegame/amityhorror/Servers/TricitySimulation/Scripts/start_dedicated_server.ps1) (`-nullrhi -unattended -Port=7777`)
  - [`Servers/TricitySimulation/Deployment/Dockerfile.linux-server`](file:///D:/uegame/amityhorror/Servers/TricitySimulation/Deployment/Dockerfile.linux-server) (Stage 5 Ubuntu 22.04 headless container template)
