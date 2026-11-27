"""Floor plans drawn from the aperture contracts (rooms, apertures by kind, entry) - visual check of the contract data."""
import glob
import json
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.patches import Polygon as MPoly, Rectangle  # noqa: E402

EOW = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APC = os.path.join(EOW, "registry", "aperture_contracts")
OUT = os.path.join(EOW, "visualizations", "fig07_aperture_contracts_ground_floor.png")
COL = {"window": "#1f77b4", "door": "#d62728", "entrance": "#d62728", "entrance_shutter": "#d62728", "balcony_door": "#ff7f0e",
       "ventilator": "#9467bd", "opening": "#2ca02c"}
files = [f for f in sorted(glob.glob(os.path.join(APC, "*.json"))) if not f.endswith("contracts_report.json")]
fig, axes = plt.subplots(1, len(files), figsize=(6 * len(files), 6.5))
for ax, fn in zip(axes, files):
    c = json.load(open(fn))
    f0 = next(f for f in c["floors"] if f["index"] == (1 if c["building_id"] == "ARCH_PG_001" else 0))
    ax.add_patch(MPoly(f0["usable_boundary"], closed=True, fill=False, ec="k", lw=2))
    for i, r in enumerate(f0["rooms"]):
        if "polygon" in r:
            ax.add_patch(MPoly(r["polygon"], closed=True, fc=plt.cm.Pastel1(i % 9), ec="#666", lw=0.6, alpha=0.9))
            xs, ys = zip(*r["polygon"])
        else:
            x0, y0, x1, y1 = r["rect"]
            ax.add_patch(Rectangle((x0, y0), x1 - x0, y1 - y0, fc=plt.cm.Pastel1(i % 9), ec="#666", lw=0.6))
            xs, ys = (x0, x1), (y0, y1)
        ax.text(sum(xs) / len(xs), sum(ys) / len(ys), r.get("name", "R%02d" % (i + 1)) + "\n%.1f m²" % r["area_m2"], ha="center", va="center", fontsize=6.5)
    for a in c["apertures"]:
        if a["floor_index"] != f0["index"]:
            continue
        x, y = a["center_local_m"][:2]
        nx, ny = a["normal"]
        tx, ty = -ny, nx
        w = a["width_m"] / 2
        ax.plot([x - tx * w, x + tx * w], [y - ty * w, y + ty * w], color=COL.get(a["kind"], "k"), lw=4, solid_capstyle="butt")
    for e in c["entries"]:
        ex, ey = e["exit_transform_local"][:2]
        nx_, ny_ = e["entry_transform_local"][:2]
        ax.annotate("", xy=(nx_, ny_), xytext=(ex, ey), arrowprops=dict(arrowstyle="->", color="#d62728", lw=2))
    ax.set_aspect("equal"); ax.autoscale_view(); ax.margins(0.12)
    ax.set_title("%s\n%s  floor %d  |  %d apertures, %d rooms (all floors)\nenvelope %s" % (
        c["building_id"][:24], c["category"], f0["index"], len(c["apertures"]), sum(len(f["rooms"]) for f in c["floors"]), c["exterior_envelope_hash"][:12]), fontsize=8.5)
handles = [plt.Line2D([], [], color=v, lw=4) for v in ("#1f77b4", "#d62728", "#ff7f0e", "#9467bd", "#2ca02c")]
fig.legend(handles, ["window", "door / entrance", "balcony door", "ventilator", "internal opening"], loc="lower center", ncol=5)
fig.suptitle("Aperture contracts generated from the building generators (rooms, apertures, entry arrow)", fontsize=11)
fig.savefig(OUT, dpi=120, bbox_inches="tight")
print("wrote", OUT)
