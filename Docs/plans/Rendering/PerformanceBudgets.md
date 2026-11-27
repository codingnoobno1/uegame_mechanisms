# Rendering — Performance Budgets, Adaptive Scaling & Benchmark Lab

## 1. Frame & Memory Budgets (`1920 × 1080`, RTX 4060 `WindowsMedium`)
- **Gameplay Target:** `>= 60 FPS` (`<= 16.67 ms` total; verified `160.9 FPS / 5.53 ms` GPU on Sukhna Realism Stage F).
- **UI HUD Overlay Budget:** **`<= 1.0 ms`** CPU + GPU combined during ordinary gameplay.
- **Draw Calls:** `<= 1,500` desktop (`<= 700` AndroidLow). **VRAM:** `<= 3.2 GB` (`WindowsMedium`), `<= 4.5 GB` (`WindowsHigh`).

## 2. Optional Adaptive Quality Controller (`UTricityAdaptiveQualitySubsystem`)
- Monitors rolling `30`-frame averages of `GpuFrameMs`, `GameThreadMs`, `RenderThreadMs`, `VramPressure01`, `TexPoolPressure01`, and `StreamingLatencyMs`.
- **Hysteresis & Cooldown:** Scales down only when rolling frame time exceeds `TargetMs * 1.12` for `3.0 s` continuously (`Cooldown = 10.0 s`); scales back up only when below `TargetMs * 0.78` for `8.0 s`.
- **Adjustment Ladder:** `ScreenPercentage` (`100 → 70%` in `5%` steps) → `VolumetricCloud/Fog` → `Effects/Foliage` → `ShadowQuality`.
- **Hard Safety Invariant:** NEVER touches Chaos physics substeps, Landscape collision, road collision, vehicle handling, or streaming collision pre-load lead distance!

## 3. Isolated Performance Laboratory Matrix (11 Scenes)
Measured via `UAmityPerfBenchmarkSubsystem` / `UTricityDriveTestSubsystem` (reporting real measured FPS/1% low/P99/GPU ms/VRAM — NEVER estimated FPS):
1. PG interior · 2. Residential street · 3. Dense vegetation · 4. Sukhna Lake · 5. High-speed road traversal (`120 km/h`) · 6. Night lighting · 7. Active monsoon rain · 8. Large-distance skyline · 9. Main menu · 10. Full-screen map · 11. Inventory & phone overlays.
