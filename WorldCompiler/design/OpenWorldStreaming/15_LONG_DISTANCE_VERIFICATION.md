# 15 · Long-distance verification protocol

## 1. Fixed capture conditions (all distances, all buildings)
- 1920×1080.
- **FOV 60 fixed.** No digital zoom in primary images. Magnified crops are separate files named `*_crop_xN.png` and labelled MAGNIFIED. This fixes the earlier contact sheet that mixed ×3/×6/×10 tiles with unzoomed ones.
- Fixed manual exposure (EV100 set, auto-exposure off), fixed time of day and weather (EnvironmentSubsystem preset), vsync off (`-NoVSync` harness mode), 5 s settle + 3 s measure.
- Repeatable transforms from `registries/benchmark_route_registry.json` and figure 19.
- **In-game `-game` sessions**, not editor SceneCapture. The editor capture path produced the dark shadows and speckle (04-B).

## 2. Distances and subjects
- **Distances:** 5, 10, 25, 50, 100, 200, 300, 500, 750, 1,000, 1,500, 2,000 m.
- **Subjects:**
  - PG_001.
  - One commercial SCO row.
  - One residential row.
  - One irregular/large complex (NE, Marbella candidate area, labelled unresolved).
  - Amity campus edge.
- **Viewpoints:** street level (1.7 m), rooftop (12 m), elevated overview (60 m), walking path, driving path (R2/R3), stationary 360° rotation.

## 3. Per-distance record
Screenshot, mesh LOD index (also per HISM instance; build the missing probe), HLOD state (`wp.Runtime.HLOD` and cell debug), visible/loaded actors, triangles, material slots/draws, texture residency (`stat streaming`, Required Texture Resolution view), collision state at the subject, GPU/GT/RT ms.

## 4. Comparisons
- Full-detail map (no HLOD, all actors loaded) vs optimized map, same transforms.
- **Pass criteria:**
  - silhouette difference ≤ 2 px at 1,000 m;
  - no missing building in an HLOD-covered cell;
  - no z-fight or flicker over 3 s;
  - no ground speckle;
  - texture over-budget 0.

## 5. Artifact investigation checklist
- Popping at LOD and HLOD swaps (frame-pair diff).
- Missing assets.
- Shadow artefacts: VSM page pool, `r.Shadow.Virtual.*` stats.
- Texture blur: mip level via view mode.
- Terrain discontinuities at TerrainGrid borders.
- Speckle A/B with distance-field AO off.
