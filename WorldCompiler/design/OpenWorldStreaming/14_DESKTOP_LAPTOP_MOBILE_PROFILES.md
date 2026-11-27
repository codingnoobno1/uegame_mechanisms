# 14 · Desktop / laptop / mobile profiles

## 1. Hardware (verified locally where possible)
| Profile | Hardware | Verified? |
|---|---|---|
| Desktop dev | i7-14700F (20C/28T), RTX 4060 8,188 MiB (driver 610.88), 16,219 MB RAM, project on SATA SSD (Crucial BX500) with 15 GB free, NVMe C: with 23 GB free | **VERIFIED** (nvidia-smi, CIM); disk throughput **UNMEASURED** |
| Laptop | Ryzen 5 7040U, 16 GB, iGPU | user-reported, UNVERIFIED |
| Android | Samsung SM-A176B, Mali-G68, Vulkan; VehicleLab APK ~45 fps | from project memory/notes; re-measure |

## 2. Targets (PROPOSED; none achieved yet)
| Metric | Desktop 1080p | Laptop low | Android |
|---|---|---|---|
| Frame rate | 60 fps (16.67 ms), p99 ≤ 20 ms | 30 fps (33.3 ms) | 30 fps (device-specific) |
| Max streaming hitch | 50 ms | 100 ms | 100 ms |
| Rendering | Lumen + VSM (current project defaults), Nanite optional for landmarks | Lumen off, shadow maps, scalability Medium/Low | no Nanite, no Lumen, no VSM; conventional LOD + HLOD; simplified materials and lighting |
| Texture pool | 3,072–3,584 MB, to validate | ≤ 2,048 | 512 (current Android_Low) |
| WP | MainGrid 128/384 + TerrainGrid 256/768 (experiment C) | same grids; `wp.Runtime.OverrideRuntimeSpatialHashLoadingRange` lower | ranges ≈ 0.5× desktop; HLOD from 300 m |
| Interiors | ≤ 3 resident | ≤ 2 | 1 |

Full numeric matrix: `registries/performance_acceptance_matrix.json`.

## 3. Verified baseline to beat
- PG hero GPU p50 3.93–6.54 ms, 130–569 draws, VRAM 795–1,136 MB (run_03).
- 100-PG lab street view GPU 6.73 ms, 729 draws.
- These come from **isolated lab maps**, not the city. Android PG numbers do not exist yet.

## 4. Tools (5.3, verified to exist)
- `stat unit / gpu / rhi / streaming / levels / memory`.
- Unreal Insights (UnrealTraceServer present).
- `ProfileGPU`.
- `wp.Runtime.ToggleDrawRuntimeHash2D / ToggleDrawStreamingSources / ToggleDrawStreamingPerfs`.
- `wp.Runtime.HLOD 0|1`.
- Texture streaming view modes.
- `memreport -full`.

**Rule:** never claim an unmeasured number.
