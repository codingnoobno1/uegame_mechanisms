# 04 · Landscape Architecture & TerrainCompiler Design (Phase 3)

This document specifies the `TerrainCompiler` subsystem, UE 5.3.2 native Landscape + Landscape Streaming Proxy architecture, Edit Layers stack, incremental tile rebuilding, manual overrides, and safe player spawning.

---

## 1. Compiler Tile Grid vs. UE Landscape Component Alignment

Direct verification in `01_EXISTING_TERRAIN_AUDIT.md` proved:
- **Compiler feature tiles:** All `256` tiles in `mohali_82a_amity` are **`128 × 128 m`** (`ix, iy ∈ [-8, 7]`, total span `[-1024, +1024] m` = `2,048 × 2,048 m`), clipped at `±1000 m` (outer tiles have `104 m` active span).
- **UE 5.3.2 valid Landscape components (`63 × 63` quads/section, `2 × 2` sections/component at `ScaleXY = 100.0` cm):** Each component is **`126 × 126 m`**, and a `16 × 16` component Landscape (`2017 × 2017` vertices) spans **`2,016 × 2,016 m`** (`[-1008, +1008] m`).

### Architectural Decision: Decouple Grids; Never Distort Landscape XY Scale
**Rule:** Keep UE Landscape at exact **`ScaleXY = (100.0, 100.0)`** (`1.000 m/quad`). Do **NOT** scale the Landscape by `128 / 126 = 1.015873...` to force `126 m` components onto `128 m` compiler tiles.

| Aspect | Exact `1.00 m/quad` (`126 m` Component) — **CHOSEN** | Distorted `1.015873 m/quad` (`128 m` Component) — **REJECTED** |
|---|---|---|
| Coordinate mapping | Exact integer UTM metre ↔ vertex lookup | Non-terminating float drift across 15+ km Tricity |
| Weightmap & road mask rasterization | Exact `1.0 m` pixel alignment with zero resampling blur | Fractional pixel shear across kerbs and riverbanks |
| Material UV texel density | Exact `100 uu = 1 m` world-aligned match with Roads V2 | `1.59%` scale mismatch between terrain and road textures |
| World Partition streaming | Cleanly grouped into `TerrainGrid` proxies (`252 m` or `504 m`) independent of `MainGrid` (`128 m`) | Unnecessary coupling; WP already supports multiple runtime grids |

### Sector 82A vs Multi-Region Landscape Footprint
- **`mohali_82a_amity` (`[-1000, +1000] m`):** `2017 × 2017` vertices (`16 × 16` components = `2,016 × 2,016 m`, `[-1008, +1008] m`), covering 100% of the active region with an `8 m` apron. (Roads V2 will enforce strict region clipping so zero road triangles spill outside `[-1000, +1000]` as `T_m0009_m0006` currently does.)
- **Future Multi-Sector Tricity (`20 × 20 km`):** Partition macro terrain into `4033 × 4033` (`4,032 × 4,032 m`, `32 × 32` components) or `2017 × 2017` (`2,016 × 2,016 m`) geographic Landscape regions snapped to multiples of `2,016 m` (or `4,032 m`) from the shared origin, sharing the exact border vertex row/column.

---

## 2. Native UE 5.3.2 Landscape & Streaming Proxy Architecture

In `Tricity_Master` (World Partition enabled):
1. **Master Actor (`ALandscape`):** One `ALandscape` actor per region (or unified Tricity Landscape) storing shared Landscape settings:
   - `bCanHaveLayersContent = true` (Edit Layers enabled — verified property on `ALandscape`, `Landscape.h:461`).
   - `LandscapeMaterial = /Game/Tricity_UT/Environment/Materials/MI_TricityLandscape_Master`.
   - `ComponentSizeQuads = 126`, `SubsectionSizeQuads = 63`, `NumSubsections = 2`.
   - `ActorScale3D = (100.0, 100.0, 200.0)` (`ZScale = 200.0`, `±512 m` span, `1.5625 cm` step).
   - `CollisionMipLevel = 0`, `SimpleCollisionMipLevel = 0` (full 1 m collision fidelity for Chaos vehicles and tyres!).
2. **Landscape Streaming Proxies (`ALandscapeStreamingProxy`):**
   - UE 5.3 World Partition automatically partitions `ALandscape` into `ALandscapeStreamingProxy` ExternalActors according to **World Partition Landscape Grid Size** (`WorldPartitionLandscapeGridSize`).
   - **Recommended Proxy Grid Size:** **`2` components per proxy (`252 × 252 m` per proxy)** → `8 × 8 = 64` streaming proxies for `mohali_82a_amity` (or `4` components = `504 × 504 m` → `4 × 4 = 16` proxies if lower actor overhead is preferred on mobile; benchmark both in M6/M7).
   - Each proxy is **spatially loaded (`bIsSpatiallyLoaded = true`)** on dedicated runtime grid **`TerrainGrid`** (`CellSize = 25600` cm / `256 m`, `LoadingRange = 76800` cm / `768 m` on Windows, `38400` cm / `384 m` on Android Low — see `13_WORLD_PARTITION_STREAMING.md`).
   - Because `TerrainGrid.LoadingRange` (`768 m`) is strictly greater than `MainGrid.LoadingRange` (`384 m`), **terrain ALWAYS loads ahead of buildings, roads, and vehicles**.

---

## 3. Landscape Edit Layers Stack (Non-Destructive Compilation)

Enabling `bCanHaveLayersContent = true` cleanly separates deterministic procedural layers from artist overrides:

| Order | Edit Layer Name | Owner | Regeneration Behavior | Contents |
|---:|---|---|---|---|
| `0` | `TRC_Base_DEM` | `TerrainCompiler` | Overwritten deterministically on DEM/filter changes | Reprojected, bare-earth filtered Copernicus GLO-30 heightmap + base biome weightmaps |
| `1` | `TRC_Hydro_Carve` | `HydrologyCompiler` | Overwritten deterministically on OSM hydrology changes | Riverbed/canal/lakebed depressions (`Δz <= 0`), bank slopes, `RiverbedSediment` & `WetSoil` weightmaps |
| `2` | `TRC_Infra_Grading` | `TerrainCompiler` (Roads + Buildings) | Overwritten deterministically on road/building changes | Road corridor cut/fill benches, `-0.04 m` under-asphalt subgrade clearance, building terraced pads, `UrbanGround`/`Gravel` verge weightmaps |
| `3` | `TRC_Exclusion_Amity` | `TerrainCompiler` (`landmark_overrides.json`) | Overwritten deterministically | Flat `Z = 0.0 m` plateau inside `amity_campus` (`r = 230 m`) with smooth `25 m` cosine apron (`230 → 255 m`) |
| `4` | `TRC_Manual_Overrides` | **Human Artists / Level Designers** | **NEVER OVERWRITTEN BY COMPILER** (locked & preserved!) | Hero landmark sculpting: Sukhna Lake bund/promenade details, custom cliffs, park mounds, hand-painted transitions |

> **Packaged Build Note:** Landscape Edit Layers are composited at editor time in UE 5.3. Cooked builds for Windows and Android bake the final flattened heightmap/weightmaps directly into each `ALandscapeStreamingProxy`, adding zero runtime GPU overhead.

---

## 4. Headless Automation Bridge (UE 5.3.2 C++ vs Python Reality)

Direct inspection of UE 5.3.2 engine headers (`LandscapeProxy.h:1220`, `Landscape.h:285`, `LandscapeEditorUtils.h:15–29`) verified:
- UE 5.3's Python API exposes `ALandscapeProxy.landscape_import_heightmap_from_render_target` and export helpers, **NOT** `ALandscapeProxy::Import(...)`, `ALandscape::CreateLayer(...)`, or `LandscapeEditorUtils::SaveLandscapeProxies(...)`.
- Driving Landscape import via simulated Editor UI clicks fails in headless `-nullrhi` automation.

### Solution: Thin Editor-Only C++ BlueprintFunctionLibrary (`UTricityTerrainEditorLibrary`)
Add one `WITH_EDITOR` C++ library (`TricityTerrainEditorLibrary.{h,cpp}`) exposing `UFUNCTION(BlueprintCallable)` functions invoked from `build_ue_world.py`:

| Function | Underlying UE 5.3.2 C++ API (Verified in Engine Headers) |
|---|---|
| `ImportOrUpdateLandscapeFromManifest(FString ManifestJsonPath)` | Reads `.r16` (`TArray<uint16>`) and `.r8` weightmaps (`TArray<uint8>`), spawns/finds `ALandscape`, calls `ALandscapeProxy::Import(Guid, MinX, MinY, MaxX, MaxY, NumSubsections, SubsectionSizeQuads, HeightDataPerLayer, ..., MaterialLayerInfos, ...)` |
| `UpdateEditLayerRegion(ALandscape* Target, FName LayerName, FIntRect VertexRect, TArray<uint16> SubHeightData)` | Uses `FLandscapeEditDataInterface` + `ALandscape::SetEditingLayer(LayerGuid)` to incrementally patch ONLY dirty components without touching `TRC_Manual_Overrides` |
| `SaveAllLandscapeProxies(ALandscape* Target)` | Calls `LandscapeEditorUtils::SaveLandscapeProxies(Proxies, WorldPartition)` so One-File-Per-Actor `.uasset` packages save cleanly headless |
| `PurgeStaleTemplateHLODs(UWorld* World)` | Destroys the `49` stale `OpenWorld_MainGrid_*` `AWorldPartitionHLOD` actors (only invoked during planned M7 migration of `Tricity_Master`) |

---

## 5. Shared `TerrainElevationProvider` Contract

Every downstream compiler stage (`Roads V2`, `Building Foundations`, `HydrologyCompiler`, `VegetationCompiler`, `validate_world.py`) MUST query the **exact same elevation surface**:

### 5.1 Offline Python Provider (`WorldCompiler/tricity/terrain_provider.py`, Zero Dependencies)
- Reads compiled `elevation_grid.f32` (raw little-endian float32 `[H, W]`) + `terrain_manifest.json` using Python stdlib `array` / `mmap` (runs identically in Python 3.13, `.venv`, and UE Python 3.9.7!).
- **Core Methods:**
  - `height_m(x_m, y_m) -> float`: Exact **barycentric triangle interpolation matching Unreal's Landscape quad split** (`(0,0)→(1,1)` diagonal), preventing `10–20 cm` diagonal discrepancy on steep slopes.
  - `normal(x_m, y_m) -> (nx, ny, nz)` & `slope_deg(x_m, y_m) -> float`: Analytical triangle normal matching UE's collision quad.
  - `layer_weights(x_m, y_m) -> dict[str, float]`: Reads compiled 8-bit weightmap values at `(x, y)` for vegetation surface validation.
  - `quantized_height_m(x_m, y_m) -> float`: Simulates UE 16-bit quantization at `ZScale` so offline checks know the exact quantized UE collision surface.

### 5.2 Runtime UE C++ Provider (`UTricityTerrainQuerySubsystem`)
- Wraps `ALandscapeProxy::GetHeightAtLocation(WorldPos)` with fallback to `LineTraceSingleByChannel(ECC_WorldStatic)` for bridges/decks/overpasses.
- Used by safe player spawning, vehicle reset (`BackSpace`), mission/NPC spawning, and future Amity Level Instance docking.

---

## 6. Deterministic Generation, Incremental Rebuilding & Manual Overrides

### 6.1 Determinism & Content Hashing
- `terrain_manifest.json` stores per-component SHA-256 hashes (`components[cx, cy].height_sha256`, `weight_sha256`) alongside input dataset hashes (`dem_sha256`, `roads_sha256`, `buildings_sha256`, `waterways_sha256`, `overrides_sha256`, `generator_version`).
- Re-running `compile_terrain.py` with unchanged inputs rewrites **0 component payloads** and preserves bit-identical `content_sha256`.

### 6.2 Incremental Component Rebuilding
- When a single road, building, or override polygon changes, `TerrainCompiler` computes the dirty bounding box (expanded by grading blend radius `<= 20 m`), identifies only the intersecting `126 × 126 m` Landscape components (`1–4` components out of `256`), recomputes those blocks, and calls `UpdateEditLayerRegion(...)` so only dirty `ALandscapeStreamingProxy` ExternalActors are touched.

### 6.3 Manual Terrain Overrides (`terrain_override_registry.json`)
Schema in `schemas/terrain_override_registry.schema.json`. Supports four deterministic operations:
1. `flatten_plateau`: Forces polygon interior to constant `target_z_m` with cosine feathering over `blend_width_m` (used for `amity_campus` at `Z = 0.0 m`, Sukhna Lake promenade/complex pads, sports pitches).
2. `height_delta`: Adds/subtracts signed `delta_z_m` within polygon (used for `Tricity_TerrainLab` optional slope stress hill, artificial bunds/berms).
3. `lock_manual_sculpt`: Marks a polygon/component bounding box as **compiler-frozen** (compiler outputs zero delta inside it, preserving artist sculpting in `TRC_Manual_Overrides`).
4. `force_material_layer`: Overrides landscape weightmap layer (e.g., `UrbanGround` or `Sand`) inside hero plaza zones.

---

## 7. Safe Player & Vehicle Spawning Under Streamed Landscape

Currently, `TRC_Ground_mohali_82a_amity` has `bIsSpatiallyLoaded = False` so players never fall through before cells stream. Replacing it with spatially streamed `ALandscapeStreamingProxy` actors requires a **four-layer anti-fall guarantee**:
1. **World Partition Blocking Load at Spawn (`bBlockOnSlowStreaming`):** Attach a `UWorldPartitionStreamingSourceComponent` on `PlayerController` and wait for `IsStreamingCompleted()` before releasing pawn/vehicle physics gravity (`SetSimulatePhysics(true)`).
2. **`TerrainGrid` Wider Loading Range:** Load `ALandscapeStreamingProxy` cells at `768 m` (Windows) / `384 m` (Android) vs `MainGrid` `384 m` / `256 m`, ensuring terrain is always resident ahead of high-speed Chaos vehicles (`120 km/h = 33.3 m/s`).
3. **`PlayerStart` Build-Time Auto-Snap:** `build_ue_world.py` queries `TerrainElevationProvider.height_m(x, y)` (plus road `asphalt` offset when on a lane) and places `PlayerStart` at `z_surface + 1.20 m` (vehicles) or `z_surface + 1.00 m` (pawns) — never hardcoded `Z = 200 cm`.
4. **Vehicle Reset & Safety Recovery:** Vehicle reset (`BackSpace`) traces downward against both `RoadMesh` and `Landscape` channels and places wheels `25 cm` above the highest hit; a lightweight kill-Z recovery monitor snaps any vehicle below `z_terrain - 5.0 m` safely back onto the nearest lane spline.
