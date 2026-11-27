"""Generate all 5 multi-panel Geographical Maps for TricityMasterArchitecture.

Covers all 8 required geographical map views:
  1. Current compiled regions, snapped macro-tile boundaries, missing coverage & Coverage A/B/C
  2. Amity-to-Sukhna road connectivity (real OSRM routes) & Tricity landmark locations
  3. Terrain elevation continuity, Copernicus DSM bias & mathematical border seam proofs
  4. Cross-tile road boundary connections graph (Sector 82A + Sukhna Lake)
  5. Corrected Sector 82A building spatial eligibility, urban context & attached/detached classifications
"""
import json
import math
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.patches as mpatches
from matplotlib.collections import LineCollection, PatchCollection
from matplotlib.patches import Polygon as MplPolygon, Rectangle
import numpy as np
import rasterio

WC = Path(r"d:\uegame\amityhorror\WorldCompiler")
OUT = WC / "design" / "TricityMasterArchitecture"
VIZ = OUT / "visualizations"
VIZ.mkdir(parents=True, exist_ok=True)
DEM_TIF = WC / "WorldData" / "Raw" / "dem" / "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif"

sys.path.insert(0, str(WC))
from tricity.geo import WorldFrame  # noqa: E402
from tricity.terrain_provider import ORIGIN_ELEV_EGM2008_M  # noqa: E402

frame = WorldFrame.from_config(WC / "config" / "tricity_regions.json")

gt = json.loads((OUT / "global_tile_registry.json").read_text(encoding="utf-8"))
reg = json.loads((OUT / "region_registry.json").read_text(encoding="utf-8"))
tbc = json.loads((OUT / "terrain_boundary_contract.json").read_text(encoding="utf-8"))
rbc = json.loads((OUT / "road_boundary_connections.json").read_text(encoding="utf-8"))
lm = json.loads((OUT / "landmark_coordinate_registry.json").read_text(encoding="utf-8"))
bse = json.loads((OUT / "building_spatial_eligibility.json").read_text(encoding="utf-8"))


def sample_dem_grid(x0, x1, y0, y1, nx=260, ny=230):
    xs = np.linspace(x0, x1, nx)
    ys = np.linspace(y0, y1, ny)
    grid = np.zeros((ny, nx), dtype=np.float32)
    with rasterio.open(DEM_TIF) as ds:
        arr = ds.read(1)
        inv = ~ds.transform
    for r, y in enumerate(ys):
        for c, x in enumerate(xs):
            lon, lat, _ = frame.to_geo(float(x), float(y))
            col, row = inv * (lon, lat)
            ri = min(max(int(round(row)), 0), arr.shape[0] - 1)
            ci = min(max(int(round(col)), 0), arr.shape[1] - 1)
            grid[r, c] = arr[ri, ci] - ORIGIN_ELEV_EGM2008_M
    return xs, ys, grid


def fig01_lattice_and_coverage():
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(18, 8.6), dpi=160)
    x0, x1, y0, y1 = -4032, 16128, -3024, 15120
    xs, ys, zgrid = sample_dem_grid(x0, x1, y0, y1, 220, 200)

    # Panel A: Current compiled regions vs snapped 1,008m / 2,016m lattice + missing coverage
    ax1.imshow(zgrid, extent=[x0/1000, x1/1000, y0/1000, y1/1000], origin="lower", cmap="terrain", alpha=0.38, vmin=-15, vmax=260)
    # Draw 1,008 m macro-tile grid (thin) & 2,016 m regional grid (medium)
    for ix in range(-4, 17):
        xkm = ix * 1.008
        lw = 0.9 if ix % 2 == 0 else 0.35
        col = "#374151" if ix % 2 == 0 else "#9ca3af"
        ax1.axvline(xkm, color=col, lw=lw, alpha=0.65)
    for iy in range(-3, 16):
        ykm = iy * 1.008
        lw = 0.9 if iy % 2 == 0 else 0.35
        col = "#374151" if iy % 2 == 0 else "#9ca3af"
        ax1.axhline(ykm, color=col, lw=lw, alpha=0.65)

    # Highlight snapped macro-tiles by current compilation status
    for t in gt["tiles"]:
        b = t["local_enu_bounds_m"]
        st = t["generation_status"]
        if st.startswith("compiled_legacy"):
            fc, al = "#2563eb", 0.35
        elif st.startswith("compiled_isolated"):
            fc, al = "#0891b2", 0.35
        else:
            fc, al = "#e5e7eb", 0.14
        ax1.add_patch(Rectangle((b["x_min"]/1000, b["y_min"]/1000), 1.008, 1.008, facecolor=fc, edgecolor="none", alpha=al))

    # Overlay CURRENT unsnapped region boxes (red dashed) vs SNAPPED targets (solid bold)
    ax1.add_patch(Rectangle((-1.0, -1.0), 2.0, 2.0, fill=False, edgecolor="#dc2626", lw=2.0, ls="--", label="Current mohali_82a_amity (flat Z=0, ±1000m)"))
    ax1.add_patch(Rectangle((-1.008, -1.008), 2.016, 2.016, fill=False, edgecolor="#1d4ed8", lw=2.2, label="Snapped 82A (±1008m, 2×2 macro-tiles)"))
    ax1.add_patch(Rectangle((5.7, 9.6), 4.032, 4.032, fill=False, edgecolor="#dc2626", lw=2.0, ls="--", label="Current Sukhna (off-lattice 5700/9600m)"))
    ax1.add_patch(Rectangle((5.04, 9.072), 5.04, 5.04, fill=False, edgecolor="#0e7490", lw=2.2, label="Snapped Sukhna (5×5 macro-tiles 5040..10080)"))
    ax1.add_patch(Rectangle((-0.376, 0.374), 0.252, 0.252, facecolor="#f59e0b", edgecolor="#92400e", lw=1.2, label="TerrainLab (isolated 252m sandbox)"))

    # Annotate missing gap
    ax1.annotate("MISSING OSM/OVERTURE CORRIDOR\n(~8.6 km gap; Copernicus DEM ready)", xy=(2.5, 5.5), xytext=(0.2, 5.2),
                 fontsize=8.5, fontweight="bold", color="#991b1b",
                 bbox=dict(boxstyle="round,pad=0.35", fc="#fee2e2", ec="#dc2626", alpha=0.92))
    ax1.plot(0, 0, "r*", ms=11, zorder=10)
    ax1.text(0.25, -0.7, "Amity Origin\n(0, 0)", fontsize=7.5, fontweight="bold", color="#7f1d1d")
    ax1.set_xlim(x0/1000, x1/1000)
    ax1.set_ylim(y0/1000, y1/1000)
    ax1.set_aspect("equal")
    ax1.set_xlabel("Local ENU East X (km from Amity Origin)")
    ax1.set_ylabel("Local ENU North Y (km from Amity Origin)")
    ax1.set_title("A. Current Regions vs. Global Snapped 1,008 m Macro-Tile Lattice\n(360 Tiles = 365.8 km² | Bold Grid = 2,016 m Regional Tiles)", fontsize=10.5, fontweight="bold")
    ax1.legend(loc="lower right", fontsize=7.5, framealpha=0.92)

    # Panel B: Coverage A / B / C tier allocation map
    im = ax2.imshow(zgrid, extent=[x0/1000, x1/1000, y0/1000, y1/1000], origin="lower", cmap="gist_earth", alpha=0.45, vmin=-15, vmax=260)
    cov_colors = {"A": ("#94a3b8", 0.28), "B": ("#f59e0b", 0.40), "C": ("#16a34a", 0.62)}
    for t in gt["tiles"]:
        b = t["local_enu_bounds_m"]
        fc, al = cov_colors[t["coverage_level"]]
        ax2.add_patch(Rectangle((b["x_min"]/1000, b["y_min"]/1000), 1.008, 1.008, facecolor=fc, edgecolor="#475569", lw=0.35, alpha=al))

    # Plot key city anchor labels
    for lbl, lx, ly in [
        ("Mohali 82A\n(Cov C)", 0.0, -0.1),
        ("Mohali 66-68\n& IT City", -0.8, 3.8),
        ("Chandigarh\n17 / 22 / 34", 3.2, 9.8),
        ("Sukhna Lake\n(Cov C)", 7.5, 11.4),
        ("Panchkula\n5 / 10 / 20", 11.2, 5.8),
        ("Shivalik Foothills\n(Cov A Backbone)", 12.2, 13.0),
    ]:
        ax2.text(lx, ly, lbl, fontsize=7.8, fontweight="bold", ha="center", va="center",
                 bbox=dict(boxstyle="round,pad=0.2", fc="white", ec="#334155", alpha=0.82))

    c_patches = [
        mpatches.Patch(color="#16a34a", alpha=0.7, label=f"Coverage C — Detailed Gameplay ({gt['coverage_level_counts']['C']} tiles, 9.1 km²)"),
        mpatches.Patch(color="#f59e0b", alpha=0.55, label=f"Coverage B — Standard Urban ({gt['coverage_level_counts']['B']} tiles, 145.3 km²)"),
        mpatches.Patch(color="#94a3b8", alpha=0.45, label=f"Coverage A — Continuous Backbone ({gt['coverage_level_counts']['A']} tiles, 211.3 km²)"),
    ]
    ax2.legend(handles=c_patches, loc="lower right", fontsize=7.8, framealpha=0.92)
    ax2.set_xlim(x0/1000, x1/1000)
    ax2.set_ylim(y0/1000, y1/1000)
    ax2.set_aspect("equal")
    ax2.set_xlabel("Local ENU East X (km from Amity Origin)")
    ax2.set_ylabel("Local ENU North Y (km from Amity Origin)")
    ax2.set_title("B. Three-Tier Geographical Coverage Architecture (A / B / C)\n(Rendering/Streaming Owned by Claude — Independent of Macro-Tiles)", fontsize=10.5, fontweight="bold")
    cbar = fig.colorbar(im, ax=ax2, fraction=0.042, pad=0.02)
    cbar.set_label("Copernicus GLO-30 Elev. Relative to Amity (m)", fontsize=8)

    fig.suptitle("Tricity Master World — Global Macro-Tile Lattice, Missing Coverage & Tier Allocation", fontsize=13, fontweight="bold", y=0.98)
    fig.tight_layout(rect=[0, 0, 1, 0.95])
    fig.savefig(VIZ / "01_tricity_macro_tile_lattice_and_coverage.png", bbox_inches="tight")
    plt.close(fig)


def fig02_corridor_and_landmarks():
    fig, ax = plt.subplots(figsize=(14.5, 10.5), dpi=160)
    x0, x1, y0, y1 = -3024, 15120, -2016, 15120
    xs, ys, zgrid = sample_dem_grid(x0, x1, y0, y1, 240, 220)
    im = ax.imshow(zgrid, extent=[x0/1000, x1/1000, y0/1000, y1/1000], origin="lower", cmap="terrain", alpha=0.42, vmin=-15, vmax=240)

    # Light 1,008 m tile grid
    for ix in range(-3, 16):
        ax.axvline(ix * 1.008, color="#64748b", lw=0.35, alpha=0.45)
    for iy in range(-2, 16):
        ax.axhline(iy * 1.008, color="#64748b", lw=0.35, alpha=0.45)

    # Snapped 82A & Sukhna boxes
    ax.add_patch(Rectangle((-1.008, -1.008), 2.016, 2.016, facecolor="#2563eb", edgecolor="#1d4ed8", lw=2.0, alpha=0.16, label="Snapped mohali_82a_amity"))
    ax.add_patch(Rectangle((5.04, 9.072), 5.04, 5.04, facecolor="#0891b2", edgecolor="#0e7490", lw=2.0, alpha=0.16, label="Snapped chandigarh_sukhna"))

    # Plot OSRM road-network routes
    cor = rbc.get("amity_to_sukhna_corridor_routes", {})
    if cor.get("available"):
        styles = [("#dc2626", "-", 3.0, "OSRM Route 1 (17.38 km): Airport Rd → Purv Marg → Chandi Path → Vigyan Path"),
                  ("#7c3aed", "--", 2.5, "OSRM Route 2 (19.54 km): Airport Rd → Himalaya Marg → Uttar Marg → Sarovar Path")]
        for rt, (col, ls, lw, lbl) in zip(cor["routes"], styles):
            pts = np.array(rt["sampled_enu_polyline"])
            ax.plot(pts[:, 0]/1000.0, pts[:, 1]/1000.0, color=col, ls=ls, lw=lw, label=lbl, zorder=6)

    # Straight geodesic reference line
    ax.plot([0, 7.369], [0, 11.230], color="#334155", ls=":", lw=1.2, alpha=0.7, label="Geodesic Straight Line (13.43 km)")

    # Plot all 19 landmarks colored by verification confidence
    offsets = {
        "LM_AMITY_PUNJAB": (0.35, -0.55),
        "LM_MARBELLA_GRAND": (-2.4, 0.35),
        "LM_MCC_AEROCITY": (0.3, -0.55),
        "LM_FALCON_VIEW_JLPL": (0.4, -0.15),
        "LM_JLPL_IND_82": (-2.6, 0.2),
        "LM_INFOSYS_MOHALI_83A": (-2.4, -0.45),
        "LM_PLAKSHA_UNIV": (-1.5, -0.65),
        "LM_IISER_MOHALI": (-1.8, 0.05),
        "LM_ISB_MOHALI": (-1.7, 0.35),
        "LM_BESTECH_SQUARE": (0.35, 0.15),
        "LM_CP67_MALL": (-1.3, 0.4),
        "LM_CHD_INTL_AIRPORT": (0.35, 0.25),
        "LM_PCA_STADIUM": (-1.7, 0.35),
        "LM_ELANTE_MALL": (0.35, -0.3),
        "LM_SECTOR_17_CHD": (-1.6, 0.25),
        "LM_ROCK_GARDEN": (-1.8, 0.5),
        "LM_SUKHNA_LAKE": (0.45, 0.35),
        "LM_PKL_SECTOR_05": (0.35, 0.2),
        "LM_MANSA_DEVI": (0.35, 0.3),
    }
    high_x, high_y, med_x, med_y = [], [], [], []
    for l in lm["landmarks"]:
        xkm, ykm = l["local_enu_m"][0]/1000.0, l["local_enu_m"][1]/1000.0
        is_high = l["confidence_level"].startswith("HIGH")
        if is_high:
            high_x.append(xkm); high_y.append(ykm)
        else:
            med_x.append(xkm); med_y.append(ykm)
        dx, dy = offsets.get(l["landmark_id"], (0.3, 0.2))
        short_nm = l["verified_name"].split("(")[0].strip()
        if l["landmark_id"] == "LM_MARBELLA_GRAND":
            short_nm = "Marbella Grand (?)\n[Pin Unverified]"
        elif l["landmark_id"] == "LM_FALCON_VIEW_JLPL":
            short_nm = "JLPL Falcon View (?)\n[Confirm Polygon]"
        elif l["landmark_id"] == "LM_MCC_AEROCITY":
            short_nm = "MCC Aerocity E/F\n[EC Filing Pin]"
        ax.annotate(short_nm, xy=(xkm, ykm), xytext=(xkm + dx, ykm + dy),
                    fontsize=7.3, fontweight="bold" if not is_high else "normal",
                    color="#9a3412" if not is_high else "#0f172a",
                    arrowprops=dict(arrowstyle="-", color="#64748b", lw=0.6),
                    bbox=dict(boxstyle="round,pad=0.16", fc="#ffedd5" if not is_high else "white",
                              ec="#ea580c" if not is_high else "#475569", alpha=0.88),
                    zorder=9)

    # Also plot OSM node/11892007743 ("Near Marbella Grand") inside 82A to show discrepancy visually
    ax.scatter([0.478], [0.600], marker="D", s=45, color="#ea580c", edgecolor="black", zorder=9)
    ax.scatter(high_x, high_y, s=62, color="#15803d", edgecolor="white", lw=0.8, zorder=8, label="HIGH Confidence (Verified OSM / Official Compliance Doc)")
    ax.scatter(med_x, med_y, marker="^", s=78, color="#ea580c", edgecolor="black", lw=0.8, zorder=8, label="MEDIUM Confidence (RERA/EC Filing — Parcel Polygon Needs Survey)")

    ax.set_xlim(x0/1000, x1/1000)
    ax.set_ylim(y0/1000, y1/1000)
    ax.set_aspect("equal")
    ax.set_xlabel("Local ENU East X (km from Amity Origin)")
    ax.set_ylabel("Local ENU North Y (km from Amity Origin)")
    ax.set_title("Amity-to-Sukhna Road Connectivity Routes & Verified Tricity Landmark Registry\n(Copernicus GLO-30 Elevation Backdrop | 1,008 m Snapped Macro-Tile Grid)", fontsize=11.5, fontweight="bold")
    ax.legend(loc="lower right", fontsize=7.6, framealpha=0.94)
    cbar = fig.colorbar(im, ax=ax, fraction=0.036, pad=0.02)
    cbar.set_label("Elevation Relative to Amity Origin (m)", fontsize=8.5)
    fig.tight_layout()
    fig.savefig(VIZ / "02_amity_sukhna_corridor_and_landmarks.png", bbox_inches="tight")
    plt.close(fig)


def fig03_terrain_seams():
    fig, axes = plt.subplots(1, 3, figsize=(18.5, 5.8), dpi=160)
    p1, p2 = tbc["adjacent_tile_seam_tests"]

    # Panel A: Sector 82A x=0 border profile & legacy vs proposed seam jump
    ax = axes[0]
    ys = p1["border_profile_y_m_sample"]
    ax.plot(ys, p1["border_profile_z_left_m"], "b-", lw=2.2, label="Left Tile MT_m001_p000 (Proposed)")
    ax.plot(ys, p1["border_profile_z_right_m"], "r--", lw=1.6, label="Right Tile MT_p000_p000 (Proposed)")
    ax_r = ax.twinx()
    ax_r.bar(ys, p1["border_profile_broken_diff_cm"], width=28, color="#dc2626", alpha=0.38, label="LEGACY Interior-Only Jump (cm)")
    ax_r.set_ylabel("Legacy Broken Border Jump (cm)", color="#dc2626", fontsize=8.5)
    ax_r.set_ylim(0, 30)
    ax.set_xlabel("Shared Border Y Coordinate along x = 0 m (m)")
    ax.set_ylabel("Local Elevation Z (m)", fontsize=8.5)
    ax.set_title(f"A. Sector 82A Seam (x = 0 m, 505 verts)\nLegacy: {p1['legacy_interior_only_grading_max_seam_cm']} cm CLIFF → Proposed: {p1['proposed_halo_grading_f32_max_diff_mm']} mm (0 u16 steps)", fontsize=9.2, fontweight="bold")
    ax.grid(True, alpha=0.3)
    h1, l1 = ax.get_legend_handles_labels()
    h2, l2 = ax_r.get_legend_handles_labels()
    ax.legend(h1 + h2, l1 + l2, loc="upper left", fontsize=7.2)

    # Panel B: Sukhna / Shivalik steep seam x=7,056 m
    ax = axes[1]
    ys2 = p2["border_profile_y_m_sample"]
    ax.plot(ys2, p2["border_profile_z_left_m"], color="#0284c7", lw=2.2, label="Left Tile MT_p006_p011 (Proposed)")
    ax.plot(ys2, p2["border_profile_z_right_m"], color="#ea580c", ls="--", lw=1.6, label="Right Tile MT_p007_p011 (Proposed)")
    ax.axhline(52.91, color="#0ea5e9", ls=":", lw=1.5, label="Sukhna Water Surface (52.91 m local)")
    ax.set_xlabel("Shared Border Y Coordinate along x = 7,056 m (m)")
    ax.set_ylabel("Local Elevation Z (m)", fontsize=8.5)
    ax.set_title(f"B. Sukhna / Shivalik Steep Seam (x = 7,056 m)\nProposed: {p2['proposed_halo_grading_f32_max_diff_mm']} mm f32 | {p2['proposed_u16_border_max_diff_steps']} u16 steps (0.0 cm)", fontsize=9.2, fontweight="bold")
    ax.grid(True, alpha=0.3)
    ax.legend(loc="upper left", fontsize=7.5)

    # Panel C: Summary bar comparison of DSM bias & Normal discontinuity
    ax = axes[2]
    dsm = tbc["dsm_vs_bare_earth_audit"]["dsm_minus_bare_on_buildings_m"]
    metrics = ["82A Legacy\nSeam Jump\n(cm)", "82A Proposed\nSeam (u16)\n(cm)", "82A Disjoint\nNormal Crease\n(deg)", "82A Unified\nHalo Normal\n(deg)", "DSM Building\nMax Bias\n(dm = 0.1m)"]
    vals = [
        p1["legacy_interior_only_grading_max_seam_cm"],
        p1["proposed_u16_border_max_diff_cm"],
        p1["normal_diff_onesided_max_deg"],
        p1["normal_diff_shared_halo_max_deg"],
        dsm["max"] * 10.0,
    ]
    cols = ["#dc2626", "#16a34a", "#f97316", "#16a34a", "#6366f1"]
    bars = ax.bar(range(len(metrics)), vals, color=cols, edgecolor="black", lw=0.7)
    for b, v in zip(bars, vals):
        ax.text(b.get_x() + b.get_width()/2, v + 0.6, f"{v:.2f}", ha="center", va="bottom", fontsize=8, fontweight="bold")
    ax.set_xticks(range(len(metrics)))
    ax.set_xticklabels(metrics, fontsize=7.5)
    ax.set_ylabel("Measured Magnitude (units on bar label)", fontsize=8.5)
    ax.set_title("C. Quantitative Seam Closure & DSM Bias Proof\n(Measured Directly on Copernicus GLO-30 GeoTIFF)", fontsize=9.2, fontweight="bold")
    ax.set_ylim(0, max(vals) * 1.2)
    ax.grid(True, axis="y", alpha=0.3)

    fig.suptitle("Terrain Elevation Continuity & Shared-Halo Seam Mathematical Validation", fontsize=12.5, fontweight="bold", y=0.99)
    fig.tight_layout(rect=[0, 0, 1, 0.95])
    fig.savefig(VIZ / "03_terrain_elevation_continuity_and_seams.png", bbox_inches="tight")
    plt.close(fig)


def fig04_road_boundary_connections():
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(17.5, 8.2), dpi=160)

    def plot_region_roads(ax, reg_key, roads_json_path, xlim, ylim, title, grid_xs, grid_ys):
        rdoc = json.loads(roads_json_path.read_text(encoding="utf-8"))
        hw_col = {"primary": "#dc2626", "secondary": "#ea580c", "tertiary": "#2563eb", "residential": "#64748b", "service": "#94a3b8"}
        for r in rdoc["roads"]:
            pts = r.get("points") or []
            if len(pts) < 2:
                continue
            xs = [p[0] for p in pts]
            ys = [p[1] for p in pts]
            hw = r.get("highway", "")
            lw = 2.0 if hw in ("primary", "secondary") else (1.2 if hw == "tertiary" else 0.55)
            ax.plot(xs, ys, color=hw_col.get(hw, "#cbd5e1"), lw=lw, alpha=0.85)
        for gx in grid_xs:
            ax.axvline(gx, color="#0f172a", lw=1.6, ls="--", alpha=0.8)
        for gy in grid_ys:
            ax.axhline(gy, color="#0f172a", lw=1.6, ls="--", alpha=0.8)
        cr = rbc["compiled_region_analyses"][reg_key]["macro_1008m_crossings"]
        cx = [c["crossing_enu_m"][0] for c in cr]
        cy = [c["crossing_enu_m"][1] for c in cr]
        ax.scatter(cx, cy, s=26, color="#facc15", edgecolor="#991b1b", lw=0.8, zorder=8, label=f"Exact 1,008 m Boundary Portals (n={len(cr)})")
        ax.set_xlim(*xlim)
        ax.set_ylim(*ylim)
        ax.set_aspect("equal")
        ax.set_xlabel("Local ENU East X (m)")
        ax.set_ylabel("Local ENU North Y (m)")
        ax.set_title(title, fontsize=10, fontweight="bold")
        leg = [
            mpatches.Patch(color="#dc2626", label="Primary"),
            mpatches.Patch(color="#ea580c", label="Secondary"),
            mpatches.Patch(color="#2563eb", label="Tertiary"),
            mpatches.Patch(color="#64748b", label="Residential / Service"),
            plt.Line2D([0], [0], marker="o", color="w", markerfacecolor="#facc15", markeredgecolor="#991b1b", markersize=7, label=f"1,008 m Crossings ({len(cr)} portals, 0 dups)"),
        ]
        ax.legend(handles=leg, loc="lower right", fontsize=7.5, framealpha=0.92)

    plot_region_roads(
        ax1, "mohali_82a_amity",
        WC / "WorldData" / "Compiled" / "mohali_82a_amity" / "roads.json",
        (-1050, 1050), (-1050, 1050),
        "A. Sector 82A Road Network & 1,008 m Macro-Tile Portals\n(401 roads, 1,503 segs, 97 macro crossings, 0 duplicates)",
        [-1008, 0, 1008], [-1008, 0, 1008],
    )
    plot_region_roads(
        ax2, "chandigarh_sukhna",
        WC / "WorldData" / "Compiled" / "chandigarh_sukhna" / "roads.json",
        (5600, 9850), (9500, 13750),
        "B. Sukhna Lake Basin Road Network & 1,008 m Macro-Tile Portals\n(799 roads, 4,393 segs, 205 macro crossings, 0 duplicates)",
        [6048, 7056, 8064, 9072], [10080, 11088, 12096, 13104],
    )
    fig.suptitle("Cross-Tile Road Connectivity Graph & Deterministic Midpoint Ownership", fontsize=12.5, fontweight="bold", y=0.98)
    fig.tight_layout(rect=[0, 0, 1, 0.95])
    fig.savefig(VIZ / "04_road_boundary_connections_graph.png", bbox_inches="tight")
    plt.close(fig)


def fig05_building_eligibility():
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(18, 8.6), dpi=160)
    blds = bse["buildings"]

    # Panel A: Urban context & attached/detached party-wall classification
    ctx_col = {
        "amity_campus_exclusion": "#9333ea",
        "jlpl_sector82_industrial_nw": "#475569",
        "active_construction_zone": "#a16207",
        "park_encroachment_or_pavilion": "#15803d",
    }
    for b in blds:
        poly = MplPolygon(b["corrected_polygon_mm"], closed=True)
        disp = b["build_disposition"]
        ctx = b["urban_context_zone"]
        if disp in ("quarantined_pending_alignment_survey", "suppressed_severe_road_conflict"):
            fc = "#dc2626"
        elif ctx in ctx_col:
            fc = ctx_col[ctx]
        else:
            fc = "#0284c7" if b["party_wall_status"] != "detached" else "#22c55e"
        poly.set_facecolor(fc)
        poly.set_edgecolor("#1e293b")
        poly.set_linewidth(0.25)
        ax1.add_patch(poly)

    # Annotate key ground-truth OSM anchors that corrected our earlier assumptions!
    ax1.annotate("OSM way/540614417:\nLabat Asia (JLPL Industrial Sec 82)\n→ C03 NOT residential PG zone!",
                 xy=(-552.8, 856.7), xytext=(-980, 320), fontsize=7.6, fontweight="bold", color="#0f172a",
                 arrowprops=dict(arrowstyle="->", color="#0f172a", lw=1.2),
                 bbox=dict(boxstyle="round,pad=0.25", fc="#e2e8f0", ec="#334155", alpha=0.95))
    ax1.annotate("OSM node/11892007743:\n'Near Marbella Grand IT City 82A'",
                 xy=(477.6, 599.9), xytext=(280, 840), fontsize=7.4, fontweight="bold", color="#9a3412",
                 arrowprops=dict(arrowstyle="->", color="#ea580c", lw=1.2),
                 bbox=dict(boxstyle="round,pad=0.22", fc="#ffedd5", ec="#ea580c", alpha=0.95))
    ax1.annotate("Amity Campus Exclusion\n(r = 230 m, 101 bldgs)", xy=(0, 0), xytext=(-320, -250),
                 fontsize=7.6, fontweight="bold", color="#581c87",
                 arrowprops=dict(arrowstyle="->", color="#9333ea", lw=1.1),
                 bbox=dict(boxstyle="round,pad=0.2", fc="#f3e8ff", ec="#9333ea", alpha=0.92))

    ax1.set_xlim(-1040, 1040); ax1.set_ylim(-1040, 1040); ax1.set_aspect("equal")
    ax1.set_xlabel("Local ENU East X (m)"); ax1.set_ylabel("Local ENU North Y (m)")
    ax1.set_title("A. Urban Context, Land-Use Evidence & Party-Wall Status\n(1,370 Corrected Polygons | Zero PG Allocation Finalized Yet)", fontsize=10, fontweight="bold")
    pA = [
        mpatches.Patch(color="#22c55e", label=f"Candidate Detached ({bse['party_wall_counts_all']['detached']} all)"),
        mpatches.Patch(color="#0284c7", label=f"Candidate Attached Party-Wall ({bse['party_wall_counts_all']['attached_one_side'] + bse['party_wall_counts_all']['attached_both_sides']} all)"),
        mpatches.Patch(color="#475569", label=f"JLPL Industrial NW — Excluded from PG ({bse['urban_context_zone_counts'].get('jlpl_sector82_industrial_nw', 0)})"),
        mpatches.Patch(color="#9333ea", label="Amity Campus Exclusion (101)"),
        mpatches.Patch(color="#a16207", label="OSM Construction Zone"),
        mpatches.Patch(color="#dc2626", label="Quarantined (53) / Suppressed (19)"),
    ]
    ax1.legend(handles=pA, loc="lower right", fontsize=7.2, framealpha=0.93)

    # Panel B: Strict EXACT Non-Stretched Containment Eligibility
    for b in blds:
        poly = MplPolygon(b["corrected_polygon_mm"], closed=True)
        el = set(b["eligible_templates_exact"])
        if not b["build_disposition"].startswith("candidate_build"):
            fc = "#e2e8f0"
        elif "PG_Attached_Row_9x16" in el:
            fc = "#0284c7"
        elif "PG_Detached_8x14" in el:
            fc = "#16a34a"
        elif "PG_Wide_11x17" in el or "PG_Large_Hostel_14x20" in el:
            fc = "#f59e0b"
        elif "Irregular_MultiWing_Modular" in el:
            fc = "#9333ea"
        elif "Small_House_6x10" in el or "Shop_SCO_Compact_5x10" in el:
            fc = "#94a3b8"
        else:
            fc = "#cbd5e1"
        poly.set_facecolor(fc)
        poly.set_edgecolor("#1e293b")
        poly.set_linewidth(0.22)
        ax2.add_patch(poly)

    # Mark the 6 re-audited samples (green circle = exact PASS, red X = approximate claim REJECTED)
    by_id = {b["building_id"]: b for b in blds}
    for s in bse["previous_sample_reaudit"]:
        r = by_id[s["building_id"]]
        cx, cy = r["enu_centroid_m"]
        if s["exact_eligibility_pass"]:
            ax2.scatter([cx], [cy], s=75, color="#15803d", edgecolor="white", lw=1.2, zorder=10)
        else:
            ax2.scatter([cx], [cy], marker="X", s=85, color="#dc2626", edgecolor="white", lw=0.8, zorder=10)

    ax2.set_xlim(-1040, 1040); ax2.set_ylim(-1040, 1040); ax2.set_aspect("equal")
    ax2.set_xlabel("Local ENU East X (m)"); ax2.set_ylabel("Local ENU North Y (m)")
    ax2.set_title("B. Strict Exact-Containment Eligibility (ZERO Stretching)\n(4 of 6 Earlier Approximate Samples Rejected — Marked Red X)", fontsize=10, fontweight="bold")
    ec = bse["exact_containment_eligible_counts"]
    pB = [
        mpatches.Patch(color="#16a34a", label=f"Exact PG_Detached_8x14 Eligible ({ec['PG_Detached_8x14']})"),
        mpatches.Patch(color="#0284c7", label=f"Exact PG_Attached_Row_9x16 Eligible ({ec['PG_Attached_Row_9x16']})"),
        mpatches.Patch(color="#f59e0b", label=f"Exact Wide 11x17 ({ec['PG_Wide_11x17']}) / Large 14x20 ({ec['PG_Large_Hostel_14x20']})"),
        mpatches.Patch(color="#9333ea", label=f"Irregular Multi-Wing Modular ({ec['Irregular_MultiWing_Modular']})"),
        mpatches.Patch(color="#94a3b8", label=f"Small House / Compact SCO Only"),
        plt.Line2D([0], [0], marker="X", color="w", markerfacecolor="#dc2626", markersize=8, label="Rejected Earlier Approx. Sample (4/6)"),
        plt.Line2D([0], [0], marker="o", color="w", markerfacecolor="#15803d", markersize=7, label="Verified Earlier Sample (2/6)"),
    ]
    ax2.legend(handles=pB, loc="lower right", fontsize=7.1, framealpha=0.93)

    fig.suptitle("Sector 82A Corrected Building Spatial Eligibility & Land-Use Evidence Audit", fontsize=12.5, fontweight="bold", y=0.98)
    fig.tight_layout(rect=[0, 0, 1, 0.95])
    fig.savefig(VIZ / "05_sector82a_building_eligibility_and_context.png", bbox_inches="tight")
    plt.close(fig)


def main():
    fig01_lattice_and_coverage()
    print("Generated 01_tricity_macro_tile_lattice_and_coverage.png")
    fig02_corridor_and_landmarks()
    print("Generated 02_amity_sukhna_corridor_and_landmarks.png")
    fig03_terrain_seams()
    print("Generated 03_terrain_elevation_continuity_and_seams.png")
    fig04_road_boundary_connections()
    print("Generated 04_road_boundary_connections_graph.png")
    fig05_building_eligibility()
    print("Generated 05_sector82a_building_eligibility_and_context.png")


if __name__ == "__main__":
    main()
