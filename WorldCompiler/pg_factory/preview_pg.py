"""Offline preview of PG_001 (no Unreal): flat-shaded orthographic renders + SVG floor plans.

  python preview_pg.py <out_dir>
Writes preview_<view>.png for the exterior LODs and the interior, and floor_plan_G.svg / floor_plan_F.svg.
Painter's algorithm, so tiny sorting artefacts are expected; it is a layout check, not a render.
"""
import math
import os
import sys

from PIL import Image, ImageDraw

import pg_001 as P

COL = {P.EXT: (236, 232, 222), P.ACC: (214, 196, 170), P.INT: (245, 245, 240), P.CONC: (160, 160, 155),
       P.GRAN: (70, 66, 64), P.FLOOR: (200, 190, 175), P.BATH: (170, 200, 215), P.TERR: (175, 165, 150),
       P.MSB: (25, 25, 28), P.STEEL: (150, 155, 160), P.ALU: (190, 192, 196), P.GLASS: (60, 90, 110),
       P.WOOD: (130, 80, 45), P.PLB: (20, 20, 20), P.PLW: (235, 235, 235), P.CER: (250, 250, 250),
       P.PAVER: (150, 140, 130), P.SIGN: (200, 40, 40), P.TIN: (120, 140, 150), P.RUB: (30, 30, 30),
       P.FAB: (90, 110, 160), P.RED: (200, 30, 30), P.MARK: (250, 250, 250)}


def render(geo, view, path, size=(1400, 1000)):
    yaw, pitch = {"iso": (35, 30), "front": (0, 0), "rear": (180, 0), "left": (-90, 0), "right": (90, 0),
                  "top": (0, 89.9), "iso_rear": (215, 30)}[view]
    cy, sy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    cp, sp = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    light = (-0.4, -0.6, 0.7)
    tris = []
    for mat, (V, N, T) in geo.parts.items():
        c = COL.get(mat, (255, 0, 255))
        for t in T:
            pts = []
            for i in t:
                x, y, z = V[i]
                # camera looks along +y (towards the front face) rotated by yaw, tilted by pitch
                xr, yr = x * cy - y * sy, x * sy + y * cy
                u = xr
                v = z * cp + yr * sp
                depth = yr * cp - z * sp
                pts.append((u, v, depth))
            n = N[t[0]]
            shade = 0.45 + 0.55 * max(0.0, (n[0] * light[0] + n[1] * light[1] + n[2] * light[2]))
            tris.append((sum(p[2] for p in pts) / 3, pts, tuple(int(min(255, ch * shade)) for ch in c)))
    us = [p[0] for _, pts, _ in tris for p in pts]
    vs = [p[1] for _, pts, _ in tris for p in pts]
    u0, u1, v0, v1 = min(us), max(us), min(vs), max(vs)
    s = min((size[0] - 60) / max(1e-6, u1 - u0), (size[1] - 60) / max(1e-6, v1 - v0))
    img = Image.new("RGB", size, (200, 215, 230))
    d = ImageDraw.Draw(img)
    for depth, pts, col in sorted(tris, key=lambda t: -t[0]):
        d.polygon([(30 + (p[0] - u0) * s, size[1] - 30 - (p[1] - v0) * s) for p in pts], fill=col)
    img.save(path)


def main(out):
    os.makedirs(out, exist_ok=True)
    full = P.Geo()
    full.add_geo(P.build_site(0))
    full.add_geo(P.exterior_in_plot(0))
    for v in ("iso", "iso_rear", "front", "left", "top"):
        render(full, v, os.path.join(out, "preview_exterior_L0_%s.png" % v))
    for lod in (1, 2, 3):
        g = P.Geo(); g.add_geo(P.build_site(min(lod, 2))); g.add_geo(P.exterior_in_plot(lod))
        render(g, "iso", os.path.join(out, "preview_exterior_L%d_iso.png" % lod))
    inter = P.Geo()
    b = P.Geo(); b.add_geo(P.build_interior())
    # interior check: ground + first floor only, seen from above
    for mat, (V, N, T) in b.parts.items():
        keep = [t for t in T if max(V[i][2] for i in t) < P.LEVELS["F1"] + 2.95]
        if keep:
            vv, nn, tt = inter._p(mat)
            k = len(vv)
            idx = sorted({i for t in keep for i in t})
            remap = {i: k + j for j, i in enumerate(idx)}
            vv.extend(V[i] for i in idx); nn.extend(N[i] for i in idx)
            tt.extend(tuple(remap[i] for i in t) for t in keep)
    render(inter, "iso", os.path.join(out, "preview_interior_G_F1_iso.png"))
    P.floor_plan_svg("G", os.path.join(out, "floor_plan_G.svg"))
    P.floor_plan_svg("F", os.path.join(out, "floor_plan_F.svg"))
    print("wrote previews to", out)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "preview")
