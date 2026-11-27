"""Phase 4A figures from existing data (read-only): representation hierarchy, world tile map, Sector 82A classes and quality,
mountain transition profile, dependency graph. Output: ../visualizations/*.png"""
import json
import math
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.patches import FancyBboxPatch, Polygon as MPoly, Rectangle  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
EOW = os.path.dirname(HERE)
WC = os.path.dirname(os.path.dirname(EOW))
C = os.path.join(EOW, "contracts")
VIS = os.path.join(EOW, "visualizations")
os.makedirs(VIS, exist_ok=True)
J = lambda p: json.load(open(p, encoding="utf-8"))  # noqa: E731
reg = J(os.path.join(C, "building_quality_registry.json"))
tp = J(os.path.join(C, "terrain_proxy_registry.json"))
sky = J(os.path.join(C, "skyline_registry.json"))
elig = {b["building_id"]: b for b in J(os.path.join(WC, "design", "TricityMasterArchitecture", "building_spatial_eligibility.json"))["buildings"]}
pilot = J(os.path.join(WC, "design", "OpenWorldStreaming", "phase3a", "pilot_prepared.json"))
plt.rcParams.update({"font.size": 9, "axes.titlesize": 11})


def save(fig, name):
    fig.savefig(os.path.join(VIS, name), dpi=130, bbox_inches="tight")
    plt.close(fig)
    print("wrote", name)


# 1 representation hierarchy -----------------------------------------------------------
fig, ax = plt.subplots(figsize=(12, 6.2))
ax.set_xlim(0, 12); ax.set_ylim(0, 8.6); ax.axis("off")
rows = [("R0 global backdrop", "mountain silhouettes, regional skyline cards, canopy silhouettes", "always (client)", "#5b6c8f"),
        ("R1 regional proxy", "2 km terrain proxy meshes, tower silhouettes, urban cluster blocks", "> 5 km", "#6f86b0"),
        ("R2 district proxy", "HLOD L2 (256 m clusters), major roads", "1.5 - 5 km", "#7fa0c9"),
        ("R3 neighbourhood", "HLOD L1 (64-128 m clusters), local roads, parks", "0.4 - 1.5 km", "#8fb8d9"),
        ("R4 individual exterior", "building LOD0-3, facade atlas far LODs, gates", "WP visual cells (<= 384-768 m)", "#9fcbb4"),
        ("R5 gameplay geometry", "complex collision, walkable surfaces, entrances, interactables", "collision grid (~384 m) + vehicle look-ahead", "#c8d98f"),
        ("R6 active interior", "rooms, furniture, doors, lights, residents (dynamic level)", "< 45 m or on demand", "#e6c07b"),
        ("R7 mission / cinematic", "mission props, lighting, unique detail (data layer)", "mission active only", "#e08f6e")]
for i, (t, d, r, c) in enumerate(rows):
    y = 7.6 - i * 1.0
    ax.add_patch(FancyBboxPatch((0.2, y), 3.0, 0.75, boxstyle="round,pad=0.02", fc=c, ec="#333"))
    ax.text(1.7, y + 0.37, t, ha="center", va="center", fontsize=10, weight="bold", color="white")
    ax.text(3.45, y + 0.48, d, va="center", fontsize=9)
    ax.text(3.45, y + 0.18, "residency: " + r, va="center", fontsize=8.5, color="#444")
    if i:
        ax.annotate("", xy=(1.7, y + 0.78), xytext=(1.7, y + 1.0), arrowprops=dict(arrowstyle="<-", color="#333"))
ax.add_patch(Rectangle((9.4, 0.55), 2.45, 7.85, fc="#f4f4f4", ec="#999"))
ax.text(10.62, 8.15, "per building class", ha="center", weight="bold")
for k, (cls, reps) in enumerate([("B0 hut / kiosk", "R3 R4 R5"), ("B1 background", "R2 R3 R4 R5"), ("B2 small enterable", "R3 R4 R5 R6"),
                                  ("B3 PG / house", "R2-R6"), ("B4 commercial", "R2-R6 (selective floors)"), ("B5 landmark", "R1-R7"),
                                  ("B7 construction", "R3 R4 R5"), ("B8 park / pavilion", "R3 R4 R5")]):
    ax.text(9.55, 7.7 - k * 0.9, cls, fontsize=8.5, weight="bold")
    ax.text(9.55, 7.4 - k * 0.9, reps, fontsize=8.5, color="#333")
ax.set_title("World representation hierarchy R0-R7 (proposed) - a parent hides only when ALL its children are ready")
save(fig, "fig01_representation_hierarchy.png")

# 2 world tile map ---------------------------------------------------------------------
fig, ax = plt.subplots(figsize=(11, 10))
col = {"mohali_82a_amity": "#d9534f", "chandigarh_sukhna": "#5bc0de", "unassigned_planned_backbone": "#eeeeee"}
for t in tp["tiles"]:
    b = t["enu_bounds_m"]
    fc = col.get(t["owner_region"], "#eee")
    if t["owner_region"] == "unassigned_planned_backbone" and t["terrain_class"] == "foothill":
        fc = "#b9a27a"
    ax.add_patch(Rectangle((b["x_min"], b["y_min"]), 1008, 1008, fc=fc, ec="#bbb", lw=0.4))
r0 = tp["beyond_lattice_R0_ring"]["proposed_extent_enu_m"]
ax.add_patch(Rectangle((r0[0], r0[1]), r0[2] - r0[0], r0[3] - r0[1], fill=False, ec="#5b6c8f", lw=2, ls="--"))
ax.text(r0[0] + 300, r0[3] - 3500, "R0 backdrop ring (beyond lattice, coarse DEM 250 m;\nneeds GLO-30 N30E077 for Morni hills - NOT on disk)", color="#5b6c8f", fontsize=8.5)
for s in sky["entries"]:
    x, y = s["enu_m"][0], s["enu_m"][1]
    v3 = s["visibility_class"].startswith("V3")
    ax.plot(x, y, marker="*" if v3 else "o", ms=12 if v3 else 6, color="#222" if v3 else "#555")
    ax.text(x + 200, y + 150, s["id"].replace("LM_", ""), fontsize=7)
ax.plot([0, 7369.5], [0, 11230], color="#f0ad4e", lw=2.5, alpha=0.8)
ax.text(3200, 5600, "Amity - Sukhna corridor\n(96 tiles planned)", color="#a66", fontsize=8.5, rotation=55)
ax.add_patch(Rectangle((50, -550), 250, 250, fill=False, ec="k", lw=1.2))
ax.set_xlim(r0[0] - 500, r0[2] + 500); ax.set_ylim(r0[1] - 500, r0[3] + 500); ax.set_aspect("equal")
ax.set_xlabel("ENU east (m) from Amity"); ax.set_ylabel("ENU north (m)")
from matplotlib.lines import Line2D  # noqa: E402
ax.legend(handles=[Rectangle((0, 0), 1, 1, fc="#d9534f"), Rectangle((0, 0), 1, 1, fc="#5bc0de"), Rectangle((0, 0), 1, 1, fc="#b9a27a"), Rectangle((0, 0), 1, 1, fc="#eee", ec="#bbb"),
                   Line2D([], [], marker="*", ls="", color="#222", ms=10), Line2D([], [], marker="o", ls="", color="#555")],
          labels=["compiled: mohali_82a_amity (detailed R4-R6)", "compiled: chandigarh_sukhna (hero map)", "foothill tiles (z > +100 m local): R0/R1 mountain proxy",
                  "planned tiles: R1 terrain proxy until compiled", "V3 regional skyline landmark", "V2 district landmark"], loc="lower right", fontsize=8)
ax.set_title("Global lattice (360 x 1,008 m macro tiles) - where lightweight vs detailed representations live (proposed)")
save(fig, "fig02_world_tiles_representations.png")

# 3/4 Sector 82A classes + quality -----------------------------------------------------
cls_col = {"B0": "#999999", "B1": "#9ecae1", "B2": "#fdd49e", "B3": "#fc8d59", "B4": "#6a51a3", "B5": "#d7301f", "B7": "#8c6d31", "B8": "#41ab5d"}
q_col = {"Q0": "#eeeeee", "Q1": "#cccccc", "Q2": "#fdd49e", "Q3": "#fc8d59", "Q4": "#d7301f", "Q5": "#7f0000", "Q_manual_unaudited": "#9e9ac8"}
for name, key, cmap, title in (("fig03_sector82a_building_classes.png", "building_class", cls_col, "Sector 82A: building class registry B0-B8 (proposed defaults)"),
                               ("fig04_sector82a_exterior_quality.png", "quality", q_col, "Sector 82A: exterior development maturity Q0-Q7 (today)")):
    fig, ax = plt.subplots(figsize=(11, 11))
    for b in reg["buildings"]:
        e = elig.get(b["building_id"])
        if not e:
            continue
        v = b[key] if key == "building_class" else b["quality"]["exterior"]
        ax.add_patch(MPoly(e["corrected_polygon_mm"], closed=True, fc=cmap.get(v, "#eee"), ec="#555", lw=0.2))
    ax.add_patch(Rectangle((50, -550), 250, 250, fill=False, ec="k", lw=1.4))
    ax.text(55, -295, "Phase 3A pilot", fontsize=8)
    for k, bid in pilot["enterable"].items():
        rec = next(r for r in pilot["buildings"] if r["id"] == bid)
        ax.plot(*rec["centroid_enu"], marker="D", color="k", ms=6)
        ax.text(rec["centroid_enu"][0] + 8, rec["centroid_enu"][1] + 8, "enterable " + k, fontsize=7)
    ax.set_xlim(-1100, 1100); ax.set_ylim(-1100, 1100); ax.set_aspect("equal")
    ax.legend(handles=[Rectangle((0, 0), 1, 1, fc=c) for c in cmap.values()], labels=list(cmap.keys()), loc="upper right", fontsize=8)
    ax.set_title(title); ax.set_xlabel("ENU east (m)"); ax.set_ylabel("ENU north (m)")
    save(fig, name)

# 5 mountain transition ----------------------------------------------------------------
tiles = tp["tiles"]
prof = []
for t in tiles:
    b = t["enu_bounds_m"]
    cx, cy = (b["x_min"] + b["x_max"]) / 2, (b["y_min"] + b["y_max"]) / 2
    if abs(cx - cy * (15120 / 15120)) < 1100 and cx > -1000:
        prof.append((math.hypot(cx, cy), t["elevation_local_m"][1]))
prof.sort()
fig, (a1, a2) = plt.subplots(2, 1, figsize=(12, 7.5), gridspec_kw={"height_ratios": [1.2, 1]})
a1.plot([p[0] / 1000 for p in prof], [p[1] for p in prof], "-o", color="#8c6d31")
a1.set_xlabel("distance from Amity along the NE diagonal (km)"); a1.set_ylabel("max local elevation per tile (m)")
a1.set_title("Terrain rises toward the Shivalik foothills (GLO-30 DSM per macro tile; interpolated, not survey)")
bands = [(0, 0.4, "gameplay terrain\n(collision + detail veg.)", "#c8d98f"), (0.4, 1.5, "local landscape\n+ landscape proxies", "#9fcbb4"),
         (1.5, 5, "regional terrain proxy R1\n(63 m mesh, canopy proxy)", "#7fa0c9"), (5, 40, "skyline silhouette R0\n(250 m ring, atmosphere)", "#5b6c8f")]
for x0, x1, t, c in bands:
    a2.axvspan(x0, x1, color=c, alpha=0.85)
    a2.text((x0 + x1) / 2 if x1 < 10 else 15, 0.5, t, ha="center", va="center", fontsize=8.5, color="black" if x1 < 5 else "white")
a2.set_xscale("symlog", linthresh=1); a2.set_xlim(0, 40); a2.set_yticks([])
a2.set_xlabel("distance from viewer (km, symlog)"); a2.set_title("Representation bands for terrain/forest: same ridgeline heights in every band (shared DEM, conservative skirts)")
save(fig, "fig05_mountain_transition.png")

# 6 dependency graph -------------------------------------------------------------------
g = J(os.path.join(C, "change_dependency_graph.json"))
layers = [["material_instance", "furniture_pkg", "aperture_contract", "road_geometry"],
          ["facade_atlas", "exterior_geometry", "interior_level", "road_collision", "foundation", "terrain_component"],
          ["exterior_lod_chain", "interior_lighting", "collision_exterior", "navigation", "vehicle_routes", "save_schema"],
          ["hlod_cluster", "network_version", "release_chunk"], ["skyline_proxy"]]
pos = {}
for i, L in enumerate(layers):
    for j, n in enumerate(L):
        pos[n] = (j * (11.0 / max(1, len(L) - 1)) if len(L) > 1 else 5.5, 8 - i * 2)
fig, ax = plt.subplots(figsize=(13, 8.5)); ax.axis("off")
for e in g["edges"]:
    a, b = e[0], e[1]
    if a in pos and b in pos:
        ax.annotate("", xy=pos[b], xytext=pos[a], arrowprops=dict(arrowstyle="->", color="#c44" if len(e) > 2 else "#555", lw=1.0,
                                                                  shrinkA=18, shrinkB=18, connectionstyle="arc3,rad=0.08"))
for n, (x, y) in pos.items():
    ax.text(x, y, n.replace("_", "\n"), ha="center", va="center", fontsize=8,
            bbox=dict(boxstyle="round,pad=0.35", fc="#e8f0fb" if y >= 6 else "#f7f7f7", ec="#333"))
ax.set_title("Change dependency / invalidation graph (proposed). Red = conditional edge (only if the change affects it)")
save(fig, "fig06_dependency_graph.png")
