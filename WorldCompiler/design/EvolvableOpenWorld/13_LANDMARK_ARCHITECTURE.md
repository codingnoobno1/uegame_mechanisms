# 13 · Landmark architecture (W14)

Example: a **fictional corporate headquarters** inspired by Mohali's IT/commercial environment (Airport Road / IT City). It is not a copy
of any real company's building or interior; real landmark names (Bestech, Infosys, MCC…) stay in the registry as geography only.

## Exterior (B5, V3 skyline)
Recognisable silhouette, premium facade (own master material, not the residential atlas), landscaped arrival, entrance plaza, parking,
exterior lighting. Assets: `SM_EXT_HQ` (LOD0–3), `SM_EXT_HQ_Site` (plaza, landscape, parking), `SM_SKY_HQ` (≤ 200 tris skyline proxy).

## Interior zones (each its own level, same building origin)
| Zone | Level | Loaded when |
|---|---|---|
| reception + atrium | `L_INT_HQ_Lobby` | player within 45 m of the entrance, or mission |
| lifts | lift car actor + floor stops (contract `vertical_links`) | lobby loaded |
| cafeteria | `L_INT_HQ_F01` | entering via lift or mission |
| office floors | `L_INT_HQ_F02..Fnn` | only the floor the player travels to (+1 prefetch) |
| meeting rooms | inside floor levels | with their floor |
| mission spaces | Data Layer `DL_Mission_HQ_*` or `L_MIS_HQ_*` | mission active |
Seen from Airport Road the building costs: exterior LOD (or HLOD/skyline) only — **no office floor is resident**.

## Version coexistence
```
HQ Exterior v1  ──┐ contract v1 ──┬── HQ Lobby v1 / v2
HQ Exterior v2  ──┘ (same apertures, envelope hash) └── HQ Floor01 v1
                                                    └── HQ Mission Extension v1 (Data Layer, requires Lobby >= v1, contract 1)
```
- Exterior v2 is compatible with Lobby v1/v2 as long as contract v1 holds (same envelope hash).
- If Exterior v2 moves the entrance → contract v2 → Lobby v3 required in the same release (dependency engine blocks otherwise).
- Mission extensions declare `requires` on zone versions; they never modify the zone assets.
