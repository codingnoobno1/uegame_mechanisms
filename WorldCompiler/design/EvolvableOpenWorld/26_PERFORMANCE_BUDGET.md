# 26 · Performance budgeting (W30)

Target machine: RTX 4060-class GPU (VRAM budget reported 7,189 MB by DXGI in our runs), 16 GB RAM (single channel, see earlier RAM analysis).
**No new FPS is claimed.** Budgets are allocations of a frame/memory envelope, to be checked against measurements.

## Measured baseline (Phase 3A pilot, editor `-game`, VERIFIED)
avg frame 4.15 ms · GPU 2.7–3.0 ms · draw calls max 2,096 · process RAM peak 2.95 GB (editor-game; the cooked Sukhna Shipping build used ~1.1 GB) ·
VRAM peak 952 MB · far-LOD triangles −95 to −97 % at LOD2/3 · **draw calls do not fall with distance** (102 buildings at LOD3 ≈ 1,500 draws) ·
WP streaming **unmeasured**. The pilot is an empty city: no NPCs, traffic, interiors in view, vegetation at scale.

## Proposed budget: "High" profile, 60 fps (16.6 ms) on the target machine
| Item | GPU ms | Draw calls | Memory |
|---|---|---|---|
| R0 backdrop + R1 proxies + skyline | 0.3 | ≤ 60 | ≤ 60 MB |
| terrain (landscape + proxies) | 1.5 | ≤ 300 | ≤ 400 MB |
| roads + markings | 0.5 | ≤ 250 | ≤ 80 MB |
| neighbourhood/district HLOD | 0.8 | ≤ 250 | ≤ 250 MB |
| detailed exteriors (R4) | 2.0 | ≤ 900 | ≤ 400 MB |
| active interiors (R6, ≤ 2) | 1.0 | ≤ 400 | ≤ 250 MB |
| vegetation | 2.0 | ≤ 500 | ≤ 400 MB |
| lighting/shadows/post (Lumen/VSM per TricityRendering profile) | 4.0 | — | ≤ 600 MB |
| NPCs (≤ 30 visible) + vehicles (≤ 40) | 1.5 | ≤ 300 | ≤ 400 MB |
| UI | 0.3 | ≤ 80 | ≤ 150 MB |
| **reserve** | 2.7 | — | — |
| **total** | ~16.6 GPU ms | ≤ 3,000 | VRAM ≤ 4.5 GB; process RAM ≤ 6 GB cooked |
CPU (game thread): physics ≤ 2 ms, AI/population ≤ 2 ms, streaming/GC ≤ 1 ms amortised, audio ≤ 0.5 ms, multiplayer replication ≤ 1 ms.

## Scalability profiles (map onto TricityRendering's 7 profiles; collision never changes)
| Profile | HLOD distance | Foliage | Interiors | Shadows | Notes |
|---|---|---|---|---|---|
| Ultra-perf / laptop | shorter MainGrid range, earlier HLOD | ×0.5 | 1 | low | 16 GB RAM laptops |
| Medium (default) | default | ×1 | 2 | VSM medium | |
| High/Epic | default + higher LOD bias near | ×1.3 | 2 | VSM high | |
| Mobile (Android VehicleLab precedent) | separate cooked profile; R0/R1 + HLOD only beyond 300 m | ×0.3 | 0–1 | off | Antigravity |
Draw calls are the primary risk at distance → HLOD L1/L2 are the first architecture investment after the LOD chain (already verified).
