# Audio — Native UE 5.3.2 Audio Mixer & MetaSounds Architecture

- **Engine Choice:** Native Unreal Audio Mixer + Sound Waves + Sound Cues + **MetaSounds** + Submixes (`Master` → `SFX`, `Ambience`, `Vehicle`, `Footsteps`, `Dialogue`, `VoiceChat`, `Music`, `UI`, `HorrorFX`).
- **No Redundant Middleware:** Rejects adding FMOD, Wwise, miniaudio, or OpenAL Soft simultaneously; evaluates built-in UE 5.3 **Steam Audio** strictly as an optional spatialization/occlusion plugin.
- **Orchestrator:** `UTricityAudioManagerSubsystem` (`TricityAudio` plugin) handles surface footsteps, regional ambient crossfades, vehicle audio hooks, concurrency budgets, and lazy soft-object sound streaming (never loading all audio at startup).
