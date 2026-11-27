"""Offline analytical maps and charts for the Spatial Mathematics audit (matplotlib + shapely; never touches Unreal).

    WorldCompiler/.venv/Scripts/python.exe design/SpatialMathematics/scripts/make_visualizations.py
"""
import json
import math
import pickle
from collections import Counter
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt                     # noqa: E402
import numpy as np                                  # noqa: E402
import shapely                                      # noqa: E402
from matplotlib.collections import PatchCollection  # noqa: E402
from matplotlib.lines import Line2D                 # noqa: E402
from matplotlib.patches import Patch, PathPatch, Polygon as MPoly  # noqa: E402
from matplotlib.path import Path as MPath           # noqa: E402
from shapely.geometry.polygon import orient         # noqa: E402

HERE = Path(__file__).resolve().parent
SM = HERE.parent
RAW = SM / "raw"
OUT = SM / "visualizations"
OUT.mkdir(parents=True, exist_ok=True)
REC = json.loads((RAW / "building_records_full.json").read_text(encoding="utf-8"))
RES = json.loads((RAW / "analysis_results.json").read_text(encoding="utf-8"))
LY = pickle.loads((RAW / "layers.pkl").read_bytes())
LAYERS = {k: shapely.from_wkb(v) for k, v in LY["layers"].items()}
EXCL = {k: shapely.from_wkb(v) for k, v in LY["cover_excl"].items()}
UNCL = shapely.from_wkb(LY["unclassified"])
H = RES["region"]["half_size_m"]
BY = {x["id"]: x for x in REC}
DPI = 170


def short(bid):
    return bid[:12] if bid.startswith("ovt_") else bid


def polys_of(g):
    if g is None or g.is_empty:
        return []
    if g.geom_type == "Polygon":
        return [g]
    if hasattr(g, "geoms"):
        out = []
        for p in g.geoms:
            out += polys_of(p)
        return out
    return []


def _poly_to_path(p):
    """Exact matplotlib compound Path for a Shapely Polygon with any number of holes (CCW exterior, CW interiors)."""
    p = orient(p, sign=1.0)
    verts = []
    codes = []

    def add_ring(coords):
        arr = np.asarray(coords, dtype=float)
        if len(arr) < 4:
            return
        verts.append(arr)
        c = np.full(len(arr), MPath.LINETO, dtype=np.uint8)
        c[0] = MPath.MOVETO
        c[-1] = MPath.CLOSEPOLY
        codes.append(c)

    add_ring(p.exterior.coords)
    for ring in p.interiors:
        add_ring(ring.coords)
    if not verts:
        return None
    return MPath(np.concatenate(verts, axis=0), np.concatenate(codes, axis=0))


def draw_geom(ax, g, fc, ec="none", lw=0.0, alpha=1.0, z=1, hatch=None):
    patches = []
    for p in polys_of(g):
        mp = _poly_to_path(p)
        if mp is not None:
            patches.append(PathPatch(mp))
    if patches:
        pc = PatchCollection(patches, facecolor=fc, edgecolor=ec, linewidth=lw, alpha=alpha, zorder=z, hatch=hatch)
        ax.add_collection(pc)


def draw_rings(ax, rings, colors, ec="none", lw=0.0, z=3, alpha=1.0):
    patches = [MPoly(np.asarray(r), closed=True) for r in rings]
    pc = PatchCollection(patches, facecolor=colors, edgecolor=ec, linewidth=lw, zorder=z, alpha=alpha)
    ax.add_collection(pc)


def scale_bar(ax, length, x0, y0, label_size=8):
    seg = length / 4
    for i in range(4):
        ax.add_patch(plt.Rectangle((x0 + i * seg, y0), seg, length * 0.03, facecolor="k" if i % 2 == 0 else "w",
                                   edgecolor="k", lw=0.6, zorder=20))
    for i in (0, 2, 4):
        ax.text(x0 + i * seg, y0 + length * 0.05, "{:g}".format(i * seg), ha="center", va="bottom", fontsize=label_size, zorder=21)
    ax.text(x0 + length + length * 0.04, y0, "m", ha="left", va="bottom", fontsize=label_size, zorder=21)


def north(ax, x, y, s):
    ax.annotate("N", xy=(x, y + s), xytext=(x, y), ha="center", fontsize=9, fontweight="bold", zorder=21,
                arrowprops=dict(arrowstyle="-|>", color="k", lw=1.2))


def base(ax, extent=None, roads=True, zone=True):
    ax.set_aspect("equal")
    if roads:
        draw_geom(ax, LAYERS.get("asphalt"), "#9a9a9a", z=1)
        draw_geom(ax, LAYERS.get("pavement"), "#c9c4bb", z=1)
        draw_geom(ax, LAYERS.get("footpath"), "#d8cdb5", z=1)
    ax.plot([-H, H, H, -H, -H], [-H, -H, H, H, -H], color="k", lw=0.8, ls="--", zorder=15)
    if zone:
        for z in LY["zones"]:
            c = plt.Circle(z["center_local_m"], z["radius_m"], fill=False, ls=":", lw=1.0, color="#7a1fa2", zorder=15)
            ax.add_patch(c)
    if extent:
        ax.set_xlim(extent[0], extent[2])
        ax.set_ylim(extent[1], extent[3])
    else:
        ax.set_xlim(-H - 40, H + 40)
        ax.set_ylim(-H - 40, H + 40)
    ax.set_xlabel("x east (m from Amity origin)")
    ax.set_ylabel("y north (m)")
    ax.tick_params(labelsize=7)


def zoom_window():
    """300 x 300 m window with the most buildings (deterministic grid search)."""
    best = None
    cents = np.array([x["centroid"] for x in REC])
    for cx in range(-850, 851, 50):
        for cy in range(-850, 851, 50):
            n = int(((np.abs(cents[:, 0] - cx) < 150) & (np.abs(cents[:, 1] - cy) < 150)).sum())
            if best is None or n > best[0]:
                best = (n, cx, cy)
    _, cx, cy = best
    return (cx - 150, cy - 150, cx + 150, cy + 150)


ZW = zoom_window()


def label_rep(ax, recs, ext, n=8, key=lambda x: -x["area_m2"]):
    inside = [x for x in recs if ext[0] + 10 < x["centroid"][0] < ext[2] - 25 and ext[1] + 20 < x["centroid"][1] < ext[3] - 15]
    inside.sort(key=key)
    picks = []
    for x in inside:
        if all(math.hypot(x["centroid"][0] - p["centroid"][0], x["centroid"][1] - p["centroid"][1]) > 42.0 for p in picks):
            picks.append(x)
        if len(picks) >= n:
            break
    for x in picks:
        ax.annotate("{}\n{:.1f}x{:.1f} m, {:.0f} m²".format(short(x["id"]), x["frontage_m"], x["depth_m"], x["area_m2"]),
                    xy=x["centroid"], xytext=(x["centroid"][0] + 10, x["centroid"][1] + 10), fontsize=5.5, zorder=30,
                    arrowprops=dict(arrowstyle="-", lw=0.5, color="k"),
                    bbox=dict(boxstyle="round,pad=0.15", fc="white", ec="0.4", lw=0.4, alpha=0.88))


def two_panel(title, fname, draw, legend=None, note=None):
    fig, (a1, a2) = plt.subplots(1, 2, figsize=(20, 10.5), gridspec_kw={"width_ratios": [1.15, 1]})
    base(a1)
    draw(a1, False)
    a1.add_patch(plt.Rectangle((ZW[0], ZW[1]), ZW[2] - ZW[0], ZW[3] - ZW[1], fill=False, ec="red", lw=1.2, zorder=25))
    scale_bar(a1, 400, -H + 20, -H - 30)
    north(a1, H - 30, H - 120, 80)
    base(a2, ZW)
    draw(a2, True)
    scale_bar(a2, 60, ZW[0] + 10, ZW[1] + 8)
    north(a2, ZW[2] - 15, ZW[3] - 45, 25)
    a1.set_title("Full region (2 x 2 km, Sector 82A Mohali)  |  red box = zoom", fontsize=10)
    a2.set_title("Zoom 300 x 300 m  (labels: id, frontage x depth, area)", fontsize=10)
    fig.suptitle(title, fontsize=14, fontweight="bold")
    if legend:
        a1.legend(handles=legend, loc="lower right", fontsize=7, framealpha=0.92)
    if note:
        fig.text(0.01, 0.01, note, fontsize=8, va="bottom")
    fig.tight_layout(rect=(0, 0.03, 1, 0.96))
    fig.savefig(OUT / fname, dpi=DPI)
    plt.close(fig)
    print("wrote", fname)


def colour_by(recs, func, palette):
    return [palette[func(x)] for x in recs]


SRC_COL = {"Google Open Buildings": "#e07b39", "Microsoft ML Buildings": "#3a7dc9", "OpenStreetMap": "#2ca02c"}
AREA_LABELS = ["<25", "25-50", "50-75", "75-100", "100-125", "125-150", "150-200", "200-300", "300-500", "500-1000", ">1000"]
AREA_COL = dict(zip(AREA_LABELS, plt.cm.viridis(np.linspace(0, 1, len(AREA_LABELS)))))
LEN_LABELS = ["<4", "4-6", "6-8", "8-10", "10-12", "12-15", "15-20", "20-30", "30-50", ">50"]
LEN_COL = dict(zip(LEN_LABELS, plt.cm.plasma(np.linspace(0, 0.95, len(LEN_LABELS)))))
NOTE_COMMON = "Source: compiled mohali_82a_amity (OSM + Overture), Unreal dump of Tricity_Master (read-only). Grey = carriageway, beige = pavement/footpath. Dashed square = region, dotted circle = Amity exclusion zone (r 230 m)."


def m01():
    def d(ax, z):
        draw_rings(ax, [x["mrr"]["corners"] and BYFP[x["id"]] for x in REC], colour_by(REC, lambda x: x["source"], SRC_COL),
                   ec="k" if z else "none", lw=0.3)
        if z:
            label_rep(ax, REC, ZW)
    two_panel("1. Building footprint polygons (actual geographical footprints, n = {})".format(len(REC)), "01_building_footprints.png", d,
              [Patch(color=c, label="{} ({})".format(s, sum(1 for x in REC if x["source"] == s))) for s, c in SRC_COL.items()], NOTE_COMMON)


def m02():
    built = [x for x in REC if x["ue"]]

    def d(ax, z):
        draw_rings(ax, [x["ue"]["box_footprint"] for x in built], "#c0504d", ec="k" if z else "none", lw=0.3, alpha=0.85)
        nb = [x for x in REC if not x["ue"]]
        draw_rings(ax, [BYFP[x["id"]] for x in nb], "none", ec="#7a1fa2", lw=0.6, z=4)
        if z:
            label_rep(ax, built, ZW)
    two_panel("2. Generated Unreal building boxes (projected ground footprint of actual actor transforms, n = {})".format(len(built)),
              "02_generated_boxes.png", d,
              [Patch(color="#c0504d", label="UE box (Cube x scale, rotated)"), Patch(fc="none", ec="#7a1fa2", label="source footprint NOT built ({})".format(len(REC) - len(built)))],
              NOTE_COMMON)


def m03():
    built = [x for x in REC if x["ue"]]

    def d(ax, z):
        out_g, un_g = [], []
        for x in built:
            B = shapely.Polygon(x["ue"]["box_footprint"])
            P = shapely.Polygon(BYFP[x["id"]])
            out_g.append(B.difference(P))
            un_g.append(P.difference(B))
        cols = [plt.cm.RdYlGn(min(1, max(0, (x["ue"]["iou"] - 0.5) / 0.5))) for x in built]
        draw_rings(ax, [BYFP[x["id"]] for x in built], cols, ec="k" if z else "none", lw=0.25, z=3)
        draw_geom(ax, shapely.union_all(out_g), "#d7191c", z=5, alpha=0.9)
        draw_geom(ax, shapely.union_all(un_g), "#2b83ba", z=6)
        if z:
            label_rep(ax, built, ZW, key=lambda x: x["ue"]["iou"])
    two_panel("3. Footprint-to-box discrepancies (fill = IoU, red = box outside footprint, blue = footprint not covered)",
              "03_footprint_box_discrepancy.png", d,
              [Patch(color=plt.cm.RdYlGn(1.0), label="IoU 1.0"), Patch(color=plt.cm.RdYlGn(0.6), label="IoU 0.8"),
               Patch(color=plt.cm.RdYlGn(0.0), label="IoU <= 0.5"), Patch(color="#d7191c", label="box area outside source footprint"),
               Patch(color="#2b83ba", label="source area not represented")],
              "IoU = intersection / union of the source polygon and the actual projected Unreal box. " + NOTE_COMMON)


def m04():
    def d(ax, z):
        draw_rings(ax, [BYFP[x["id"]] for x in REC], colour_by(REC, lambda x: x["area_bin"], AREA_COL), ec="k" if z else "none", lw=0.25)
        if z:
            label_rep(ax, REC, ZW)
    two_panel("4. Building footprint area categories (m²)", "04_area_categories.png", d,
              [Patch(color=AREA_COL[k], label="{} m² ({})".format(k, sum(1 for x in REC if x["area_bin"] == k))) for k in AREA_LABELS], NOTE_COMMON)


def m05():
    fig, axs = plt.subplots(1, 2, figsize=(20, 10.5))
    for ax, key, ttl in ((axs[0], "frontage_bin", "Frontage width (road-facing MRR side)"), (axs[1], "depth_bin", "Depth (perpendicular to frontage)")):
        base(ax)
        draw_rings(ax, [BYFP[x["id"]] for x in REC], colour_by(REC, lambda x: x[key], LEN_COL))
        scale_bar(ax, 400, -H + 20, -H - 30)
        north(ax, H - 30, H - 120, 80)
        ax.set_title(ttl, fontsize=11)
        ax.legend(handles=[Patch(color=LEN_COL[k], label="{} m ({})".format(k, sum(1 for x in REC if x[key] == k))) for k in LEN_LABELS],
                  loc="lower right", fontsize=7, framealpha=0.92)
    fig.suptitle("5. Building width (frontage) and depth categories", fontsize=14, fontweight="bold")
    fig.text(0.01, 0.01, "Frontage/depth are inferred from the minimum rotated rectangle side facing the nearest road centreline. " + NOTE_COMMON, fontsize=8)
    fig.tight_layout(rect=(0, 0.03, 1, 0.96))
    fig.savefig(OUT / "05_width_depth_categories.png", dpi=DPI)
    plt.close(fig)
    print("wrote 05")


def m06():
    bins = [(1.0, 1.25, "1.00-1.25 square"), (1.25, 1.5, "1.25-1.50"), (1.5, 2.0, "1.50-2.00"), (2.0, 3.0, "2.0-3.0 elongated"), (3.0, 1e9, ">3.0 very elongated")]
    cols = dict(zip([b[2] for b in bins], plt.cm.cividis(np.linspace(0, 1, len(bins)))))

    def lab(x):
        return next(b[2] for b in bins if b[0] <= x["aspect_ratio"] < b[1])

    def d(ax, z):
        draw_rings(ax, [BYFP[x["id"]] for x in REC], colour_by(REC, lab, cols), ec="k" if z else "none", lw=0.25)
        if z:
            label_rep(ax, REC, ZW)
    two_panel("6. Building aspect ratios (longer / shorter MRR side)", "06_aspect_ratios.png", d,
              [Patch(color=c, label="{} ({})".format(k, sum(1 for x in REC if lab(x) == k))) for k, c in cols.items()], NOTE_COMMON)


def m07():
    built = [x for x in REC if x["ue"]]
    hs = sorted({round(x["ue"]["mesh_height_m"], 2) for x in built})
    cols = dict(zip(hs, plt.cm.magma(np.linspace(0.2, 0.9, len(hs)))))

    def d(ax, z):
        draw_rings(ax, [x["ue"]["box_footprint"] for x in built], [cols[round(x["ue"]["mesh_height_m"], 2)] for x in built],
                   ec="k" if z else "none", lw=0.25)
        draw_rings(ax, [x["ue"]["box_footprint"] for x in built], "none", ec="white", lw=0.0, z=4)
        if z:
            for x in built:
                if ZW[0] < x["centroid"][0] < ZW[2] and ZW[1] < x["centroid"][1] < ZW[3]:
                    ax.text(x["centroid"][0], x["centroid"][1], "{:.1f}".format(x["ue"]["mesh_height_m"]), fontsize=4.5,
                            ha="center", va="center", color="cyan", zorder=31)
    two_panel("7. Building heights and height confidence: 0 of {} heights are known; all {} Unreal box heights are seeded estimates".format(len(REC), len(built)),
              "07_heights_confidence.png", d,
              [Patch(color=cols[h], label="{:.1f} m generated (ESTIMATED)".format(h)) for h in hs] +
              [Patch(fc="none", ec="none", label="confidence: none (no OSM/Overture height or levels)")],
              "Heights come from the compiler's seeded LEVEL_RANGE x 3.2 m, not from evidence. " + NOTE_COMMON)


def m08():
    conf_col = {"high": "#1a9641", "medium": "#fdae61", "low": "#d7191c"}

    def d(ax, z):
        draw_rings(ax, [BYFP[x["id"]] for x in REC], "#bbbbbb", ec="none")
        xs = [x for x in REC if (not z) or (ZW[0] < x["centroid"][0] < ZW[2] and ZW[1] < x["centroid"][1] < ZW[3])]
        sc = 12 if z else 18
        for x in xs:
            b = math.radians(x["road_facing_bearing_deg"])
            ax.arrow(x["centroid"][0], x["centroid"][1], math.sin(b) * sc, math.cos(b) * sc, head_width=sc * 0.35, lw=0.4,
                     color=conf_col[x["frontage_confidence"]], zorder=6, length_includes_head=True)
    two_panel("8. Road-facing building orientations (arrow = outward normal of frontage side toward the nearest road)",
              "08_road_facing_orientation.png", d,
              [Line2D([], [], color=c, lw=2, label="{} confidence ({})".format(k, sum(1 for x in REC if x["frontage_confidence"] == k)))
               for k, c in conf_col.items()], NOTE_COMMON)
    fig = plt.figure(figsize=(7, 7))
    ax = fig.add_subplot(111, projection="polar")
    ax.set_theta_zero_location("N")
    ax.set_theta_direction(-1)
    b = np.radians([x["road_facing_bearing_deg"] for x in REC])
    ax.hist(b, bins=36, color="#3a7dc9", edgecolor="k")
    ax.set_title("Road-facing bearing rose (n = {}, 10 degree bins)".format(len(REC)))
    fig.savefig(OUT / "08b_orientation_rose.png", dpi=DPI)
    plt.close(fig)


def cand_map(fname, title, cats):
    cols = dict(zip(cats, ["#1b9e77", "#d95f02", "#7570b3", "#e7298a", "#66a61e", "#e6ab02"]))

    def first(x):
        for c in cats:
            if any(cc["category"] == c for cc in x["candidates"]["inferred"]):
                return c
        return None

    def d(ax, z):
        none = [x for x in REC if first(x) is None]
        draw_rings(ax, [BYFP[x["id"]] for x in none], "#dddddd")
        some = [x for x in REC if first(x)]
        draw_rings(ax, [BYFP[x["id"]] for x in some], [cols[first(x)] for x in some], ec="k" if z else "none", lw=0.25, z=4)
        if z:
            label_rep(ax, some, ZW)
    counts = Counter(first(x) for x in REC)
    two_panel(title, fname, d, [Patch(color=cols[c], label="{} ({})".format(c, counts.get(c, 0))) for c in cats] +
              [Patch(color="#dddddd", label="not in these categories")],
              "INFERRED geometric possibilities only (first matching category shown); not a claim of actual use. " + NOTE_COMMON)


def m11():
    def d(ax, z):
        draw_rings(ax, [BYFP[x["id"]] for x in REC], "#cccccc")
        src = [x for x in REC if x["road_overlap_carriageway_m2"] > 0.5]
        draw_rings(ax, [BYFP[x["id"]] for x in src], "#d7191c", ec="k", lw=0.3, z=5)
        bx = [x for x in REC if x["ue"] and x["ue"]["box_road_overlap_carriageway_m2"] > 0.5]
        draw_rings(ax, [x["ue"]["box_footprint"] for x in bx], "none", ec="#ff7f00", lw=1.0, z=6)
        ov = [x for x in REC if x["building_overlaps"]]
        draw_rings(ax, [BYFP[x["id"]] for x in ov], "#2b83ba", z=5)
        if not z:
            for x in src:
                ax.plot(*x["centroid"], "o", ms=5, mfc="none", mec="#d7191c", mew=0.8, zorder=7)
    c = RES["conflicts"]
    two_panel("11. Road and building conflicts", "11_road_building_conflicts.png", d,
              [Patch(color="#d7191c", label="source footprint on carriageway > 0.5 m² ({})".format(c["source_footprint_road_conflicts"])),
               Patch(fc="none", ec="#ff7f00", label="UE box on carriageway > 0.5 m² ({})".format(c["ue_box_road_conflicts"])),
               Patch(color="#2b83ba", label="footprint overlaps another footprint ({} pairs)".format(c["source_building_overlap_pairs"]))],
              "Carriageway = roads_v2 asphalt triangles (widths mostly class defaults). " + NOTE_COMMON)


def m12():
    cols = {"buildings": "#8c510a", "carriageway": "#555555", "kerb": "#333333", "pavement": "#b0a898", "footpath": "#d8cdb5",
            "parking": "#999966", "sports": "#66c2a5", "parks_green": "#1a9850", "construction_sites": "#fdae61", "scrub_open_land": "#a6d96a"}

    def d(ax, z):
        draw_geom(ax, UNCL, "#f4a6d7", z=1)
        for k, c in cols.items():
            draw_geom(ax, EXCL.get(k), c, z=2)
        draw_geom(ax, LAYERS["exclusion"].intersection(shapely.box(-H, -H, H, H)), "none", ec="#7a1fa2", lw=1.0, z=8, hatch="///")
    cv = RES["coverage"]
    leg = [Patch(color="#f4a6d7", label="UNCLASSIFIED ({:.1f}%) - not available land".format(cv["unclassified_pct"]))]
    leg += [Patch(color=c, label="{} ({:.2f}%)".format(k, cv["exclusive_pct"][k])) for k, c in cols.items()]
    leg += [Patch(fc="none", ec="#7a1fa2", hatch="///", label="exclusion zone (Amity campus, unavailable)")]
    fig, ax = plt.subplots(figsize=(13, 13))
    base(ax, roads=False)
    d(ax, False)
    scale_bar(ax, 400, -H + 20, -H - 30)
    north(ax, H - 30, H - 120, 80)
    ax.legend(handles=leg, loc="lower right", fontsize=8, framealpha=0.95)
    ax.set_title("12. Unclassified and unavailable land (exclusive priority partition, polygon unions)", fontsize=12, fontweight="bold")
    fig.text(0.01, 0.01, "Priority: buildings > carriageway > kerb > pavement > footpath > parking > sports > parks > construction > scrub. "
             "Unclassified land is NOT construction land.", fontsize=8)
    fig.tight_layout(rect=(0, 0.02, 1, 1))
    fig.savefig(OUT / "12_unclassified_unavailable_land.png", dpi=DPI)
    plt.close(fig)
    print("wrote 12")


def m13_pg():
    rows = {p["id"]: p for p in LY["pg_plots"]}

    def d(ax, z):
        draw_rings(ax, [BYFP[x["id"]] for x in REC], "#dddddd")
        ok = [p for p in LY["pg_plots"] if p["ok"]]
        bad = [p for p in LY["pg_plots"] if not p["ok"]]
        draw_rings(ax, [BYFP[p["id"]] for p in ok], "#1a9641", z=4)
        draw_rings(ax, [BYFP[p["id"]] for p in bad], "#fdae61", z=4)
        if z:
            draw_rings(ax, [p["plot"] for p in ok], "none", ec="#1a9641", lw=0.8, z=6)
            draw_rings(ax, [p["plot"] for p in bad], "none", ec="#d7191c", lw=0.8, z=6)
    s = RES["pg_001"]
    two_panel("13. PG_001 (8 x 14 m building, 10 x 20 m hypothetical plot) footprint compatibility", "13_pg_001_compatibility.png", d,
              [Patch(color="#1a9641", label="building fits frontage-aligned AND hypothetical plot clear ({})".format(s["complete_property_fit_hypothetical"])),
               Patch(color="#fdae61", label="building fits, plot overlaps road/neighbour ({})".format(s["plot_overlaps_road_or_neighbours"])),
               Patch(fc="none", ec="#d7191c", label="hypothetical 10 x 20 plot outline (zoom)")],
              "Hypothetical test only; no plot boundaries are known. PG_001 was not placed in any map. " + NOTE_COMMON)


# ------------------------------------------------------------------ charts
def charts():
    fig, axs = plt.subplots(2, 3, figsize=(18, 10))
    a = axs[0, 0]
    cnt = [RES["distribution"]["area_bins"][k]["count"] for k in AREA_LABELS]
    a.bar(AREA_LABELS, cnt, color=[AREA_COL[k] for k in AREA_LABELS], edgecolor="k")
    a.set_title("Count by footprint area (m²)")
    a.tick_params(axis="x", rotation=45, labelsize=8)
    for i, c in enumerate(cnt):
        a.text(i, c, str(c), ha="center", va="bottom", fontsize=7)
    for a, key, ttl in ((axs[0, 1], "frontage_bins", "Count by frontage width (m)"), (axs[0, 2], "depth_bins", "Count by depth (m)")):
        d = RES["distribution"][key]
        a.bar(LEN_LABELS, [d[k] for k in LEN_LABELS], color=[LEN_COL[k] for k in LEN_LABELS], edgecolor="k")
        a.set_title(ttl)
        a.tick_params(axis="x", rotation=45, labelsize=8)
        for i, k in enumerate(LEN_LABELS):
            a.text(i, d[k], str(d[k]), ha="center", va="bottom", fontsize=7)
    a = axs[1, 0]
    hb = RES["distribution"]["ue_height_bins"]
    a.bar([str(k) for k in hb], list(hb.values()), color="#999999", edgecolor="k", hatch="//")
    a.set_title("Unreal box heights (m) - ALL SEEDED ESTIMATES\nknown source heights: 0")
    a = axs[1, 1]
    ar = [min(x["aspect_ratio"], 6) for x in REC]
    a.hist(ar, bins=np.arange(1, 6.25, 0.25), color="#5e3c99", edgecolor="k")
    a.set_title("Count by aspect ratio (clipped at 6)")
    a = axs[1, 2]
    iou = [x["ue"]["iou"] for x in REC if x["ue"]]
    a.hist(iou, bins=np.arange(0.45, 1.0001, 0.025), color="#d7191c", edgecolor="k")
    a.axvline(0.90, color="k", ls="--")
    a.text(0.905, a.get_ylim()[1] * 0.8, "inaccurate < 0.90", fontsize=8)
    a.set_yscale("log")
    a.set_title("IoU source footprint vs Unreal box (log count)")
    fig.suptitle("Building distributions (n = {} source footprints; {} Unreal boxes)".format(len(REC), len(iou)), fontsize=14, fontweight="bold")
    fig.tight_layout(rect=(0, 0, 1, 0.95))
    fig.savefig(OUT / "14_distribution_charts.png", dpi=DPI)
    plt.close(fig)
    # frontage-depth scatter with PG_001
    fig, ax = plt.subplots(figsize=(10, 9))
    xs = np.array([x["frontage_m"] for x in REC])
    ys = np.array([x["depth_m"] for x in REC])
    cc = [AREA_COL[x["area_bin"]] for x in REC]
    ax.scatter(xs, ys, s=8, c=cc, edgecolor="none")
    ax.add_patch(plt.Rectangle((8, 14), 200, 200, fc="#1a9641", alpha=0.08, ec="#1a9641"))
    ax.plot(8, 14, "r*", ms=16, label="PG_001 building 8 x 14 m")
    ax.plot(10, 20, "b*", ms=14, label="PG_001 plot 10 x 20 m")
    ax.set_xscale("log")
    ax.set_yscale("log")
    ax.set_xlim(1.5, 200)
    ax.set_ylim(1.5, 200)
    ax.plot([1, 200], [1, 200], "k:", lw=0.8)
    ax.set_xlabel("frontage (m, log)")
    ax.set_ylabel("depth (m, log)")
    ax.legend(handles=[Patch(color=AREA_COL[k], label=k + " m²") for k in AREA_LABELS] +
              [Line2D([], [], marker="*", color="r", ls="", ms=12, label="PG_001 building 8 x 14"),
               Line2D([], [], marker="*", color="b", ls="", ms=12, label="PG_001 plot 10 x 20")], fontsize=7, loc="lower right")
    ax.set_title("Frontage vs depth (green = frontage >= 8 and depth >= 14)")
    fig.tight_layout()
    fig.savefig(OUT / "15_frontage_depth_scatter.png", dpi=DPI)
    plt.close(fig)
    # CDFs
    fig, axs = plt.subplots(1, 3, figsize=(18, 5.5))
    for a, key, ttl in ((axs[0], "area_m2", "Footprint area (m²)"), (axs[1], "frontage_m", "Frontage (m)"), (axs[2], "depth_m", "Depth (m)")):
        v = np.sort([x[key] for x in REC])
        a.plot(v, np.arange(1, len(v) + 1) / len(v) * 100, color="k")
        a.set_xscale("log")
        a.grid(True, which="both", lw=0.3)
        p = RES["distribution"]["percentiles"][key]
        for q in ("P10", "P25", "P50", "P75", "P90"):
            a.axvline(p[q], color="r", lw=0.6, ls="--")
            a.text(p[q], 2, "{} {:.1f}".format(q, p[q]), rotation=90, fontsize=7, va="bottom")
        a.set_title("Cumulative distribution: " + ttl)
        a.set_ylabel("% of footprints <= x")
    fig.tight_layout()
    fig.savefig(OUT / "16_percentile_cdfs.png", dpi=DPI)
    plt.close(fig)
    # coverage bar
    cv = RES["coverage"]
    keys = [k for k in cv["priority_order"] if cv["exclusive_area_m2"][k] > 0] + ["unclassified"]
    vals = [cv["exclusive_area_m2"][k] / 1e4 if k != "unclassified" else cv["unclassified_m2"] / 1e4 for k in keys]
    fig, ax = plt.subplots(figsize=(11, 5.5))
    ax.barh(keys, vals, color=["#8c510a", "#555", "#333", "#b0a898", "#d8cdb5", "#996", "#66c2a5", "#1a9850", "#fdae61", "#a6d96a", "#f4a6d7"][:len(keys)],
            edgecolor="k")
    for i, v in enumerate(vals):
        ax.text(v, i, " {:.2f} ha ({:.2f}%)".format(v, v * 1e4 / cv["region_area_m2"] * 100), va="center", fontsize=8)
    ax.set_xlabel("hectares (exclusive partition of the 400 ha region)")
    ax.set_title("Land coverage by class (polygon unions, no double counting)")
    fig.tight_layout()
    fig.savefig(OUT / "17_coverage_bar.png", dpi=DPI)
    plt.close(fig)
    print("wrote charts")


BYFP = {}


def main():
    reg = json.loads((SM / "building_geometry_registry.json").read_text(encoding="utf-8"))
    for b in reg["buildings"]:
        BYFP[b["id"]] = b["measurements"]["1_geographical_footprint"]["polygon_local_m"]
    ids = [short(x["id"]) for x in REC]
    assert len(set(ids)) == len(ids), "short ids not unique"
    m01()
    m02()
    m03()
    m04()
    m05()
    m06()
    m07()
    m08()
    cand_map("09_residential_pg_candidates.png", "9. Potential residential and PG footprints (geometric possibility only)",
             ["standard_pg", "narrow_pg", "large_pg", "standard_residential_house", "independent_small_house"])
    cand_map("10_commercial_sco_candidates.png", "10. Potential commercial / SCO / office footprints (geometric possibility only)",
             ["sco_candidate", "office_candidate", "small_shop", "apartment_candidate", "warehouse_candidate", "institutional_candidate"])
    m11()
    m12()
    m13_pg()
    charts()
    (OUT / "zoom_window.json").write_text(json.dumps({"zoom_extent_local_m": ZW}), encoding="utf-8")


if __name__ == "__main__":
    main()
