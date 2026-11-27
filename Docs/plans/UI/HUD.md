# UI — Gameplay & Vehicle HUD Layers

## 1. Existing UI Audit Findings
- `UAmityStartMenu`: Ticks every frame (`UTickableWorldSubsystem`) even when closed; creates corner bar unconditionally unless `-AmityAutoBenchmark` is passed.
- `UAmityMinimapSubsystem`: Efficient pure Slate 2D vector drawing (zero `SceneCapture2D`), scans blips every `0.25 s`, good baseline to retain inside `TricityMap`.
- `UTricityVehicleEnterExitSubsystem`: Spawns an isolated `PromptWidget` directly into `GEngine->GameViewport` without layer coordination.
- `UTricityTouchControlsSubsystem`: Adds its own viewport overlay independently.
- **Critical Defect Fixed:** Vehicle HUD/speedometer previously risked showing in non-driving or architectural camera labs.

## 2. 11 Deterministic UI Layers (`UTricityUIManagerSubsystem`)
1. `GameplayHUD` (Z=100) · 2. `InteractionPrompt` (Z=150) · 3. `VehicleHUD` (Z=200 — **strictly gated on active `AWheeledVehiclePawn` possession AND `!bIsCameraLab`**) · 4. `PhoneOverlay` (Z=300) · 5. `InventoryOverlay` (Z=400) · 6. `FullScreenMap` (Z=500) · 7. `PauseMenu` (Z=600) · 8. `ModalDialog` (Z=700) · 9. `LoadingScreen` (Z=800) · 10. `NotificationLayer` (Z=900) · 11. `DebugLayer` (Z=1000).
