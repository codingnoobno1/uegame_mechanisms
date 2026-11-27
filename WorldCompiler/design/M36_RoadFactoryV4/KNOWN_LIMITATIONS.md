# M3.6 Known limitations (honest list)

## Not implemented (by scope)
1. **No junction connectivity.** Lanes are mid-block only. `predecessors` and `successors` are empty, and segment ends join the legacy v3 network with no lane contract (`connectivity_note` in `lanes.json`). The window was chosen to contain no junction.
2. **No intersections, roundabouts, stop/give-way lines, zebras, arrows or hatching** were placed. They are registered in `marking_registry_v1.json` (IRC:35 values) but not generated.
3. **Only one profile is validated** (`CHD_V2_BOULEVARD`). The six other profiles are `preliminary`.
4. **No World Partition / HLOD for v4 chunks.** The pilot is a non-WP level with all chunks resident. Interfaces record `streaming_dependency: pilot persistent`.
5. **No LODs on v4 chunk meshes.** The LOD policy is written in the profile, but only LOD0 is built.

## Visual quality: placeholders (flagged in `m36/M36_ASSET_MANIFEST.json`)
6. **Median hedge** is the generic SukhnaLakeRealism block hedge. It reads as low-poly up close.
7. **Trees** are STF "green tree" assets, not neem, arjun or peepal.
8. **Lamps** are the kit twin-arm mesh with two shadowless spot lights each. The photometry is not surveyed, and the lamp head has no emissive.
9. **Paint** is procedural (noise chipping, dirt, wetness). It has no retro-reflective bead response at night.
10. **Kerb paint scheme** (black-white 500 mm) and **footpath surface** (cast concrete) are confidence C. They need the user's own photos of Purv Marg.

## Environment
11. **Night exposure.** The shared `TricityEnvironmentSubsystem` keeps auto-exposure at EV100 ≥ about −0.8–−1.8 at night, so the night view looks bright overall. This affects every map (the baseline too) and was not changed: it lies outside M3.6's isolation rules.
12. **Wet view.** Wetness and puddles come from the existing MPC (`RoadWetness`, `PuddleIntensity`) read by the new material. Puddles are noise-placed, biased toward the road edges, and do not use real low points.

## Legacy context in the pilot map
13. **Legacy v3 roads around the pilot** are clipped copies of the corridor chunks. They keep the v3 defects: world-aligned asphalt, and the 3.0/4.5 m dash instead of IRC 3/6. The largest vertical jolts in the drives happened on legacy road 66–124 m from the seams (up to 1.07 m/s at 100 km/h), not on v4.
14. **The v3 corridor's own asphalt (`MI_Env_Asphalt`) shows ghost dashes.** The Megascans `Fine_Road_vgdlejpew` scan has a dashed white line baked into its albedo; the Megascans preview sphere shows it. World-aligned tiling scatters it across every v3 road (see `evidence/baseline_v3/view_03_top_down_near_ortho.jpg`). It is fixed only in `MI_RoadV4_Asphalt_ChdAged`, via the `RemoveBakedPaint` switch. Production should use a clean asphalt texture (request filed).
15. **Seam contract with v3 is ad hoc.** It works through a 20 m camber runoff, end heights pinned to the v3 surface (measured steps ≤ 5.2 mm, `m36/M36_SEAM_CHECK.json`) and footprint clipping of legacy chunks. It is not a general interface implementation.

## Process and measurement
16. **The video is about 4 fps.** Each harness frame grab stalls the game by about 0.3 s, so 110 frames were captured over 485 m and encoded at 4 fps (≈ real-time 60 km/h). It is a review aid, not a smooth gameplay recording.
17. **Geometric validation cannot see texture content.** The baked-paint ghost dashes passed every geometric check and were found by visual review. M3.7 should add an image-based check, e.g. a top-down capture compared with the marking mask.
18. **Performance** was measured only in an editor `-game` session on an RTX 4060. Cooked, Shipping and Android were not measured.
