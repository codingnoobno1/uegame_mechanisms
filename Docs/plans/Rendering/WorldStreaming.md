# Rendering — World Streaming & Claude HLOD Coordination

- **Strict Ownership Split:** Claude (`WorldCompiler/design/OpenWorldStreaming/`) exclusively owns World Partition spatial hash grid cell sizes, loading ranges, HLOD layers, and building LOD0–3 chains. `TricityRendering` **NEVER** creates a second competing HLOD layer or overrides Claude's WP conversion `.ini`.
- **Antigravity Contributions:** `1,008 m` macro-tile `0`-step `u16` Landscape streaming proxies, HISM vegetation/street-prop distance culling (`end_cull = 150–2,200 m`), and `ATricityBuildingInterior` (`ULevelStreamingDynamic`, `LoadRadius = 45 m`, `UnloadRadius = 60 m`) residency control.
- **Regional Skyline Proxies:** Ring 4 (`1.5–5.0 km`) renders lightweight non-colliding distant landmark silhouettes (`Amity`, `Elante`, `CP67`, `Shivalik Ridge`) without keeping interior geometry resident.
