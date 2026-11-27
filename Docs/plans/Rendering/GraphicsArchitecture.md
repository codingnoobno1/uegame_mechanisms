# Rendering — Graphics Architecture

- **Principle:** Orchestrate native UE `5.3.2` DX12 SM6 (Windows) and Vulkan/ES3.1 (Android) pipelines — never build a custom renderer.
- **Core Service:** `UTricityGraphicsOrchestratorSubsystem` (`TricityRendering` plugin) supersedes and extends `UAmityGraphicsSettingsSubsystem` while remaining backward-compatible with `Saved/Config/AmityGraphics.json` (migrating to `Saved/Config/TricityGraphics.json`).
- **Coexistence with `UTricityEnvironmentSubsystem`:** Graphics Orchestrator owns scalability CVars, resolution/window mode, AA/GI/shadow/texture/cloud/water quality, and adaptive hysteresis; Environment Subsystem owns sun/sky/fog/rain/MPC weather aesthetics.
- **Permanent Stabilization Invariant:** `landscape.SupportGPUCulling=0` and `landscape.EnableGPUCulling=0` are re-applied with `ECVF_SetByCode` on EVERY profile switch so UE 5.3.2 LWC tile-origin voids can never regress.
