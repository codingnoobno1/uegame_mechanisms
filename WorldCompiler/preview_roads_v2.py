"""Render the compiled roads-v2 triangles (not the source polylines) for a window, north up.

    python preview_roads_v2.py --region mohali_82a_amity --center 0 0 --size 300
"""
import argparse
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
FILL = {"footpath": "#c9bca4", "asphalt": "#2c2d31", "pavement": "#a9a69f", "kerb": "#e8e4da", "marking": "#ffffff"}
ORDER = ["footpath", "asphalt", "pavement", "kerb", "marking"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--region", required=True)
    ap.add_argument("--center", nargs=2, type=float, default=[0.0, 0.0])
    ap.add_argument("--size", type=float, default=300.0)
    a = ap.parse_args()
    d = HERE / "WorldData" / "Compiled" / a.region
    cx, cy = a.center
    h = a.size / 2
    x0, y1 = cx - h, cy + h
    layers = {k: [] for k in ORDER}
    for f in sorted((d / "roads_v2").glob("T_*.json")):
        tile = json.loads(f.read_text(encoding="utf-8"))
        for layer, m in tile.items():
            ox, oy = m["origin"]
            v = m["v"]
            for t in m["t"]:
                pts = [(v[i][0] + ox, v[i][1] + oy) for i in t]
                if all(abs(p[0] - cx) > h + 5 or abs(p[1] - cy) > h + 5 for p in pts):
                    continue
                layers[layer].append(" ".join("{:.2f},{:.2f}".format(p[0] - x0, y1 - p[1]) for p in pts))
    out = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {0} {0}" width="1000" height="1000">'.format(a.size),
           '<rect width="100%" height="100%" fill="#7d9a5b"/>']
    for layer in ORDER:
        col = FILL[layer]
        out += ['<polygon points="{}" fill="{}" stroke="{}" stroke-width="0.05"/>'.format(p, col, col)
                for p in layers[layer]]
    out.append('<text x="4" y="12" font-size="9" font-family="sans-serif" fill="#fff">roads v2 triangles, {} m window at ({}, {}), north up</text>'
               .format(int(a.size), int(cx), int(cy)))
    out.append("</svg>")
    path = d / "preview_roads_v2.svg"
    path.write_text("\n".join(out), encoding="utf-8")
    print(path, {k: len(v) for k, v in layers.items()})


if __name__ == "__main__":
    main()
