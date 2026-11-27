# 11 · Interior camera system

OBSERVED: in the user's recording the camera and character intersect walls in the PG corridor (frames 4.8–5.5 s, 13.3–16.2 s).
The corridor is narrower than the third-person spring-arm clearance (INFERRED; measure from the contract `usable_boundary`).

| Mode | When | Arm length / offset | FOV |
|---|---|---|---|
| outdoor third person | outside any interior volume | existing | existing |
| interior third person | inside a room ≥ 2.8 m short side | 180–220 cm, shoulder offset 40 cm | 75 |
| narrow corridor | room/corridor short side < 2.8 m (contract `camera_tight`) | 90–120 cm, high shoulder | 80 |
| over-the-shoulder | aiming / interaction | 120 cm | 70 |
| first person | player toggle or corridor < 1.2 m | 0 | 85 |
Rules: spring-arm probe channel collides with B structure + C linings (not furniture); interpolated arm length (≈ 0.25 s) with
smooth recovery; mode chosen from the room the pawn is in (contract room function + width), not from raycasts alone; works the same
before and after `L_INT` loads because exterior walls (A) always block the probe.
Implementation: C++ component on the player character (project module, not the TricityUI plugin), data from the contract.
