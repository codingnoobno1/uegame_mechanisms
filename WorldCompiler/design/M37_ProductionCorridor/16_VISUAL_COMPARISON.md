# 16 — Visual comparison

Evidence (local JPEGs, `*.jpg` is git-ignored): `evidence/` — `before_m36_pilot/`, `slice_v1_review/` (first slice pass, used to find defects), `slice_final/`, `corridor_final/`, `before_after_m36_vs_m37_slice/` (side-by-sides, same camera), `sheet_*.jpg` contact sheets, `lookdev_asset_audit_sheet*.jpg`. Full-size PNGs: `D:\uegame\amityhorror_build\M37\captures\`.

## Method (identical for before and after)
Editor SceneCapture2D, 1920×1080, Final Color LDR, cameras from `m37/m37_views.py` (derived from the compiled lanes + terrain, not hand-placed), same lighting presets applied by `capture_m37_ue.py`: midday/morning/afternoon/sunset/night/wet as an **editor approximation** of the environment director (sun rotation, sky light, MPC time/wetness). Auto-exposure with persistent capture state, fixed per-preset compensation. 330 s warm-up (shorter warm-ups left foliage textures non-resident — a 200 s pass rendered grass grey; verified by re-capturing the unchanged map). Views: driver eye, third-person vehicle, pedestrian on footpath, grass close-up, asphalt close-up, gutter/footpath, median, roadside buildings, elevated 30 m, top-down, long distance, landscape transition, V3→V4 seam, night driver, wet, morning, afternoon, sunset, night median lamps, aerial corridor, window-end approach (21 views). Not real gameplay footage; no driving video was recorded (needs a game session).

## Before (M3.6 pilot) → after (M3.7), same cameras
| View | Before | After |
|---|---|---|
| Driver / long distance | road on a flat uniform green plane, cube buildings, low-poly hedge | graded terrain with coherent green/dry patches, roadside grass bands, shrubs and groves, facade buildings, turf median with continuous hedge |
| Grass close-up | landscape texture only | layered grass/ground cover clumps on the verge, colour following the ground |
| Median | low-poly geometric hedge on orange soil | grass turf, trimmed hedge mass, lamp gaps, flowering groups |
| Roadside buildings | white/grey boxes | real footprints with windows, slab lines, plinth, parapet, tint variation; lit windows at night |
| Asphalt close-up | Fine Road scan with shader de-paint | de-cracked clean scan, wear/dust from UV1, no ghost marks |
| Seam V3→V4 | M3.6 pilot window | exact-clipped legacy road meets V4 with no hole (first slice pass showed a hole: fixed) |
| Night | bright night (shared director) | darker night with lamp pools and lit windows (editor approximation; in-game exposure unverified) |

## Defects found by the review loop and fixed (slice v1 → v2 → final)
1. Hole in the legacy road at window ends (whole-triangle dropping) → exact clipping.
2. Dark/black grass from the PN ColorExamples material override → native MI + derived dry MI.
3. Glowing oak canopy (emissive leaves, visible at night) → oak rejected.
4. Orange median soil, very dark hedge core → median turf material, brighter core tint.
5. v3 twin-arm lamps and roadside-barrier walls standing on carriageway asphalt at the kept junction → dropped by rule (29/58 slice, 91/155 corridor).

## Remaining visible weaknesses (manual review, not claimed as AAA)
Trees render very dark (STF materials, also in the M3.6 baseline); the hedge reads as a dark mass; grass blades look temperate; facades are flat at close range; the corridor map ends at the 1.4 × 1.1 km crop (visible edge in aerial views); legacy junction asphalt still shows v3 dashes. A side-by-side review by the user in game is still needed — editor captures are not the in-game image.
