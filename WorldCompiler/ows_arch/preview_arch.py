"""Offline build + preview of the Phase 3A architecture kit (no Unreal). Writes phase3a/kit_stats.json and preview PNGs."""
import json
import os
import sys
import time

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "pg_factory"))
import arch_kit  # noqa: E402
import arch_far  # noqa: E402
from PIL import Image
ATLAS_PNG = os.path.join(os.path.dirname(HERE), "design", "OpenWorldStreaming", "phase3a", "OWS_FacadeAtlas.png")
arch_far.make_atlas(ATLAS_PNG)
ATL = Image.open(ATLAS_PNG).convert("RGBA")

OUT = os.path.join(os.path.dirname(HERE), "design", "OpenWorldStreaming", "phase3a")
COL = {"Plaster": "#e9dcc2", "Accent": "#b9865a", "Concrete": "#9a9a95", "Glass": "#22313a", "Frame": "#dddddd", "Railing": "#2b2b2b",
       "Tank": "#111111", "Solar": "#24346b", "Shutter": "#8a9aa6", "Signage": "#c0392b", "Door": "#6b3e1f", "Terrace": "#a89f92",
       "Brick": "#a4472f", "Interior": "#f2f2ee", "Floor": "#c9b99b", "Stair": "#8d8d88", "Soil": "#7a5c3a", "Formwork": "#b08a4f"}

P = json.load(open(os.path.join(OUT, "pilot_prepared.json")))
C = json.load(open(os.path.join(OUT, "construction_prepared.json")))
stats = {"pilot": {}, "construction": {}}
t0 = time.time()
errors = []
for name, S, cls in (("pilot", P, arch_kit.Building), ("construction", C, arch_kit.Construction)):
    for rec in S["buildings"]:
        row = {"category": rec["category"], "floors": rec["floors"], "enterable": rec.get("enterable"), "stage": rec.get("construction_stage")}
        for lod in range(4):
            try:
                g = cls(rec).build(lod)
                row["lod%d_tris" % lod] = g.tris()
                row["lod%d_mats" % lod] = len(g.materials())
            except Exception as ex:  # noqa
                import traceback
                errors.append((rec["id"], lod, traceback.format_exc()[-600:]))
        stats[name][rec["id"]] = row
stats["errors"] = errors
stats["build_seconds"] = round(time.time() - t0, 2)
for name in ("pilot", "construction"):
    for lod in range(4):
        v = [r.get("lod%d_tris" % lod, 0) for r in stats[name].values()]
        stats["%s_lod%d_total_tris" % (name, lod)] = sum(v)
        stats["%s_lod%d_max_tris" % (name, lod)] = max(v) if v else 0
json.dump(stats, open(os.path.join(OUT, "kit_stats.json"), "w"), indent=1)
print({k: v for k, v in stats.items() if k not in ("pilot", "construction")})


def atlas_rgb(uvs, col):
    u = sum(x for x, _ in uvs) / len(uvs); v = sum(y for _, y in uvs) / len(uvs)
    r, g_, b, a = ATL.getpixel((min(1023, int(u * 1024)), min(1023, int(v * 1024))))
    t = a / 255.0
    rgb = [(c / 255.0) * (1 - t) + (c / 255.0) * col[i] * 1.15 * t for i, c in enumerate((r, g_, b))]
    return tuple(min(1, x) for x in rgb)


def draw(ax, g, title):
    polys, cols = [], []
    if isinstance(g, arch_far.AtlasGeo):
        for a, b, c in g.T:
            polys.append([g.V[a], g.V[b], g.V[c]])
            cols.append(atlas_rgb([g.UV[a], g.UV[b], g.UV[c]], g.C[a]))
        pc = Poly3DCollection(polys, facecolors=cols, edgecolors="none", linewidths=0)
        ax.add_collection3d(pc)
        (x0, y0, z0), (x1, y1, z1) = g.bounds()
        m = max(x1 - x0, y1 - y0, z1 - z0) / 2 + 0.5
        cx, cy, cz = (x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2
        ax.set_xlim(cx - m, cx + m); ax.set_ylim(cy - m, cy + m); ax.set_zlim(max(0, cz - m), cz + m)
        ax.set_title(title, fontsize=8); ax.view_init(elev=22, azim=-60); ax.set_axis_off()
        return
    for mat, (V, N, T) in g.parts.items():
        for a, b, c in T:
            polys.append([(V[a][0], V[a][1], V[a][2]), (V[b][0], V[b][1], V[b][2]), (V[c][0], V[c][1], V[c][2])])
            cols.append(COL.get(mat, "#ff00ff"))
    pc = Poly3DCollection(polys, facecolors=cols, edgecolors="none", linewidths=0)
    ax.add_collection3d(pc)
    (x0, y0, z0), (x1, y1, z1) = g.bounds()
    m = max(x1 - x0, y1 - y0, z1 - z0) / 2 + 0.5
    cx, cy, cz = (x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2
    ax.set_xlim(cx - m, cx + m); ax.set_ylim(cy - m, cy + m); ax.set_zlim(max(0, cz - m), cz + m)
    ax.set_title(title, fontsize=8)
    ax.view_init(elev=22, azim=-60)
    ax.set_axis_off()


rep = P["representative_lod_set"]
by = {r["id"]: r for r in P["buildings"]}
fig = plt.figure(figsize=(16, 24))
k = 1
for label, bid in rep.items():
    rec = by[bid]
    for lod in range(4):
        ax = fig.add_subplot(6, 4, k, projection="3d")
        g = arch_kit.Building(rec).build(lod)
        draw(ax, g, "%s LOD%d (%d tris)\n%s %s fl=%s %s" % (label, lod, g.tris(), bid[:12], rec["category"], rec["floors"], rec.get("enterable")))
        k += 1
fig.tight_layout()
fig.savefig(os.path.join(OUT, "preview_representative_lods.png"), dpi=80)
plt.close(fig)

stg = {}
for r in C["buildings"]:
    s = r.get("construction_stage")
    if s and s not in stg:
        stg[s] = r
fig = plt.figure(figsize=(16, 4 * len(stg)))
k = 1
for s_, rec in sorted(stg.items()):
    for lod in range(4):
        ax = fig.add_subplot(len(stg), 4, k, projection="3d"); k += 1
        g = arch_kit.Construction(dict(rec)).build(lod)
        draw(ax, g, "stage %s %s LOD%d (%d tris) FICTIONAL" % (s_, rec.get("construction_stage_name"), lod, g.tris()))
fig.tight_layout()
fig.savefig(os.path.join(OUT, "preview_construction_stages.png"), dpi=80)
print("previews written")
