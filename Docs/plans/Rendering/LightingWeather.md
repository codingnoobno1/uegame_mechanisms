# Rendering — Lighting & Tricity Weather Integration

- Reuses verified `UTricityEnvironmentSubsystem` (`ClearSummerDay`, `GoldenHourEvening`, `OvercastMonsoon`, `ActiveMonsoonRain`, `WinterMorningMist`, `Night`) and `MPC_TricityEnvironment`.
- Keeps `r.Lumen.HardwareRayTracing=0` on 8 GB RTX 4060 GPUs; switches cleanly between CSM (`Medium` and below, `160+ FPS` verified) and VSM (`High+`, `83.8 FPS` verified).
- Night lighting limits shadow-casting streetlights via distance fade (`<= 80 m`) and uses unshadowed emissive fixtures beyond `80 m` to hold draw calls `< 1,400`.
