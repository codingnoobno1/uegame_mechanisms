# Network — Authoritative Unreal Server vs Go Gateway Separation

- **Unreal Gameplay Server:** Authoritative over character/vehicle movement, inventory, equipment, damage, NPCs, doors, world state via native UE replication (never replaced by custom WebSockets).
- **Go Communication Gateway (`Servers/TricityGateway`):** Single deployable Go binary (NO Kubernetes/Kafka/microservice bloat) managing accounts, pairing, presence, contacts, call signaling, messages, LiveKit media tokens, and AI NPC voice orchestration.
- **UE 5.3.2 Dedicated Server Note:** Installed Epic Launcher build lacks `UnrealServer.exe`; use **Listen Server (`?listen`) for 2-player LAN testing** immediately, and switch to source-built UE 5.3.2 when deploying headless cloud Dedicated Servers.
