# 11 · Lighting and camera configuration

Lighting (detail: PG_Architecture_V2 doc 10): one world sun / sky atmosphere / skylight / clouds / weather / time of day. Interiors add
only local fixtures (a visible fixture mesh for each light source) and a **bounded** interior post-process volume (usable boundary).
Audit (VERIFIED in code): `setup_template_level` puts an **unbound** PPV with auto-exposure fixed at 1.0 into every OWS lab map — fine for
comparison captures, wrong for gameplay. The streaming lab uses the world's normal exposure plus the interior bounded PPV
(limited EV range, ~0.5–1 s adaptation) so stepping through the door adapts instead of blowing out the corridor.
Mission test light (`L_MIS_…` red point light at the door) is mission content: loaded only while its mission is active (retain
request), not part of free roam.
Camera (detail: V2 doc 11): exterior third person · interior third person · narrow corridor · over-the-shoulder · first person ·
vehicle. Mode chosen from the contract room (function + short side); collision probe against A + B + C (not furniture); 0.25 s
interpolation. Glass blocks the probe, so the camera never passes through a window; looking out works in first person and interior
third person.
