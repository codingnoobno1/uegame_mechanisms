# 07 — Clean asphalt, road material and markings (M3.7D)

## Clean, marking-free asphalt
| Candidate (audit) | Finding | Used |
|---|---|---|
| Megascans `Fine_Road_vgdlejpew` (M3.6) | baked dashed white line (M3.6 finding); PNG export from 5.3 failed (`ok: false`), so it could not be cleaned offline | no |
| Epic AutomotiveBridgeScene `T_Asphalt_Cracked_{A,N,R,AO}` (8192²) | genuine scan, **no painted markings**, but light filled cracks across the whole tile | **yes, de-cracked** |
| `Scene_RoadsideConstruction` asphalt | not visible to the 5.3 asset registry | no |

`m37/m37_clean_asphalt.py` (deterministic, ~35 s): 8K → 4K area resample; crack mask by hysteresis on a band-pass (σ 3–16 px) seeded by long components; masked pixels refilled from the same scan rolled by fixed offsets (tile-safe) with a 1.5 px feather; the same mask/fill is applied to normal, roughness and AO; then the crack-width band (σ 2.5–18 px) is attenuated 85 % (frequency separation) to flatten remaining hairlines while keeping aggregate and macro tone; normals re-normalised.

| Metric (`m37/data/M37_CLEAN_ASPHALT.json`) | Before | After |
|---|---|---|
| long bright crack components | 75 | **0** |
| crack pixel fraction | 1.13 % | 0 % |
| straight painted-line score (row/column high-pass mean) | 2.42 | 0.40 |

Honest status: at 1:1 texel view **faint hairline cracks remain** (≈1–2 px, below the attenuated band). They read as asphalt texture at driving distance but a genuine clean scan is requested (`m37_req_mat_asphalt_clean_v01`). Textures: `/Game/Tricity_UT/Experiments/M37/Textures/T_M37_AsphaltClean_{D,N,ORM}` (4096², local-only binaries, regenerable from the exported source PNGs). The baked-paint removal switch is OFF for every M3.7 asphalt instance (no shader de-painting, 4 fewer samples).

## Road material system (M3.7 copies, shared/M3.6 assets untouched)
Master `M_M37_RoadSurface` (same graph as `M_RoadV4_Surface`, built by the M3.6 function into the M3.7 folder): road-aligned UV0 (chainage/lateral), UV1 metres for wheel-path wear and edge dust, world-noise macro variation and sparse patch repairs, ageing desaturation, MPC wetness/puddles/dust. Instances:
| MI | Use |
|---|---|
| `MI_M37_Asphalt_ChdAged` | Purv Marg (default): wear 0.8, patches 0.45 @ 10 %, age 0.25 |
| `MI_M37_Asphalt_New` | fresh overlay: no patches, little wear, darker |
| `MI_M37_Asphalt_Highway` | heavier wheel-path wear |
| `MI_M37_Asphalt_Residential` | older, more repairs, lighter |
| `MI_M37_Asphalt_DustyEdges` | wide edge dust (unkerbed roads) |
| wet | not a separate MI: wetness/puddles come from the shared MPC (`RoadWetness`, `PuddleIntensity`) so all variants react to weather |
Kerb, painted kerb, gutter, footpath and median soil MIs are M3.7 copies with the M3.6 values. Wear is computed in the shader from UV1 and never baked into the paint; markings stay separate geometry (`MI_M37_Paint_White`), so nothing is painted twice.

Texture scale: the clean scan is finer than Fine Road, so `UVScale` 3.0 on the profile's 8 m tile (≈2.7 m repeat). Road-aligned UVs, chunk continuity (UV jump 0.0), marking dimensions, geometry, lane IDs and collision are unchanged by the material.

## Markings
Same IRC:35 registry (LM02 normal 3/6 m, LM12 warning 3/3 m, LM24 edge lines, 150 mm). New in M3.7: `snap_marking_sections` (see 01 finding 3) — section starts move to a common boundary of both patterns, so every interior dash is exactly 3.000 m, gaps are 3 or 6 m, and warning sections are 127–135 m (≥ 120 m). Strict connected-component check: 0 bad lengths, 0 bad gaps, 0 phase errors (15_ENGINEERING_VALIDATION).

## Android
Not built. The road master is ~500 PS instructions on PC (M3.6 measured 498). A mobile variant should drop the custom wear/dust HLSL and the de-paint branch (already off) and use one macro noise; with the clean texture the de-paint samples are no longer needed. **No Android compatibility is claimed.**
