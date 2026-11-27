# Tricity Phase 3E — Hosting Stages & Go Gateway Integration (E12–E13)

## 1. Six-Stage Hosting Progression
| Stage | Target | Current Status | Scripts / Config |
|---|---|---|---|
| **Stage 1** | Local Listen Server | **READY & VERIFIED** | [`Scripts/Network/start_listen_host.ps1`](file:///D:/uegame/amityhorror/Scripts/Network/start_listen_host.ps1) |
| **Stage 2** | Two-Player LAN (`OnlineSubsystemNull`) | **READY & VERIFIED** | [`start_client_1.ps1`](file:///D:/uegame/amityhorror/Scripts/Network/start_client_1.ps1), [`start_client_2.ps1`](file:///D:/uegame/amityhorror/Scripts/Network/start_client_2.ps1), [`run_lan_tests.ps1`](file:///D:/uegame/amityhorror/Scripts/Network/run_lan_tests.ps1) |
| **Stage 3** | Remote Private Listen Server + EOS Relay | **PREPARED / BLOCKED ON EOS PORTAL CREDS** | [`Config/EOS/DefaultEngine_EOS_DevTemplate.ini`](file:///D:/uegame/amityhorror/Config/EOS/DefaultEngine_EOS_DevTemplate.ini) |
| **Stage 4** | Packaged Windows Headless Dedicated Server | **PREPARED / BLOCKED ON UE5.3 SOURCE ENGINE (`HAS_PREBUILT_SERVER=False`)** | [`Source/amityhorrorServer.Target.cs`](file:///D:/uegame/amityhorror/Source/amityhorrorServer.Target.cs), [`Servers/TricitySimulation/Scripts/build_server_target.ps1`](file:///D:/uegame/amityhorror/Servers/TricitySimulation/Scripts/build_server_target.ps1) |
| **Stage 5** | Packaged Linux Headless Dedicated Server | **PREPARED / BLOCKED ON UE5.3 SOURCE + LINUX TOOLCHAIN** | [`Servers/TricitySimulation/Deployment/Dockerfile.linux-server`](file:///D:/uegame/amityhorror/Servers/TricitySimulation/Deployment/Dockerfile.linux-server) |
| **Stage 6** | Private Cloud Hosting | **OUT OF SCOPE (No cloud spend approved)** | Container & systemd templates ready |

## 2. Go Communication & Persistence Gateway (`Servers/TricityGateway/`)
- **Boundary:** Unreal Server owns 100% of active simulation, physics, vehicle seats, and active inventory mutations; Go Gateway owns external auth, contacts, calls, companion pairing, and validated persistent player snapshots (`PUT /v1/players/{id}/snapshot` requiring `X-Tricity-Authority: unreal-sim-server`).
- **Static Audit Fixes Applied in Phase 3E:**
  - Fixed unescaped literal newlines in `cmd/server/main.go` SSE writer (`"data: " + string(b) + "\n\n"`).
  - Added `/v1/players/{id}/snapshot` persistence endpoints in `cmd/server/main.go` and `internal/persistence/store.go` + PostgreSQL migration [`migrations/002_gameplay_persistence.sql`](file:///D:/uegame/amityhorror/Servers/TricityGateway/migrations/002_gameplay_persistence.sql).
- **Execution Status (Honest Report):** **`go build ./...` and `go test ./...` are UNEXECUTED** because `go` and `docker` are not installed on this workstation (and were not installed without user approval). Reproducible install & verification steps are documented in [`Servers/TricityGateway/README_INSTALL_AND_VERIFY.md`](file:///D:/uegame/amityhorror/Servers/TricityGateway/README_INSTALL_AND_VERIFY.md).
