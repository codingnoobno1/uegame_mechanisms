# 02 — Phased Development Order & Execution Gates

## Execution Priority While Claude Holds `UNREAL_EXCLUSIVE.lock`
- **P0 (Done):** Verified Sector 82A `Compiled_v2` `v1.2.0` terrain handoff (`1,370` footprints), Phase 3B binary asset audit (`42` packs), `docs/plans/` module architecture (`89` docs), C++ UI/Rendering audit.
- **P1 (Done Offline):** Milestone C4 original visual identity (`16` widescreen artworks + `50+` transparent PNG UI assets), Milestone C6 real WorldCompiler multi-zoom map tiles & A* road graph, Milestone C9 audio folder tree & registry, Milestone C1–C9/C11 modular C++ plugin source (`Staging/Phase3C_Plugins/`) + compiled native C++17 domain unit tests.
- **P2 (Done Offline):** Milestone C13–C14 Go communication gateway (`Servers/TricityGateway/` + OpenAPI 3.1 + SQL + Docker Compose), Milestone C12 real analyzed & tested Flutter Companion app (`Apps/TricityCompanion/`), Phase 3B Amity–Sukhna corridor & free-roam audit.

## Execution Priority After Exclusive Unreal Lock Release (Sequential Batches — NEVER Concurrent)
1. **Batch 1 (Phase 3B Lock-Queued):** Run `run_phase3b_ue_validation.py --suite all` (`M_Tricity_*`, `Tricity_MaterialLab`, `Tricity_TwoTilePilot_82A`, Benchmarks A–F).
2. **Batch 2 (Phase 3C Core Compile):** Copy `Staging/Phase3C_Plugins/*` → `Plugins/`, enable `CommonUI`/`Metasound` in `amityhorror.uproject` (after backup), compile `amityhorrorEditor Win64 Development` via `Build.bat` and save logs under `docs/plans/Testing/compile_logs/`.
3. **Batch 3 (UE Automation Suite):** Run `UnrealEditor-Cmd.exe ... -ExecCmds="Automation RunTests Tricity; Quit"`.
4. **Batch 4 (`Tricity_GameplayLab` Integration):** Build `/Game/Tricity_UT/Simulation/Tricity_GameplayLab` and verify the 16-step Milestone C19 demonstration sequence end-to-end.
