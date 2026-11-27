# 14 — Performance Budget (RTX 4060 desktop, 1080p, 60 FPS target)

## Graphics configuration to document per benchmark
Scalability profile (currently "Medium" in the HUD of user screenshots), Lumen GI + reflections ON (`DefaultEngine.ini` r.DynamicGlobalIlluminationMethod=1, r.ReflectionMethod=1), VSM ON, TSR/TAA, VSync state, frame cap, resolution scale. User sessions run with a 60 FPS cap; harness runs uncapped — never mix.

## Measured today (not targets)
| Source | Avg FPS | 1 % low | Draw calls | VRAM | RAM | Notes |
|---|---|---|---|---|---|---|
| RefKit lab (12 views) | 262–293 | — | 88–183 | 762–827 MB | — | tiny lab |
| EXP01 hybrid drives (2.8 km crop) | 275–287 | 188–207 | 465–741 | 1.21–1.34 GB | 2.6–2.9 GB peak | uncapped, editor -game |
| EXP01 views 2 km→10 m | 253–314 | — | 285–1,526 | 0.71–1.21 GB | — | |
| User screenshot (free-roam/EXP01 play) | 60 (capped) | 55 | 363 | 1.44 GB (tex 840 MB) | 1.23 GB | GPU 3.6 ms |

## Proposed budget at 60 FPS (16.6 ms), to validate in M3.6/M3.7
| Item | Proposed budget (target, not measured) |
|---|---|
| GPU frame | ≤ 11 ms at 120 km/h on pilot (headroom for traffic/weather) |
| Game thread | ≤ 8 ms |
| Render thread | ≤ 8 ms |
| Draw calls (road + roadside in view) | ≤ 1,500 total scene, roads+markings ≤ 250 |
| Visible triangles | ≤ 4 M (non-Nanite path) |
| VRAM | ≤ 4.5 GB of 8 GB (texture pool ≤ 2.5 GB) |
| System RAM (packaged) | ≤ 6 GB |
| Road meshes per km | ≤ 12 (merged per 252 m chunk × LODs) |
| Material instances (roads) | ≤ 40 shared |
| Decals in view | ≤ 300 |
| Roadside HISM instances loaded | ≤ 60 k per active area |
| Collision | complex mesh per chunk, ≤ 30 k tris/chunk |
| Streaming | no hitch > 50 ms at 120 km/h; detail ready before entry (EXP01 metric) |
| Packaged size | road pilot delta ≤ 300 MB |

## Lower-spec / Android
Keep the non-Nanite path; per-profile LOD bands; marking dash LOD beyond 300 m.

## Rule
No improvement claims without before/after measurements on the same paths, camera positions and settings (doc 16).
