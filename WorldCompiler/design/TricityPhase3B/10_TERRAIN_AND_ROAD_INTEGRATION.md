# 10 — Terrain and Road Integration Architecture

- **Authoritative Registries:** [`terrain_tile_registry.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/terrain_tile_registry.json), [`road_grading_registry.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/road_grading_registry.json), [`building_grounding_registry.json`](file:///D:/uegame/amityhorror/WorldCompiler/design/TricityPhase3B/building_grounding_registry.json)
- **Compiler:** [`compile_sector82a_v2.py`](file:///D:/uegame/amityhorror/WorldCompiler/compile_sector82a_v2.py) (`v2.1.0-stab-sector82a`)
- **Two-Tile UE Builder:** [`build_two_tile_pilot_ue.py`](file:///D:/uegame/amityhorror/WorldCompiler/tricity/build_two_tile_pilot_ue.py)

## 1. Global Lattice, Datum & Resolution Caveat

| Layer | Dimensions / Spacing | Alignment Invariant |
|---|---|---|
| **Landscape Component** | `252 m` (`2 × 2` subsections × `63 × 63` quads @ `2.0 m/quad`) | Exact UE 5.3.2 native Landscape component multiple |
| **Canonical Macro-Tile (`MT_*`)** | `1,008 × 1,008 m` (`4 × 4` components, `505 × 505` verts) | Global Amity-origin grid `ix = floor(x/1008), iy = floor(y/1008)` |
| **Sector 82A Region (`2×2` macro-tiles)** | `2,016 × 2,016 m` (`1009 × 1009` verts, `128 m` shared halo) | Covers `MT_m001_m001`, `MT_m001_p000`, `MT_p000_m001`, `MT_p000_p000` |
| **Vertical Datum** | **`H0 = 299.593 m` EGM2008 (`EPSG:3855`)** | Shared across Sector 82A, Sukhna Lake (`+52.907 m` local), and corridor |
| **Vertical Quantization** | `ZScale = 200.0` → **`1.5625 cm` / `uint16` step** | Identical scale across all regions so macro-tile borders match bitwise |

> **Honest Resolution Caveat:** The `2.0 m` Landscape vertex grid is interpolated from **`30 m` Copernicus GLO-30 DSM** (`Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif`) after bare-earth building-roof suppression (`smooth_sigma = 4.0 m`) and road/pad engineering grading. The `2.0 m` spacing faithfully models smooth longitudinal road profiles, drainage swales, and building pads, but does **not** represent `2 m` field-survey micro-topography outside graded road corridors and footprints.

## 2. Bit-Exact Macro-Tile Seam Continuity

Adjacent macro-tiles share a `128 m` compilation halo and are sliced directly from the same globally quantized `uint16` elevation field before export. Verified internal macro-tile border step counts across Sector 82A (`terrain_tile_registry.json`):

- `MT_m001_m001 ↔ MT_p000_m001` (`X = 0.0 m`): **`0` `uint16` steps (`0.0000 cm`)**
- `MT_m001_p000 ↔ MT_m001_m001` (`Y = 0.0 m`): **`0` `uint16` steps (`0.0000 cm`)**
- `MT_m001_p000 ↔ MT_p000_p000` (`X = 0.0 m`): **`0` `uint16` steps (`0.0000 cm`)**
- `MT_p000_p000 ↔ MT_p000_m001` (`Y = 0.0 m`): **`0` `uint16` steps (`0.0000 cm`)**

## 3. Two-Pass Engineering Grading & Stabilization Integration

Reusing every verified lesson from [`SukhnaStabilization/02_TASK2_3_TERRAIN_AND_ROAD_STABILIZATION.md`](file:///D:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/02_TASK2_3_TERRAIN_AND_ROAD_STABILIZATION.md):

1. **Pass 2A — Road Corridor Grading FIRST:**
   - Bare-earth road reference (`sigma = 20.0 m`), longitudinal grade caps (`6.0%` arterial, `8.0%` local target), divided carriageway cross-slope (`<= 2.5%`), roundabout plane tilt (`<= 2.0%`).
   - Under-asphalt sub-base lowered `-11 cm` with `2×2` bilinear ceiling clamped `<= asphalt - 7 cm` (`61,163` DEM guard-clamped pixels) and `10 m` verge batter transition.
   - **Verified Sector 82A Metrics:** `0` buried asphalt vertices across all `211` road tiles (`463,543.2 m²` asphalt); minimum asphalt clearance `+6.24 cm` regional / `+6.25 cm` southern pilot (`p50 = +7.85 cm`); `0` abrupt grade kinks `> 5%`; `0.00 cm` max junction seam across `416` junctions (`2,820` connections).
   - **Kerb & Overlap Suppression:** Mountable beveled kerbs (`11.31°` bevel, `35 cm` width, `7 cm` rise, `2.5 m` end tapers) with `1,453` spatially overlapping kerb samples suppressed at junctions/medians.
2. **Pass 2B — Building Foundation Grading SECOND (Roads & Water Protected):**
   - Grades terrain pads beneath all `1,370` M1 building footprints without modifying graded road corridors or water surfaces.
   - **Verified Metrics:** `0` buried ground floors and `0` floating plinths across all `1,370` M1 footprints (`63` pilot + `43` construction + `1,095` context + remainder), `15/15` boundary walls grounded, `3/3` enterable hero entrances verified (`24.9–33.9 cm` smooth stoop rise from `1.5 m` apron).
3. **Bridges, Overpasses & Underpasses Contract:**
   - Bridge decks (`bridge_deck` layer) remain strictly separated from underlying terrain/water grading and use `CTF_USE_COMPLEX_AS_SIMPLE` (`BlockAll`) collision without pulling terrain up to deck height.
4. **Mandatory UE 5.3.2 Physics & Culling Rules:**
   - Colliding layers (`asphalt`, `bridge_deck`, `kerb`, `pavement`): `CTF_USE_COMPLEX_AS_SIMPLE`, `double_sided_geometry = True`, followed by `enable_section_collision(sm, False, 0, 0) -> True` so Chaos actually cooks the TriMesh.
   - Non-colliding visual layers (`marking`, `footpath`, `visual_skirt`): strictly `NO_COLLISION` (`NoCollision`) to prevent dual-surface tire snagging and roadside cliff walls.
   - Landscape GPU culling workaround (`landscape.SupportGPUCulling=0`, `landscape.EnableGPUCulling=0`) remains permanently enforced in `Config/DefaultEngine.ini` and C++ (`AmityGraphicsSettings.cpp`) to avoid UE 5.3.2 LWC blue terrain voids.
