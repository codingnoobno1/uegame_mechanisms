# 11 — Distant Sector Representation

## Evidence from EXP01 (MEASURED)
- Baked base-colour elevations of the real market rows + archetype houses → Stage B proxies (recessed ground floor, columns, rooflines, stair cores) and Stage A shells; same footprints/heights/colours.
- Draw calls at 600 m: full detail 1,165 vs hybrid 486 vs mid 364 vs far shells 320; at 2 km: 705 vs 285.
- Line of sight from the highway is mostly blocked by real roadside buildings → distant representation matters most from elevated/aerial views and long straight approaches.

## Comparison (to validate per brief §12)
| Method | Parallax | Perf | Identity | Use |
|---|---|---|---|---|
| Simplified 3D proxies (EXP01 Stage B) | correct | good | high (baked from real assets) | 200–900 m |
| HLOD clusters (WP) | correct | very good | medium | 700 m+ |
| Impostors (octahedral) | approximate | very good | medium | trees, isolated buildings |
| Skyline meshes | correct silhouette | excellent | low–medium | > 2 km |
| Photographic facade atlases on boxes | wrong depth up close | good | medium | only far |
| Depth-aware photo cards | partial | good | medium | background only |
| Vegetation impostors / Exchange silhouettes | approximate | very good | high for species | far tree rows only |

Decision proposal: **3D proxies baked from the approved near assets + WP HLOD for far + skyline for the horizon; photo cards never as near/mid substitutes.** Transitions: readiness-gated swaps (EXP01), never hiding a stage before the next is resident.

## Open questions
Elevated viewpoints (flyovers) need HLOD quality checks; first-person entry into sectors needs near detail resident earlier than for cars.
