# Audio — Spatialization & Optional Steam Audio Evaluation

- **Baseline:** Native Unreal distance attenuation, panning, focus/priority curves, and low-pass occlusion line traces (`<= 4` traces/sec per active near emitter).
- **Optional Phase 2 (`SteamAudio`, Apache 2.0, built-in UE 5.3 plugin + Android `arm64` `.so`):** Enable selectively for HRTF binaural horror interiors, PG corridors, and doorway occlusion — **NEVER** run full geometric acoustic simulation on distant exterior city blocks (`> 60 m`).
