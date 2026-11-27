"""Textured front-elevation check of the baked far LODs (verifies atlas UV mapping, tile choice, tint, orientation)."""
import json
import math
import os
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "pg_factory"))
import arch_kit  # noqa: E402
import arch_far  # noqa: E402

P3A = os.path.join(os.path.dirname(HERE), "design", "OpenWorldStreaming", "phase3a")
ATL = Image.open(os.path.join(P3A, "OWS_FacadeAtlas.png")).convert("RGBA")
PX = 40   # px per metre


def tinted(crop, col):
    out = Image.new("RGB", crop.size)
    src, dst = crop.load(), out.load()
    for y in range(crop.size[1]):
        for x in range(crop.size[0]):
            r, g, b, a = src[x, y]
            t = a / 255.0
            dst[x, y] = tuple(int(min(255, c * ((1 - t) + t * col[i] * 1.15))) for i, c in enumerate((r, g, b)))
    return out


def elevation(rec, lod):
    b = arch_kit.Building(rec)
    G = b.build(lod)
    k = next((i for i, e in enumerate(b.edges) if e.get("front")), max(range(len(b.frames)), key=lambda i: b.frames[i][2]))
    A, B, L, u, n = b.frames[k]
    nU = (n[0], -n[1], 0.0)
    Au = (A[0], -A[1])
    uU = (u[0], -u[1])
    H = b.H + 4.5
    canvas = Image.new("RGB", (int(L * PX) + 2, int(H * PX) + 2), (150, 190, 230))
    for q in range(0, len(G.V), 4):
        if q + 3 >= len(G.V):
            break
        nn = G.N[q]
        if abs(nn[2]) > 0.1 or nn[0] * nU[0] + nn[1] * nU[1] < 0.99:
            continue
        pts = G.V[q:q + 4]
        ss = [(p[0] - Au[0]) * uU[0] + (p[1] - Au[1]) * uU[1] for p in pts]
        zz = [p[2] for p in pts]
        uvs = G.UV[q:q + 4]
        u0, u1 = min(x for x, _ in uvs), max(x for x, _ in uvs)
        v0, v1 = min(y for _, y in uvs), max(y for _, y in uvs)
        w, h = max(1, int((max(ss) - min(ss)) * PX)), max(1, int((max(zz) - min(zz)) * PX))
        crop = ATL.crop((int(u0 * 1024), int(v0 * 1024), max(int(u0 * 1024) + 1, int(u1 * 1024)), max(int(v0 * 1024) + 1, int(v1 * 1024)))).resize((w, h))
        canvas.paste(tinted(crop, G.C[q]), (int(min(ss) * PX), int((H - max(zz)) * PX)))
    return canvas, G.tris()


P = json.load(open(os.path.join(P3A, "pilot_prepared.json")))
by = {r["id"]: r for r in P["buildings"]}
rows = []
for label, bid in P["representative_lod_set"].items():
    row = []
    for lod in (2, 3):
        img, tris = elevation(by[bid], lod)
        d = ImageDraw.Draw(img)
        d.text((4, 4), "%s LOD%d %d tris" % (label, lod, tris), fill=(0, 0, 0))
        row.append(img)
    rows.append(row)
W = sum(max(r[i].size[0] for r in rows) for i in range(2)) + 30
Hh = sum(max(im.size[1] for im in r) for r in rows) + 10 * len(rows)
sheet = Image.new("RGB", (W, Hh), (255, 255, 255))
y = 0
colw = [max(r[i].size[0] for r in rows) for i in range(2)]
for r in rows:
    x = 0
    for i, im in enumerate(r):
        sheet.paste(im, (x, y))
        x += colw[i] + 15
    y += max(im.size[1] for im in r) + 10
sheet.save(os.path.join(P3A, "elevation_far_lods.png"))
print("written", sheet.size)
