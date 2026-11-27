# 01 · GTA San Andreas technical research (source-grounded)

**Scope:** how the original GTA SA engine (RenderWare-based, 2004) streams and renders a large city, as recovered by the community reimplementation `gta-reversed`. The aim is to learn **concepts**. No Rockstar assets, data, or reverse-engineered code is copied into this project (see 02).

**Evidence base:** `gta-reversed/gta-reversed` at commit `bc4d03d4189e8bd59e65dfa719f66f87f77535db` (2026-11-24). Files read: `source/game_sa/Streaming.cpp/.h`, `StreamingInfo.h`, `Renderer.cpp/.h`, `World.h`, `Sector.h`, `RepeatSector.h`, `Models/BaseModelInfo.h`, `Models/LodAtomicModelInfo.h`, `IplStore.cpp`, `Collision/ColStore.cpp`, `Occlusion.cpp`, `CdStreamInfo.cpp`, `TxdStore.h`. Downloaded to the session scratchpad for reading only.

**Labels:**
- **ORIGINAL-RE**: behaviour of the 2004 executable, as reconstructed by gta-reversed. The project hooks the original binary function by function, so this is the closest available evidence. It is still a reconstruction.
- **MODERN**: features of later reimplementations.
- **PROPOSAL**: our idea for Tricity.

---

## 1. Spatial partitioning (ORIGINAL-RE)

| Item | Value in source | Meaning |
|---|---|---|
| World extent | `MAX_WORLD_UNITS = 6000`, bounds ±3000 | 6 × 6 km map |
| Detail sectors | `MAX_SECTORS_X/Y = 120` | 6000 / 120 = **50 m sectors** |
| Sector contents | `CSector { Buildings; Dummies }` | static map entities |
| Repeat sectors | `CRepeatSector { Vehicles; Peds; Objects }` | dynamic entities, hashed separately |
| LOD sectors | `MAX_LOD_PTR_LISTS_X/Y = 30` | 6000 / 30 = **200 m LOD sectors**, a separate coarse grid for low-detail models |

Two grids at two resolutions (50 m detail, 200 m LOD) map directly onto UE World Partition: a runtime grid for detailed actors, plus HLOD cells for distant representation.

## 2. Model definitions, placements and LOD links (ORIGINAL-RE + MODERN docs)

- **IDE** files define models (`CBaseModelInfo`). Each model has a per-model **draw distance** (`m_fDrawDistance`) and an `IsLod` flag (`bIsLod`).
- **IPL** files place instances. Each instance can point to a **LOD instance**. The LOD is itself a placed entity with a much larger draw distance, and one LOD often stands in for a whole block. The Avatarchik/opensa plan `docs/plans/009-world-streaming-lod.md` describes this as "near = HD, mid = LOD, far = nothing".
- **DFF** = geometry, **TXD** = texture dictionaries (with parent TXD chains, per gta-sa-cpp README), **COL** = collision, packed in **IMG** archives addressed in 2,048-byte sectors (`STREAMING_SECTOR_SIZE = 2048`).
- Resource id ranges are unified in one table: DFF, then TXD (+20000), COL (+25000), IPL, DAT, IFP, RRR, SCM (`eResourceFirstID`). Streaming treats geometry, textures, collision and placement files the same way.

## 3. Visibility / LOD selection (ORIGINAL-RE, `CRenderer::SetupMapEntityVisibility`)

- Effective draw radius = `min(camera LOD multiplier × model draw distance, colModel bound radius + far clip)`.
- Big buildings (`m_bIsBIGBuilding`) get an extra `ms_lowLodDistScale` factor, so low-LOD silhouettes reach further.
- If the HD model is not resident yet but its LOD parent has more than one child, the **LOD is rendered and the HD model is requested** (`RENDERER_STREAMME`). The proxy stays until the replacement is ready.
- **Distance fading:** alpha fades over a fading distance (`fDrawDistance/15 + 10` for large draw distances). This hides the HD↔LOD swap.
- A LOD is only hidden when its children have actually been rendered (`AddLodChildrenRendered` / `HasLodChildrenRendered`). This prevents holes and double-draw.
- Visible lists are capped: `MAX_VISIBLE_ENTITY_PTRS = 1000`, `MAX_VISIBLE_LOD_PTRS = 1000`, `MAX_VISIBLE_SUPERLOD_PTRS = 50`. A small "super-LOD" class exists for the most distant tier.
- `ScanWorld()` builds a 2D frustum polygon and rasterises it over the **sector grid** (near frustum to `MAX_LOD_DISTANCE`) and over the **LOD-sector grid** (full far plane). The scan is camera-relative, not a radius around the player.
- Time-of-day models (`MODEL_INFO_TIME`) swap with an "other time" model and only hide once the other is loaded.
- Occlusion: `Occluder.cpp` / `Occlusion.cpp` / `ActiveOccluder.cpp`, a list of authored occluders (`IsEntityOccluded`). Details beyond the file list were not read.

## 4. Streaming lifecycle (ORIGINAL-RE, `CStreaming`)

- **States:** `NOT_LOADED → REQUESTED → READING → FINISHING → LOADED` (`eStreamingLoadState`). Large files finish over two steps (`FinishLoadingLargeFile`).
- **Flags:** `GAME_REQUIRED`, `MISSION_REQUIRED`, `KEEP_IN_MEMORY`, `PRIORITY_REQUEST`, `LOADING_SCENE`. Priority requests are serviced first, and pinned items are never evicted.
- **I/O:** exactly **two streaming channels** (`ms_channel` array of 2). Requests are sorted by disc position (`GetNextFileOnCd`) to minimise seeks.
- **Budget:** `ms_memoryAvailable` default **25.6 MB** (comment in `Streaming.h`). `MakeSpaceFor` evicts with `RemoveLeastUsedModel` (LRU over the loaded list, skipping referenced models and TXDs used by pending requests). If that fails it falls back to **`DeleteRwObjectsBehindCamera`**, which scans sectors behind the camera's forward axis first.
- **Per-frame update** (`CStreaming::Update`):
  - If the camera is ≥ 50 m above ground, request only **LODs** in the far-clip box (`AddLodsToRequestList`).
  - Otherwise, request models around the camera in a radius of **80 m outside / 40 m in interiors** (`AddModelsToRequestList`). An inner ring is unconditional; an outer ring is checked against the rectangle and radius.
  - Then stream vehicles and peds (skipped when `IsVeryBusy()`), load requested models, and ensure **collision and IPLs around the player are in memory** (`CColStore::EnsureCollisionIsInMemory`, `CIplStore::EnsureIplsAreInMemory`).
- **Velocity-aware prefetch (verified in source):**
  - `CIplStore::LoadIpls` shifts the query point by `min(40, v × 80)` per axis when the player is in a vehicle.
  - `CColStore::LoadCollision` shifts by `v × 20`.
  - IPL bounding boxes are tested with expanded margins (−140 / −160 / −190 units). The engine loads placements and collision ahead of the vehicle along its velocity.
- **Load scene** (`LoadScene`) is the blocking path used for teleports and cutscenes: purge non-pinned requests, request big buildings, IPLs, models and collision around the target, then `LoadAllRequestedModels`. This is the **teleport preparation** pattern.
- **Interiors:** areas/interiors are separate (`IsInCurrentArea`, `isInterior` IPL handling, `StreamPedsForInterior`). Interiors stream only when entered.

## 5. What to adopt for Tricity (PROPOSAL)

| GTA SA concept | Tricity / UE 5.3 adoption |
|---|---|
| Two-resolution grid (50 m detail / 200 m LOD) | WP MainGrid (128 m experiment) + HLOD layer cells (256 m / 1,024 m) |
| LOD instance linked to HD with larger draw distance | SM LOD chain + HLOD parent layer; the engine keeps HLOD until the cell is visible |
| "Keep LOD until children rendered" | Acceptance criterion: proxy visible until replacement ready, no double-draw beyond transition |
| Big-building distance scale | Landmark skyline layer, not spatially loaded or larger loading range |
| Velocity prefetch of collision and placements | Velocity-aware streaming source or prefetch component, **after** measuring hitches |
| Collision ensured around the player every frame | Terrain + collision on the larger-range grid; never rely on HLOD for collision |
| Load scene for teleports | Teleport readiness: wait for cells around the target to load before moving the player |
| LRU eviction and memory budget | Engine-managed; add **monitoring only** (cell state telemetry) |
| Separate interiors | Interiors as on-demand level instances, separate from exterior visibility |
| Super-LOD cap (50) | Skyline proxy budget (≤ 30 draws) |

**Not adopted:** CD-seek ordering (irrelevant on SSD/IoStore), RenderWare formats, 25.6 MB memory model.
