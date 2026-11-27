# 06 · Building Foundation & Plot Grading Architecture (Phase 4)

This document specifies how `generate_buildings.py`, `TerrainCompiler`, and `build_ue_world.py` migrate the `1,370` Sector 82A buildings (and all future Chandigarh, Mohali, and Panchkula structures) from hardcoded `z_bottom_m = 0.0` to geographically grounded foundations without floating corners, buried doors, or road-corridor conflicts.

---

## 1. Current State & Failure Modes on Sloped Terrain

In `WorldCompiler/build_ue_world.py:366–380`:
- All `1,250` built buildings (`1,370` total minus `101` Amity overrides minus `22` carriageway conflicts + `3` overlap) spawn `/Engine/BasicShapes/Cube.Cube` with **`z_bottom_m = 0.0`**, centred at `(o["cx"], o["cy"])`, height `b["height_m"]`.
- On sloped terrain (even a modest `3–5%` grade across a `20 m` building footprint = `0.6–1.0 m` vertical drop, or `15–25%` in Panchkula/Shivalik foothills = `3–5 m` drop):
  - **Downhill side floats in mid-air**, exposing a hollow void under the mesh.
  - **Uphill side gets buried** by terrain triangles, blocking ground-floor entrances and interiors.

---

## 2. Deterministic Building Elevation & Foundation Solver

For every non-overridden, non-road-conflicting building footprint $P$ in `buildings.json`:

### 2.1 Elevation Sampling (Using Post-Hydro, Post-Road-Profile Elevation)
1. Sample `TerrainElevationProvider.height_m(x, y)` at all polygon vertices, edge midpoints (every `2 m`), and centroid → compute `z_min`, `z_max`, `z_median`, and slope drop `Δz = z_max - z_min`.
2. **Nearest Road Access Snap:** Query the closest drivable road edge within `25 m` of the building centroid (if any) to obtain `z_road_access`. In planned sectors (Chandigarh/Mohali), building plinths sit slightly above the adjacent street crown (`+0.30 m` to `+0.60 m` typical Indian monsoon drainage plinth!).
3. Compute canonical **Ground-Floor Finished Level (`z_floor_m`)**:
   - If a nearby road exists and `|z_road_access - z_median| <= 1.5 m`:
     `z_floor_m = max(z_median + 0.15, z_road_access + 0.30)`
   - Otherwise:
     `z_floor_m = z_median + 0.20`

### 2.2 Three-Tier Foundation & Grading Strategy

| Tier | Terrain Drop `Δz` Across Footprint | Typical Tricity Zone | Terrain Grading (`TRC_Infra_Grading`) | Building Plinth / Mesh Geometry |
|---|---|---|---|---|
| **Tier A: Flat / Gentle Plinth** | `Δz <= 0.50 m` | Mohali Sector 82A, Chandigarh flat sectors | Flatten footprint + `1.5 m` apron to `z_floor_m - 0.15 m`; smooth cosine blend over `2.0 m` (`1.5 → 3.5 m`). | Spawn building shell starting at `z_floor_m`, PLUS solid **plinth skirt** extending down `0.75 m` (`z_bottom = z_floor_m - 0.75 m`) embedded cleanly into terrain. |
| **Tier B: Terraced Cut-and-Fill Pad** | `0.50 m < Δz <= 2.50 m` | Mohali riverbanks, Sukhna approaches, Panchkula sectors | Terrace pad inside `footprint + 1.5 m` to `z_floor_m - 0.20 m`; cosine batter blend `3.0–6.0 m` (clamped if road/neighbour is closer). | Building shell at `z_floor_m` + deeper reinforced concrete **plinth foundation** extending to `min(z_min, z_floor_m - 0.50) - 0.60 m` (guaranteed zero floating corners!). |
| **Tier C: Hillside Retaining / Half-Basement** | `Δz > 2.50 m` | Panchkula foothills, Mansa Devi slopes, Shivalik ridges | Minimal cut only at uphill entry (`<= 1.5 m` cut depth) to avoid carving giant unnatural cliffs into mountainsides. | Generate full **retaining plinth / stepped basement base** from `z_floor_m` down to `z_min - 1.00 m` with concrete/stone material (`MI_River_Stone_Wall_vfvkdcto_2K` / `MI_Env_BuildingPlaster`). Flagged `foundation_mode: "retaining_basement"` for modular Buildings V2! |

---

## 3. Strict Grading Precedence & Conflict Rules

When multiple vector features compete to grade the same `1 × 1 m` Landscape vertex inside `TRC_Infra_Grading`, `TerrainCompiler` resolves them deterministically in strict priority order (highest priority wins):

1. **Priority 5 (Highest): `TRC_Manual_Overrides`** (artist hero edits & `terrain_override_registry.json` locked zones).
2. **Priority 4: `TRC_Exclusion_Amity`** (`amity_campus`, `r = 230 m` flat at `Z = 0.0 m`, cosine feather `230 → 255 m`).
3. **Priority 3: Road Corridors (Non-Bridge)** — roads ALWAYS take priority over adjacent building pad aprons so a house's blend slope can NEVER push dirt onto an asphalt carriageway or kerb!
4. **Priority 2: Building Pads** — flattened only outside road corridor benches (`distance_to_road_bench > 0`).
5. **Priority 1: Hydrology Channel Carving (`TRC_Hydro_Carve`)** — riverbed/lakebed depressions (note: if an Overture ML building footprint sits inside a river polygon or active riverbed, flag it `water_conflict: true` just like `road_conflict` and suppress spawning!).
6. **Priority 0 (Base): `TRC_Base_DEM`** (bare-earth conditioned Copernicus GLO-30).

---

## 4. Schema Extensions to `buildings.json` (Backwards-Compatible)

Every building entry in `WorldData/Compiled/<region>/buildings.json` gains an additive `foundation` block without altering `id`, `obb`, `footprint`, `seed`, or `override`:

```json
"foundation": {
  "z_floor_m": 1.42,
  "z_plinth_bottom_m": 0.42,
  "terrain_z_min_m": 1.11,
  "terrain_z_max_m": 1.48,
  "slope_delta_m": 0.37,
  "foundation_mode": "tier_a_plinth",
  "pad_graded": true,
  "water_conflict": false
}
```

### Greybox & Future Modular Buildings V2 Compatibility
- **Greybox (Immediate M2/M6):** `build_ue_world.py` computes `total_height_m = (z_floor_m - z_plinth_bottom_m) + b["height_m"]` and spawns the cube with `z_bottom_m = z_plinth_bottom_m`, so the roofline sits at `z_floor_m + b["height_m"]` and the lower plinth buries seamlessly into the Landscape with zero floating edges.
- **Modular Buildings V2 (Future):** Ground-floor doors, verandas, and interiors anchor exactly to `z_floor_m`, while a separate modular foundation/plinth mesh fills `[z_plinth_bottom_m, z_floor_m]` automatically.
- **Weightmap Integration:** Inside every graded building pad (`footprint + 1.5 m`), `TerrainCompiler` paints `UrbanGround` weight = `1.0`, eliminating grass poking through building floors and ensuring `VegetationCompiler` never places shrubs under eaves.
