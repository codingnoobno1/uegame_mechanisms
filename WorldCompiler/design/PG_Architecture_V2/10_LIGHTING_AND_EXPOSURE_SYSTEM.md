# 10 · Lighting and exposure system

## Defects and probable causes
| Defect (OBSERVED) | Probable cause | Check |
|---|---|---|
| corridor blown out | white unlit-looking plaster + point light close to walls + fixed exposure (`auto_exposure_min/max = 1.0` in the lab PPV set by `setup_template_level`) + daylight through the door | measure luminance with the view harness |
| bedrooms nearly black | lights only at `rec.interior.lights` positions, not one per room; Lumen GI off at the Medium/Epic preset used? | per-room rig; verify GI setting in the graphics preset |
| red exterior wash | mission level red point light at the door (`L_MIS_…`) | mission marker → small emissive marker, no façade light |
| excessive reflectivity | glossy floor + no roughness variation | `M_Arch_Tile` roughness ≥ 0.15 + normal |
| streaming discontinuity | interior lights appear/disappear with the level | fade light intensity over 0.5 s on Ready/unload |

## Room profiles (LightingProfileFactory; lumens are starting values, measured afterwards — not one global 4,000 lm)
| Room function | Rig | Colour temp | Target |
|---|---|---|---|
| drawing room | 4–6 downlights (rect/spot, 400–600 lm each) + warm cove (rect light strip) | 3000–3500 K cove, 4000 K downlights | even, warm edges |
| bedroom | 2–4 downlights + cove (if ceiling profile has one) + bedside task | 3000 K | soft |
| kitchen | 2 downlights + under-cabinet strip | 4000 K | task-bright |
| bathroom | 1 downlight + mirror light | 4000 K | bright, small |
| corridor/stair | 1 downlight per 3 m | 3500 K | lower than rooms |
| terrace/washing | daylight + 1 bulkhead | 4000 K | |
## Exposure
Interior post-process volume per building (in `L_INT`, unbound = false, bounds = usable boundary): auto-exposure range limited
(e.g. EV100 −1…+3 indoors vs outdoor 8…14 — values to be tuned on screenshots) with a short adaptation so stepping through the door
adapts in ~0.5–1 s. The lab-wide fixed exposure stays only for comparison captures.
