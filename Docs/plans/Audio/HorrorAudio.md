# Audio — Horror Spatial Tension & Silence Design

- Event-driven cues triggered via `Tricity.Event.Horror.*` (`IsolatedFootstep`, `HeavyWoodDoor`, `DistantKnock`, `AmbientDropSilence`, `StingerLow`).
- Strict concurrency cap (`MaxActive = 4`) so tension cues remain crisp and spatially legible rather than muddy.
