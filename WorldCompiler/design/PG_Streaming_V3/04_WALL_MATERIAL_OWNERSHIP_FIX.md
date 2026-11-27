# 04 · Wall material ownership fix

Defect (VERIFIED in code): `arch_kit.Building.build(lod=0)` emitted the inner face of exterior walls (`inner_faces`) in the `Plaster`
slot, whose material is the exterior palette instance (`MI_OWS_Plaster_<family>_<variant>`); jambs/sills at openings were not emitted
(open wall cavity, light leak); glass was one outward quad of an opaque material.

Fix (implemented 2026-11-26 in `arch_kit.py`, opt-in `wall_ownership: "v2"` per building — every other building keeps byte-identical
geometry because the original code path is untouched):
| Surface | Slot | Owner | Material |
|---|---|---|---|
| outer wall face | `Plaster` | A exterior | exterior palette |
| inner wall face | `WallInner` | A (shell primer), lined by C | `MI_OWS_WallInner` neutral primer — never the exterior colour |
| outer reveal (outer face → frame plane, 8 cm) | `Plaster` | A | exterior palette |
| inner reveal (frame plane → inner face) | `WallInner` | A primer, C trims | primer |
| door/window jambs, sills, heads | emitted, split at `REVEAL_SPLIT` = 0.08 m | A | as above |
| window glass | `GlassClear`, both faces | A (aperture assembly) | `M_OWS_GlassClear`: translucent, surface-lit, no opaque shadow |
| window frames | `Frame`, all faces (room side closed) | A | existing |

Offline check (pilot PG, same overrides, with/without v2): v1 = Plaster 664 tris, Glass 54; v2 = Plaster 700, **WallInner 432**,
**GlassClear 108**, Frame 1656; the enterable house and shop are unchanged. Unreal side: `WallInner` entry in `GLOBAL` and
`ensure_glass_clear()` in `build_phase3a_ue.py` (applied on the next build — needs the Unreal lock).
Interior finishing (C) adds paint linings 3 mm inside the primer when the interior is loaded (no coplanar faces); collision stays with A.
An exterior colour change rewrites only A's slots; an interior paint change only C's linings.
