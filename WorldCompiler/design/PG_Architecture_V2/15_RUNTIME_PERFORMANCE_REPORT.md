# 15 · Runtime performance report

## Baseline measured so far (VERIFIED, Shipping B1, EOW_Lab, RTX 4060, Epic preset, 1600×900 window)
| View | FPS (overlay) | Frame / GPU | Draw calls | Tris | Working set |
|---|---|---|---|---|---|
| outside the PG with car (`B1_shipping_exterior_with_car.png`) | 79.6–80.3 | 12.5 / 12.1 ms | 300 | 310 K | ≈ 1.2 GB |
| corridor (`B1_shipping_corridor.png`) | 69.8 | 14.3 / 13.7 ms | 262 | 111 K | ≈ 1.0 GB |
| bedroom (`B1_shipping_bedroom.png`) | 61.5 | 16.3 / 15.8 ms | 272 | 113 K | ≈ 1.0 GB |
Values read from the in-game perf overlay in the screenshots; VRAM ≈ 3.2–3.3 GB of 7.2 GB.

## Premium PG acceptance run (pending — doc 18)
Continuous route in the packaged build and the editor (`run_pkg_test.ps1` + drive/walk specs): road approach → exterior before interior
load → vehicle approach, park, exit → walk in → corridor → bedrooms → bath/kitchen → stairs → terrace → exit → beyond release radius
(memory released) → return/reload → rapid repeats → teleport → two multiplayer clients in different buildings.
Recorded per segment: interior load latency (Requested→Ready), collision readiness time, CPU/GPU frame time, draw calls, RAM, VRAM,
texture memory, hitches (> 33 ms), HLOD transitions. Budget targets (proposal): premium PG interior ≤ +150 draw calls and ≤ +80 MB
texture memory over the B1 interior; no hitch > 50 ms at Ready.
