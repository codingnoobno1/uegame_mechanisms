# Testing — Network, Signaling & LAN Multiplayer Tests

- **Gateway Suite:** Automated HTTP/WebSocket tests verifying login/refresh, pairing/revocation, contact blocking, 10-state call transitions, concurrent accept rejection (`409 Conflict`), atomic PC↔Phone handoff & failed-transfer rollback, rate limiting (`429`), and AI NPC scripted fallback.
- **LAN Multiplayer (UE 5.3.2 Listen Server):** Two-client local test (`UnrealEditor.exe ... ?listen` + second client `127.0.0.1`) verifying replicated movement, `FFastArraySerializer` inventory sync, server-authoritative pickup/drop/fire, and disconnect/reconnect persistence.
