# Rendering — Texture Streaming & Mip Budgeting

- **Packed ORM Standard:** `T_*_ORM` (`R=AO`, `G=Roughness`, `B=Metallic`, `TC_Masks`, `sRGB=False`) cuts desktop texture fetches from `5 → 3` (`1` on `M_Tricity_MobileSurface`).
- **Resolution Policy:** `2048²` hero surfaces on Windows (`LOD Bias +1` → `1024²` on Android), `1024²` secondary bark/foliage/ripples, **zero blind `4096²`**.
- **Pool Sizing:** Profile-driven `r.Streaming.PoolSize` (`512 MB` Android Low → `2560 MB` Windows Medium → `4608 MB` Epic) monitored against `r.Streaming.PoolSize` pressure telemetry (`StreamingPoolUtilization01`) inside `UTricityAdaptiveQualitySubsystem`.
- **Loading & UI Unload:** Full-screen loading artwork and menu backgrounds use `TSoftObjectPtr<UTexture2D>` released immediately upon transition completion.
