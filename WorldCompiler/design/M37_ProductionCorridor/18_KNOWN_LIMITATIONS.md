# 18 — Known limitations (honest list)

## Not done / out of scope by the brief
1. **Junctions**: the sector-road crossing and Tribune Chowk (OSM roundabout) are the kept legacy v3 junctions — traversable, but with v3 defects (world-aligned asphalt with ghost dashes, 3.0/4.5 m dashes, flat profile). Full junction model = M3.8. Lane `predecessors/successors` stay empty.
2. **No World Partition / HLOD / runtime data layers** for the M3.7 maps (non-WP levels). Master map, WP grids and HLOD settings untouched (12).
3. **No frame-time measurements** (avg/1 % low/P95/P99, GPU/game/render ms, draw calls, VRAM): they need a game session, which this project's standing rule reserves for the user's OK. Specs are prepared (`m37/m37_drive_spec.py perf|drives`, `m37/run_m37_harness.ps1`). Only editor scene-content numbers are reported (14).
4. **No driving at 30/60/100 km/h, first-person walk, or real gameplay video** on the M3.7 windows (same reason). Collision continuity is verified by traces only.
5. **Android**: no mobile material variant built; no compatibility claimed.
6. **Unreal build is not incremental** (full map rebuild); offline data is.

## Visual quality: placeholders (flagged in 05/17)
7. **Tree species**: STF temperate broadleaf trees stand in for neem/arjun/jamun etc. They also render very dark in the editor captures (their leaf materials; same in the M3.6 baseline). The EnvironmentPack1 oak was rejected (emissive canopy glows at night).
8. **Hedge**: procedural (box core + STF bush shell); reads as a dark trimmed mass, not a species-accurate Murraya/Duranta hedge. Flowering groups use the STF nettle (yellow) as a stand-in.
9. **Grass look** is temperate (PN pack), not Indian doob/Bermuda; dry variant is a tint of the same meshes.
10. **Clean asphalt**: faint hairline cracks remain at 1:1 texel view (07). A genuine clean scan is requested.
11. **Buildings**: flat walls with shader windows (good at 40–100 m, flat at 5 m), no balconies/tanks/gates geometry, single LOD, grammar assignment from registry class whose `industrial` labels have a known provenance issue. Compound walls are a plausible reconstruction (no plot data).
12. **Streetlights**: kit mesh + emissive cards + shadowless spot lights, photometry unsurveyed; lamps on the kept legacy junctions are the v3 ones.
13. **Kerb paint, footpath dimensions, verge width, median planting**: profile defaults, confidence C (no licence-clean Purv Marg photos; user photos requested).

## Environment / lighting
14. **Night exposure**: the shared environment director's night EV floor (−1.8) was not changed globally. M3.7 maps add a *bound* post-process volume (`M37_ExposureFloor`, priority 50) overriding only the minimum auto-exposure (EV100 0.6) — local to these maps. Its effect in the real game session is **unverified**; the editor captures use an editor approximation of the director's presets (sun angle, sky light, MPC time/wetness), not the subsystem itself.
15. Captures are editor SceneCapture2D frames with persistent auto-exposure; not identical to in-game frames (no Lumen history parity, no TAA history).

## Data / method
16. **DEM is a DSM** (GLO-30): the 30 m low-pass (L0b) is an inferred correction without a DTM to check against. Max change 5–6 m at isolated blobs.
17. **Sector IDs unresolved** (no sector polygons in the data); interfaces carry evidence only.
18. **M3.6 pilot keeps its stub dash** at the start of its warning section (the fix is opt-in for M3.7 segments so the M3.6 pilot stays byte-identical).
19. The shared `tricity/ue_hism_helper.py` forces a low LOD on many foliage meshes in every map that uses it (incl. M3.6 trees); M3.7 bypasses it but did not change it (shared code, other maps).
20. Legacy lamps standing on v3 carriageway asphalt are dropped only inside the M3.7 maps (29 slice / 91 corridor); the v3 data itself is unchanged.
21. `Scene_RoadsideConstruction` (Megascans shrubs, street props) is on disk but invisible to the 5.3 asset registry — not used, cause not investigated.
22. Bands > 100 m have no skyline/distant proxies; beyond the 1.39 × 1.13 km crop the corridor map ends (sky only).
