# M3.6 Performance report: Road Factory V4 pilot

**Test setup:** `/Game/Tricity_UT/Experiments/M36/LV_RoadFactoryV4_Pilot`, running as UnrealEditor `-game` (uncooked, development editor binaries). D3D12, NVIDIA GeForce RTX 4060, 1920×1080, VSync off, no FPS cap. The drives were run by TricityDriveTest with physical input blocked. Raw data: `D:\uegame\amityhorror_build\M36\harness\pilot_drives\out\raw_results.json`. Summary: `WorldCompiler/m36/M36_DRIVE_SUMMARY.json`.

## Frame time while driving across both v3↔v4 seams (path ≈ 485 m: 150 m legacy, 220 m v4, 120 m legacy)

| Run | Average fps | Frame p50 / p95 / p99 (ms) | GPU average / p95 (ms) | Game thread average (ms) | Render thread average (ms) | Hitches not caused by screenshots |
|---|---|---|---|---|---|---|
| NE 30 km/h | 207 | 4.27 / 6.18 / 8.83 | 3.19 / 3.82 | 2.32 | 3.68 | 0 |
| NE 60 km/h | 216 | 4.17 / 5.57 / 7.69 | 3.22 / 3.96 | 2.34 | 3.56 | 0 |
| NE 100 km/h | 189 | 4.59 / 7.51 / 10.09 | 3.18 / 3.99 | 2.48 | 3.82 | 0 |
| SW 60 km/h | 199 | 4.30 / 7.19 / 11.04 | 3.06 / 3.65 | 2.19 | 3.72 | 0 |

The worst frames (about 280–330 ms; p99.9) are all harness screenshot frames: every hitch event carries `during_screenshot: true`. No hitch came from streaming, shader compilation or PSO creation (`shader_jobs 0`, `pso_remaining 0`).

## Scene load during the drives (per-frame samples)

| Metric | Maximum | Average |
|---|---|---|
| Draw calls | 538 | ~345 |
| Triangles drawn | 382 K | – |
| VRAM in use (DXGI) | 874 MB | – |
| Process RAM | 2.2 GB | – |

## Cost of the v4 road itself (`M36_PERF_PROBE.json`)

| Item | Value |
|---|---|
| v4 visual triangles, 12 chunks, markings included | 2,194 (≈10 per metre of dual carriageway) |
| v4 collision triangles | 1,556 |
| v4 actors | 24 (12 visual and 12 hidden collision). One draw per material section: 6–7 sections per visual chunk |
| `M_RoadV4_Surface`, default permutation (kerb, gutter, footpath, soil) | 498 PS / 141 VS instructions, 5 texture samples |
| `MI_RoadV4_Asphalt_ChdAged` (baked-paint removal switch on) | 525 PS instructions, 9 texture samples |
| `M_RoadV4_Paint` (masked) | 410 PS instructions, 2 samples |
| Nanite | off (Android-safe, as with EXP01) |
| Roadside | 3,012 HISM instances in the map: v4 grammar 230 plus legacy context 2,718. 14 movable spot lights without shadows (placeholder lamps) |

## Assessment

- The v4 road is cheap in geometry and draw calls. Frame time is dominated by the shared environment (sky, clouds, Lumen) and the legacy context, not by the road.
- The surface shader costs about 500 instructions. That is acceptable on PC but too heavy for the Android target. M3.7 needs a mobile permutation: drop the custom wear/dust nodes, use one noise lookup, and keep the paint-removal samples off by authoring a clean asphalt texture.
- The 14 movable spot lights are a placeholder for lamp photometry. A production lamp should use a light function or emissive card plus a few shadowless lights per segment, with a cull distance.
- Not measured: cooked or Shipping builds, Android, and World Partition streaming of v4 chunks. The pilot map is a non-WP level with everything resident.
