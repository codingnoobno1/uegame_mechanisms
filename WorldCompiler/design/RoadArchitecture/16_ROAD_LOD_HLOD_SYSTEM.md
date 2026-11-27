# 16 — Road LOD and HLOD Architecture (R15)

**Visual Reference:** [`visualizations/05_cross_tile_portals_and_upgrade_units_map.png`](visualizations/05_cross_tile_portals_and_upgrade_units_map.png)  
**Machine-Readable Policy:** [`road_lod_policy.json`](road_lod_policy.json)

---

## 1. Budget Alignment & Why Legacy Chunking Must Change

Claude Phase 4A (`EvolvableOpenWorld/26_PERFORMANCE_BUDGET.md`) allocates roads **$\le 0.5\text{ ms}$ GPU, $\le 250$ draw calls, and $\le 80\text{ MB}$ memory** at 60 FPS High across the full world. Legacy `Tricity_Master` burned **`2,311–2,491` draw calls** across just `4 km²` (`625` 128 m road meshes + `1,400` lane actors). Conversely, `build_two_tile_pilot_ue.py`'s `1,008 m` merged road meshes are too large for tight `CollisionGrid` / `TerrainGrid` streaming cells.

Phase 4B aligns road geometry to **`252 m` (`TerrainGrid` / UE Landscape component quantum)** merged per-material StaticMeshes (4×4 = 16 chunks per `1,008 m` macro-tile) paired with a 5-tier **RLOD0–RLOD4** hierarchy that maps cleanly onto Claude Phase 4A's `R1–R5` world representations!

---

## 2. Five Road Representation Levels (`RLOD0` – `RLOD4`)

| Level | Distance Band | Phase 4A Tier | Eligible Road Classes | Visual Representation | Collision Status |
|---|---|---|---|---|---|
| **RLOD0** | `0 – 180 m` | `R5` Nearby Gameplay | **ALL (`RC01–RC16`)** | Full curvature-adaptive 3D carriageway, `+7 cm` beveled kerbs, pavements, markings, drain grates, HISM lamps/signals/signs/trees, selective decals, `MPC_TricityEnvironment` ripples/puddles | **Decoupled Active** (`252 m` CollisionGrid TriMesh) |
| **RLOD1** | `180 – 500 m` | `R4` Individual Exterior | `RC01–RC15` (cull `RC16` micro props) | Simplified road + merged kerb strip (50% fewer tris), reduced HISM prop LODs, zero decals/drains/grass | **Active `<384 m`**, unloaded beyond |
| **RLOD2** | `500 – 1,500 m` | `R3` Neighbourhood HLOD L1 | `RC01–RC10`, `RC12–RC14` (cull `RC11` narrow lanes & `RC15/16`) | Coarse flat-profile ribbon (`<= 15%` tris), markings baked into vertex/atlas material, simplified medians, billboard tree impostors | **NONE (Visual Only)** |
| **RLOD3** | `1.5 – 5.0 km` | `R2` District HLOD L2 | `RC01–RC06`, `RC08` (V1, PR-7, V2, V3 & major arterials only) | Merged `1,008 m` HLOD L2 district corridor proxy (1–2 draw calls per macro-tile); all V5/V6/service lanes invisible | **NONE** |
| **RLOD4** | `> 5.0 km` | `R1` Regional Backdrop | `RC01–RC04` (NH-5, PR-7, Madhya/Jan/Dakshin/Purv/Uttar Margs) | Major highway & boulevard silhouettes baked directly into the `2,016 m` R1 regional terrain proxy texture (`0` separate road draw calls!) | **NONE** |

---

## 3. Hard Collision Decoupling & HLOD Update Safety

1. **Collision NEVER Depends on Visual LOD or HLOD:**
   - Dedicated `252 m` `CollisionGrid` road physics actors contain ONLY the minimal, watertight `ComplexAsSimple` Chaos TriMesh (`asphalt + beveled kerb + pavement + bridge_deck`) with `bHiddenInGame = true`, `bCastShadow = false`, and `0` rendering draw calls.
   - Visual `RLOD0–RLOD4` meshes have `ECollisionEnabled::NoCollision`, so swapping visual LODs, resurfacing asphalt, or rebuilding HLOD L1/L2 **can never cause a vehicle to fall through the road or snag a seam**!
2. **HLOD Grouping Without Blocking Local Updates:**
   - **HLOD L1 (`RLOD2`, `252 m` cells):** Built strictly within a single `252 m` cell, so upgrading one road chainage unit only dirties `1–2` local `252 m` HLOD actors—never the whole district!
   - **HLOD L2 (`RLOD3`, `1,008 m` macro-tile):** Rebuilt asynchronously offline per `MT_*` tile ONLY when a major arterial (`RC01–RC06`) changes horizontal alignment or material albedo significantly (nightly/milestone batch, never blocking daily local Q4→Q5 streetscape work).
   - **Zero Per-Object Distant Draw Calls:** Lamps, signs, bollards, and trees live in per-`252 m`-cell HISMs with aggressive `EndCullDistance` (`180 m` signs/furniture, `260 m` lamps, `450 m` avenue trees, `65 m` grass—validated in `SukhnaLake_Realism` at `160.9 FPS`).
