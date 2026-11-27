# 09 · Interior streaming

**Rule (brief):** never load high-resolution interiors for buildings seen from distant roads. Interiors are separate content groups loaded by proximity.

## 1. Content split (VERIFIED in Unreal)

| Group | Where | Contains |
|---|---|---|
| Exterior + site | persistent level (later World Partition `MainGrid` + `HLOD0_Urban`) | `SM_PG001_Exterior`, `SM_PG001_Site`, gate leaves, parked vehicles |
| Interior | its own level `Maps/PG001_Interior`, authored in plot space | `SM_PG001_Interior` (partitions, stairs, fixtures), furniture batches, 26 door leaves, 28 tube lights (capsule point lights), interior scale figures |

## 2. Loader: `ATricityBuildingInterior` (compiled and verified in-game 2026-11-25, see 11)

Files: `source/amityhorror/TricityBuildingInterior.h/.cpp`.

- **Properties:** `InteriorLevel` (soft reference), `LoadRadius` / `UnloadRadius` (hysteresis), `FocusPoint` = building centre (5, 12, 5 m in plot space).
  - The C++ defaults are 45 / 60 m. The builder sets **25 / 35 m** on every streamer (`INTERIOR_LOAD_CM` / `INTERIOR_UNLOAD_CM` in `build_pg_001_ue.py`).
  - Why: run_01 measured 5–8 interiors loaded at street level with 45 / 60 m (about 150 draw calls each). With 25 / 35 m it is 2.
- **Tick (5 Hz):** measures the distance from the player's camera to the focus.
  - Inside `LoadRadius`: `ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(InteriorLevel, actor transform)`.
  - Beyond `UnloadRadius`: `SetIsRequestingUnloadAndRemoval(true)`.
- **One interior level serves every placed copy:** it loads at each building's own transform (rotation included), so the 100-PG scale scene uses the same interior asset 100 times. Only the nearby one is ever in memory.
- **Works in both world types:** plain levels (lab) and World Partition (production). Dynamic level instances are independent of WP cells.
- **Cooking:** the soft reference is followed by the cooker, so `PG001_Interior` is cooked whenever the map that references it is cooked.
- **Telemetry:** the harness views mode records `requested / loaded / camera_distance / load_count` per streamer for every camera (11).

## 3. Inside the interior

| Item | How it's handled |
|---|---|
| Furniture | `ATricityPropInstancer`: one HISM per existing mesh, with cull distance 20–30 m, so furniture also disappears before the level unloads. Components are rebuilt at BeginPlay from serialized batch data, so nothing transient is saved. |
| Doors | separate actors (gameplay state: open/close later). They are the only per-object actors. |
| Lights | 4 ft LED tube battens: Movable capsule point lights (SourceLength 120 cm, 1800 lm, 5600 K, radius 4.5 m, shadowed so light does not leak through 115 mm partitions). The first downward rect lights left the ceilings black (run_01). Lights unload with the interior, so they cost nothing far away. |

## 4. Production World Partition alternative (documented, not needed yet)

- **Option:** a `LevelInstance` actor per PG, placed in a dedicated runtime grid `InteriorGrid` (cell 64 m, loading range 50 m), would give the same behaviour through WP streaming sources.
- **Why not now:** the streamer actor is kept because it is deterministic, testable in the plain lab, and independent of the terrain agent's grid migration (M7).

## 5. Verification (2026-11-25, runs 02–04, see 11)

1. **Hero lab:** interior loaded at 5 m and 25 m and in every inside view; not loaded at 50 m and beyond. **PASS**
2. **`return_far_unload_check`:** unloaded again at 1 km. Actors went 99 → 39, HISM instances 84 → 0, VRAM 1134 → 878 MB. **PASS**
3. **Memory:** loaded vs unloaded is +200–400 MB VRAM and about +50 MB RAM (RTX 4060). Android not measured.
4. **Scale scenes:** 2 of 10 / 50 / 100 interiors loaded at street level, 0 in aerial and far views. **PASS** after the radius change.
