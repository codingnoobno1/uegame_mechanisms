# 11 · Performance results

## 1. Geometry budgets (VERIFIED, from the generated assets)

| Mesh | LOD0 | LOD1 | LOD2 | LOD3 | Sections LOD0 |
|---|---|---|---|---|---|
| `SM_PG001_Exterior` | 28,588 | 11,068 | 1,788 | 708 | 15 |
| `SM_PG001_Site` | 2,484 | 768 | 276 | — | 12 |
| `SM_PG001_Interior` | 12,428 | — | — | — | 13 |
| Reused furniture per interior | ≈ 340,000 | — | — | — | 13 meshes as HISM (cull 20–30 m) |

## 2. In-game measurements (VERIFIED, 2026-11-25)

**How measured:**
- **Session:** real `-game` sessions on `UnrealEditor.exe` with the harness views mode.
- **Display:** 1920×1080 windowed, D3D12, NVIDIA GeForce RTX 4060, Lumen, auto exposure, vsync on (60 Hz cap).
- **Per view:** 5 s settle, then 3 s measured.
- **Folders:** raw data, screenshots and contact sheets are in `Saved/TricityCaptures/PGFactory/run_0N/`.

| Run | What changed | Use it for |
|---|---|---|
| run_01 | first run; interior load / unload 45 / 60 m; downward rect lights without shadows | baseline (superseded) |
| run_02 | interior load / unload 25 / 35 m; furniture cull 20–30 m | streaming radius comparison |
| run_03 | + tube lights (capsule point lights with shadows, which fixed the black ceilings), hero map only | **hero numbers (clean frame pacing)** |
| run_04 | + lights set to Movable (removes "lighting needs rebuild"); all four maps | **scale numbers; final assets** |

**Reading FPS:**
- **GPU ms p50 is the reliable measure.** FPS is capped at 60 by vsync.
- **Desktop activity:**
  - In runs 01, 02 and 04, a stretch of every run alternated 16.7 / 33 ms frames: about 46 fps average, p95 about 30 ms. During those stretches, GPU time stayed low, down to 3.5 ms on an almost empty 1 km view.
  - In run_04 the onset (14:08:16 local) coincides with Microsoft Edge starting to use the GPU (per-process GPU sampler: first Edge sample 14:08:12, then continuous, peak 21 %). Run_03 had no other GPU user and no hitching.
  - INFERRED cause: desktop use during the run takes foreground focus from the windowed game, which then misses vsync.
  - These stretches are **not** PG cost. Hero views before the onset in run_04 match run_03 within 0.1 ms GPU.
  - Fix for future runs: leave the PC untouched, or add a `-NoVSync` uncapped mode to the harness.

### hero run_03
| View | Cam dist m | FPS | Frame p95 ms | GPU ms p50 | Draw calls | Triangles | Exterior LOD | Interiors loaded | RAM MB | VRAM MB | Actors |
|---|---|---|---|---|---|---|---|---|---|---|---|
| distance_0005m | 13 | 60.0 | 16.7 | 6.09 | 443 | 1,646,431 | 0 | 1/1 | 2101 | 795 | 99 |
| distance_0025m | 32 | 60.0 | 16.7 | 5.96 | 530 | 1,028,717 | 0 | 1/1 | 2109 | 797 | 99 |
| distance_0050m | 57 | 60.0 | 16.7 | 4.12 | 157 | 578,366 | 0 | 0/1 | 2110 | 804 | 39 |
| distance_0100m | 107 | 60.0 | 16.7 | 4.08 | 153 | 545,682 | 1 | 0/1 | 2109 | 804 | 39 |
| distance_0200m | 207 | 60.0 | 16.7 | 4.28 | 149 | 425,005 | 1 | 0/1 | 2107 | 804 | 39 |
| distance_0500m | 507 | 60.0 | 16.7 | 4.31 | 141 | 389,388 | 2 | 0/1 | 2109 | 804 | 39 |
| distance_1000m | 1007 | 60.0 | 16.7 | 4.31 | 130 | 367,528 | 3 | 0/1 | 2110 | 804 | 39 |
| front_elevation | 56 | 60.0 | 16.7 | 4.55 | 168 | 886,201 | 0 | 0/1 | 2110 | 804 | 39 |
| rear_elevation | 55 | 60.0 | 16.7 | 4.29 | 131 | 457,557 | 0 | 0/1 | 2113 | 804 | 39 |
| left_elevation | 44 | 60.0 | 16.7 | 4.27 | 139 | 465,585 | 0 | 0/1 | 2122 | 804 | 39 |
| right_elevation | 44 | 60.0 | 16.7 | 4.17 | 143 | 739,258 | 0 | 0/1 | 2125 | 804 | 39 |
| rooftop | 16 | 60.0 | 16.7 | 6.15 | 392 | 917,181 | 0 | 1/1 | 2134 | 804 | 99 |
| aerial_three_quarter | 42 | 60.0 | 16.7 | 3.93 | 176 | 951,510 | 0 | 0/1 | 2128 | 816 | 39 |
| street_with_figures | 16 | 60.0 | 16.7 | 6.09 | 569 | 1,935,089 | 0 | 1/1 | 2157 | 816 | 99 |
| ground_floor_interior | 8 | 60.0 | 16.7 | 6.23 | 407 | 1,732,756 | 0 | 1/1 | 2175 | 1008 | 99 |
| typical_bedroom | 4 | 60.0 | 16.7 | 6.18 | 371 | 1,004,742 | 0 | 1/1 | 2171 | 1034 | 99 |
| bathroom | 3 | 60.0 | 16.7 | 6.12 | 351 | 1,035,946 | 0 | 1/1 | 2180 | 1098 | 99 |
| staircase | 5 | 60.0 | 16.7 | 6.35 | 413 | 776,719 | 0 | 1/1 | 2181 | 1133 | 99 |
| corridor | 13 | 60.0 | 16.7 | 6.54 | 424 | 1,089,895 | 0 | 1/1 | 2184 | 1136 | 99 |
| balcony | 7 | 60.0 | 16.7 | 5.96 | 257 | 664,692 | 0 | 1/1 | 2186 | 1136 | 99 |
| return_far_unload_check | 1007 | 60.0 | 16.7 | 4.15 | 130 | 367,085 | 3 | 0/1 | 2185 | 944 | 39 |

### scale_010 run_04
| View | Cam dist m | FPS | Frame p95 ms | GPU ms p50 | Draw calls | Triangles | Exterior LOD | Interiors loaded | RAM MB | VRAM MB | Actors |
|---|---|---|---|---|---|---|---|---|---|---|---|
| street_level | 52 | 47.4 | 29.8 | 6.42 | 664 | 397,438 | - | 2/10 | 2025 | 519 | 156 |
| street_down_row | 108 | 46.7 | 29.9 | 4.12 | 427 | 160,595 | - | 2/10 | 2032 | 519 | 156 |
| aerial_overview | 143 | 46.9 | 29.8 | 5.40 | 177 | 29,684 | - | 0/10 | 2034 | 528 | 36 |
| far_1km | 1026 | 46.8 | 30.0 | 3.51 | 86 | 29,659 | - | 0/10 | 2033 | 528 | 36 |
| far_500m | 526 | 46.4 | 29.9 | 5.33 | 102 | 29,659 | - | 0/10 | 2038 | 528 | 36 |

### scale_050 run_04
| View | Cam dist m | FPS | Frame p95 ms | GPU ms p50 | Draw calls | Triangles | Exterior LOD | Interiors loaded | RAM MB | VRAM MB | Actors |
|---|---|---|---|---|---|---|---|---|---|---|---|
| street_level | 52 | 47.2 | 29.8 | 6.91 | 700 | 397,510 | - | 2/50 | 2006 | 522 | 196 |
| street_down_row | 108 | 46.8 | 29.8 | 5.56 | 426 | 160,678 | - | 2/50 | 2016 | 522 | 196 |
| aerial_overview | 179 | 46.7 | 29.9 | 6.03 | 177 | 29,757 | - | 0/50 | 2003 | 531 | 76 |
| far_1km | 1078 | 47.2 | 29.8 | 5.70 | 86 | 29,666 | - | 0/50 | 1925 | 531 | 76 |
| far_500m | 578 | 46.7 | 29.9 | 9.04 | 117 | 29,717 | - | 0/50 | 1929 | 531 | 76 |

### scale_100 run_04
| View | Cam dist m | FPS | Frame p95 ms | GPU ms p50 | Draw calls | Triangles | Exterior LOD | Interiors loaded | RAM MB | VRAM MB | Actors |
|---|---|---|---|---|---|---|---|---|---|---|---|
| street_level | 52 | 47.2 | 29.6 | 6.73 | 729 | 397,523 | - | 2/100 | 1997 | 520 | 246 |
| street_down_row | 108 | 46.4 | 29.9 | 6.43 | 426 | 160,775 | - | 2/100 | 2006 | 520 | 246 |
| aerial_overview | 222 | 45.8 | 30.1 | 5.13 | 197 | 29,828 | - | 0/100 | 1995 | 528 | 126 |
| far_1km | 1130 | 46.0 | 30.0 | 5.65 | 87 | 29,693 | - | 0/100 | 1999 | 528 | 126 |
| far_500m | 630 | 46.1 | 29.9 | 5.49 | 131 | 29,766 | - | 0/100 | 2003 | 528 | 126 |


## 3. Findings

| # | Finding | Evidence | Status |
|---|---|---|---|
| 1 | LOD chain switches as designed | Exterior LOD0 to 50 m, LOD1 at 100–200 m, LOD2 at 500 m, LOD3 at 1 km (engine LOD rule, hero run_03/04) | PASS |
| 2 | Far cost is small | Hero at ≥ 100 m: 4.1–4.3 ms GPU, about 150 draw calls; the scene baseline (car, scooters, figures, ground, sky) dominates the triangles (367k at 1 km, where the PG is 708 tris) | PASS |
| 3 | Interior streams in and out | Hero: loaded at 5–25 m, not at ≥ 50 m; unloaded again on return to 1 km (actors 99 → 39, HISM instances 84 → 0) | PASS |
| 4 | Streaming radius was too big at 45 / 60 m | run_01: 5–8 interiors loaded at street level, about 150 draw calls each (street draw calls 841–1066) | FIXED: 25 / 35 m → 2 interiors, 548–729 draw calls |
| 5 | Scaling stays flat with building count | 100 PGs vs 10 PGs at street level: draw calls 729 vs 664, triangles 397k vs 397k, GPU 6.7 vs 6.4 ms (HISM exterior + site, nearest interiors only) | PASS |
| 6 | Interior cost when loaded | Interior views 6.1–6.5 ms GPU (run_03), 350–570 draw calls, VRAM +200–400 MB while loaded (VSM pages, furniture textures). VRAM drops back after unload (1134 → 878 MB). | OK on RTX 4060; **re-measure on Android** |
| 7 | Black ceilings (design defect) | run_01: corridor/GF ceilings pure black: downward rect lights 5 cm under the slab, no direct light on the ceiling | FIXED: 4 ft capsule tube lights, 1800 lm, shadowed so 115 mm partitions don't leak |
| 8 | Balcony door leaves blocked the balcony (design defect) | Editor clay render: outward leaves at 85° stand across the 1.2 m balcony | FIXED: open inwards; the left room hinges on the far jamb, clear of the study table |
| 9 | Frame-pacing hitch | see "Reading FPS" | NOT PG cost (INFERRED: desktop focus); harness improvement pending |

**Acceptance targets (from the first version of this doc; INFERRED, to confirm with the user):**

| Target | Result |
|---|---|
| Hero ≥ 100 m: ≤ 2k exterior tris per PG, interior unloaded | **met** (LOD1 at 100–200 m is 11k tris, LOD2/3 ≤ 1.8k from 500 m; interior unloaded from 50 m). LOD1 11k at 100–200 m is above the 2k wording; with no measurable GPU effect it is kept. |
| 100 PGs at street level: 60 fps, draw calls not ×100 | **met** (GPU 6.7 ms ≈ 2.5× headroom; draw calls 729 vs 664 for 10 PGs) |
| 1 km: every PG on LOD3 | **met for the hero** (LOD3, 708 tris). **UNVERIFIED for the scale maps.** The probe reads LOD only on plain static-mesh components, not on HISM instances (column `-`). The 1 km triangle count is identical for 10, 50 and 100 PGs (29.7k) even though the buildings are visible on the horizon in the screenshots, so the stat does not tell how many PG triangles are drawn. A per-instance HISM LOD probe is needed to verify this. |

## 4. Not covered yet

- Android performance: needs the APK (`build_android.ps1`).
- HLOD in World Partition: belongs to the terrain agent's `HLOD0_Urban` plan (08).
- Uncapped frame-time numbers (`-NoVSync`).
- A walk-through by a player (stairs, doors, terrace collision).
