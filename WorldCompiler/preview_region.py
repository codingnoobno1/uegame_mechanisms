"""Top-down SVG of a compiled region (north up) to eyeball roads, buildings and the origin.

    python preview_region.py --region mohali_82a_amity   ->  WorldData/Compiled/<region>/preview.svg
"""
import argparse
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
COL = {"road": "#3a3a40", "footpath": "#b5ab98", "park": "#9ccf8c", "grass": "#b9dca4", "sports": "#cfd99a",
       "construction": "#d8c09a", "scrub": "#c6d3a0", "water": "#8fb7e6", "residential": "#f2ede4",
       "pg": "#e07a2c", "minor": "#8c7f6a", "commercial": "#4f7fd0", "institutional": "#8a5bb0", "unknown": "#9a9a96"}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--region", required=True)
    a = ap.parse_args()
    d = HERE / "WorldData" / "Compiled" / a.region
    m = json.loads((d / "manifest.json").read_text(encoding="utf-8"))
    roads = json.loads((d / "roads.json").read_text(encoding="utf-8"))
    lu = json.loads((d / "landuse.json").read_text(encoding="utf-8"))
    bs = json.loads((d / "buildings.json").read_text(encoding="utf-8"))
    cx, cy = m["boundary"]["center_local_m"]
    h = m["boundary"]["half_size_m"]
    x0, y1 = cx - h, cy + h
    px = lambda x, y: "{:.1f},{:.1f}".format(x - x0, y1 - y)  # noqa: E731  north up
    out = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {0} {0}" width="1000" height="1000">'.format(2 * h),
           '<rect width="100%" height="100%" fill="#e9ecdf"/>']
    for p in lu["landuse"]:
        if p["area_m2"] < 200000:
            out.append('<polygon points="{}" fill="{}" opacity="0.8"/>'.format(
                " ".join(px(*q) for q in p["ring"]), COL.get(p["class"], "#ccc")))
    for r in lu["waterways"]:
        out.append('<polyline points="{}" fill="none" stroke="#5d8fd0" stroke-width="6"/>'.format(
            " ".join(px(*q) for q in r["points"])))
    for r in sorted(roads["roads"], key=lambda r: r["kind"] == "road"):
        out.append('<polyline points="{}" fill="none" stroke="{}" stroke-width="{}" stroke-linecap="round"/>'.format(
            " ".join(px(*q) for q in r["points"]), COL[r["kind"]], max(1.5, r["width_m"])))
    for b in bs:
        out.append('<polygon points="{}" fill="{}" stroke="#222" stroke-width="0.6"/>'.format(
            " ".join(px(*q) for q in b["footprint"]), COL.get(b["class"], "#999")))
    ox, oy = px(0, 0).split(",")
    out.append('<circle cx="{}" cy="{}" r="230" fill="none" stroke="#d22" stroke-width="4" stroke-dasharray="14 8"/>'.format(ox, oy))
    out.append('<circle cx="{}" cy="{}" r="10" fill="#d22"/>'.format(ox, oy))
    out.append('<text x="{}" y="{}" font-size="44" font-family="sans-serif" fill="#a11">Amity (origin) - excluded zone r 230 m</text>'.format(float(ox) + 20, float(oy) - 20))
    out.append('<text x="20" y="60" font-size="48" font-family="sans-serif">{}  2x2 km, north up  (c) OpenStreetMap contributors</text>'.format(a.region))
    out.append('<text x="{}" y="60" font-size="60" font-family="sans-serif">N ^</text>'.format(2 * h - 140))
    for i in range(0, 2 * h + 1, int(m["tile_size_m"]) * 4):
        out.append('<line x1="{0}" y1="0" x2="{0}" y2="{1}" stroke="#000" stroke-opacity="0.08"/>'.format(i, 2 * h))
        out.append('<line x1="0" y1="{0}" x2="{1}" y2="{0}" stroke="#000" stroke-opacity="0.08"/>'.format(i, 2 * h))
    out.append("</svg>")
    path = d / "preview.svg"
    path.write_text("\n".join(out), encoding="utf-8")
    print(path)


if __name__ == "__main__":
    main()
