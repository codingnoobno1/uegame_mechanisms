# 14 — Performance report

**Status: frame-time performance was NOT measured in M3.7.** Average FPS, 1 % low, P95/P99, game/render/GPU ms, RAM/VRAM and draw calls require a game session (`UnrealEditor -game` with the TricityDriveTest harness). This project's standing rule is that game sessions/harness runs happen only with the user's OK, so they are prepared and listed at the gate instead of run. Nothing below is extrapolated to 400 km².

Prepared, screenshot-free: `python -I m37/m37_drive_spec.py <dir> perf` (8 static views on the corridor, 8 s settle + 10 s measurement each, `no_screenshot`) and `... drives` (NE 30/60/100 km/h W1 → kept junction → W2, SW 60 km/h, ≈1,019 m, shots only every 8 s and excluded from the statistics); runner `m37/run_m37_harness.ps1 -Kind perf|drives -Map /Game/Tricity_UT/Experiments/M37/LV_PurvMarg_ProductionCorridor -Label <name>`.

## Measured without a game session (editor, `m37/probe_cost_m37_ue.py` → `m37/data/M37_COST_*.json`)
Scene content per category — slice map (final numbers for the corridor in `M37_COST_CORRIDOR.json`):
| Category | Actors | Mesh comps / HISM comps | Instances | LOD0 tris (× instances) | Shadow-casting instances | Lights |
|---|---|---|---|---|---|---|
| V4 road (12 chunks, visual) | 24 | 24 / 0 | — | 4,080 | — | — |
| Landscape | 1 | 25 landscape components (126 quads, 1 m) | — | — | — | — |
| Vegetation (72 cells) | 72 | 0 / 2,487 | 156,761 | 31.7 M | 3,890 | — |
| Median hedge + flowering | 3 | 0 / 3 | 866 | 3.28 M | 866 | — |
| Buildings (46 cell meshes) | 46 | 46 / 0 | — | 3,412 | all | — |
| Furniture (lamps, heads, grates) | 17 | 0 / 3 | 55 | 4,156 | 41 | 14 spot (no shadows) |
| Kept legacy context | 17 | 12 / 5 | 340 | 21,671 + 58,890 | 340 | — |

Corridor map (`M37_COST_CORRIDOR.json`) and the M3.6 pilot for comparison (`M37_COST_M36PILOT.json`):
| Category | M3.6 pilot | M3.7 corridor |
|---|---|---|
| V4 road visual meshes / tris | 24 / 3,750 | 76 / 11,744 |
| Landscape components | 16 (4 m grid) | 99 (1 m grid) |
| Vegetation HISM components / instances | 5 / 190 (roadside grammar) | **10,569 / 747,323** (+ median 3 / 3,053) |
| Vegetation LOD0 tris × instances (upper bound) | 0.84 M | 147.7 M (+ hedge 11.5 M) |
| Shadow-casting vegetation instances | 190 | 17,385 (+ 3,053 hedge) |
| Buildings | cube HISM (legacy context) | 118 cell meshes, 8,902 tris |
| Kept legacy context | 40 meshes / 73,707 tris, 2,822 props | 50 meshes / 85,799 tris, 1,248 props |
| Lights | 14 spots | 52 spots (shadowless, 300 m cull) |

LOD0 × instances is an upper bound (HISM LODs and the 35–300 m cull distances cut it hard); it identifies where cost concentrates: grass by instance count, the hedge shell by triangle count (STF bush01 is 4,293 tris at LOD0).

Material instruction counts (editor statistics, default permutation): road surface 498 PS / 5 samples (same as M3.6), paint 410, landscape V2 255 PS / 5 samples (per component cost grows with painted layers), facade 348 PS / 3 samples, simple surface 341, lamp emissive 250. Nanite: off everywhere. VSM/Lumen settings: template defaults (not tuned, not measured).

## Expected risks (to check first when the game session is approved)
1. **HISM component count**: 64 m cells × (mesh × colour) → 2,487 components in the slice, ~10 k in the corridor. Fewer, larger components (cell 128 m, or one component per archetype per cell with mesh variants merged) is the first lever if CPU/draw-call time is high — a profile change (`cell_m`), regenerated incrementally.
2. **Hedge shell triangles**: replace the STF bush shell with a dedicated hedge module (requested) or force LOD1 on the shell.
3. **Grass overdraw**: masked two-sided cards in the 0–40 m band; measure with `stat gpu`/`ShowFlag.ShaderComplexity`; lever = density per archetype (incremental) and cull distance.
4. **Shadows**: grass/ground cover cast no shadows (policy); shrubs, trees, hedge and buildings do (VSM page cost unmeasured).
5. **Lights**: 14 (slice) / 52 (corridor) movable shadowless spot lights, culled at 300 m.

Targets from the brief (preferred 90–120 FPS, minimum 60 FPS at 1080p on i7-14700F + RTX 4060) remain **unverified** for M3.7. The M3.6 pilot measured 190–216 fps average with ≤ 538 draw calls on the same machine (M3.6 report), with far less content.
