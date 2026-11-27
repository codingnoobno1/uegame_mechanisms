# Tricity Phase 3E — Multiplayer Session & Player Roster Interface (E17)

**Implementation:** `STricityMultiplayerOverlayLayer` in [`TricityUI_PhoneAndMultiplayer.cpp`](file:///D:/uegame/amityhorror/Staging/Phase3C_Plugins/TricityNetwork/Source/TricityNetwork/Private/TricityUI_PhoneAndMultiplayer.cpp)

## Features Implemented (`[F6]` Toggle)
- **Live Session Header:** Session title, `ConnectedPlayerCount / MaxPlayers`, authoritative `ServerTickRateHz`, `ServerFrameTimeMs`, and `ActiveReplicatedActorCount` replicated from `ATricityMultiplayerGameState`.
- **Live Player Roster:** Iterates `GameState->PlayerArray` showing each player's `DisplayHandle`, persistent `TricityPlayerId`, `DRIVING` vs `ON FOOT` state, equipped weapon display name, health %, and ping ms.
- **Session Controls:** `Save State` (triggers `Server_SaveMyStateNow()`), `Invite (EOS)` (checks `UTricitySessionSubsystem::IsEOSConfigured()` and cleanly reports credential gate), and red `DISCONNECT` button (saves authoritative state before cleanly calling `UTricitySessionSubsystem::DisconnectSession()`).
