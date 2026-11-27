# 02 · GitHub repository evaluation

Metadata comes from the public GitHub REST API, fetched anonymously on 2026-11-25 (`gh` CLI is not installed, so curl was used). LICENSE files were read directly where present.

| Repo | Licence (verified) | Commit (default branch head) | Activity | Language | What it is |
|---|---|---|---|---|---|
| `gta-reversed/gta-reversed` | **None declared** (API `license: null`; no LICENSE file at root, 404) | `bc4d03d4189e8bd59e65dfa719f66f87f77535db` (2026-11-24) | active, ~1.4k stars | C++ | Function-by-function reimplementation of GTA SA 1.0 US, hooking the original exe |
| `LakoMoor/openSA` | **MIT** | `4ec5242c8cbdb628566ea6459d2658b4b40c0d3f` (2026-10-31) | early stage, 2 stars | C++ (librw) | Data/streaming layer + viewers; "not a playable game"; streamer is synchronous with no memory budget yet (README) |
| `Avatarchik/opensa` | **AGPL-3.0** | `d30f4e8ad2d41a9c7965c1416d7e857b5ef5f7e6` (2026-06-25) | 16 stars | TypeScript / three.js | Browser engine compatible with RenderWare assets; grid HD/LOD rings; `tools/lod-generator` (per-cell merge + QEM decimation + atlas) |
| `zeux/meshoptimizer` | **MIT** | `8547fc321b782a2235dfc14c65a346a640544cd8` (2026-11-21), release **v1.3** (2026-09-25) | mature, ~8.9k stars | C++ | Simplification (attribute-aware, permissive, lock-border), vertex cache/fetch/overdraw optimization, quantization, compression, meshlets |
| `goonJungus/gta-sa-cpp` | **MIT text** in LICENSE (API reports NOASSERTION because of an extra paragraph excluding Rockstar assets) | `7116b9b5638f3a056fbbc2e35e8e96cf10e8c05c` (2026-11-04) | 4 stars; README progress 14% | C++20 (D3D) | Port reading a user-owned SA install; LOD swapping, adjustable draw distance, parent TXD chains, collision audit |

## Per-repo assessment

### gta-reversed
- **Relevant files:**
  - `Streaming.cpp`: request lists, channels, eviction, `LoadScene`, velocity prefetch.
  - `Renderer.cpp`: visibility, LOD, fade, frustum sector scan.
  - `IplStore.cpp`, `ColStore.cpp`: placement and collision streaming with velocity offset.
  - `World.h`: sector constants.
  - `StreamingInfo.h`: states and flags.
- **Maturity:** high. It runs with the original game.
- **Licence status:** no licence is granted. The code also derives from a proprietary binary.
- **Use:** **educational reference only.** No code, constants tables or data are copied into the project. Doc 01 records concepts in our own words.

### LakoMoor/openSA (MIT)
- **Use:** an independent statement of the same SetupMapEntityVisibility distance rule. Its README notes no culling, tunnels or fade yet.
- **Suitability for UE 5.3:** none as a dependency, because it targets the librw runtime.
- **Value:** reference only. It is MIT, but adds nothing UE lacks.

### Avatarchik/opensa (AGPL-3.0)
- **Use:**
  - The streaming plan (009) documents HD/LOD rings over a grid, with cell caching and dispose-on-unload.
  - `lod-generator` describes per-cell merged LOD meshes with texture atlases ("cf. GTA V SLOD").
- **AGPL is incompatible** with shipping this proprietary game. **Concept reference only. Do not copy code.**

### zeux/meshoptimizer (MIT, v1.3)
- **Use:** the only candidate **production dependency**. It could serve an **offline WorldCompiler step** that simplifies building massing or generates custom proxies while preserving attributes (UVs and normals) and borders (silhouette).
- **Not needed for Phase 3 start:** UE 5.3 already has mesh reduction, HLOD MeshSimplify and MeshApproximate.
- **Install decision:** requires approval (pip/CMake install; no install done).

### goonJungus/gta-sa-cpp (MIT)
- **Use:**
  - Reference for draw-distance and LOD residency as reimplemented with modern D3D.
  - Shows parent TXD chains, a practical case for shared texture dictionaries (shared trim sheets).
- **Maturity:** low (14%).
- **Status:** reference only.

## Rules applied
- No Rockstar assets, textures, models or reverse-engineered code are imported. Nothing was downloaded into the project tree. Sources were fetched only to the session scratchpad and read as text.
- Only generic concepts are used: grids, LOD links, proxy-until-ready, velocity prefetch, collision-first, load-scene for teleport, LRU budgets. All of these are standard open-world techniques that UE implements natively (03).
