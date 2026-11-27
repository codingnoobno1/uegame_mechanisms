# 17 — Performance Benchmarks (`1080p` RTX 4060 Baseline & Phase 3B Matrix)

- **Machine-Readable Registry:** [`runtime_benchmark_results.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/runtime_benchmark_results.json)
- **Hardware:** Intel Core i7-14700F, NVIDIA GeForce RTX 4060 (`8 GB VRAM`), D3D12 SM6, `1920 × 1080` standalone `-game`
- **Physical Android Device Verification:** **`connected_devices: []`** (`adb` available, no handset attached) — `AndroidLow` numbers below are **Windows desktop simulation only** and are **NOT** reported as physical Android verification.

## 1. Verified Measured Baseline (`Tricity_SukhnaLake_Realism`, Stages A–F)

Measured in [`SukhnaRealism/03_BENCHMARKS_REGRESSION_AND_ACCEPTANCE.md`](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaRealism/03_BENCHMARKS_REGRESSION_AND_ACCEPTANCE.md) (`42 km/h` autopilot, `ClearSummerDay`, `WindowsMedium`, `1920 × 1080`, screenshot-write frames separated from gameplay frames):

| Stage | Configuration | 60-Cap GP FPS | 60-Cap 1% Low | 60-Cap P99 | GP H>33 | Uncapped FPS | Uncapped 1% Low | GPU ms | Draw Calls | Tris Avg | VRAM MB | Shader Frames |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **A** | Stabilized Baseline (`Tricity_SukhnaLake_Stab`) | `60.0` | `57.0` | `16.91 ms` | `0` | **`189.6`** | `158.4` | `4.82 ms` | `559.8` | `910,126` | `2,464.0` | `0` |
| **B** | Improved Materials Only | `60.0` | `58.6` | `16.92 ms` | `0` | **`208.2`** | `176.8` | `4.37 ms` | `456.5` | `955,892` | `2,399.6` | `0` |
| **C1** | + Veg Low (`8,707` HISM inst) | `60.0` | `57.8` | `16.91 ms` | `0` | **`182.9`** | `155.4` | `4.99 ms` | `652.4` | `958,003` | `2,532.7` | `0` |
| **C2** | + Veg Med (`30,178` HISM inst) | `60.0` | `58.6` | `16.93 ms` | `0` | **`169.0`** | `141.0` | `5.39 ms` | `894.9` | `957,102` | `2,568.5` | `0` |
| **C3** | + Veg High (`42,848` HISM inst) | `60.0` | `58.8` | `16.91 ms` | `0` | **`164.7`** | `124.9` | `5.46 ms` | `1,075.8` | `962,361` | `2,600.5` | `0` |
| **D** | + Chandigarh Street Props (`+3,861`) | `60.0` | `58.5` | `16.96 ms` | `0` | **`162.9`** | `132.7` | `5.50 ms` | `1,117.7` | `961,890` | `2,600.5` | `0` |
| **E** | + `8` Multi-Material 3D Landmarks | `60.0` | `58.5` | `16.95 ms` | `0` | **`163.1`** | `131.5` | `5.50 ms` | `1,126.3` | `983,585` | `2,600.5` | `0` |
| **F** | **Complete Realistic Pilot** | **`60.0`** | **`54.9`** | **`16.93 ms`** | **`0`** | **`160.9`** | **`132.4`** | **`5.53 ms`** | **`1,127.7`** | **`983,441`** | **`2,600.5`** | **`0`** |

### Platform Profiles (Measured Uncapped on Sukhna Realism)
- `WindowsMedium` (`landscape.EnableGPUCulling=0`): **`164.3 FPS`** (`134.8` 1% low, `5.51 ms` GPU, `1,123.1` draw calls, `2,593.4 MB` VRAM).
- `WindowsHigh` (VSM, `EnableGPUCulling=0`): **`83.8 FPS`** (`46.4` 1% low, `11.26 ms` GPU, `1,410.0` draw calls, `3,771.9 MB` VRAM).
- `AndroidLow` *(Desktop-Simulated ONLY — NOT physical Android)*: **`202.3 FPS`** (`135.0` 1% low, `2.25 ms` GPU, `650.2` draw calls).

## 2. Phase 3B Two-Tile Pilot & Selective Texture Resolution Status

- **Two-Tile Pilot Benchmarks A–F (`Tricity_TwoTilePilot_82A`):** **`DEFERRED_PENDING_CLAUDE_LOCK_RELEASE`** (`claude-ows` PID `49624` holds `D:\uegame\UNREAL_EXCLUSIVE.lock`).
- **Texture Resolution Tier Policy (Selective, Zero Blind 4K):** `2048 × 2048` desktop (`1024` mobile cap) for primary roads/masonry/plaster/signage sheets, `1024 × 1024` (`512` mobile) for bark/foliage/ripples; ORM packing cuts shader fetches from `5` → `3` desktop (`1` on `M_Tricity_MobileSurface`). Any `4096 × 4096` upgrade requires an explicit MaterialLab A/B win within the `2.8 GB` desktop VRAM envelope.
