"""Phase 2.5 visualizations (isolated). Reads only source data + OpenWorldStreaming/registries; writes visualizations/*.png.
Every map: axes in local ENU metres, scale bar, north arrow, legend, source line, evidence labels. Planning maps are marked PROPOSED.
"""
import json, math, os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Polygon as MPoly, Rectangle, Circle, FancyArrow, FancyBboxPatch
from matplotlib.lines import Line2D
from matplotlib.collections import PatchCollection, LineCollection
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OWS = os.path.dirname(HERE)
DESIGN = os.path.dirname(OWS)
WC = os.path.dirname(DESIGN)
REG = os.path.join(OWS, "registries")
VIS = os.path.join(OWS, "visualizations")
os.makedirs(VIS, exist_ok=True)


def J(n):
    return json.load(open(os.path.join(REG, n), encoding="utf-8"))


SIG = J("building_spatial_signature.json")["buildings"]
BY = {b["id"]: b for b in SIG}
ALLOC = {a["id"]: a for a in J("proposed_building_allocation.json")["allocations"]}
BLOCKS = J("urban_block_registry.json")["blocks"]
ADJ = J("building_adjacency_graph.json")
LUR = J("land_use_confidence_registry.json")
LM = J("landmark_registry.json")
CST = J("construction_stage_registry.json")
STREAM = J("streaming_cell_plan.json")
PIL = J("pilot_candidates.json")
ROUTES = J("benchmark_route_registry.json")
DIVA = J("architectural_diversity_audit.json")
FAM = J("archetype_candidate_matrix.json")["size_family_discovery"]
VAL = J("validation_report.json")
ROADS = json.load(open(os.path.join(WC, "WorldData", "Compiled", "mohali_82a_amity", "roads.json")))
LU = json.load(open(os.path.join(WC, "WorldData", "Compiled", "mohali_82a_amity", "landuse.json")))["landuse"]

SRC = "Sources: OSM (c) OpenStreetMap contributors ODbL; Overture 2026-11-18 (Google Open Buildings, Microsoft ML Buildings, ODbL); Phase 2 corrected polygons; Copernicus GLO-30 DSM"
ROADCOL = "#b9b9b9"
CATCOL = {"standard_residential_house": "#f2c57c", "small_independent_house": "#f7dca8", "kothi": "#d99a4e", "attached_row_house": "#c97b3a",
          "detached_pg": "#7b4fa0", "attached_pg": "#a77bc9", "large_student_accommodation": "#4b2a6b", "commercial_sco": "#d23f3f",
          "mixed_use": "#e8807b", "shop_kiosk": "#f0a0a0", "office": "#2f6db3", "apartment_complex": "#1f4e79", "warehouse_industrial": "#6b6b6b",
          "construction_stage_structure": "#e0b000", "utility": "#9fa8a3", "irregular_custom": "#3f8f7a", "unknown_neutral_shell": "#cfcfcf",
          "park_pavilion_or_neutral": "#7fbf6a", "landmark_campus_protected": "#1b9e77", "unallocated_quarantined": "#ff00ff", "unallocated_suppressed": "#000000"}


def poly_xy(b):
    g = b["geometry_enu_m"]
    return g["coordinates"][0] if g["type"] == "Polygon" else g["coordinates"][0][0]


def base(ax, title, subtitle, extent=(-1050, 1050, -1050, 1050), roads=True, status="VERIFIED data"):
    ax.set_xlim(extent[0], extent[1]); ax.set_ylim(extent[2], extent[3]); ax.set_aspect("equal")
    ax.set_xlabel("local East (m)  [UE X = +100*E uu]"); ax.set_ylabel("local North (m)  [UE Y = -100*N uu]")
    ax.set_title(title, fontsize=12, fontweight="bold", loc="left", pad=16)
    ax.text(0.0, 1.005, subtitle + "   |   " + status, transform=ax.transAxes, fontsize=8, color="#444", va="bottom")
    if roads:
        segs = [r["points"] for r in ROADS["roads"] if r.get("highway") != "footway"]
        ax.add_collection(LineCollection(segs, colors=ROADCOL, linewidths=[2.2 if r.get("highway") in ("primary", "tertiary") else 0.9
                                                                          for r in ROADS["roads"] if r.get("highway") != "footway"], zorder=1))
    ax.add_patch(Rectangle((-1000, -1000), 2000, 2000, fill=False, ec="#333", lw=0.8, ls="--", zorder=2))
    w = extent[1] - extent[0]
    sb = 500 if w > 1500 else (100 if w > 400 else 50)
    x0, y0 = extent[0] + 0.05 * w, extent[2] + 0.04 * (extent[3] - extent[2])
    ax.plot([x0, x0 + sb], [y0, y0], color="k", lw=3, zorder=9); ax.text(x0 + sb / 2, y0 + 0.012 * w, "%d m" % sb, ha="center", fontsize=8, zorder=9)
    nx, ny = extent[1] - 0.06 * w, extent[3] - 0.12 * (extent[3] - extent[2])
    ax.add_patch(FancyArrow(nx, ny, 0, 0.06 * w, width=0.008 * w, head_width=0.025 * w, head_length=0.025 * w, color="k", zorder=9))
    ax.text(nx, ny + 0.095 * w, "N (grid)", ha="center", fontsize=8, zorder=9)
    ax.add_patch(Circle((0, 0), 230, fill=False, ec="#1b9e77", lw=1, ls=":", zorder=3))
    ax.grid(alpha=0.15)


def foot(fig, extra=""):
    fig.text(0.01, 0.005, SRC + (" | " + extra if extra else ""), fontsize=6.5, color="#555")


def draw_buildings(ax, colfn, ids=None, ec="none", lw=0.0, z=4, alpha=1.0):
    pats, cols = [], []
    for b in SIG:
        if ids is not None and b["id"] not in ids:
            continue
        pats.append(MPoly(poly_xy(b), closed=True)); cols.append(colfn(b))
    pc = PatchCollection(pats, facecolors=cols, edgecolors=ec, linewidths=lw, zorder=z, alpha=alpha)
    ax.add_collection(pc)


def lu_draw(ax, classes, color, alpha=0.5, z=1.5):
    for l in LU:
        if l["class"] in classes:
            ax.add_patch(MPoly(l["ring"], closed=True, fc=color, ec="none", alpha=alpha, zorder=z))


def legend(ax, items, loc="lower right", title=None):
    hs = [Line2D([0], [0], marker="s", ls="", ms=8, mfc=c, mec="#555", label=t) for t, c in items]
    ax.legend(handles=hs, loc=loc, fontsize=7, title=title, title_fontsize=8, framealpha=0.9)


def save(fig, name):
    fig.savefig(os.path.join(VIS, name), dpi=110)
    plt.close(fig)
    print("saved", name)


DISP = {"candidate_build_clean": "#4a78b5", "candidate_build_flag_road_width_review": "#f39c12", "quarantined_pending_alignment_survey": "#ff00ff",
        "suppressed_severe_road_conflict": "#000000", "excluded_landmark_zone": "#1b9e77"}

# 01 full corrected region
fig, ax = plt.subplots(figsize=(11, 11))
base(ax, "01 Full corrected region - mohali_82a_amity (2 x 2 km)", "1,370 Phase-2 corrected polygons by build disposition; roads = compiled OSM")
draw_buildings(ax, lambda b: DISP[b["build_disposition"]])
legend(ax, [(k.replace("_", " "), v) for k, v in DISP.items()] + [("Amity exclusion r=230 m (dotted)", "white")])
foot(fig); save(fig, "01_full_corrected_region.png")

# 02 blocks
fig, ax = plt.subplots(figsize=(11, 11))
base(ax, "02 Road-bounded block segmentation (INFERRED)", "region minus buffered vehicular roads (estimated widths); colour = block character rule", status="INFERRED")
chcol = {"mixed_infill": "#fde0c5", "sparse_developing": "#e9f5db", "detached_plots": "#f6c6a8", "row_terrace": "#d9a066", "commercial_frontage_candidate": "#f4a6a6",
         "large_complex": "#a6c8f4", "developing_construction": "#ffe680", "campus_protected": "#bfe6d6", "no_mapped_buildings": "#f2f2f2"}
for bl in BLOCKS:
    if bl["polygon_enu_m"]:
        ax.add_patch(MPoly(bl["polygon_enu_m"], closed=True, fc=chcol.get(bl["character"], "#eee"), ec="#888", lw=0.4, zorder=1.5))
draw_buildings(ax, lambda b: "#555", z=4)
legend(ax, [(k.replace("_", " "), v) for k, v in chcol.items()], title="%d blocks" % len(BLOCKS))
foot(fig); save(fig, "02_block_segmentation.png")

# 03 adjacency / party walls (zoom NW + overview)
fig, axs = plt.subplots(1, 2, figsize=(16, 8.5))
for ax, ext, t in ((axs[0], (-1050, 1050, -1050, 1050), "overview"), (axs[1], (-700, -400, 700, 1000), "zoom: Phase-1 NW audit window")):
    base(ax, "03 Adjacency graph & party walls (%s)" % t, "edges: party wall (TMA owner rule), near gap < 3 m", extent=ext)
    pw = [e for e in ADJ["edges"] if e["kind"] == "party_wall"]
    rowset = {m for r in ADJ["rows"] for m in r["members_ordered"]}
    draw_buildings(ax, lambda b: "#c97b3a" if b["id"] in rowset else "#cfd8e3", z=3)
    segs = [[BY[e["a"]]["centroid_enu_m"], BY[e["b"]]["centroid_enu_m"]] for e in pw]
    ax.add_collection(LineCollection(segs, colors="#b30000", linewidths=1.2, zorder=5))
    segs2 = [[BY[e["a"]]["centroid_enu_m"], BY[e["b"]]["centroid_enu_m"]] for e in ADJ["edges"] if e["kind"] != "party_wall"]
    ax.add_collection(LineCollection(segs2, colors="#2f6db3", linewidths=0.5, alpha=0.6, zorder=5))
legend(axs[1], [("in attached row (%d rows)" % len(ADJ["rows"]), "#c97b3a"), ("detached", "#cfd8e3"), ("party-wall edge (%d)" % ADJ["edge_counts"].get("party_wall", 0), "#b30000"),
                ("near-gap edge < 3 m", "#2f6db3")])
foot(fig); save(fig, "03_adjacency_party_walls.png")

# 04 construction / development state
fig, ax = plt.subplots(figsize=(11, 11))
base(ax, "04 Construction & development state", "OSM landuse=construction (dated by OSM edit) + construction roads; building stages are FICTIONAL", status="VERIFIED polygons / FICTIONAL stages")
lu_draw(ax, ("construction",), "#ffd24d", 0.55)
for r in CST["construction_roads_osm"]:
    xy = np.array(r["points"]); ax.plot(xy[:, 0], xy[:, 1], color="#e67e00", lw=2.5, ls="--", zorder=3)
stg = {a["id"]: a["stage"] for a in CST["assignments"]}
cmap = plt.get_cmap("YlOrBr")
draw_buildings(ax, lambda b: cmap(0.2 + 0.08 * stg[b["id"]]) if b["id"] in stg else "#d0d0d0", z=4)
for p in CST["evidence_polygons"]:
    pass
legend(ax, [("OSM construction polygon (2024-09 / 2025-08 edits)", "#ffd24d"), ("construction road (OSM)", "#e67e00"), ("building w/ fictional stage 3-9", cmap(0.75)), ("other building", "#d0d0d0")])
foot(fig); save(fig, "04_construction_development_state.png")

# 05 parks / open / unclassified
fig, ax = plt.subplots(figsize=(11, 11))
base(ax, "05 Parks, open land & unclassified land (mutually exclusive partition)", "precedence: building > road > park/green > construction > scrub > parking > unclassified")
ax.add_patch(Rectangle((-1000, -1000), 2000, 2000, fc="#f4f4f4", ec="none", zorder=0.5))
lu_draw(ax, ("park", "grass", "sports"), "#5fb35f", 0.7); lu_draw(ax, ("scrub",), "#b5a36a", 0.6); lu_draw(ax, ("construction",), "#ffd24d", 0.55); lu_draw(ax, ("parking",), "#7f7fff", 0.7)
draw_buildings(ax, lambda b: "#444", z=4)
sh = LUR["region_exclusive_shares"]
legend(ax, [("park/green/sports %.1f%%" % (100 * sh["park_green_sports"]), "#5fb35f"), ("open land / scrub %.1f%%" % (100 * sh["open_land_scrub"]), "#b5a36a"),
            ("construction mapped %.1f%%" % (100 * sh["construction_mapped"]), "#ffd24d"), ("parking", "#7f7fff"), ("buildings %.1f%%" % (100 * sh["building_footprint"]), "#444"),
            ("roads %.1f%%" % (100 * sh["road_corridor"]), ROADCOL), ("UNCLASSIFIED %.1f%% (not buildable)" % (100 * sh["unclassified"]), "#f4f4f4")])
foot(fig); save(fig, "05_parks_open_unclassified.png")

# 06 proposed allocation
fig, ax = plt.subplots(figsize=(11, 11))
base(ax, "06 Proposed archetype allocation (FICTIONAL interpretation)", "weighted deterministic greedy; templates only from TMA eligible_templates_exact", status="PROPOSED")
draw_buildings(ax, lambda b: CATCOL.get(ALLOC[b["id"]]["category"], "#eee"), ec="#333", lw=0.1)
cnt = J("proposed_building_allocation.json")["counts"]
legend(ax, [("%s (%d)" % (k.replace("_", " "), cnt.get(k, 0)), v) for k, v in CATCOL.items() if cnt.get(k)], loc="lower right")
foot(fig, "PROPOSED - not survey data"); save(fig, "06_proposed_archetype_allocation.png")

# 07 PG compatibility vs placement
fig, ax = plt.subplots(figsize=(11, 11))
base(ax, "07 PG compatibility vs proposed PG placement", "grey = has an eligible PG template (TMA exact containment); purple = proposed PG", status="PROPOSED")
pgt = {"PG_Compact_Detached_7x12", "PG_Detached_8x14", "PG_Wide_11x17", "PG_Narrow_Row_6x13", "PG_Large_Hostel_14x20", "PG_Attached_Row_9x16"}
draw_buildings(ax, lambda b: ("#7b4fa0" if ALLOC[b["id"]]["category"] in ("detached_pg", "attached_pg", "large_student_accommodation")
                              else ("#bdbdbd" if set(b["tma_eligible_templates_exact"]) & pgt else ("#f0e0b0" if b["tma_urban_context_zone"] == "jlpl_sector82_industrial_nw" else "#eeeeee"))), z=4)
s7 = J("proposed_building_allocation.json")["pg_share_sensitivity"]
legend(ax, [("proposed PG (%d at experimental 30%% block cap)" % sum(cnt.get(k, 0) for k in ("detached_pg", "attached_pg", "large_student_accommodation")), "#7b4fa0"),
            ("PG-template eligible, not chosen", "#bdbdbd"), ("inferred industrial zone (PG excluded)", "#f0e0b0"), ("not PG-eligible", "#eeeeee")])
ax.text(-1030, 1020, "PG count sensitivity: " + ", ".join("%s=%d" % (k, v["pg_total"]) for k, v in s7.items()), fontsize=8, va="top", bbox=dict(fc="white", alpha=0.85))
foot(fig); save(fig, "07_pg_compatibility_placement.png")

# 08 landmarks & skyline significance (wide)
fig, ax = plt.subplots(figsize=(12, 11))
base(ax, "08 Landmarks & skyline significance (TMA coordinates + discrepancies)", "TMA landmark pins (owner); ring = noticeable if subtending >= 1.5 deg (inferred heights)", extent=(-3200, 3200, -2200, 4200), status="MIXED: see labels")
for l in LM["tma_landmarks"]:
    if not l["local_enu_m"]:
        continue
    x, y = l["local_enu_m"][:2]
    if -3200 < x < 3200 and -2200 < y < 4200:
        ax.plot(x, y, "o", color="#d62728" if l["inside_region"] else "#1f77b4", ms=7, zorder=8)
        ax.text(x + 40, y + 40, l["landmark_id"].replace("LM_", "") + ("" if l["height_verified"] else " (h unverified)"), fontsize=7, zorder=8)
        hgt = l["height_inferred_mid_m"]
        if hgt:
            ax.add_patch(Circle((x, y), hgt / math.tan(math.radians(1.5)), fill=False, ec="#1f77b4", lw=0.6, alpha=0.5, zorder=2))
mr = LM["discrepancies_for_geographical_compiler"][0]
ax.plot(*mr["osm_address_reference_local_enu_m"], "*", color="#ff7f0e", ms=14, zorder=9)
ax.annotate("OSM addr 'near Marbella Grand' (inside region)", mr["osm_address_reference_local_enu_m"], (900, 1500), fontsize=8, arrowprops=dict(arrowstyle="->"))
draw_buildings(ax, lambda b: "#999", z=3)
legend(ax, [("landmark inside region", "#d62728"), ("outside region -> skyline layer", "#1f77b4"), ("unresolved Marbella reference", "#ff7f0e")], loc="lower left")
foot(fig); save(fig, "08_landmarks_skyline.png")

# 09 logical planning grid
fig, ax = plt.subplots(figsize=(11, 11))
base(ax, "09 Logical planning grid (100 m, half-open ownership)", "cell colour = buildings owned by centroid", status="PROPOSED planning grid")
cells = STREAM["planning_cells_100m"]["cells"]
mx = max(c["buildings"] for c in cells) or 1
for c in cells:
    x0, y0, x1, y1 = c["bounds_enu_m"]
    ax.add_patch(Rectangle((x0, y0), 100, 100, fc=plt.get_cmap("Blues")(c["buildings"] / mx), ec="#999", lw=0.3, zorder=0.8, alpha=0.8))
    if c["buildings"]:
        ax.text(x0 + 50, y0 + 50, str(c["buildings"]), ha="center", va="center", fontsize=5.5, zorder=6)
draw_buildings(ax, lambda b: "#333", z=4, alpha=0.5)
foot(fig, "max %d buildings/cell" % mx); save(fig, "09_logical_planning_grid.png")

# 10 runtime grid (current 256 vs proposed 128)
fig, axs = plt.subplots(1, 2, figsize=(17, 8.5))
for ax, key, size, t in ((axs[0], "experiment_B_runtime_256m_current", 256, "CURRENT MainGrid 256 m / 768 m (VERIFIED)"),
                         (axs[1], "experiment_A_runtime_128m", 128, "EXPERIMENT A: 128 m cells (PROPOSED)")):
    base(ax, "10 Runtime grid - " + t, "cell value = massing triangles of owned footprints", status="VERIFIED" if size == 256 else "PROPOSED")
    cc = STREAM[key]["cells"]; m = max(c["massing_triangles_estimate"] for c in cc) or 1
    for c in cc:
        x0, y0, x1, y1 = c["bounds_enu_m"]
        ax.add_patch(Rectangle((x0, y0), size, size, fc=plt.get_cmap("Oranges")(c["massing_triangles_estimate"] / m), ec="#666", lw=0.4, zorder=0.8, alpha=0.8))
    if size == 256:
        ax.add_patch(Circle((0, 0), 768, fill=False, ec="red", lw=1.5, ls="--", zorder=7)); ax.text(0, 780, "768 m loading range @ origin", color="red", ha="center", fontsize=8)
    else:
        ax.add_patch(Circle((0, 0), 384, fill=False, ec="red", lw=1.5, ls="--", zorder=7)); ax.text(0, 396, "384 m candidate range", color="red", ha="center", fontsize=8)
foot(fig); save(fig, "10_runtime_grid_current_vs_proposed.png")


# diagram helper for non-map figures
def boxes(ax, items, title, sub):
    ax.set_xlim(0, 100); ax.set_ylim(0, 100); ax.axis("off")
    ax.set_title(title, fontsize=12, fontweight="bold", loc="left", pad=16); ax.text(0, 98, sub, fontsize=8, color="#444")
    for (x, y, w, hh, txt, col) in items:
        ax.add_patch(FancyBboxPatch((x, y), w, hh, boxstyle="round,pad=0.6", fc=col, ec="#333", lw=0.8))
        ax.text(x + w / 2, y + hh / 2, txt, ha="center", va="center", fontsize=7.5, wrap=True)


def arrow(ax, a, b, txt=""):
    ax.annotate("", b, a, arrowprops=dict(arrowstyle="->", lw=1))
    if txt:
        ax.text((a[0] + b[0]) / 2, (a[1] + b[1]) / 2 + 1.5, txt, fontsize=7, ha="center")


# 11 HLOD hierarchy
fig, ax = plt.subplots(figsize=(14, 8))
boxes(ax, [(3, 70, 18, 14, "Tier A 0-30 m\nfull exterior + collision\ninteriors via ATricityBuildingInterior", "#d9ead3"),
           (24, 70, 18, 14, "Tier B 30-120 m\nSM LOD1, no interior\n(screen size 0.41..0.15)", "#d9ead3"),
           (45, 70, 18, 14, "Tier C 120-300 m\nSM LOD2/3 shared slot MIs\nno interior actors", "#fff2cc"),
           (66, 70, 14, 14, "Tier D 300-800 m\nHLOD L0 Neighbourhood\n256 m cells", "#fce5cd"),
           (83, 70, 15, 14, "Tier E 800 m+\nHLOD L1 District 1024 m\n+ skyline proxies", "#f4cccc"),
           (3, 35, 30, 18, "World Partition MainGrid (runtime cells)\nactors: building exterior, site, props,\nroad meshes, lanes", "#cfe2f3"),
           (38, 35, 26, 18, "HLOD_L0_Neighbourhood (UHLODLayer)\nType: Instancing or MeshSimplify\nParentLayer -> HLOD_L1", "#fce5cd"),
           (69, 35, 28, 18, "HLOD_L1_District (UHLODLayer)\nType: MeshApproximate (5.3 enum)\nnot spatially loaded OR 1024 m cells", "#f4cccc"),
           (3, 5, 94, 18, "Rules: proxy stays visible until its cell's actors are visible (engine HLOD swap); interiors, door/gate leaves, lights, small props excluded from HLOD; no solid district boxes over streets/parks;\n"
                          "stale 49 template HLODs must be deleted before any build (Phase 3 step, needs approval). All tiers by screen size, not fixed distance; distances shown are for 1080p/FOV 70.", "#eeeeee")],
      "11 Proposed HLOD hierarchy (PROPOSED, not built)", "UE 5.3 HLOD layer types verified in installed headers: Instancing / MeshMerge / MeshSimplify / MeshApproximate / Custom; ParentLayer supported")
arrow(ax, (33, 44), (38, 44), "cell unload"); arrow(ax, (64, 44), (69, 44), "parent layer")
foot(fig); save(fig, "11_hlod_hierarchy.png")

# 12 player-centred streaming
fig, ax = plt.subplots(figsize=(11, 11))
pc = PIL["top10"][1]["bounds_enu_m"]
cx, cy = (pc[0] + pc[2]) / 2, (pc[1] + pc[3]) / 2
base(ax, "12 Player-centred streaming rings (PROPOSED experiment)", "player at pilot centre; MainGrid 128 m / 384 m, terrain 256 m / 768 m, HLOD beyond", extent=(cx - 1000, cx + 1000, cy - 1000, cy + 1000), status="PROPOSED")
draw_buildings(ax, lambda b: "#888", z=3)
for r, c, t in ((30, "#2ca02c", "Tier A 30 m"), (120, "#98df8a", "Tier B 120 m"), (384, "#ff7f0e", "MainGrid range 384 m"), (768, "#d62728", "Terrain/collision range 768 m")):
    ax.add_patch(Circle((cx, cy), r, fill=False, ec=c, lw=2, zorder=7)); ax.text(cx + r * 0.72, cy + r * 0.72, t, color=c, fontsize=8, zorder=8)
for gx in range(-1024, 1025, 128):
    ax.axvline(gx, color="#ccc", lw=0.4, zorder=0.5); ax.axhline(gx, color="#ccc", lw=0.4, zorder=0.5)
ax.plot(cx, cy, "k^", ms=10, zorder=9)
foot(fig); save(fig, "12_player_centred_streaming.png")

# 13 vehicle predictive streaming
fig, ax = plt.subplots(figsize=(11, 11))
rt = next(r for r in ROUTES["routes"] if r["route_id"].startswith("R2"))
xy = np.array(rt["waypoints_enu_m"])
base(ax, "13 Vehicle predictive streaming along R2 (PROPOSED)", "prefetch = speed x P95 readiness latency + margin; latency UNMEASURED (placeholder 2 s shown)", status="PROPOSED")
ax.plot(xy[:, 0], xy[:, 1], color="#1f77b4", lw=3, zorder=6)
k = len(xy) // 3
p = xy[k]; d = xy[min(k + 3, len(xy) - 1)] - p; d = d / (np.linalg.norm(d) + 1e-9)
for spd, col in ((14, "#2ca02c"), (25, "#ff7f0e"), (33, "#d62728")):
    L = spd * 2.0 + 50
    ax.add_patch(FancyArrow(p[0], p[1], d[0] * L, d[1] * L, width=6, head_width=25, head_length=25, color=col, alpha=0.7, zorder=8))
    ax.text(p[0] + d[0] * L, p[1] + d[1] * L + 30, "%d m/s -> %.0f m" % (spd, L), color=col, fontsize=8)
ax.add_patch(Circle(tuple(p), 384, fill=False, ec="#999", ls="--", zorder=7))
draw_buildings(ax, lambda b: "#bbb", z=3)
foot(fig); save(fig, "13_vehicle_predictive_streaming.png")

# 14 lifecycle state machine
fig, ax = plt.subplots(figsize=(14, 7))
st = [("UNLOADED", 3, 60, "#eeeeee"), ("REQUESTED", 20, 60, "#cfe2f3"), ("LOADING", 37, 60, "#cfe2f3"), ("LOADED", 54, 60, "#d9ead3"), ("READY", 71, 60, "#d9ead3"),
      ("ACTIVE", 86, 60, "#b6d7a8"), ("EVICTION_PENDING", 54, 20, "#fff2cc"), ("FAILED", 20, 20, "#f4cccc")]
boxes(ax, [(x, y, 11, 10, n, c) for n, x, y, c in st], "14 Asset / cell lifecycle state machine",
      "native WP: Unloaded/Loaded/Activated (EStreamingSourceTargetState, cell states) - READY, EVICTION_PENDING, FAILED are CUSTOM monitoring states (proposed)")
for a, b, t in (((14, 65), (20, 65), "in range"), ((31, 65), (37, 65), "IO"), ((48, 65), (54, 65), "async load"), ((65, 65), (71, 65), "collision+mips ok"),
                ((82, 65), (86, 65), "visible"), ((91, 60), (65, 31), "out of range+hysteresis"), ((54, 25), (14, 58), "evicted"), ((42, 60), (30, 31), "timeout"), ((25, 31), (25, 58), "retry x3")):
    arrow(ax, a, b, t)
foot(fig); save(fig, "14_lifecycle_state_machine.png")

# 15 building LOD chain
fig, ax = plt.subplots(figsize=(13, 6))
tiers = [("LOD0", 28588, "0-40 m"), ("LOD1", 11068, "40-110 m"), ("LOD2", 1788, "110-330 m"), ("LOD3", 708, "330 m+"), ("HLOD L0\n(target)", 300, "300-800 m"), ("HLOD L1\n(target)", 60, "800 m+")]
ax.bar(range(len(tiers)), [t[1] for t in tiers], color=["#2ca02c", "#98df8a", "#ffbb78", "#ff7f0e", "#d62728", "#8c564b"])
ax.set_yscale("log"); ax.set_xticks(range(len(tiers))); ax.set_xticklabels([t[0] + "\n" + t[2] for t in tiers])
for i, t in enumerate(tiers):
    ax.text(i, t[1] * 1.15, "{:,}".format(t[1]) + (" (VERIFIED)" if i < 4 else " (PROPOSED budget)"), ha="center", fontsize=8)
ax.set_ylabel("exterior triangles per PG (log)"); ax.set_title("15 PG_001 exterior LOD chain (VERIFIED LOD0-3) + proposed HLOD budgets", loc="left", fontweight="bold")
foot(fig, "LOD triangles from PGFactory/11_PERFORMANCE_RESULTS (VERIFIED); HLOD per-building budgets are PROPOSED"); save(fig, "15_building_lod_chain.png")

# 16 interior streaming
fig, ax = plt.subplots(figsize=(13, 7))
boxes(ax, [(3, 62, 22, 16, "Exterior always (LOD chain/HLOD)\nwindow/curtain facade cards\nkeep night window emissive", "#d9ead3"),
           (30, 62, 22, 16, "Interior shell level instance\nLevelStreamingDynamic (async)\nload 25 m / unload 35 m (VERIFIED)", "#cfe2f3"),
           (57, 62, 20, 16, "Furniture HISM\n(ATricityPropInstancer)\ncull 20-30 m, collision on", "#cfe2f3"),
           (81, 62, 16, 16, "Room-level sim\nNPC/doors state in\nsave subsystem (PROPOSED)", "#fff2cc"),
           (3, 22, 44, 22, "VERIFIED today: per-building actor ticks every 0.2 s, distance from first player camera, no concurrency budget,\nno state persistence, new level instance name per load, not multiplayer-aware.", "#f4cccc"),
           (52, 22, 45, 22, "PROPOSED: one InteriorStreamingSubsystem (budget 2 concurrent loads, priority = door distance & view),\nhysteresis, state snapshot on unload, server-authoritative gameplay state, per-player relevance.", "#d9ead3")],
      "16 Interior / gameplay streaming separated from exterior visibility", "classes: exterior only | selectively enterable | fully enterable | landmark (fictionalized) | interior gameplay instance")
arrow(ax, (25, 70), (30, 70), "near door"); arrow(ax, (52, 70), (57, 70), "loaded"); arrow(ax, (77, 70), (81, 70), "player inside")
foot(fig); save(fig, "16_interior_streaming.png")

# 17 performance budget
fig, ax = plt.subplots(figsize=(13, 6.5))
cats = ["Desktop RTX 4060\n1080p 60 fps", "Laptop iGPU 7040U\n30 fps", "Android SM-A176B\n30 fps"]
frame = [16.67, 33.3, 33.3]
parts = {"terrain+roads": [2.5, 5, 6], "buildings/HLOD": [4.0, 9, 9], "vegetation": [1.5, 3, 3], "characters/vehicles": [2.0, 4, 4], "lighting/shadows/GI": [3.5, 6, 5], "post/UI": [1.0, 2, 2], "headroom": [2.17, 4.3, 4.3]}
bottom = np.zeros(3)
for k, v in parts.items():
    ax.bar(cats, v, bottom=bottom, label=k); bottom += np.array(v)
for i, f in enumerate(frame):
    ax.text(i, f + 0.8, "%.2f ms target" % f, ha="center", fontsize=9)
measured = [6.73, None, None]
ax.plot([0], [6.73], "k*", ms=14); ax.text(0.08, 6.73, "measured GPU p50 6.73 ms\n(100-PG lab, run_04)", fontsize=8)
ax.set_ylabel("GPU ms per frame"); ax.legend(fontsize=8, ncol=2)
ax.set_title("17 Frame-time budget allocation (PROPOSED targets; only the starred value is measured)", loc="left", fontweight="bold")
foot(fig); save(fig, "17_performance_budget.png")

# 18 pilot selection
fig, ax = plt.subplots(figsize=(11, 11))
base(ax, "18 Pilot neighbourhood selection (250 x 250 m windows, step 50 m)", "rectangles: named candidates; recommended = runner-up south of Amity (see 17_PILOT)", status="PROPOSED")
draw_buildings(ax, lambda b: CATCOL.get(ALLOC[b["id"]]["category"], "#eee"), z=3, alpha=0.7)
colors = {"best_scoring_window": "#d62728", "phase1_nw_audit_window_300m": "#1f77b4", "ne_irregular_complex_window": "#9467bd", "construction_window": "#e0b000",
          "commercial_corridor_window": "#ff7f0e", "landmark_route_window": "#17becf"}
for k, m in PIL["named_candidates"].items():
    if not m:
        continue
    x0, y0, x1, y1 = m["bounds_enu_m"]
    ax.add_patch(Rectangle((x0, y0), x1 - x0, y1 - y0, fill=False, ec=colors.get(k, "k"), lw=2.2, zorder=8))
    ax.text(x0, y1 + 12, "%s (%.2f)" % (k.replace("_", " "), m["score"]), color=colors.get(k, "k"), fontsize=7, zorder=9)
r = PIL["top10"][1]["bounds_enu_m"]
ax.add_patch(Rectangle((r[0], r[1]), r[2] - r[0], r[3] - r[1], fill=False, ec="#2ca02c", lw=3.5, ls="--", zorder=9))
ax.text(r[0], r[1] - 30, "RECOMMENDED pilot (%d,%d)-(%d,%d)" % tuple(r), color="#2ca02c", fontsize=8, fontweight="bold")
foot(fig); save(fig, "18_pilot_selection.png")

# 19 long-distance camera positions
fig, ax = plt.subplots(figsize=(11, 11))
base(ax, "19 Long-distance verification camera stations (PROPOSED)", "target = pilot centre; stations at 5..2000 m along two real-road azimuths + rooftop/elevated", status="PROPOSED")
draw_buildings(ax, lambda b: "#bbb", z=3)
tx, ty = (r[0] + r[2]) / 2, (r[1] + r[3]) / 2
for az, col in ((0, "#d62728"), (135, "#1f77b4")):
    for d in (5, 10, 25, 50, 100, 200, 300, 500, 750, 1000, 1500, 2000):
        x = tx + d * math.sin(math.radians(az)); y = ty + d * math.cos(math.radians(az))
        ax.plot(x, y, "o", color=col, ms=4, zorder=8)
        if d >= 200:
            ax.text(x + 15, y, "%d m" % d, fontsize=7, color=col)
ax.plot(tx, ty, "k*", ms=14, zorder=9)
ax.set_xlim(tx - 2100, tx + 2100); ax.set_ylim(ty - 2100, ty + 2100)
foot(fig, "stations beyond the 2 km region test skyline/HLOD only; fixed FOV 60, 1920x1080, fixed exposure+time+weather"); save(fig, "19_long_distance_camera_positions.png")

# 20 before vs proposed
fig, axs = plt.subplots(1, 2, figsize=(17, 8.5))
ext = (r[0] - 125, r[2] + 125, r[1] - 125, r[3] + 125)
base(axs[0], "20a BEFORE: current Tricity_Master greybox", "1,250 OBB cube boxes (Phase 1) shown as Phase-1 grey massing", extent=ext)
draw_buildings(axs[0], lambda b: "#9e9e9e" if b["build_disposition"] != "excluded_landmark_zone" else "#cfcfcf", z=3)
base(axs[1], "20b PROPOSED: allocation + diversity (FICTIONAL)", "categories + kept gaps; dashed = recommended pilot", extent=ext, status="PROPOSED")
draw_buildings(axs[1], lambda b: CATCOL.get(ALLOC[b["id"]]["category"], "#eee"), ec="#333", lw=0.2, z=3)
lu_draw(axs[1], ("park", "grass", "sports"), "#5fb35f", 0.5)
axs[1].add_patch(Rectangle((r[0], r[1]), r[2] - r[0], r[3] - r[1], fill=False, ec="#2ca02c", lw=2.5, ls="--", zorder=9))
legend(axs[1], [(k.replace("_", " "), v) for k, v in CATCOL.items() if any(ALLOC[b["id"]]["category"] == k for b in SIG
                                                                              if ext[0] <= b["centroid_enu_m"][0] <= ext[1] and ext[2] <= b["centroid_enu_m"][1] <= ext[3])], loc="lower right")
foot(fig); save(fig, "20_before_vs_proposed.png")
print("done")
