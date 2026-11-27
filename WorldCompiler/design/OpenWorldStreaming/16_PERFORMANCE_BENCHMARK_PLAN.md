# 16 · Performance benchmark plan (standalone / packaged Development builds)

**Rules:**
- Results come from **standalone `-game` or packaged Development builds**; no PIE-only claims.
- Leave the PC idle during runs (Edge GPU activity caused the earlier hitches).
- Do not run while another Unreal process is cooking.

## Routes (on the connected road network, clipped to the region; one-way rules respected)
From `registries/benchmark_route_registry.json`. Network: 316 open vehicular roads → 1,016 nodes, **5 connected components** (largest 86 %).

| Route | Length | 256 m cells crossed | Purpose |
|---|---:|---:|---|
| R1 pilot residential loop | 1,340 m | 7 | walk / slow drive |
| R2 west–east crossing | 1,636 m | 9 | continuous drive across many cells |
| R3 Airport Road high speed | 3,358 m | 16 | 90 km/h, skyline view |
| R4 pilot → Marbella candidate | 530 m | 2 | landmark approach |
| R5 south–north crossing | 3,553 m | 11 | crossing incl. Amity frontage |

## Stress tests and acceptance
| # | Test | Acceptance (PROPOSED) |
|---|---|---|
| 1 | Residential walk R1 | p95 ≤ 16.7 ms desktop; 0 load failures |
| 2 | Continuous drive R2 at 50 km/h | max hitch ≤ 50 ms; 0 missing collision |
| 3 | High-speed R3 at 90–120 km/h | no visible pop of terrain or roads; cells READY before entry (telemetry) |
| 4 | Crossing many WP boundaries | cell activation p95 measured; no thrash (hysteresis) |
| 5 | Sudden reversal mid-R2 | no unload/reload of the cell just left within 2 s |
| 6 | Approach to commercial district | draws ≤ budget; texture over-budget 0 |
| 7 | Looking at skyline landmarks | skyline layer always visible; ≤ 30 draws |
| 8 | Enter/exit a PG | interior visible ≤ 1 s after the door; no empty-window frame |
| 9 | Exterior → rooftop | no interior loads triggered by height alone |
| 10 | Rapid 360° camera rotation | no HLOD/actor flicker |
| 11 | Teleport pilot ↔ NE complex | no fall-through; wait-for-ready ≤ 5 s (measure) |
| 12 | Repeated traversal ×10 R2 | memory growth ≤ 150 MB |
| 13 | Cold-cache start (cleared DDC/PSO) vs warm | record shader-compile hitches; PSO cache plan |
| 14 | Dense foliage block | GPU ≤ budget |
| 15 | Night lighting | window emissives; no light-count spike |
| 16 | Low memory (`-memory` cap or second app) | no crash; graceful mip drop |
| 17 | Delayed asset loading (`wp.Runtime.MaxLoadingStreamingCells 1`) | proxies stay; no holes |

**Record:** avg fps, 1 % low, p95/p99/max frame ms, GT/RT/GPU ms, draws, tris, resident textures, VRAM, RAM, streaming request latency, cell activation latency, load failures, max hitch, memory after traversal. Use Insights traces (`-trace=cpu,gpu,frame,loadtime,file`) plus the existing `UTricityDriveTestSubsystem` harness, extended with WP cell telemetry.
