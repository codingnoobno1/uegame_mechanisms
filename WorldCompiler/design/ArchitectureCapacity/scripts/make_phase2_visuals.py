"""Offline visualizations for WorldCompiler Phase 2 (M1–M6). Never touches Unreal.

    WorldCompiler/.venv/Scripts/python.exe design/ArchitectureCapacity/scripts/make_phase2_visuals.py

Produces 7 high-resolution engineering figures in design/ArchitectureCapacity/visualizations/:
  01_before_after_geographical_map.png
  02_corrected_footprints_multiwing_preview.png
  03_conflict_resolution_before_after.png
  04_usable_area_efficiency_charts.png
  05_human_scale_manny_quinn_validation.png
  06_furniture_clearance_room_plans.png
  07_pg001_before_after_site_and_floorplans.png
"""
import csv
import json
import math
import pickle
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt                     # noqa: E402
import numpy as np                                  # noqa: E402
import shapely                                      # noqa: E402
from matplotlib.collections import PatchCollection  # noqa: E402
from matplotlib.patches import Arc, Circle, Patch, PathPatch, Polygon as MPoly, Rectangle  # noqa: E402
from matplotlib.path import Path as MPath           # noqa: E402
from shapely.geometry import Polygon, box           # noqa: E402
from shapely.geometry.polygon import orient         # noqa: E402

HERE = Path(__file__).resolve().parent
AC = HERE.parent
WC = AC.parent.parent
SM = WC / "design" / "SpatialMathematics"
CORR = AC / "corrected_compiled" / "mohali_82a_amity"
OUT = AC / "visualizations"
OUT.mkdir(parents=True, exist_ok=True)
DPI = 170


def jload(p):
    return json.loads(Path(p).read_text(encoding="utf-8"))


def _poly_to_path(p):
    p = orient(p, sign=1.0)
    verts, codes = [], []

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
    return MPath(np.concatenate(verts), np.concatenate(codes)) if verts else None


def draw_geom(ax, g, fc, ec="none", lw=0.0, alpha=1.0, z=1):
    if g is None or g.is_empty:
        return
    polys = list(g.geoms) if hasattr(g, "geoms") else [g]
    patches = []
    for p in polys:
        if p.geom_type == "Polygon":
            mp = _poly_to_path(p)
            if mp is not None:
                patches.append(PathPatch(mp))
    if patches:
        ax.add_collection(PatchCollection(patches, facecolor=fc, edgecolor=ec, linewidth=lw, alpha=alpha, zorder=z))


def draw_rings(ax, rings, fc, ec="none", lw=0.0, alpha=1.0, z=3):
    if not rings:
        return
    patches = [MPoly(np.asarray(r), closed=True) for r in rings]
    ax.add_collection(PatchCollection(patches, facecolor=fc, edgecolor=ec, linewidth=lw, alpha=alpha, zorder=z))


def scale_bar(ax, length, x0, y0):
    seg = length / 4.0
    for i in range(4):
        ax.add_patch(Rectangle((x0 + i * seg, y0), seg, length * 0.03,
                               facecolor="k" if i % 2 == 0 else "w", edgecolor="k", lw=0.6, zorder=20))
    for i in (0, 2, 4):
        ax.text(x0 + i * seg, y0 + length * 0.05, "{:g}".format(i * seg), ha="center", va="bottom", fontsize=7, zorder=21)
    ax.text(x0 + length + length * 0.03, y0, "m", ha="left", va="bottom", fontsize=7, zorder=21)


def fig01_before_after_map(cb, p1_recs, ly):
    asph = shapely.from_wkb(ly["layers"]["asphalt"])
    fig, axs = plt.subplots(2, 2, figsize=(18, 16))
    # Zoom on the giant irregular complex cluster in NE (x: 0..550, y: 450..950)
    Z = (50, 480, 500, 930)
    built_p1 = [x for x in p1_recs if x["ue"]]

    # Top-left: BEFORE full map (Phase 1 OBB boxes + red excess outside source)
    for ax, ext, is_zoom in ((axs[0, 0], (-1030, -1030, 1030, 1030), False), (axs[1, 0], Z, True)):
        ax.set_aspect("equal")
        draw_geom(ax, asph, "#b0b0b0", z=1)
        out_polys = []
        for x in built_p1:
            P = Polygon(cb_by_id[x["id"]]["source_footprint_mm"])
            B = Polygon(x["ue"]["box_footprint"])
            d = B.difference(P)
            if d.area > 0.05:
                out_polys.append(d)
        draw_rings(ax, [x["ue"]["box_footprint"] for x in built_p1], "#4e79a7", ec="k" if is_zoom else "none", lw=0.25, z=3)
        draw_geom(ax, shapely.union_all(out_polys), "#e15759", z=5, alpha=0.95)
        ax.set_xlim(ext[0], ext[2])
        ax.set_ylim(ext[1], ext[3])
        if not is_zoom:
            ax.add_patch(Rectangle((Z[0], Z[1]), Z[2] - Z[0], Z[3] - Z[1], fill=False, ec="red", lw=1.2, zorder=20))
            scale_bar(ax, 400, -980, -990)
            ax.set_title("BEFORE (Phase 1 OBB Boxes): 158 IoU<0.90 | 28,255.6 m² red excess | 144 box overlaps", fontsize=10, fontweight="bold")
            ax.legend(handles=[Patch(color="#4e79a7", label="Phase 1 OBB cube"), Patch(color="#e15759", label="Phantom mass OUTSIDE footprint (28,256 m²)")], loc="lower right", fontsize=7.5)
        else:
            scale_bar(ax, 100, Z[0] + 15, Z[1] + 15)
            ax.set_title("BEFORE Zoom (NE complex): Oversized rectangular cubes spill into courtyards & neighbours", fontsize=9.5)

    # Right column: AFTER M1 exact corrected polygons (by build disposition)
    disp_col = {
        "candidate_build_clean": "#2ca02c",
        "candidate_build_flag_road_width_review": "#f28e2b",
        "quarantined_pending_alignment_survey": "#d62728",
        "suppressed_severe_road_conflict": "#7f1f1f",
        "excluded_landmark_zone": "#9467bd",
    }
    for ax, ext, is_zoom in ((axs[0, 1], (-1030, -1030, 1030, 1030), False), (axs[1, 1], Z, True)):
        ax.set_aspect("equal")
        draw_geom(ax, asph, "#b0b0b0", z=1)
        draw_rings(ax, [b["corrected_footprint_mm"] for b in cb], [disp_col[b["build_disposition"]] for b in cb],
                   ec="k" if is_zoom else "none", lw=0.25, z=3)
        ax.set_xlim(ext[0], ext[2])
        ax.set_ylim(ext[1], ext[3])
        if not is_zoom:
            ax.add_patch(Rectangle((Z[0], Z[1]), Z[2] - Z[0], Z[3] - Z[1], fill=False, ec="red", lw=1.2, zorder=20))
            scale_bar(ax, 400, -980, -990)
            ax.set_title("AFTER (M1 Exact Polygons): 0.10 m² outside | 0 building overlaps | 100% polygon road audit", fontsize=10, fontweight="bold")
            ax.legend(handles=[Patch(color=c, label=k.replace("_", " ")) for k, c in disp_col.items()], loc="lower right", fontsize=7)
        else:
            scale_bar(ax, 100, Z[0] + 15, Z[1] + 15)
            ax.set_title("AFTER Zoom (NE complex): Exact polygon extrusions preserve true courtyards & zero collisions", fontsize=9.5)

    fig.suptitle("M1 Before-and-After Geographical Geometry Correction (mohali_82a_amity)", fontsize=14, fontweight="bold")
    fig.tight_layout(rect=(0, 0, 1, 0.97))
    fig.savefig(OUT / "01_before_after_geographical_map.png", dpi=DPI)
    plt.close(fig)
    print("wrote 01")


def fig02_multiwing_preview(cb, conf_reg, emeshes):
    worst = sorted(conf_reg["shape_corrections_158"], key=lambda x: x["old_obb_iou"])[:8]
    fig, axs = plt.subplots(2, 4, figsize=(20, 10.5))
    wing_pal = plt.cm.Set2(np.linspace(0, 1, 8))
    for ax, rec in zip(axs.flat, worst):
        b = cb_by_id[rec["id"]]
        P = Polygon(b["corrected_footprint_mm"])
        mrr = b["mrr"]
        # Old OBB box corners
        a = math.radians(mrr["yaw_enu_deg"])
        u = (math.cos(a), math.sin(a))
        v = (-u[1], u[0])
        hl, hw = mrr["length_m"] / 2, mrr["width_m"] / 2
        obb = [(mrr["cx"] + s1 * hl * u[0] + s2 * hw * v[0], mrr["cy"] + s1 * hl * u[1] + s2 * hw * v[1])
               for s1, s2 in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        ax.set_aspect("equal")
        ax.add_patch(MPoly(obb, closed=True, facecolor="#ffcccc", edgecolor="#d62728", ls="--", lw=1.2, alpha=0.55, zorder=1))
        # Draw exact triangulation wireframe
        em = emeshes[b["id"]]
        v2 = em["vertices_2d"]
        for t in em["tris_2d"]:
            tri = [v2[t[0]], v2[t[1]], v2[t[2]]]
            ax.add_patch(MPoly(tri, closed=True, facecolor="none", edgecolor="#555555", lw=0.25, zorder=4))
        # Draw multi-wing decomposition
        for wi, wg in enumerate(b["wing_decomposition"]["wings"]):
            ax.add_patch(MPoly(wg["polygon"], closed=True, facecolor=wing_pal[wi % 8], edgecolor="#1f77b4", lw=0.8, alpha=0.72, zorder=3))
        ax.add_patch(MPoly(b["corrected_footprint_mm"], closed=True, facecolor="none", edgecolor="black", lw=1.4, zorder=5))
        x0, y0, x1, y1 = Polygon(obb).bounds
        pad = max(x1 - x0, y1 - y0) * 0.12
        ax.set_xlim(x0 - pad, x1 + pad)
        ax.set_ylim(y0 - pad, y1 + pad)
        ax.set_title("{}\nOBB IoU {:.3f} -> Extr. {:.3f} | {} wings (IoU {:.3f})\nArea {:.0f} m² ({} tris)".format(
            rec["id"][:14], rec["old_obb_iou"], rec["new_extrusion_iou"],
            rec["wing_count"], rec["wing_union_iou"], b["area_corrected_m2"], em["total_triangle_count"]), fontsize=8)
        ax.tick_params(labelsize=6.5)
    fig.suptitle("M1 Corrected Footprint Previews: Exact Triangulated Extrusion & Multi-Wing Decomposition (8 Worst Phase-1 OBBs)", fontsize=13, fontweight="bold")
    fig.legend(handles=[
        Patch(fc="#ffcccc", ec="#d62728", ls="--", label="Old Phase-1 OBB Box (phantom excess)"),
        Patch(fc=wing_pal[0], ec="#1f77b4", label="Decomposed Rectangular Wings (W0..Wn)"),
        Patch(fc="none", ec="black", lw=1.4, label="Exact Corrected Extrusion Outline (IoU = 1.000 to corrected)"),
    ], loc="lower center", ncol=3, fontsize=9)
    fig.tight_layout(rect=(0, 0.04, 1, 0.94))
    fig.savefig(OUT / "02_corrected_footprints_multiwing_preview.png", dpi=DPI)
    plt.close(fig)
    print("wrote 02")


def fig03_conflicts(cb, conf_reg, ly):
    asph = shapely.from_wkb(ly["layers"]["asphalt"])
    fig, axs = plt.subplots(1, 2, figsize=(19, 9.5), gridspec_kw={"width_ratios": [1.3, 1]})
    # Panel 1: Road conflicts by root cause
    ax = axs[0]
    ax.set_aspect("equal")
    draw_geom(ax, asph, "#cccccc", z=1)
    draw_rings(ax, [b["corrected_footprint_mm"] for b in cb], "#e6e6e6", z=2)
    rcols = {
        "resolved_by_exact_polygon": "#1f77b4",
        "junction_fan_sensitive_review": "#17becf",
        "width_sensitive_review": "#ff7f0e",
        "partial_misalignment_quarantined": "#e15759",
        "severe_carriageway_obstruction": "#7f0000",
    }
    for st, col in rcols.items():
        grp = [b for b in cb if b["road_conflict_polygon"]["status"] == st]
        draw_rings(ax, [b["corrected_footprint_mm"] for b in grp], col, ec="k", lw=0.3, z=5)
        for b in grp:
            ax.plot(*b["centroid_mm"], "o", ms=5, mfc="none", mec=col, mew=1.0, zorder=6)
    ax.set_xlim(-1030, 1030)
    ax.set_ylim(-1030, 1030)
    scale_bar(ax, 400, -980, -990)
    ax.legend(handles=[Patch(color=c, label="{} ({})".format(k.replace("_", " "), sum(1 for b in cb if b["road_conflict_polygon"]["status"] == k))) for k, c in rcols.items()],
              loc="lower right", fontsize=8)
    ax.set_title("Road Conflict Root-Cause Attribution (Polygon Intersection, n = 136 audited)", fontsize=11, fontweight="bold")

    # Panel 2: Zoom on symmetric party-wall bisection of largest residential overlap pair
    ax = axs[1]
    splits = sorted(conf_reg["building_overlap_splits"], key=lambda s: -s["overlap_before_m2"])
    # Show 4 top overlap pairs in a 2x2 sub-grid inside axs[1]
    ax.axis("off")
    gs = axs[1].get_subplotspec().subgridspec(2, 2, wspace=0.25, hspace=0.32)
    for k, sp in enumerate(splits[:4]):
        sa = fig.add_subplot(gs[k // 2, k % 2])
        sa.set_aspect("equal")
        ba, bb = cb_by_id[sp["a"]], cb_by_id[sp["b"]]
        pa_o, pb_o = Polygon(ba["source_footprint_mm"]), Polygon(bb["source_footprint_mm"])
        pa_c, pb_c = Polygon(ba["corrected_footprint_mm"]), Polygon(bb["corrected_footprint_mm"])
        inter = pa_o.intersection(pb_o)
        sa.add_patch(MPoly(ba["source_footprint_mm"], closed=True, fc="none", ec="#d62728", ls="--", lw=1.0, zorder=2))
        sa.add_patch(MPoly(bb["source_footprint_mm"], closed=True, fc="none", ec="#d62728", ls="--", lw=1.0, zorder=2))
        sa.add_patch(MPoly(ba["corrected_footprint_mm"], closed=True, fc="#a6cee3", ec="#1f78b4", lw=1.2, alpha=0.8, zorder=3))
        sa.add_patch(MPoly(bb["corrected_footprint_mm"], closed=True, fc="#b2df8a", ec="#33a02c", lw=1.2, alpha=0.8, zorder=3))
        draw_geom(sa, inter, "#ff0000", alpha=0.35, z=4)
        bx0, by0, bx1, by1 = pa_o.union(pb_o).bounds
        pad = max(bx1 - bx0, by1 - by0) * 0.12
        sa.set_xlim(bx0 - pad, bx1 + pad)
        sa.set_ylim(by0 - pad, by1 + pad)
        sa.set_title("{} & {}\nBefore: {:.2f} m² ({:.1f}%) -> After: 0.00 m²".format(
            sp["a"][:10], sp["b"][:10], sp["overlap_before_m2"], sp["overlap_pct_of_smaller"]), fontsize=7.5)
        sa.tick_params(labelsize=6)
    fig.suptitle("M1 Conflict Resolution: Road Root Causes & Symmetric Party-Wall Overlap Bisection (74 -> 0 pairs)", fontsize=13, fontweight="bold")
    fig.tight_layout(rect=(0, 0, 1, 0.95))
    fig.savefig(OUT / "03_conflict_resolution_before_after.png", dpi=DPI)
    plt.close(fig)
    print("wrote 03")


def fig04_usable_and_archetypes(u_rows, u_sum, arch_doc):
    fig, axs = plt.subplots(2, 2, figsize=(17, 11.5))
    # 1. Efficiency vs gross area (proving NON-flat deduction!)
    ax = axs[0, 0]
    areas = [float(r["gross_footprint_m2"]) for r in u_rows]
    eff_g = [float(r["efficiency_g_only_pct"]) for r in u_rows]
    eff_u = [float(r["efficiency_upper_pct"]) for r in u_rows if r["efficiency_upper_pct"] != ""]
    areas_u = [float(r["gross_footprint_m2"]) for r in u_rows if r["efficiency_upper_pct"] != ""]
    ax.scatter(areas, eff_g, s=7, alpha=0.5, color="#1f77b4", label="Ground-only (n=1,370)")
    ax.scatter(areas_u, eff_u, s=7, alpha=0.5, color="#ff7f0e", label="Upper floor w/ stair core (n=1,073)")
    ax.set_xscale("log")
    ax.set_xlabel("Corrected Gross Footprint Area (m², log scale)")
    ax.set_ylabel("Net Usable Efficiency (%)")
    ax.set_title("M3 Geometric Net Usable Efficiency vs Area (No Universal % Deduction)")
    ax.grid(True, which="both", lw=0.3)
    ax.legend(fontsize=8)

    # 2. Component breakdown by area band (G_only)
    ax = axs[0, 1]
    bands = list(u_sum["by_area_band"].keys())
    ext_pct = [u_sum["by_area_band"][k]["ext_wall_mean_pct"] for k in bands]
    use_pct = [u_sum["by_area_band"][k]["eff_g_only_mean_pct"] for k in bands]
    oth_pct = [max(0.0, 100.0 - e - u) for e, u in zip(ext_pct, use_pct)]
    x = np.arange(len(bands))
    ax.bar(x, use_pct, color="#2ca02c", label="Net Usable Room Area (%)")
    ax.bar(x, oth_pct, bottom=use_pct, color="#ff7f0e", label="Cols + Corridor + Utility + Int. Walls (%)")
    ax.bar(x, ext_pct, bottom=np.array(use_pct) + np.array(oth_pct), color="#7f7f7f", label="External Masonry Wall (%)")
    ax.set_xticks(x)
    ax.set_xticklabels(bands, rotation=30, fontsize=8)
    ax.set_ylabel("% of Gross Footprint (Ground Floor)")
    ax.set_title("M3 Mean Geometric Deduction Shares by Area Band")
    ax.legend(fontsize=7.5, loc="lower right")

    # 3. Hypothetical floor scenarios
    ax = axs[1, 0]
    sc_keys = ["G_only", "G+1_hyp", "G+2_hyp", "G+3_hyp"]
    sc_labs = ["G Only\n(1,370 bldgs)", "G+1 HYP.\n(1,073 stair-OK)", "G+2 HYP.\n(1,073 stair-OK)", "G+3 HYP.\n(1,073 stair-OK)"]
    g_vals = [u_sum["scenarios"][k]["gross_m2"] / 1e4 for k in sc_keys]
    n_vals = [u_sum["scenarios"][k]["net_usable_m2"] / 1e4 for k in sc_keys]
    x = np.arange(len(sc_keys))
    ax.bar(x - 0.18, g_vals, 0.35, color="#aec7e8", edgecolor="k", label="Hypothetical Gross Floor Area (ha)")
    ax.bar(x + 0.18, n_vals, 0.35, color="#1f77b4", edgecolor="k", label="Hypothetical Net Usable Area (ha)")
    for i, (g, n) in enumerate(zip(g_vals, n_vals)):
        ax.text(i + 0.18, n + 0.8, "{:.1f} ha".format(n), ha="center", fontsize=8, fontweight="bold")
    ax.set_xticks(x)
    ax.set_xticklabels(sc_labs, fontsize=8.5)
    ax.set_ylabel("Floor Area (hectares = 10,000 m²)")
    ax.set_title("M3 Hypothetical Multi-Floor Capacity (0 Verified Heights; 297 Micro-Bldgs Single-Storey Only)")
    ax.legend(fontsize=8)

    # 4. M4 Archetype footprint coverage
    ax = axs[1, 1]
    anames = [a["archetype"].replace("_", " ") for a in arch_doc["archetypes"]]
    acnts = [a["matching_footprints_union"] for a in arch_doc["archetypes"]]
    y = np.arange(len(anames))
    ax.barh(y, acnts, color="#6b6ecf", edgecolor="k")
    for i, c in enumerate(acnts):
        ax.text(c + 4, i, str(c), va="center", fontsize=8)
    ax.set_yticks(y)
    ax.set_yticklabels(anames, fontsize=8.5)
    ax.invert_yaxis()
    ax.set_xlabel("Matching Corrected Footprints (Unstretched Exact Containment, Fill >= 45%)")
    ax.set_title("M4 Archetype Matrix Coverage (1,048 / 1,370 Matched; 0 Stretched)")

    fig.suptitle("M3 Usable Area Mathematics & M4 Architectural Archetype Coverage", fontsize=14, fontweight="bold")
    fig.tight_layout(rect=(0, 0, 1, 0.96))
    fig.savefig(OUT / "04_usable_area_efficiency_charts.png", dpi=DPI)
    plt.close(fig)
    print("wrote 04")


def fig05_human_scale(hum_val):
    fig, axs = plt.subplots(1, 3, figsize=(19, 6.5))
    # 1. Character capsule & reach elevation
    ax = axs[0]
    chars = [("SK_Mannequin\n(Legacy)", 182.57, 183.53, 180.0, 154.0, None, None, "#d62728"),
             ("SKM_Manny\n(Canonical)", 180.54, 180.54, 182.0, 169.04, 200.58, 219.44, "#1f77b4"),
             ("SKM_Quinn\n(Canonical)", 180.17, 180.17, 182.0, 168.67, 197.68, 215.59, "#2ca02c")]
    x = np.arange(len(chars))
    for i, (lbl, mh, top, cap, eye, r_comf, r_max, col) in enumerate(chars):
        ax.bar(i - 0.16, top, 0.30, color=col, alpha=0.75, edgecolor="k", label="Visual head top" if i == 1 else "")
        ax.bar(i + 0.16, cap, 0.30, color="none", edgecolor="k", lw=1.6, ls="--", label="Collision capsule H" if i == 1 else "")
        ax.plot(i - 0.16, eye, "ko", ms=5)
        if r_comf:
            ax.plot([i, i], [88, r_comf], color=col, lw=3, alpha=0.5)
            ax.plot(i, r_max, "^", color=col, ms=6)
        ax.text(i - 0.16, top + 2, "{:.1f}".format(top), ha="center", fontsize=7.5)
        ax.text(i + 0.16, cap + 2, "{:.0f}".format(cap), ha="center", fontsize=7.5)
    ax.axhline(210, color="purple", ls=":", lw=1, label="Door clear height (210 cm)")
    ax.axhline(253, color="brown", ls="-.", lw=1, label="Ceiling fan blade (253 cm)")
    ax.set_xticks(x)
    ax.set_xticklabels([c[0] for c in chars], fontsize=8.5)
    ax.set_ylim(0, 275)
    ax.set_ylabel("Height Above Floor (cm)")
    ax.set_title("M2 Character Height, Capsule & Reach Envelopes\n(Manny/Quinn Fit Inside 182 cm Capsule; 0 cm Sole Gap)")
    ax.legend(fontsize=7, loc="lower right")

    # 2. Live UE5 Physics Capsule Door-Width Sweep Heatmap (canonical r = 34 cm, H = 182 cm)
    ax = axs[1]
    ws = sorted(int(k) for k in hum_val["capsule_sweeps"]["door_clear_width_cm"])
    offs = ["offset_0cm", "offset_2cm", "offset_5cm", "offset_8cm"]
    mat = np.array([[1 if hum_val["capsule_sweeps"]["door_clear_width_cm"][str(w)]["canonical_r34_h182"][o] else 0
                     for o in offs] for w in ws])
    ax.imshow(mat, cmap="RdYlGn", aspect="auto", vmin=0, vmax=1)
    for i, w in enumerate(ws):
        for j in range(len(offs)):
            ax.text(j, i, "PASS" if mat[i, j] else "BLOCK", ha="center", va="center", fontsize=7.5, fontweight="bold")
    ax.set_xticks(range(len(offs)))
    ax.set_xticklabels(["0 cm\ncenter", "±2 cm\noffset", "±5 cm\noffset", "±8 cm\noffset"], fontsize=8)
    ax.set_yticks(range(len(ws)))
    ax.set_yticklabels(["{} cm".format(w) + (" (PG v1 bath!)" if w == 60 else (" (Bath min)" if w == 80 else (" (Room rec)" if w == 85 else ""))) for w in ws], fontsize=7.5)
    ax.set_title("Live UE5 Capsule Sweep: Clear Door Width\n(Canonical Manny/Quinn r = 34 cm, D = 68 cm)")

    # 3. Live UE5 Third-Person Camera Boom Compression
    ax = axs[2]
    ds = sorted(int(k) for k in hum_val["camera_clearance"]["player_at_room_center_by_room_depth_cm"])
    for key, lbl, col in (("current_effective_208cm", "Current Boom (208 cm)", "#d62728"),
                          ("canonical_indoor_160cm", "Proposed Indoor Boom (160 cm)", "#1f77b4"),
                          ("canonical_outdoor_240cm", "Proposed Outdoor Boom (240 cm)", "#2ca02c")):
        vals = [hum_val["camera_clearance"]["player_at_room_center_by_room_depth_cm"][str(d)][key]["effective_distance_cm"] for d in ds]
        ax.plot(ds, vals, "o-", color=col, lw=2, label=lbl)
    ax.axvline(293, color="k", ls=":", lw=0.9, label="PG_001 Room Width (293 cm)")
    ax.set_xlabel("Interior Room Depth / Width (cm, player at center)")
    ax.set_ylabel("Actual Unclipped Camera Distance (cm)")
    ax.set_title("Live UE5 Camera Boom Collision Test (12 cm Probe)")
    ax.grid(True, lw=0.3)
    ax.legend(fontsize=7.5)

    fig.suptitle("M2 UE5 Manny & Quinn Human-Scale & Clearance Validation Results", fontsize=14, fontweight="bold")
    fig.tight_layout(rect=(0, 0, 1, 0.94))
    fig.savefig(OUT / "05_human_scale_manny_quinn_validation.png", dpi=DPI)
    plt.close(fig)
    print("wrote 05")


def draw_room_plan(ax, r):
    W, D = r["clear_dims_m"]
    ax.set_aspect("equal")
    room = box(0, 0, W, D)
    ax.add_patch(Rectangle((0, 0), W, D, facecolor="#fafafa", edgecolor="black", lw=2.0, zorder=1))
    # Draw Minkowski navigable free space (r = 0.34 m)
    fpolys = [box(it["x0"], it["y0"], it["x1"], it["y1"]) for it in r["items"]]
    free = room.difference(shapely.union_all(fpolys)) if fpolys else room
    nav = free.buffer(-0.34, join_style=2)
    draw_geom(ax, nav, "#c7e9c0", ec="#31a354", lw=0.6, alpha=0.75, z=2)
    # Draw furniture
    for it in r["items"]:
        ax.add_patch(Rectangle((it["x0"], it["y0"]), it["x1"] - it["x0"], it["y1"] - it["y0"],
                               facecolor="#fdd0a2", edgecolor="#8c510a", lw=1.0, zorder=4))
        ax.text((it["x0"] + it["x1"]) / 2, (it["y0"] + it["y1"]) / 2, it["name"].replace("_", "\n"),
                ha="center", va="center", fontsize=5.8, zorder=5)
    # Draw door sweep arcs
    for d in r["door_defs"]:
        hx, hy = d["hinge"]
        cw = d["clear_w"]
        sx, sy = d.get("arc_quadrant", (1, 1))
        if d.get("opens_inward", True):
            t1, t2 = (0, 90) if (sx > 0 and sy > 0) else ((90, 180) if (sx < 0 and sy > 0) else ((180, 270) if (sx < 0 and sy < 0) else (270, 360)))
            ax.add_patch(Arc((hx, hy), 2 * cw, 2 * cw, theta1=t1, theta2=t2, color="#1f77b4", ls="--", lw=1.1, zorder=6))
            ax.plot([hx, hx + sx * cw], [hy, hy], color="#1f77b4", lw=1.3, zorder=6)
            ax.plot([hx, hx], [hy, hy + sy * cw], color="#1f77b4", lw=1.3, zorder=6)
        ax.plot(*d["entry_pt"], "b*", ms=7, zorder=7)
    ax.set_xlim(-0.25, W + 0.25)
    ax.set_ylim(-0.25, D + 0.25)
    ax.set_title("{} ({:.2f}x{:.2f} m = {:.1f} m²)\nPass={} | Nav(r34)={:.2f} m² | Cov={:.0f}%".format(
        r["room"].replace("_", " "), W, D, r["clear_area_m2"], r["overall_pass"], r["navigable_capsule_r34_area_m2"], r["furniture_coverage_pct"]), fontsize=8)
    ax.tick_params(labelsize=6.5)


def fig06_room_plans(fcap):
    picks = ["PG_Single_Bedroom_11.7m2", "PG_Double_Bedroom_13.7m2", "PG_Attached_Double_Bedroom_15.5m2",
             "Bathroom_Common_6.6m2", "Bathroom_Attached_3.6m2", "Living_Room_18.9m2"]
    by_n = {t["room"]: t for t in fcap["room_templates"]}
    fig, axs = plt.subplots(2, 3, figsize=(18, 11))
    for ax, k in zip(axs.flat, picks):
        draw_room_plan(ax, by_n[k])
    fig.legend(handles=[
        Patch(fc="#fdd0a2", ec="#8c510a", label="Realistic Canonical Furniture Footprint"),
        Patch(fc="#c7e9c0", ec="#31a354", label="Verified Manny/Quinn Capsule Walkable Zone (r = 0.34 m)"),
        Patch(fc="none", ec="#1f77b4", ls="--", label="90° Door Swing Arc (0.80 m bath / 0.85 m room clear)"),
    ], loc="lower center", ncol=3, fontsize=9)
    fig.suptitle("M5 Validated Mathematical Room & Furniture Clearance Plans (Zero Collisions, Zero Blocked Sweeps)", fontsize=13.5, fontweight="bold")
    fig.tight_layout(rect=(0, 0.04, 1, 0.95))
    fig.savefig(OUT / "06_furniture_clearance_room_plans.png", dpi=DPI)
    plt.close(fig)
    print("wrote 06")


def fig07_pg001_repair(pg):
    fig, axs = plt.subplots(1, 3, figsize=(20, 9.5))

    # Panel 1: Site Plan BEFORE vs AFTER (Zero-overshoot sliding gate + Street Infra separation)
    ax = axs[0]
    ax.set_aspect("equal")
    # Plot box [0, 10] x [0, 20]
    ax.add_patch(Rectangle((0, 0), 10, 20, fc="#eef5e8", ec="black", lw=2.0, zorder=1))
    ax.add_patch(Rectangle((1, 5), 8, 14, fc="#d9d9d9", ec="#333333", lw=1.5, zorder=2))
    ax.text(5.0, 12.0, "PG_001 Building\n8.0 x 14.0 m\n(112 m², 56% cov.)", ha="center", va="center", fontsize=9, fontweight="bold")
    # Road verge y < 0
    ax.add_patch(Rectangle((-4.2, -2.2), 15.0, 2.2, fc="#c8c8c8", ec="none", zorder=0))
    ax.text(5.0, -1.75, "STREET / VERGE LAYER (SEPARATED FROM PLOT ASSET)", ha="center", fontsize=7.5, fontweight="bold", color="#333")
    # OLD defects in red dashed
    ax.add_patch(Rectangle((-3.6, -0.15), 7.65, 0.25, fc="#ff9999", ec="#d62728", ls="--", lw=1.3, zorder=5))
    ax.annotate("OLD v1 Gate Track:\n-3.60 m LEFT OVERSHOOT!\n(73 plot conflicts)", xy=(-2.0, 0.0), xytext=(-3.9, 4.5),
                fontsize=7.5, color="#b30000", fontweight="bold", arrowprops=dict(arrowstyle="->", color="#d62728", lw=1.2))
    ax.plot(9.3, -1.2, "rx", ms=10, mew=2.5, zorder=6)
    ax.annotate("OLD v1 ElectricPole\n(y = -1.2 m) -> Moved to\nStreetInfrastructure", xy=(9.3, -1.2), xytext=(4.8, 2.6),
                fontsize=7, color="#b30000", arrowprops=dict(arrowstyle="->", color="#d62728", lw=1.0))
    # NEW v2 zero-overshoot gate in green
    ax.add_patch(Rectangle((0.45, -0.05), 1.10, 0.25, fc="#74c476", ec="#006d2c", lw=1.5, zorder=6))
    ax.add_patch(Rectangle((1.95, 0.05), 3.40, 0.22, fc="#31a354", ec="#00441b", lw=1.5, zorder=6))
    ax.annotate("", xy=(9.10, 0.16), xytext=(5.35, 0.16), arrowprops=dict(arrowstyle="->", color="#006d2c", lw=2.2))
    ax.text(5.0, 0.9, "NEW v2: Wicket 1.1m (left) + 3.4m Gate slides RIGHT\nbehind wall (x=5.65..9.77) -> 0.00 m OVERSHOOT", ha="center", fontsize=7.2, color="#005a32", fontweight="bold",
            bbox=dict(fc="white", ec="#006d2c", lw=0.7, alpha=0.9))
    ax.set_xlim(-4.2, 10.8)
    ax.set_ylim(-2.4, 21.0)
    ax.set_xlabel("Plot X (m)")
    ax.set_ylabel("Plot Y from Road Edge (m)")
    ax.set_title("1. PG_001 Site Repair (10 x 20 m)\nZero Gate Overshoot + Street Separation", fontsize=10, fontweight="bold")

    # Panel 2: Proposal A — Detached v2 Typical Upper Floor (8.0 x 14.0 m)
    ax = axs[1]
    ax.set_aspect("equal")
    ax.add_patch(Rectangle((0, 0), 8.0, 14.0, fc="#444444", ec="black", lw=2.0, zorder=1))
    pA_cols = {"Room": "#deebf7", "Corridor": "#f0f0f0", "Stair": "#fee0d2", "Bath": "#c7e9c0"}
    for rm in pg["proposal_A_detached_v2"]["room_schedule_F1_F2"]:
        x0, y0, x1, y1 = rm["rect_bldg_m"]
        col = next((c for k, c in pA_cols.items() if k in rm["name"]), "#ffffff")
        ax.add_patch(Rectangle((x0, y0), x1 - x0, y1 - y0, fc=col, ec="black", lw=1.0, zorder=3))
        ax.text((x0 + x1) / 2, (y0 + y1) / 2, "{}\n{:.2f}x{:.2f} m\n({:.1f} m²{})".format(
            rm["name"].replace(" (", "\n("), rm["clear_m"][0], rm["clear_m"][1], rm["area_m2"],
            ", {}B".format(rm["beds"]) if rm["beds"] else ""), ha="center", va="center", fontsize=6.5, zorder=5)
    # Recessed / projecting balcony note
    ax.add_patch(Rectangle((0, -1.1), 8.0, 1.1, fc="#fff7bc", ec="#996600", ls="--", lw=1.0, zorder=2))
    ax.text(4.0, -0.55, "Front Balcony (1.1 m proj., inside 5 m front setback)", ha="center", va="center", fontsize=7)
    ax.set_xlim(-0.5, 8.5)
    ax.set_ylim(-1.6, 14.6)
    ax.set_xlabel("Building X (m)")
    ax.set_ylabel("Building Y (m)")
    ax.set_title("2. Proposal A: PG_001_Detached_v2 (8 x 14 m)\nF1/F2: 13 Beds (0.80m Bath / 0.85m Room Doors)", fontsize=10, fontweight="bold")

    # Panel 3: Proposal B — Attached Row v2 Typical Upper Floor (9.0 x 16.0 m, zero side setbacks!)
    ax = axs[2]
    ax.set_aspect("equal")
    ax.add_patch(Rectangle((0, 0), 9.0, 16.0, fc="#444444", ec="black", lw=2.0, zorder=1))
    pB_cols = {"Room": "#deebf7", "Corridor": "#f0f0f0", "Stair": "#fee0d2", "Bath": "#c7e9c0", "OTS": "#fff7bc", "Balcony": "#e5f5e0"}
    for rm in pg["proposal_B_attached_row_v2"]["room_schedule_F1_F2"]:
        x0, y0, x1, y1 = rm["rect_bldg_m"]
        col = next((c for k, c in pB_cols.items() if k in rm["name"]), "#ffffff")
        ax.add_patch(Rectangle((x0, y0), x1 - x0, y1 - y0, fc=col, ec="black", lw=1.0, zorder=3))
        ax.text((x0 + x1) / 2, (y0 + y1) / 2, "{}\n{:.2f}x{:.2f} m\n({:.1f} m²{})".format(
            rm["name"].replace(" (", "\n("), rm["clear_m"][0], rm["clear_m"][1], rm["area_m2"],
            ", {}B".format(rm.get("beds")) if rm.get("beds") else ""), ha="center", va="center", fontsize=6.3, zorder=5)
    ax.text(-0.2, 8.0, "ZERO-SETBACK PARTY WALL (NO WINDOWS / CHAJJAS)", rotation=90, va="center", ha="center", fontsize=7, color="#880000", fontweight="bold")
    ax.text(9.2, 8.0, "ZERO-SETBACK PARTY WALL (NO WINDOWS / CHAJJAS)", rotation=90, va="center", ha="center", fontsize=7, color="#880000", fontweight="bold")
    ax.set_xlim(-0.7, 9.7)
    ax.set_ylim(-0.6, 16.6)
    ax.set_xlabel("Building X (m)")
    ax.set_ylabel("Building Y (m)")
    ax.set_title("3. Proposal B: PG_001_Attached_Row_v2 (9 x 16 m)\n18 Beds | Recessed Balcony + OTS | Fits 293 Clear Lots", fontsize=10, fontweight="bold")

    fig.suptitle("M6 PG_001 Mathematical Repair Proposals (Design Plans Only — Existing UE Assets Untouched)", fontsize=14, fontweight="bold")
    fig.tight_layout(rect=(0, 0, 1, 0.95))
    fig.savefig(OUT / "07_pg001_before_after_site_and_floorplans.png", dpi=DPI)
    plt.close(fig)
    print("wrote 07")


cb_by_id = {}


def main():
    global cb_by_id
    cb = jload(CORR / "corrected_buildings.json")
    cb_by_id = {b["id"]: b for b in cb}
    conf_reg = jload(CORR / "conflict_resolution_registry.json")
    emeshes = jload(CORR / "polygon_extrusion_meshes.json")["meshes"]
    p1_recs = jload(SM / "raw" / "building_records_full.json")
    ly = pickle.loads((SM / "raw" / "layers.pkl").read_bytes())
    u_rows = list(csv.DictReader(open(AC / "usable_area_registry.csv", encoding="utf-8")))
    u_sum = jload(AC / "usable_area_summary.json")
    arch_doc = jload(AC / "archetype_size_matrix.json")
    hum_val = jload(AC / "raw" / "ue_human_validation.json")
    fcap = jload(AC / "furniture_capacity_registry.json")
    pg = jload(AC / "pg_001_repair_design.json")

    fig01_before_after_map(cb, p1_recs, ly)
    fig02_multiwing_preview(cb, conf_reg, emeshes)
    fig03_conflicts(cb, conf_reg, ly)
    fig04_usable_and_archetypes(u_rows, u_sum, arch_doc)
    fig05_human_scale(hum_val)
    fig06_room_plans(fcap)
    fig07_pg001_repair(pg)


if __name__ == "__main__":
    main()
