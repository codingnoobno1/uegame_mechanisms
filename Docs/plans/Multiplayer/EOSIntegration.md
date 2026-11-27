# Tricity Phase 3E — Epic Online Services (EOS) Integration & Credential Gate (E11)

**Implementation:** [`TricitySessionSubsystem.h`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Public/TricitySessionSubsystem.h) / [`TricitySessionSubsystem.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Private/TricitySessionSubsystem.cpp)  
**Dev Config Template:** [`Config/EOS/DefaultEngine_EOS_DevTemplate.ini`](file:///D:/uegame/amityhorror/Config/EOS/DefaultEngine_EOS_DevTemplate.ini)

## 1. UE 5.3.2 Verified Engine Plugins
- Verified present in `C:\Program Files\Epic Games\UE_5.3\Engine\Plugins\Online\`: `OnlineSubsystem`, `OnlineSubsystemUtils`, `OnlineSubsystemNull`, `OnlineSubsystemEOS`, `EOSShared`, `SocketSubsystemEOS`, `EOSVoiceChat`.
- **Selected Approach:** Proven UE 5.3.2 `OnlineSubsystemEOS` + `NetDriverEOSBase` (`bIsUsingP2PSockets=true` for EOS NAT/relay traversal) paired with `OnlineSubsystemNull` for immediate zero-credential LAN Host / Find / Join / Direct IP.

## 2. Explicit Blocker Report (Honest — Zero Fabricated IDs)
- **Active Now:** Local LAN Listen Server (`OnlineSubsystemNull` + `IpNetDriver` UDP `7777`) — host, LAN browser discovery, direct IP join (`127.0.0.1:7777`), disconnect, and reconnect all work without external cloud credentials.
- **Blocked Pending Epic Developer Portal Account:** Live EOS Login, Cloud Presence, EOS Lobbies, EOS Invites, and EOS P2P Relay require authorized Epic Developer Portal values (`ProductId`, `SandboxId`, `DeploymentId`, `ClientId`, `ClientSecret`, `EncryptionKey`).
- **Security Guarantee:** Zero placeholder or fabricated IDs are treated as valid (`UTricitySessionSubsystem::IsEOSConfigured()` explicitly rejects `REPLACE_WITH_*` values and displays `"BLOCKED_NEEDS_EPIC_PORTAL_CREDENTIALS"` in UI and logs). Real secrets must never be committed to source control or shipped in client binaries.
- **Role Clarification:** Even with EOS enabled, EOS provides identity/lobby/relay connectivity only; active physics and gameplay simulation always execute on the developer-hosted Unreal Listen Server or Dedicated Server.
