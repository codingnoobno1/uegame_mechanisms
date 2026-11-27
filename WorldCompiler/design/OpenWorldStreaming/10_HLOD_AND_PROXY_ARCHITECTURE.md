# 10 · HLOD and proxy architecture (PROPOSED; nothing built)

## 1. Tiers per building family (≥ 4 levels)
| Tier | Range (1080p, FOV 70; screen-size driven) | Representation | Collision | Interior |
|---|---|---|---|---|
| A | 0–30 m | full exterior LOD0, doors, interactive props | full | loads near the door (13) |
| B | 30–120 m | LOD1: openings + major projections, simplified railings | simple | none |
| C | 120–300 m | LOD2/LOD3: shell, baked facade detail, simplified roof, fewer slots | simple / none | none |
| D | 300–800 m | **HLOD L0 Neighbourhood** (256 m cells): instanced LOD3 or merged/simplified per cell, shared atlas; gaps, streets and skyline kept | none | none |
| E | 800–2,000+ m | **HLOD L1 District** (1,024 m) + **skyline landmark layer** + distant terrain + atmosphere | none | none |

**Verified anchor:** PG_001 already implements A–C (28,588 / 11,068 / 1,788 / 708 tris; screen sizes 1.0 / 0.41 / 0.15 / 0.05).

## 2. Option comparison (benchmark on the pilot)
| Option | Pros | Cons | Android |
|---|---|---|---|
| SM LOD only | simple, already works for PG | draw calls grow with building count; nothing beyond the loading range | yes |
| Nanite exteriors | no LOD authoring; fine detail | desktop only; WP still unloads beyond range, so HLOD is still needed | **no** |
| HLOD Instancing L0 | cheap to build; preserves silhouettes exactly | 1 draw per mesh per cell | yes |
| HLOD MeshSimplify L0 | 1–few draws per cell, baked atlas | build time, texture memory, risk of filling courtyards | yes |
| HLOD MeshApproximate L1 | very cheap far field | can blob streets: needs voxel ≤ 2 m and validation | yes |

**Recommendation for benchmarking:** SM LOD chains + L0 Instancing first, then L0 MeshSimplify, then add L1 MeshApproximate only if the far field is missing. Desktop may add Nanite for hero landmarks later.

## 3. Quality rules
- **Screen-space significance, not fixed distances:** keep the LOD screen sizes and use `r.StaticMeshLODDistanceScale` per platform.
- **Simplification error and silhouette:** keep parapet line, balcony bands, mumty and tanks at every tier (the PG_001 rule). L1 approximation must keep road corridors and parks open (test: rasterised HLOD footprint ∩ road/park polygons ≤ 1 % of their area).
- **No solid district boxes** over open spaces, streets or courtyards.
- **Proxy stays visible until the replacement is ready.** WP shows the HLOD while the cell is not visible, which is the GTA "LOD until children rendered" rule. Verify on routes R2/R3 with `wp.Runtime.ToggleDrawRuntimeHash2D`.
- **No simultaneous full + proxy** except during the engine's transition. Watch for z-fighting at the HLOD/actor boundary; dithered LOD transitions are optional.
- **Never use proxy geometry for collision.**

## 4. Prerequisites (Phase 3, approval needed)
1. Back up, then delete the 49 stale template HLOD actors.
2. Create the layer assets (`registries/hlod_layer_plan.json`).
3. Assign layers to building actors only after kit meshes exist.
4. Free ≥ 15 GB more on D: before the first HLOD build.
5. Build with the commandlet on an **isolated copy** or the pilot map first.
