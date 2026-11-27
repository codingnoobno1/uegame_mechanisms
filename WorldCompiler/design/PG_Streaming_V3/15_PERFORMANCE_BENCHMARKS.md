# 15 · Performance benchmarks

Measured so far (VERIFIED, Shipping B1 / B1+P2, EOW_Lab, RTX 4060):
| Capture | Frame / GPU | Draw calls | Tris | RAM | VRAM | Source |
|---|---|---|---|---|---|---|
| outside PG with car (overlay) | 12.5 / 12.1 ms | 300 | 310 K | ≈ 1.2 GB WS | 3.3 GB | `B1_menu_t12.png` |
| corridor (overlay) | 14.3 / 13.7 ms | 262 | 111 K | ≈ 1.0 GB | 3.2 GB | `B1_lab_t10.png` |
| doorway view from street, harness stats (B1+P2) | p50 21.7 ms, p95 33.6 ms, p99 400 ms (load hitch); GPU p50 20.1 ms | 232 avg | 28 K | 951 MB | 2.6 GB | `P2_tests/views/raw_results.json` |
To measure in the lab (per test segment): exterior-only memory, loaded-interior memory, memory after unload (loaded objects vs
shared/cached assets distinguished with `obj list` / `memreport -full` deltas in a Development build), Requested→GeometryLoaded→
CollisionReady→Ready times (streamer telemetry), frame-time percentiles, hitches, GPU/game thread, draw calls, texture memory,
lighting cost (`stat gpu` lights/shadows), window glass cost (translucency pass), HLOD transitions. Unreal Insights traces
(`-trace=cpu,gpu,frame,loadtime,file`) in the Development build; Shipping for final numbers.
