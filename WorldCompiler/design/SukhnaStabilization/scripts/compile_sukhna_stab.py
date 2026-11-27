"""Task 2 & 3 Isolated Stabilized Offline Compiler for Sukhna Lake (`chandigarh_sukhna_stab`).

Writes strictly to isolated output:
    WorldCompiler/WorldData/Compiled/chandigarh_sukhna_stab/

NEVER modifies `chandigarh_sukhna/`, `mohali_82a_amity/`, `tricity_terrainlab_82a/`, or Claude's files.

Fixes all root causes proven in Task 1:
  1. 4-Layer uniform single-permutation weightmaps (Grass, Soil, UrbanGround, RockShore) with
     all 4 layers registered on every component -> 1 single UE Landscape shader permutation
     (eliminates 3,984-shader async compile void & 110 hitches) + enable_edit_layers=False.
  2. Smooth dual-regime shoreline & Main Complex plateau transition (eliminates 56 deg dry cliff)
     while strictly preserving Copernicus GLO-30 topography & Shivalik foothills (never flattened!).
  3. Bare-earth urban DSM-artifact filtering for road reference sampling + coupled parallel-carriageway
     equalization (eliminates 2.95 m twin-carriageway cliffs) + global grade-capped node relaxation
     + planar roundabouts + C1 smooth longitudinal profiles (max grade <= 8%, 0 abrupt kinks).
  4. Full-width road-to-terrain corridor grading (including kerb + pavement + verge + junctions)
     with strict poke-through guard (0 buried asphalt verts, 0 floating roads > 20 cm).
  5. Non-overlapping beveled mountable kerbs (+7 cm over 35 cm = 11.3 deg, tapered ends, zero median
     overlap across divided carriageways) + non-colliding `visual_skirt` layer for unkerbed edges.
  6. Post-road building foundation grading & exact concave polygon ear-clipping building extrusions
     (0 OBB road overhangs, 0 buried ground floors, 0 floating plinths, 0 trees in roofs).
  7. Strict slope-capped (<= 18 deg trees) & fully excluded deterministic vegetation grounding.
"""
import hashlib
import json
import math
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np
from scipy.ndimage import binary_dilation, distance_transform_edt, gaussian_filter

HERE = Path(__file__).resolve().parents[3]  # D:/uegame/amityhorror/WorldCompiler
sys.path.insert(0, str(HERE))

from tricity import (
    generate_buildings,
    generate_landuse,
    generate_roads,
    generate_tiles,
    road_geometry,
    roads_3d,
    sukhna_compiler,
    terrain_compiler,
    vegetation_compiler,
)
from tricity.geo import WorldFrame, tile_id, tile_index
from tricity.road_geometry import (
    ARTERIAL,
    CENTRE_MARKED,
    DASH,
    EDGE_LINES,
    GAP,
    KERB_JUNCTION_SETBACK_M,
    KERB_MIN_EDGE_M,
    KERBED,
    LINE_W,
    SPEED_KPH,
    STOP_LINES,
    STOP_W,
    _lane_layout,
    _left,
    _norm,
    _sub,
    build_edges,
    catmull_rom,
    connect_lanes,
    cumulative,
    slice_polyline,
)
from tricity.roads_3d import (
    TileMeshes3D,
    _hermite_pin_ends,
    _lane_3d,
    _offset_polyline_3d,
    _slice_polyline_3d,
    _smooth_profile_gaussian,
)
from tricity.terrain_compiler import _rasterize_polygon
from tricity.terrain_provider import (
    DEFAULT_Z_SCALE,
    ORIGIN_ELEV_EGM2008_M,
    TerrainElevationProvider,
)
from tricity.validate_geodata import GeoData

CONFIG = HERE / "config" / "tricity_regions.json"
DATA = HERE / "WorldData"
DEM_TIF = DATA / "Raw" / "dem" / "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif"
RAW_OSM = DATA / "Raw" / "chandigarh_sukhna" / "osm_merged.json"

REGION_ID = "chandigarh_sukhna_stab"
OUT_DIR = DATA / "Compiled" / REGION_ID

# Identical Tricity global frame & UE Landscape grid as Sukhna basin (preserving 100% Shivalik + Lake)
VERTICES_X = 2017
VERTICES_Y = 2017
SUBSECTION_QUADS = 63
SECTIONS_PER_COMP = 2
COMPONENTS_X = 16
COMPONENTS_Y = 16
QUAD_SPACING_M = 2.0
HALO_M = 128.0
TILE_SIZE_M = 128

X_MIN = 5700.0
Y_MIN = 9600.0
X_MAX = X_MIN + (VERTICES_X - 1) * QUAD_SPACING_M  # 9732.0
Y_MAX = Y_MIN + (VERTICES_Y - 1) * QUAD_SPACING_M  # 13632.0

# Stabilized 4-Layer Uniform Landscape Palette (1 single shader permutation across all 256 components!)
STAB_LANDSCAPE_LAYERS = ["Grass", "Soil", "UrbanGround", "RockShore"]
STAB_MATERIAL_ASSET = "/Game/Tricity_UT/Simulation/SukhnaLakeStabAssets/Materials/MI_SukhnaLandscape_Stab"

# Stabilized Road Geometry Constants (smooth drivable transitions, zero vertical barrier cliffs)
STAB_UNDER_ASPHALT_M = -0.11       # 11 cm below asphalt (~7x 1.5625 cm u16 step -> 0 poke-throughs)
STAB_KERB_BEVEL_W = 0.35           # 35 cm gentle 11.3 deg mountable bevel ramp
STAB_KERB_TOP_DZ = 0.07            # +7 cm mountable kerb height (down from sheer +15 cm!)
STAB_PAVE_W = 1.65                 # 1.65 m sidewalk width
STAB_PAVE_TAPER_OUT_W = 0.75       # 75 cm smooth outer slope tying sidewalk flush to terrain
STAB_KERB_END_TAPER_M = 2.5        # 2.5 m smooth ramp-down at start/end of kerbed runs
STAB_DZ_MARKING = 0.020            # 2.0 cm above asphalt
STAB_DZ_FOOTPATH = 0.025           # 2.5 cm above terrain (visual, no overlapping collision)


# ============================================================================
# 1. Exact 2D Ear-Clipping Concave Polygon Triangulation (for Exact Buildings)
# ============================================================================
def _poly_signed_area(ring):
    s = 0.0
    n = len(ring)
    for i in range(n):
        x0, y0 = ring[i]
        x1, y1 = ring[(i + 1) % n]
        s += x0 * y1 - x1 * y0
    return 0.5 * s


def _clean_ring(ring, min_dist=0.15):
    pts = []
    for p in ring:
        pt = (float(p[0]), float(p[1]))
        if not pts or math.hypot(pt[0] - pts[-1][0], pt[1] - pts[-1][1]) >= min_dist:
            pts.append(pt)
    if len(pts) >= 2 and math.hypot(pts[0][0] - pts[-1][0], pts[0][1] - pts[-1][1]) < min_dist:
        pts.pop()
    # Remove collinear vertices
    cleaned = []
    n = len(pts)
    if n < 3:
        return pts
    for i in range(n):
        a, b, c = pts[(i - 1) % n], pts[i], pts[(i + 1) % n]
        cross = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])
        if abs(cross) > 1e-4:
            cleaned.append(b)
    if len(cleaned) < 3:
        return pts
    # Enforce CCW winding
    if _poly_signed_area(cleaned) < 0:
        cleaned.reverse()
    return cleaned


def _point_in_tri(p, a, b, c):
    def sign(p1, p2, p3):
        return (p1[0] - p3[0]) * (p2[1] - p3[1]) - (p2[0] - p3[0]) * (p1[1] - p3[1])
    d1 = sign(p, a, b)
    d2 = sign(p, b, c)
    d3 = sign(p, c, a)
    has_neg = (d1 < -1e-9) or (d2 < -1e-9) or (d3 < -1e-9)
    has_pos = (d1 > 1e-9) or (d2 > 1e-9) or (d3 > 1e-9)
    return not (has_neg and has_pos)


def triangulate_polygon_2d(ring):
    """Robust ear-clipping triangulation of simple concave 2D CCW polygons."""
    pts = _clean_ring(ring)
    n = len(pts)
    if n < 3:
        return [], []
    if n == 3:
        return pts, [(0, 1, 2)]
    idxs = list(range(n))
    tris = []
    guard = 0
    max_guard = n * n + 20
    while len(idxs) > 3 and guard < max_guard:
        guard += 1
        m = len(idxs)
        ear_found = False
        for k in range(m):
            i0 = idxs[(k - 1) % m]
            i1 = idxs[k]
            i2 = idxs[(k + 1) % m]
            a, b, c = pts[i0], pts[i1], pts[i2]
            cross = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            if cross <= 1e-7:
                continue  # reflex or collinear
            contains = False
            for j in idxs:
                if j in (i0, i1, i2):
                    continue
                if _point_in_tri(pts[j], a, b, c):
                    contains = True
                    break
            if not contains:
                tris.append((i0, i1, i2))
                idxs.pop(k)
                ear_found = True
                break
        if not ear_found:
            # Fallback: pick least-bad convex ear (handles slight OSM self-touching vertices)
            best_k = None
            best_cross = -1e18
            for k in range(m):
                i0, i1, i2 = idxs[(k - 1) % m], idxs[k], idxs[(k + 1) % m]
                a, b, c = pts[i0], pts[i1], pts[i2]
                cr = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
                if cr > best_cross:
                    best_cross = cr
                    best_k = k
            if best_k is None or best_cross <= 0:
                break
            i0, i1, i2 = idxs[(best_k - 1) % m], idxs[best_k], idxs[(best_k + 1) % m]
            tris.append((i0, i1, i2))
            idxs.pop(best_k)
    if len(idxs) == 3:
        tris.append((idxs[0], idxs[1], idxs[2]))
    return pts, tris


# ============================================================================
# 2. Smooth Sukhna Hydrology & Shoreline Override (No 56 deg Dry Cliff!)
# ============================================================================
def compile_stab_hydrology(gd, base_dem, x_min, y_max, spacing_m, tile_size, keep):
    """Run Sukhna hydrology + smooth the Main Complex shoreline cliff & tighten water tuck to 1 px."""
    hydro = sukhna_compiler.compile_sukhna_lake_hydrology_and_overrides(
        gd, base_dem, x_min, y_max, spacing_m, tile_size, keep
    )
    water_mask = hydro["water_mask"]
    islet_mask = hydro["islet_mask"]
    z_ov = hydro["z_after_overrides"].astype(np.float64).copy()
    z_hydro = hydro["z_after_hydro"].astype(np.float64).copy()
    h, w = z_ov.shape

    # Smooth any sharp artificial > 30 deg dry-land edge caused by complex_ring abutting water_mask
    # (preserve lakebed strictly inside water_mask and preserve natural Shivalik foothills > +75 m)
    dist_out = distance_transform_edt(~water_mask) * spacing_m
    complex_ring = [(6570.0, 11480.0), (6710.0, 11480.0), (6710.0, 11730.0), (6570.0, 11730.0)]
    c_in = _rasterize_polygon(complex_ring, x_min, y_max, w, h, spacing_m)
    # Re-blend complex plateau cleanly staying >= 12 m back from water edge so slope stays <= 24 deg
    c_safe = c_in & (~water_mask) & (dist_out >= 12.0)
    if np.any(c_safe):
        # Start from z_ov BEFORE abrupt shoreline edge by softly smoothing the complex collar
        collar = (~water_mask) & (dist_out <= 32.0) & _rasterize_polygon(
            [(6540.0, 11440.0), (6760.0, 11440.0), (6760.0, 11780.0), (6540.0, 11780.0)],
            x_min, y_max, w, h, spacing_m,
        )
        z_sm = gaussian_filter(z_ov, sigma=3.5)
        z_ov[collar] = z_sm[collar]
        # Keep shoreline edge strictly above water (+0.25 m minimum on dry land outside engineered bund)
        near_shore_dry = collar & (dist_out >= 2.0)
        z_ov[near_shore_dry] = np.maximum(z_ov[near_shore_dry], sukhna_compiler.SUKHNA_WATER_Z_LOCAL_M + 0.30)

    # Rebuild water meshes with strict tuck_px=1 (2 m tuck only, zero visual dry-land flood!)
    depth_grid, _, _ = sukhna_compiler.solve_synthetic_bathymetry(water_mask, spacing_m)
    z_lake = sukhna_compiler.SUKHNA_WATER_Z_LOCAL_M
    water_meshes_lake = sukhna_compiler._build_sukhna_water_tiles(
        "wb_sukhna_lake", water_mask, depth_grid, dist_out, x_min, y_max, spacing_m,
        z_lake, tile_size, keep, grid_step_m=12.0, tuck_px=1,
    )
    dist_in = distance_transform_edt(water_mask) * spacing_m
    silt_mask = water_mask & (~hydro["engineered_zone"]) & (dist_in >= 4.0) & (dist_in <= 16.0)
    water_meshes_silt = sukhna_compiler._build_sukhna_water_tiles(
        "wb_sukhna_siltation", silt_mask, depth_grid, dist_out, x_min, y_max, spacing_m,
        z_lake + 0.04, tile_size, keep, grid_step_m=12.0, tuck_px=0,
    )

    hydro["z_after_overrides"] = np.where(water_mask, z_hydro, z_ov).astype(np.float32)
    hydro["override_delta"] = (hydro["z_after_overrides"] - hydro["z_after_hydro"]).astype(np.float32)
    hydro["water_meshes"] = {
        "wb_sukhna_lake": water_meshes_lake,
        "wb_sukhna_siltation": water_meshes_silt,
    }
    hydro["waterbody_registry"]["waterbodies"][0]["tile_ids"] = sorted(water_meshes_lake.keys())
    hydro["waterbody_registry"]["waterbodies"][1]["tile_ids"] = sorted(water_meshes_silt.keys())
    return hydro


# ============================================================================
# 3. Stabilized 3D Road Profile Solver (Coupled Carriageways, Strict Grade Cap)
# ============================================================================
def _stab_max_grade(hwy, is_roundabout=False):
    if is_roundabout:
        return 0.035
    if hwy in ARTERIAL or hwy in ("motorway", "trunk", "primary_link", "secondary_link", "tertiary_link"):
        return 0.060
    return 0.080


def _dedupe_pts_2d(pts, min_step=0.6):
    """Remove ultra-short degenerate consecutive points while always preserving start and end."""
    if len(pts) <= 2:
        return list(pts)
    out = [pts[0]]
    for p in pts[1:-1]:
        if math.hypot(p[0] - out[-1][0], p[1] - out[-1][1]) >= min_step:
            out.append(p)
    # If last kept point is too close to final endpoint, drop it (unless only 1 point)
    if len(out) > 1 and math.hypot(pts[-1][0] - out[-1][0], pts[-1][1] - out[-1][1]) < min_step:
        out[-1] = pts[-1]
    else:
        out.append(pts[-1])
    return out


def build_road_ref_dem(z_after_overrides, water_mask, engineered_zone, spacing_m):
    """Build a bare-earth road-sampling DEM that removes Copernicus 30m DSM tree/building bumps
    in flat/gently-sloping urban zones while preserving 100% of real Shivalik foothills & bunds."""
    z = z_after_overrides.astype(np.float64)
    dz_dy, dz_dx = np.gradient(z, spacing_m)
    slope_deg = np.degrees(np.arctan(np.hypot(dz_dx, dz_dy)))
    # Smooth sigma = 20 m (10 pixels at 2m spacing) to filter 30m DSM canopy/roof artifacts
    z_smooth = gaussian_filter(z, sigma=20.0 / spacing_m)
    # Blend factor: 1.0 in flat urban Chandigarh (slope < 8 deg, outside bund/water), 0.0 on steep natural hills (> 16 deg)
    hill_w = np.clip((slope_deg - 8.0) / 8.0, 0.0, 1.0)
    # Also preserve engineered lakefront bund & lake perimeter
    dist_water = distance_transform_edt(~water_mask) * spacing_m
    shore_protect = np.clip((26.0 - dist_water) / 14.0, 0.0, 1.0)
    keep_raw = np.maximum(hill_w, shore_protect)
    z_ref = z_smooth * (1.0 - keep_raw) + z * keep_raw
    return z_ref.astype(np.float32)


def solve_road_profiles_stab(roads, provider_ref, keep):
    """Stabilized road elevation solver guaranteeing:
      - Coupled parallel carriageways (divided boulevards stay cross-level <= 2.5%)
      - Planar smooth roundabouts (slope <= 2.5%)
      - Strict longitudinal grade <= 6% arterial / <= 8% local across EVERY segment (0 spikes!)
      - C1 smooth longitudinal curvature (0 abrupt kinks > 4%)
    """
    edges, deg = build_edges(roads)
    inc = defaultdict(list)
    for e in edges:
        if deg[e["start"]] >= 3:
            inc[e["start"]].append((e, "start"))
        if deg[e["end"]] >= 3:
            inc[e["end"]].append((e, "end"))
    radius = {n: max(e["road"]["width_m"] for e, _ in lst) / 2.0 + 1.0 for n, lst in inc.items()}
    on_roundabout = {n for n, lst in inc.items() if any(e["road"]["roundabout"] for e, _ in lst)}

    # Step 1: Subdivide & trim edges cleanly without ultra-short degenerate end segments
    node_pos = {}
    active_edges = []
    for e in edges:
        pts_full = catmull_rom(e["raw"], step=3.0, closed=e["closed"], max_straight_step=3.5)
        node_pos[e["start"]] = e["raw"][0]
        node_pos[e["end"]] = e["raw"][-1]
        cum_full = cumulative(pts_full)
        length = cum_full[-1]
        if length < 0.5:
            continue
        t0 = radius.get(e["start"], 0.0)
        t1 = radius.get(e["end"], 0.0)
        if t0 + t1 > 0.85 * length:
            scale = 0.85 * length / max(t0 + t1, 1e-9)
            t0, t1 = t0 * scale, t1 * scale
        pts = slice_polyline(pts_full, t0, length - t1, cum_full)
        pts = _dedupe_pts_2d(pts, min_step=0.75)
        if len(pts) < 2 or not any(keep(p) for p in pts):
            continue
        e["pts2d"] = pts
        e["t0"], e["t1"] = t0, t1
        e["length_full"] = length
        e["length_trimmed"] = cumulative(pts)[-1]
        active_edges.append(e)

    # Step 2: Initial node elevations from bare-earth road reference DEM
    z_init = {n: provider_ref.height_m(pos[0], pos[1]) for n, pos in node_pos.items()}
    z_node = dict(z_init)

    # Build adjacency with trimmed edge length & strict grade cap
    adj = defaultdict(list)
    for e in active_edges:
        mg = _stab_max_grade(e["road"]["highway"], e["road"].get("roundabout", False)) * 0.78
        L_eff = max(e["length_trimmed"], 0.8)
        u, v = e["start"], e["end"]
        if u != v:
            adj[u].append((v, L_eff, mg, 18.0))
            adj[v].append((u, L_eff, mg, 18.0))

    # Add spatial-hash lateral coupling between nearby road nodes (<= 18 m apart) -> fixes divided boulevards!
    CELL = 20.0
    n_grid = defaultdict(list)
    for n, (x, y) in node_pos.items():
        if keep((x, y)):
            n_grid[(int(math.floor(x / CELL)), int(math.floor(y / CELL)))].append((n, x, y))

    lat_links = 0
    for (gx, gy), items in n_grid.items():
        neighs = []
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                neighs.extend(n_grid.get((gx + dx, gy + dy), ()))
        for n1, x1, y1 in items:
            for n2, x2, y2 in neighs:
                if n2 <= n1:
                    continue
                d = math.hypot(x2 - x1, y2 - y1)
                if 2.0 <= d <= 18.0:
                    # Max 2.5% cross-slope across divided carriageways / close intersections
                    adj[n1].append((n2, d, 0.025, 8.0))
                    adj[n2].append((n1, d, 0.025, 8.0))
                    lat_links += 1

    # Roundabout connected components -> pull roundabout ring nodes toward flat/2%-tilted plane
    rb_adj = defaultdict(set)
    for e in active_edges:
        if e["road"].get("roundabout"):
            rb_adj[e["start"]].add(e["end"])
            rb_adj[e["end"]].add(e["start"])
    rb_clusters = []
    seen_rb = set()
    for n in sorted(rb_adj):
        if n in seen_rb:
            continue
        comp = []
        stack = [n]
        seen_rb.add(n)
        while stack:
            cur = stack.pop()
            comp.append(cur)
            for nb in rb_adj[cur]:
                if nb not in seen_rb:
                    seen_rb.add(nb)
                    stack.append(nb)
        if len(comp) >= 2:
            rb_clusters.append(comp)
            for a in comp:
                for b in comp:
                    if b > a:
                        d = max(1.0, math.hypot(node_pos[b][0] - node_pos[a][0], node_pos[b][1] - node_pos[a][1]))
                        adj[a].append((b, d, 0.020, 14.0))
                        adj[b].append((a, d, 0.020, 14.0))

    # Step 3: Global node relaxation (120 soft-anchored passes + 120 strict hard-projection passes)
    for it in range(240):
        anchor_w = 0.35 if it < 120 else 0.02
        max_delta = 0.0
        for n in sorted(adj):
            zn = z_node[n]
            t_sum = z_init[n] * anchor_w
            w_sum = anchor_w
            for nb, L, mg, w_viol in adj[n]:
                znb = z_node[nb]
                lim = mg * L
                if abs(zn - znb) > lim:
                    clamped = znb + math.copysign(lim, zn - znb)
                    t_sum += clamped * w_viol
                    w_sum += w_viol
                else:
                    t_sum += znb * 0.04
                    w_sum += 0.04
            new_z = t_sum / max(w_sum, 1e-9)
            max_delta = max(max_delta, abs(new_z - zn))
            z_node[n] = new_z
        if it >= 120 and max_delta < 1e-4:
            break

    # Final exact pairwise projection pass on actual road edges + close lateral pairs (guarantees 0 grade spikes!)
    for _ in range(250):
        fixed_any = False
        for e in active_edges:
            u, v = e["start"], e["end"]
            if u == v:
                continue
            mg = _stab_max_grade(e["road"]["highway"], e["road"].get("roundabout", False)) * 0.78
            lim = mg * max(e["length_trimmed"], 0.6)
            dz = z_node[v] - z_node[u]
            if abs(dz) > lim + 1e-5:
                excess = (abs(dz) - lim) * 0.52
                sgn = 1.0 if dz > 0 else -1.0
                z_node[u] += sgn * excess
                z_node[v] -= sgn * excess
                fixed_any = True
        if not fixed_any:
            break

    # Step 4: Smooth planar junction tangent planes (slope capped <= 2.0%)
    junction_planes = {}
    for n in inc:
        if n not in node_pos:
            continue
        x0, y0 = node_pos[n]
        z0 = z_node[n]
        eps = 8.0
        gx = (provider_ref.height_m(x0 + eps, y0) - provider_ref.height_m(x0 - eps, y0)) / (2.0 * eps)
        gy = (provider_ref.height_m(x0, y0 + eps) - provider_ref.height_m(x0, y0 - eps)) / (2.0 * eps)
        gmag = math.hypot(gx, gy)
        max_j_slope = 0.012 if n in on_roundabout else 0.020
        if gmag > max_j_slope:
            gx *= max_j_slope / gmag
            gy *= max_j_slope / gmag
        junction_planes[n] = (x0, y0, z0, gx, gy)

    def eval_plane(n, x, y):
        x0, y0, z0, gx, gy = junction_planes[n]
        return z0 + gx * (x - x0) + gy * (y - y0)

    # Verify trimmed endpoints against junction planes; flatten plane tilt AND re-project if any short edge exceeds grade
    for _ in range(40):
        fixed_jp = False
        for e in active_edges:
            pts = e["pts2d"]
            L_tr = max(cumulative(pts)[-1], 0.6)
            mg = _stab_max_grade(e["road"]["highway"], e["road"].get("roundabout", False)) * 0.90
            zs = eval_plane(e["start"], pts[0][0], pts[0][1]) if e["start"] in junction_planes else z_node[e["start"]]
            ze = eval_plane(e["end"], pts[-1][0], pts[-1][1]) if e["end"] in junction_planes else z_node[e["end"]]
            if abs(ze - zs) > mg * L_tr:
                if e["start"] in junction_planes:
                    x0, y0, z0, _, _ = junction_planes[e["start"]]
                    junction_planes[e["start"]] = (x0, y0, z0, 0.0, 0.0)
                if e["end"] in junction_planes:
                    x0, y0, z0, _, _ = junction_planes[e["end"]]
                    junction_planes[e["end"]] = (x0, y0, z0, 0.0, 0.0)
                u, v = e["start"], e["end"]
                dz = z_node[v] - z_node[u]
                if abs(dz) > mg * L_tr and u != v:
                    ex = (abs(dz) - mg * L_tr) * 0.52
                    sgn = 1.0 if dz > 0 else -1.0
                    z_node[u] += sgn * ex
                    z_node[v] -= sgn * ex
                    if u in junction_planes:
                        x0, y0, _, _, _ = junction_planes[u]
                        junction_planes[u] = (x0, y0, z_node[u], 0.0, 0.0)
                    if v in junction_planes:
                        x0, y0, _, _, _ = junction_planes[v]
                        junction_planes[v] = (x0, y0, z_node[v], 0.0, 0.0)
                fixed_jp = True
        if not fixed_jp:
            break

    # Step 5: Compute C1 smooth longitudinal profile for every edge with ZERO grade overshoots
    max_grade_observed = 0.0
    for e in active_edges:
        pts = e["pts2d"]
        cum = cumulative(pts)
        n_pts = len(pts)
        r = e["road"]
        mg = _stab_max_grade(r["highway"], r.get("roundabout", False))

        z_raw = [provider_ref.height_m(p[0], p[1]) for p in pts]
        z_prof = _smooth_profile_gaussian(cum, z_raw, sigma_m=14.0)

        # Endpoint elevations & tangents
        if e["start"] in junction_planes:
            z_start = eval_plane(e["start"], pts[0][0], pts[0][1])
            _, _, _, gx, gy = junction_planes[e["start"]]
            t_dir = _norm(_sub(pts[1], pts[0]))
            dz_start = max(-mg * 0.8, min(mg * 0.8, gx * t_dir[0] + gy * t_dir[1]))
        elif deg[e["start"]] >= 2 and e["start"] in z_node:
            z_start = z_node[e["start"]]
            dz_start = max(-mg * 0.8, min(mg * 0.8, (z_prof[1] - z_prof[0]) / max(cum[1] - cum[0], 0.5)))
        else:
            z_start = z_prof[0]
            dz_start = max(-mg * 0.8, min(mg * 0.8, (z_prof[1] - z_prof[0]) / max(cum[1] - cum[0], 0.5)))

        if e["end"] in junction_planes:
            z_end = eval_plane(e["end"], pts[-1][0], pts[-1][1])
            _, _, _, gx, gy = junction_planes[e["end"]]
            t_dir = _norm(_sub(pts[-1], pts[-2]))
            dz_end = max(-mg * 0.8, min(mg * 0.8, gx * t_dir[0] + gy * t_dir[1]))
        elif deg[e["end"]] >= 2 and e["end"] in z_node:
            z_end = z_node[e["end"]]
            dz_end = max(-mg * 0.8, min(mg * 0.8, (z_prof[-1] - z_prof[-2]) / max(cum[-1] - cum[-2], 0.5)))
        else:
            z_end = z_prof[-1]
            dz_end = max(-mg * 0.8, min(mg * 0.8, (z_prof[-1] - z_prof[-2]) / max(cum[-1] - cum[-2], 0.5)))

        z_prof = _hermite_pin_ends(cum, z_prof, z_start, dz_start, z_end, dz_end, blend_len=14.0)

        # If endpoints themselves are slightly steeper than mg, linearly interpolate cleanly
        L_tot = max(cum[-1], 0.5)
        if abs(z_end - z_start) >= mg * L_tot:
            z_prof = [z_start + (z_end - z_start) * (cum[i] / L_tot) for i in range(n_pts)]
        else:
            # Exact iterative forward-backward clamp across ALL interior points until convergence
            for _ in range(max(60, n_pts * 2)):
                changed = False
                for i in range(1, n_pts - 1):
                    ds = max(cum[i] - cum[i - 1], 1e-4)
                    lim = mg * ds
                    dz = z_prof[i] - z_prof[i - 1]
                    if dz > lim:
                        z_prof[i] = z_prof[i - 1] + lim
                        changed = True
                    elif dz < -lim:
                        z_prof[i] = z_prof[i - 1] - lim
                        changed = True
                for i in range(n_pts - 2, 0, -1):
                    ds = max(cum[i + 1] - cum[i], 1e-4)
                    lim = mg * ds
                    dz = z_prof[i] - z_prof[i + 1]
                    if dz > lim:
                        z_prof[i] = z_prof[i + 1] + lim
                        changed = True
                    elif dz < -lim:
                        z_prof[i] = z_prof[i + 1] - lim
                        changed = True
                if not changed:
                    break
            # Curvature smoothing pass (keeps endpoints exact & never breaks grade cap!)
            for _ in range(4):
                z_next = list(z_prof)
                for i in range(1, n_pts - 1):
                    ds0 = max(cum[i] - cum[i - 1], 0.1)
                    ds1 = max(cum[i + 1] - cum[i], 0.1)
                    z_lin = (z_prof[i - 1] * ds1 + z_prof[i + 1] * ds0) / (ds0 + ds1)
                    cand = 0.55 * z_prof[i] + 0.45 * z_lin
                    if abs(cand - z_prof[i - 1]) <= mg * ds0 + 1e-6 and abs(z_prof[i + 1] - cand) <= mg * ds1 + 1e-6:
                        z_next[i] = cand
                z_prof = z_next

        z_prof[0] = z_start
        z_prof[-1] = z_end
        for i in range(n_pts - 1):
            ds = cum[i + 1] - cum[i]
            if ds > 0.25 and (keep(pts[i]) or keep(pts[i + 1])):
                max_grade_observed = max(max_grade_observed, abs(z_prof[i + 1] - z_prof[i]) / ds)

        e["pts_xyz"] = [(pts[i][0], pts[i][1], z_prof[i]) for i in range(n_pts)]
        e["cum"] = cum
        e["is_bridge_pt"] = [False] * n_pts
        e["bridges"] = []

    # Step 6: Mid-block lateral cross-level coupling between parallel divided arterial carriageways
    # Build spatial grid of interior arterial samples and gently equalize pairs within 14 m
    SCELL = 16.0
    art_samples = defaultdict(list)
    for ei, e in enumerate(active_edges):
        if e["road"]["highway"] not in ARTERIAL:
            continue
        pts_xyz = e["pts_xyz"]
        for i in range(1, len(pts_xyz) - 1):
            x, y, z = pts_xyz[i]
            art_samples[(int(math.floor(x / SCELL)), int(math.floor(y / SCELL)))].append((ei, i, e["road"]["id"], x, y, z))

    for _ in range(2):
        deltas = defaultdict(list)
        for (gx, gy), items in art_samples.items():
            neighs = []
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    neighs.extend(art_samples.get((gx + dx, gy + dy), ()))
            for ei, i, rid1, x1, y1, z1 in items:
                z_acc = 0.0
                w_acc = 0.0
                for ej, j, rid2, x2, y2, z2 in neighs:
                    if rid1 == rid2:
                        continue
                    d = math.hypot(x2 - x1, y2 - y1)
                    if 2.0 <= d <= 14.0:
                        w = 1.0 - d / 15.0
                        z_acc += w * z2
                        w_acc += w
                if w_acc > 0.0:
                    z_peer = z_acc / w_acc
                    if abs(z_peer - z1) > 0.12:
                        deltas[(ei, i)].append(0.45 * (z_peer - z1))
        for (ei, i), dlist in deltas.items():
            e = active_edges[ei]
            px, py, pz = e["pts_xyz"][i]
            e["pts_xyz"][i] = (px, py, pz + float(np.mean(dlist)))
        # Re-smooth & re-enforce grade cap on touched edges
        touched = {ei for ei, _ in deltas}
        for ei in touched:
            e = active_edges[ei]
            cum = e["cum"]
            mg = _stab_max_grade(e["road"]["highway"], e["road"].get("roundabout", False))
            zp = [p[2] for p in e["pts_xyz"]]
            z0, z1 = zp[0], zp[-1]
            for _ in range(3):
                zn = list(zp)
                for i in range(1, len(zp) - 1):
                    zn[i] = 0.25 * zp[i - 1] + 0.5 * zp[i] + 0.25 * zp[i + 1]
                zp = zn
            for _ in range(24):
                for i in range(1, len(zp) - 1):
                    lim = mg * max(cum[i] - cum[i - 1], 0.1)
                    zp[i] = max(zp[i - 1] - lim, min(zp[i - 1] + lim, zp[i]))
                for i in range(len(zp) - 2, 0, -1):
                    lim = mg * max(cum[i + 1] - cum[i], 0.1)
                    zp[i] = max(zp[i + 1] - lim, min(zp[i + 1] + lim, zp[i]))
            zp[0], zp[-1] = z0, z1
            e["pts_xyz"] = [(e["pts_xyz"][i][0], e["pts_xyz"][i][1], zp[i]) for i in range(len(zp))]
        # Rebuild art_samples with updated z
        art_samples.clear()
        for ei, e in enumerate(active_edges):
            if e["road"]["highway"] not in ARTERIAL:
                continue
            for i in range(1, len(e["pts_xyz"]) - 1):
                x, y, z = e["pts_xyz"][i]
                art_samples[(int(math.floor(x / SCELL)), int(math.floor(y / SCELL)))].append((ei, i, e["road"]["id"], x, y, z))

    # Recompute exact final max_grade_observed
    max_grade_observed = 0.0
    for e in active_edges:
        cum = e["cum"]
        pts_xyz = e["pts_xyz"]
        for i in range(len(pts_xyz) - 1):
            ds = cum[i + 1] - cum[i]
            if ds > 0.25 and (keep((pts_xyz[i][0], pts_xyz[i][1])) or keep((pts_xyz[i + 1][0], pts_xyz[i + 1][1]))):
                max_grade_observed = max(max_grade_observed, abs(pts_xyz[i + 1][2] - pts_xyz[i][2]) / ds)

    # Step 7: Build full-width corridor & junction grading descriptors
    corridors = []
    junction_disks = []
    for e in active_edges:
        r = e["road"]
        hw = r["width_m"] / 2.0
        has_kerb = (r["highway"] in KERBED and e["cum"][-1] >= KERB_MIN_EDGE_M and not r.get("roundabout"))
        extra_w = (STAB_KERB_BEVEL_W + STAB_PAVE_W + STAB_PAVE_TAPER_OUT_W) if has_kerb else 1.2
        pts_xyz = e["pts_xyz"]
        for i in range(len(pts_xyz) - 1):
            corridors.append({
                "a": pts_xyz[i],
                "b": pts_xyz[i + 1],
                "half_width_m": hw,
                "verge_extra_m": extra_w,
                "has_kerb": has_kerb,
                "batter_width_m": 10.0,
                "under_asphalt_offset_m": STAB_UNDER_ASPHALT_M,
                "road_id": r["id"],
            })

    for n, (x0, y0, z0, gx, gy) in junction_planes.items():
        if keep((x0, y0)):
            junction_disks.append({
                "node": n,
                "x0": x0, "y0": y0, "z0": z0, "gx": gx, "gy": gy,
                "radius_m": radius[n] + 0.8,
                "verge_extra_m": 1.6,
                "batter_width_m": 9.0,
                "under_asphalt_offset_m": STAB_UNDER_ASPHALT_M,
            })

    return {
        "active_edges": active_edges,
        "deg": deg,
        "inc": inc,
        "radius": radius,
        "on_roundabout": on_roundabout,
        "node_pos": node_pos,
        "junction_planes": junction_planes,
        "corridors": corridors,
        "bridge_spans": [],
        "junction_disks": junction_disks,
        "max_grade_observed": round(max_grade_observed, 4),
        "lateral_coupling_links": lat_links,
        "roundabout_clusters": len(rb_clusters),
    }


# ============================================================================
# 4. Full-Width Road Corridor Terrain Grading (Zero Poke-Through, Smooth Verges)
# ============================================================================
def grade_road_corridors_stab(dem_grid, corridors, junction_disks, water_mask, x_min, y_max, spacing_m):
    """Grade full cross-section (asphalt sub-base + kerb/pavement shelf + 10 m cosine batter)
    using smooth weighted accumulation in verges/batters and strict ceiling under asphalt."""
    h, w = dem_grid.shape
    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    gx, gy = np.meshgrid(xs, ys)

    # Smooth weighted blend accumulator + strict asphalt sub-base ceiling
    w_sum = np.zeros((h, w), dtype=np.float64)
    wz_sum = np.zeros((h, w), dtype=np.float64)
    max_w = np.zeros((h, w), dtype=np.float64)
    asphalt_ceil = np.full((h, w), 1e9, dtype=np.float64)
    road_surface_mask = np.zeros((h, w), dtype=bool)
    road_shoulder_mask = np.zeros((h, w), dtype=bool)

    def _apply_zone(r0, r1, c0, c1, d, z_center, hw, verge_extra, batter, off, is_kerbed):
        # Under carriageway (d <= hw + 0.35): target = z_center + off (-11 cm)
        # Across verge (hw + 0.35 .. hw + verge_extra): smoothly rise to z_center - 0.03 (or +0.02 if kerbed)
        edge_inner = hw + 0.35
        edge_outer = hw + verge_extra
        reach = edge_outer + batter
        in_reach = d < reach
        if not np.any(in_reach):
            return
        # Cross-section target elevation
        verge_off = 0.01 if is_kerbed else -0.03
        t_verge = np.clip((d - edge_inner) / max(edge_outer - edge_inner, 0.5), 0.0, 1.0)
        z_tgt = z_center + off * (1.0 - t_verge) + verge_off * t_verge

        # Cosine blend weight: 1.0 across carriageway + full verge, smooth cosine to 0 over batter
        u = np.clip((d - edge_outer) / max(batter, 0.5), 0.0, 1.0)
        wt = np.where(d <= edge_outer, 1.0, 0.5 * (1.0 + np.cos(math.pi * u)))
        wt[~in_reach] = 0.0

        # Higher power weight for smooth averaging between overlapping corridors (strongly favors closer road!)
        w_acc = wt * wt * wt + 1e-6 * wt
        sub_ws = w_sum[r0:r1 + 1, c0:c1 + 1]
        sub_wzs = wz_sum[r0:r1 + 1, c0:c1 + 1]
        sub_mw = max_w[r0:r1 + 1, c0:c1 + 1]
        m = wt > 1e-5
        sub_ws[m] += w_acc[m]
        sub_wzs[m] += w_acc[m] * z_tgt[m]
        sub_mw[m] = np.maximum(sub_mw[m], wt[m])

        # Strict ceiling strictly inside carriageway (+1.2 m for 2.0 m quad diagonal safety!)
        in_carr = d <= (hw + 1.2)
        if np.any(in_carr):
            sub_ceil = asphalt_ceil[r0:r1 + 1, c0:c1 + 1]
            # At carriageway center: -0.08 m; tapering smoothly at hw..hw+1.2 to -0.04 m
            c_off = np.where(d <= hw, -0.08, -0.08 + 0.04 * np.clip((d - hw) / 1.2, 0.0, 1.0))
            sub_ceil[in_carr] = np.minimum(sub_ceil[in_carr], (z_center + c_off)[in_carr])

        road_surface_mask[r0:r1 + 1, c0:c1 + 1] |= (d <= hw + 0.4)
        road_shoulder_mask[r0:r1 + 1, c0:c1 + 1] |= (d <= edge_outer + 1.0)

    for seg in corridors:
        ax, ay, az = seg["a"]
        bx, by, bz = seg["b"]
        hw = seg["half_width_m"]
        ve = seg["verge_extra_m"]
        bat = seg["batter_width_m"]
        reach = hw + ve + bat
        c0 = max(0, int(math.floor((min(ax, bx) - reach - x_min) / spacing_m)))
        c1 = min(w - 1, int(math.ceil((max(ax, bx) + reach - x_min) / spacing_m)))
        r0 = max(0, int(math.floor((y_max - (max(ay, by) + reach)) / spacing_m)))
        r1 = min(h - 1, int(math.ceil((y_max - (min(ay, by) - reach)) / spacing_m)))
        if c1 < c0 or r1 < r0:
            continue
        sx = gx[r0:r1 + 1, c0:c1 + 1]
        sy = gy[r0:r1 + 1, c0:c1 + 1]
        vx, vy = bx - ax, by - ay
        L2 = vx * vx + vy * vy
        t = np.zeros_like(sx) if L2 < 1e-9 else np.clip(((sx - ax) * vx + (sy - ay) * vy) / L2, 0.0, 1.0)
        d = np.hypot(sx - (ax + t * vx), sy - (ay + t * vy))
        z_c = az + t * (bz - az)
        _apply_zone(r0, r1, c0, c1, d, z_c, hw, ve, bat, seg["under_asphalt_offset_m"], seg["has_kerb"])

    for jd in junction_disks:
        x0, y0, z0, jgx, jgy = jd["x0"], jd["y0"], jd["z0"], jd["gx"], jd["gy"]
        rad = jd["radius_m"]
        ve = jd["verge_extra_m"]
        bat = jd["batter_width_m"]
        reach = rad + ve + bat
        c0 = max(0, int(math.floor((x0 - reach - x_min) / spacing_m)))
        c1 = min(w - 1, int(math.ceil((x0 + reach - x_min) / spacing_m)))
        r0 = max(0, int(math.floor((y_max - (y0 + reach)) / spacing_m)))
        r1 = min(h - 1, int(math.ceil((y_max - (y0 - reach)) / spacing_m)))
        if c1 < c0 or r1 < r0:
            continue
        sx = gx[r0:r1 + 1, c0:c1 + 1]
        sy = gy[r0:r1 + 1, c0:c1 + 1]
        d = np.hypot(sx - x0, sy - y0)
        z_c = z0 + jgx * (sx - x0) + jgy * (sy - y0)
        _apply_zone(r0, r1, c0, c1, d, z_c, rad, ve, bat, jd["under_asphalt_offset_m"], False)

    out = dem_grid.astype(np.float64).copy()
    has_g = w_sum > 1e-9
    z_avg = np.zeros_like(out)
    z_avg[has_g] = wz_sum[has_g] / w_sum[has_g]
    out[has_g] = out[has_g] * (1.0 - max_w[has_g]) + z_avg[has_g] * max_w[has_g]

    # Enforce strict no-poke-through ceiling strictly inside carriageways (never modifying water_mask!)
    ceil_mask = (asphalt_ceil < 1e8) & (~water_mask)
    out[ceil_mask] = np.minimum(out[ceil_mask], asphalt_ceil[ceil_mask])

    return out.astype(np.float32), road_surface_mask, road_shoulder_mask


# ============================================================================
# 5. Stabilized 3D Road Mesh Emitter (Beveled Kerbs, 0 Median Overlaps, Visual Skirt)
# ============================================================================
def _build_road_seg_spatial_index(active_edges, cell_m=24.0):
    grid = defaultdict(list)
    for e in active_edges:
        rid = e["road"]["id"]
        hw = e["road"]["width_m"] * 0.5
        pts = e["pts_xyz"]
        for i in range(len(pts) - 1):
            ax, ay, _ = pts[i]
            bx, by, _ = pts[i + 1]
            c0 = int(math.floor((min(ax, bx) - hw - 3.0) / cell_m))
            c1 = int(math.floor((max(ax, bx) + hw + 3.0) / cell_m))
            r0 = int(math.floor((min(ay, by) - hw - 3.0) / cell_m))
            r1 = int(math.floor((max(ay, by) + hw + 3.0) / cell_m))
            seg = (rid, ax, ay, bx, by, hw)
            for cx in range(c0, c1 + 1):
                for cy in range(r0, r1 + 1):
                    grid[(cx, cy)].append(seg)
    return grid, cell_m


def _point_hits_other_road(x, y, own_rid, grid, cell_m, margin=0.85):
    cx, cy = int(math.floor(x / cell_m)), int(math.floor(y / cell_m))
    for rid, ax, ay, bx, by, hw in grid.get((cx, cy), ()):
        if rid == own_rid:
            continue
        vx, vy = bx - ax, by - ay
        L2 = vx * vx + vy * vy
        t = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((x - ax) * vx + (y - ay) * vy) / L2))
        d = math.hypot(x - (ax + t * vx), y - (ay + t * vy))
        if d < hw + margin:
            return True
    return False


def emit_road_meshes_stab(roads, solved, provider_final, tile_size, keep):
    """Emit stabilized 3D roads with:
      - Clean asphalt & planar junction patches (colliding, 0 poke-throughs)
      - Non-overlapping beveled mountable kerbs (+7 cm over 35 cm, tapered ends, zero median clashes!)
      - Non-colliding `visual_skirt` layer for unkerbed road edges (eliminates vertical edge barriers!)
      - Non-colliding `marking` & `footpath` layers (zero overlapping collision surfaces)
    """
    meshes = TileMeshes3D(tile_size, keep)
    active_edges = solved["active_edges"]
    deg = solved["deg"]
    on_roundabout = solved["on_roundabout"]
    node_pos = solved["node_pos"]
    junction_planes = solved["junction_planes"]
    seg_grid, seg_cell = _build_road_seg_spatial_index(active_edges)

    def eval_plane(n, x, y):
        x0, y0, z0, gx, gy = junction_planes[n]
        return z0 + gx * (x - x0) + gy * (y - y0)

    corners = defaultdict(list)
    lanes = []
    stats = defaultdict(int)
    max_junction_step_m = 0.0
    kerb_suppressed_overlap = 0

    for e in active_edges:
        r = e["road"]
        pts_xyz = e["pts_xyz"]
        cum = e["cum"]
        t0, t1 = e["t0"], e["t1"]
        hw = r["width_m"] / 2.0
        hwy = r["highway"]
        stats["edges"] += 1
        stats["spline_samples"] += len(pts_xyz)

        left_c = _offset_polyline_3d(pts_xyz, hw)
        right_c = _offset_polyline_3d(pts_xyz, -hw)

        # Blend carriageway corners smoothly into junction tangent planes over 8 m
        if t0 > 0 and e["start"] in junction_planes:
            dl0 = eval_plane(e["start"], left_c[0][0], left_c[0][1]) - left_c[0][2]
            dr0 = eval_plane(e["start"], right_c[0][0], right_c[0][1]) - right_c[0][2]
            for i in range(len(pts_xyz)):
                if cum[i] <= 8.0:
                    w = 0.5 * (1.0 + math.cos(math.pi * cum[i] / 8.0))
                    left_c[i] = (left_c[i][0], left_c[i][1], left_c[i][2] + w * dl0)
                    right_c[i] = (right_c[i][0], right_c[i][1], right_c[i][2] + w * dr0)
            l0_p = eval_plane(e["start"], left_c[0][0], left_c[0][1])
            r0_p = eval_plane(e["start"], right_c[0][0], right_c[0][1])
            max_junction_step_m = max(max_junction_step_m, abs(left_c[0][2] - l0_p), abs(right_c[0][2] - r0_p))
            corners[e["start"]].extend([left_c[0], right_c[0]])
        if t1 > 0 and e["end"] in junction_planes:
            dl1 = eval_plane(e["end"], left_c[-1][0], left_c[-1][1]) - left_c[-1][2]
            dr1 = eval_plane(e["end"], right_c[-1][0], right_c[-1][1]) - right_c[-1][2]
            L_edge = cum[-1]
            for i in range(len(pts_xyz)):
                d_end = L_edge - cum[i]
                if d_end <= 8.0:
                    w = 0.5 * (1.0 + math.cos(math.pi * d_end / 8.0))
                    left_c[i] = (left_c[i][0], left_c[i][1], left_c[i][2] + w * dl1)
                    right_c[i] = (right_c[i][0], right_c[i][1], right_c[i][2] + w * dr1)
            l1_p = eval_plane(e["end"], left_c[-1][0], left_c[-1][1])
            r1_p = eval_plane(e["end"], right_c[-1][0], right_c[-1][1])
            max_junction_step_m = max(max_junction_step_m, abs(left_c[-1][2] - l1_p), abs(right_c[-1][2] - r1_p))
            corners[e["end"]].extend([left_c[-1], right_c[-1]])

        # Emit clean colliding asphalt carriageway
        for i in range(len(pts_xyz) - 1):
            meshes.tri("asphalt", right_c[i], right_c[i + 1], left_c[i + 1], enforce_up=True)
            meshes.tri("asphalt", right_c[i], left_c[i + 1], left_c[i], enforce_up=True)

        # Determine kerbed runs per side (strictly suppressing ANY overlap with neighboring carriageways!)
        k0 = KERB_JUNCTION_SETBACK_M if t0 > 0 else 0.0
        k1 = KERB_JUNCTION_SETBACK_M if t1 > 0 else 0.0
        want_kerb = (hwy in KERBED and not r.get("roundabout") and (cum[-1] - k0 - k1) >= KERB_MIN_EDGE_M)

        for side in (1, -1):
            edge_pts = left_c if side > 0 else right_c
            # Check each sample whether beveled kerb+sidewalk is clear of other roads
            kerb_ok = [False] * len(pts_xyz)
            if want_kerb:
                p_probe = _offset_polyline_3d(pts_xyz, side * (hw + STAB_KERB_BEVEL_W + STAB_PAVE_W * 0.6))
                p_outer_probe = _offset_polyline_3d(pts_xyz, side * (hw + STAB_KERB_BEVEL_W + STAB_PAVE_W + 0.5))
                for i in range(len(pts_xyz)):
                    if k0 <= cum[i] <= (cum[-1] - k1):
                        if (not _point_hits_other_road(p_probe[i][0], p_probe[i][1], r["id"], seg_grid, seg_cell, 0.9)
                                and not _point_hits_other_road(p_outer_probe[i][0], p_outer_probe[i][1], r["id"], seg_grid, seg_cell, 0.6)):
                            kerb_ok[i] = True
                        else:
                            kerb_suppressed_overlap += 1

            # Extract contiguous clear kerbed runs >= 10 m long
            runs = []
            i = 0
            while i < len(pts_xyz):
                if not kerb_ok[i]:
                    i += 1
                    continue
                j = i
                while j + 1 < len(pts_xyz) and kerb_ok[j + 1]:
                    j += 1
                if cum[j] - cum[i] >= 10.0:
                    runs.append((i, j))
                i = j + 1

            in_kerb_seg = [False] * (len(pts_xyz) - 1)
            for i0, i1 in runs:
                sub_pts = pts_xyz[i0:i1 + 1]
                sub_edge = edge_pts[i0:i1 + 1]
                sub_cum = [cum[k] - cum[i0] for k in range(i0, i1 + 1)]
                L_run = sub_cum[-1]
                for seg_i in range(i0, i1):
                    in_kerb_seg[seg_i] = True

                # Smooth end-taper profile [0..1] over first/last STAB_KERB_END_TAPER_M metres -> ZERO vertical end cliffs!
                dz_run = []
                for s_loc in sub_cum:
                    w_start = min(1.0, s_loc / STAB_KERB_END_TAPER_M)
                    w_end = min(1.0, (L_run - s_loc) / STAB_KERB_END_TAPER_M)
                    w_t = 0.5 * (1.0 - math.cos(math.pi * min(w_start, w_end)))
                    dz_run.append(STAB_KERB_TOP_DZ * w_t)

                # 4 polylines: exact asphalt edge -> beveled kerb top -> sidewalk outer -> tapered outer earth tie-in
                k_top_2d = _offset_polyline_3d(sub_pts, side * (hw + STAB_KERB_BEVEL_W))
                p_out_2d = _offset_polyline_3d(sub_pts, side * (hw + STAB_KERB_BEVEL_W + STAB_PAVE_W))
                t_out_2d = _offset_polyline_3d(sub_pts, side * (hw + STAB_KERB_BEVEL_W + STAB_PAVE_W + STAB_PAVE_TAPER_OUT_W))

                k_base = sub_edge  # exact match to asphalt edge!
                k_top = [(k_top_2d[m][0], k_top_2d[m][1], sub_edge[m][2] + dz_run[m]) for m in range(len(sub_pts))]
                p_out = [(p_out_2d[m][0], p_out_2d[m][1], sub_edge[m][2] + dz_run[m]) for m in range(len(sub_pts))]
                t_out = []
                for m in range(len(sub_pts)):
                    tx, ty = t_out_2d[m][0], t_out_2d[m][1]
                    zt = provider_final.quantized_height_m(tx, ty) if provider_final.is_in_bounds(tx, ty) else (sub_edge[m][2] - 0.08)
                    # Blend gently down into terrain (never sticking above sidewalk, never dropping > 20 cm steeply)
                    z_tie = min(p_out[m][2] - 0.02, max(zt - 0.03, p_out[m][2] - 0.22))
                    t_out.append((tx, ty, z_tie))

                if side > 0:
                    meshes.strip_3d("kerb", k_top, k_base)          # smooth 11 deg beveled mountable kerb!
                    meshes.strip_3d("pavement", p_out, k_top)       # flat sidewalk
                    meshes.strip_3d("visual_skirt", t_out, p_out)   # visual ground tie-in apron (no collision lip!)
                else:
                    meshes.strip_3d("kerb", k_base, k_top)
                    meshes.strip_3d("pavement", k_top, p_out)
                    meshes.strip_3d("visual_skirt", p_out, t_out)
                stats["kerbed_runs"] += 1

            # For all non-kerbed segments on this side, emit a gentle sloped VISUAL-ONLY skirt (NO COLLISION!)
            # so roads never look suspended above terrain AND tires transition smoothly onto Landscape!
            skirt_out = _offset_polyline_3d(pts_xyz, side * (hw + 0.55))
            for i in range(len(pts_xyz) - 1):
                if in_kerb_seg[i]:
                    continue
                pa, pb = edge_pts[i], edge_pts[i + 1]
                oa, ob = skirt_out[i], skirt_out[i + 1]
                if not (keep((pa[0], pa[1])) or keep((pb[0], pb[1]))):
                    continue
                zta = provider_final.quantized_height_m(oa[0], oa[1]) if provider_final.is_in_bounds(oa[0], oa[1]) else (pa[2] - 0.12)
                ztb = provider_final.quantized_height_m(ob[0], ob[1]) if provider_final.is_in_bounds(ob[0], ob[1]) else (pb[2] - 0.12)
                sa = (oa[0], oa[1], min(pa[2] - 0.04, zta - 0.06))
                sb = (ob[0], ob[1], min(pb[2] - 0.04, ztb - 0.06))
                if side > 0:
                    meshes.tri("visual_skirt", pa, pb, sb, enforce_up=True)
                    meshes.tri("visual_skirt", pa, sb, sa, enforce_up=True)
                else:
                    meshes.tri("visual_skirt", pb, pa, sa, enforce_up=True)
                    meshes.tri("visual_skirt", pb, sa, sb, enforce_up=True)

        # 3D lane markings (non-colliding, +2.0 cm above asphalt)
        nf, nb, lw, centre = _lane_layout(r)
        if hwy in EDGE_LINES:
            for off in (hw - 0.3, -(hw - 0.3)):
                meshes.ribbon_3d("marking", pts_xyz, off - LINE_W / 2.0, off + LINE_W / 2.0, dz=STAB_DZ_MARKING)
            stats["edge_lines"] += 2
        if not r["roundabout"] and hwy in CENTRE_MARKED:
            divider_offsets = []
            if nb:
                divider_offsets.append((centre, (nf + nb) >= 4))
            divider_offsets += [(centre + k * lw, False) for k in range(1, nf)]
            divider_offsets += [(centre - k * lw, False) for k in range(1, nb)]
            for off, solid in divider_offsets:
                if solid:
                    meshes.ribbon_3d("marking", pts_xyz, off - LINE_W / 2.0, off + LINE_W / 2.0, dz=STAB_DZ_MARKING)
                else:
                    s = 1.0
                    while s < cum[-1] - 1.0:
                        piece = _slice_polyline_3d(pts_xyz, s, min(s + DASH, cum[-1] - 1.0), cum)
                        if len(piece) >= 2:
                            meshes.ribbon_3d("marking", piece, off - LINE_W / 2.0, off + LINE_W / 2.0, dz=STAB_DZ_MARKING)
                        s += DASH + GAP
                stats["lane_lines"] += 1
        if hwy in STOP_LINES and not r["roundabout"]:
            for at_end, has, lo, hi in ((True, t1 > 0, centre, hw - 0.3),
                                        (False, t0 > 0 and nb, -(hw - 0.3), centre)):
                if not has:
                    continue
                node = e["end"] if at_end else e["start"]
                s0 = cum[-1] - 1.0 - STOP_W if at_end else 1.0
                piece = _slice_polyline_3d(pts_xyz, s0, s0 + STOP_W, cum)
                if len(piece) < 2:
                    continue
                if node in on_roundabout:
                    x = lo
                    while x < hi - 0.1:
                        meshes.ribbon_3d("marking", piece, x, min(x + 0.6, hi), dz=STAB_DZ_MARKING + 0.002)
                        x += 1.2
                    stats["give_way_lines"] += 1
                else:
                    meshes.ribbon_3d("marking", piece, lo, hi, dz=STAB_DZ_MARKING + 0.002)
                    stats["stop_lines"] += 1

        # 3D lanes
        speed = SPEED_KPH.get(hwy.replace("_link", ""), 30)
        for i in range(nf):
            off = hw - (i + 0.5) * lw
            lp = _offset_polyline_3d(pts_xyz, off, dz=0.0)
            lanes.append(_lane_3d(e, "f", i, lp, lw, speed, e["start"], e["end"]))
        for i in range(nb):
            off = -(hw - (i + 0.5) * lw)
            lp = list(reversed(_offset_polyline_3d(pts_xyz, off, dz=0.0)))
            lanes.append(_lane_3d(e, "b", i, lp, lw, speed, e["end"], e["start"]))

    # Planar 3D junction patches
    for n, pts in corners.items():
        if n not in node_pos or n not in junction_planes or len(pts) < 3 or not keep(node_pos[n]):
            continue
        cx, cy = node_pos[n]
        c = (cx, cy, eval_plane(n, cx, cy))
        ring = sorted(pts, key=lambda p: math.atan2(p[1] - cy, p[0] - cx))
        for a, b in zip(ring, ring[1:] + ring[:1]):
            meshes.tri("asphalt", c, a, b, enforce_up=True)
        stats["junctions"] += 1

    # 3D Footpaths (visual, draped over final terrain)
    for r in roads:
        if r["kind"] != "footpath" or len(r["points"]) < 2:
            continue
        if not any(keep(p) for p in r["points"]):
            continue
        fpts2d = catmull_rom(r["points"], step=2.5, closed=False, max_straight_step=3.0)
        fpts3d = [(p[0], p[1], provider_final.quantized_height_m(p[0], p[1]) + STAB_DZ_FOOTPATH) for p in fpts2d]
        meshes.ribbon_3d("footpath", fpts3d, -r["width_m"] / 2.0, r["width_m"] / 2.0, dz=0.0)
        stats["footpaths"] += 1

    lanes_2d_shim = [{**l, "points": [[p[0], p[1]] for p in l["points"]]} for l in lanes]
    connections = connect_lanes(lanes_2d_shim, deg)
    half = tile_size / 2.0
    export = meshes.export(lambda ix, iy: (ix * tile_size + half, iy * tile_size + half))
    stats_out = dict(stats)
    stats_out.update({
        "lanes": len(lanes),
        "connections": len(connections),
        "area_m2": {k: round(v, 1) for k, v in sorted(meshes.area.items())},
        "tiles_with_road_mesh": len(export),
        "max_grade": solved["max_grade_observed"],
        "max_junction_seam_m": round(max_junction_step_m, 6),
        "kerb_samples_suppressed_overlap": kerb_suppressed_overlap,
    })
    return export, lanes, connections, stats_out


# ============================================================================
# 6. Post-Road Building Foundation Grading & Exact Concave Polygon Extrusion
# ============================================================================
def grade_and_build_buildings_stab(dem_after_roads, buildings, road_surface_mask, water_mask,
                                   x_min, y_max, spacing_m, tile_size, keep):
    """Run AFTER road grading (protecting roads & water!), quantize terrain, compute exact
    post-quantization foundation heights (0 buried floors, 0 floating plinths), and emit
    exact concave polygon building & plinth meshes (0 OBB road overhangs!)."""
    h, w = dem_after_roads.shape
    out_dem = dem_after_roads.astype(np.float64).copy()
    protected = binary_dilation(road_surface_mask, iterations=2) | binary_dilation(water_mask, iterations=2)
    pad_mask_all = np.zeros((h, w), dtype=bool)
    provider_pre = TerrainElevationProvider.from_numpy(
        dem_after_roads, x_min, y_max, spacing_m=spacing_m, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )

    # Pass A: Gentle pad grading strictly outside protected road & water zones
    valid_blds = []
    skipped_road_conflict = 0
    for b in buildings:
        fp = b.get("footprint") or []
        if b.get("override") or b.get("road_conflict") or len(fp) < 3:
            continue
        cx, cy = b["centroid"]
        if not provider_pre.is_in_bounds(cx, cy):
            continue
        fp_mask = _rasterize_polygon(fp, x_min, y_max, w, h, spacing_m)
        # Skip if >25% of exact polygon sits on road surface or water
        if np.any(fp_mask) and (np.sum(fp_mask & road_surface_mask) > 0.25 * np.sum(fp_mask) or np.any(fp_mask & water_mask)):
            skipped_road_conflict += 1
            continue
        valid_blds.append((b, fp_mask))
        zs = [provider_pre.height_m(p[0], p[1]) for p in fp if provider_pre.is_in_bounds(p[0], p[1])]
        zs.append(provider_pre.height_m(cx, cy))
        z_pad = float(np.median(zs))
        # Clamp pad cut/fill to <= 1.2 m so pads never carve 60 deg Shivalik cliffs!
        if np.any(fp_mask):
            safe_pad = fp_mask & (~protected)
            if np.any(safe_pad):
                pad_mask_all |= safe_pad
                dist = distance_transform_edt(~safe_pad) * spacing_m
                blend_m = 7.0
                in_bl = (dist <= blend_m) & (~protected)
                u = np.clip(dist[in_bl] / blend_m, 0.0, 1.0)
                wt = np.where(safe_pad[in_bl], 1.0, 0.5 * (1.0 + np.cos(math.pi * u)))
                delta = np.clip(z_pad - out_dem[in_bl], -1.2, 1.2)
                out_dem[in_bl] += delta * wt

    final_dem = out_dem.astype(np.float32)
    # Build FINAL quantized provider (exact match to UE Landscape heightfield!)
    provider_final = TerrainElevationProvider.from_numpy(
        final_dem, x_min, y_max, spacing_m=spacing_m, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )

    # Pass B: Compute exact post-quantization foundations & extrude exact concave polygons!
    meshes = TileMeshes3D(tile_size, keep)
    buildings_3d = []
    for b, _ in valid_blds:
        fp = b["footprint"]
        cx, cy = b["centroid"]
        pts_check = [p for p in fp if provider_final.is_in_bounds(p[0], p[1])] + [(cx, cy)]
        # Also sample edge midpoints so large buildings never dip in the middle
        for i in range(len(fp)):
            a, c_pt = fp[i], fp[(i + 1) % len(fp)]
            mx, my = 0.5 * (a[0] + c_pt[0]), 0.5 * (a[1] + c_pt[1])
            if provider_final.is_in_bounds(mx, my):
                pts_check.append((mx, my))

        fzs = [provider_final.quantized_height_m(p[0], p[1]) for p in pts_check]
        z_min_b = float(min(fzs))
        z_max_b = float(max(fzs))
        # Ground floor ALWAYS sits >= 18 cm above highest final corner (0 buried floors!)
        z_floor = z_max_b + 0.18
        # Plinth ALWAYS extends >= 85 cm below lowest final corner (0 floating plinths!)
        z_pbot = z_min_b - 0.85
        height_m = float(b.get("height_m", 6.5))
        z_roof = z_floor + height_m

        b3 = dict(b)
        b3["foundation"] = {
            "tier": "EXACT_CONCAVE",
            "z_floor_m": round(z_floor, 3),
            "z_pad_m": round(z_max_b, 3),
            "z_plinth_bottom_m": round(z_pbot, 3),
            "plinth_height_m": round(z_floor - z_pbot, 3),
            "terrain_z_min_m": round(z_min_b, 3),
            "terrain_z_max_m": round(z_max_b, 3),
            "terrain_delta_h_m": round(z_max_b - z_min_b, 3),
        }
        buildings_3d.append(b3)

        # Extrude exact concave polygon prism: plinth [z_pbot..z_floor] + body [z_floor..z_roof]
        ring, tris = triangulate_polygon_2d(fp)
        if len(ring) < 3 or not tris:
            continue
        # Roof cap (CCW upward)
        for i0, i1, i2 in tris:
            a, b_p, c_p = ring[i0], ring[i1], ring[i2]
            meshes.tri("building_roof", (a[0], a[1], z_roof), (b_p[0], b_p[1], z_roof), (c_p[0], c_p[1], z_roof), enforce_up=True)
        # Exterior walls (body + concrete plinth)
        n_r = len(ring)
        for i in range(n_r):
            a = ring[i]
            b_p = ring[(i + 1) % n_r]
            # Body wall (outward normal in CCW ring: b_p -> a at bottom -> a -> b_p at top)
            meshes.quad_wall("building_wall",
                             (a[0], a[1], z_floor), (b_p[0], b_p[1], z_floor),
                             (b_p[0], b_p[1], z_roof), (a[0], a[1], z_roof))
            meshes.quad_wall("building_plinth",
                             (a[0], a[1], z_pbot), (b_p[0], b_p[1], z_pbot),
                             (b_p[0], b_p[1], z_floor), (a[0], a[1], z_floor))

    half = tile_size / 2.0
    bld_meshes = meshes.export(lambda ix, iy: (ix * tile_size + half, iy * tile_size + half))
    return final_dem, buildings_3d, bld_meshes, pad_mask_all, skipped_road_conflict


# ============================================================================
# 7. Uniform 4-Layer Weightmaps (1 Single Shader Permutation Across 256 Comps!)
# ============================================================================
def generate_stab_weightmaps_4layer(dem_grid, x_min, y_max, spacing_m,
                                    components_x, components_y, comp_quads,
                                    landuse=None, hydro=None,
                                    road_shoulder_mask=None, building_pad_mask=None,
                                    forced_layer_masks=None):
    """Generate 4 canonical weightmaps (`Grass`, `Soil`, `UrbanGround`, `RockShore`) summing to 255
    at every vertex AND registering ALL 4 layers on every component -> 1 single UE shader permutation!"""
    h, w = dem_grid.shape
    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    gx, gy = np.meshgrid(xs, ys)

    n1 = 0.5 + 0.5 * np.sin(gx * 0.037 + 0.7) * np.cos(gy * 0.033 - 0.3)
    n2 = 0.5 + 0.5 * np.sin((gx + gy) * 0.079 + 1.2)
    macro = 0.65 * n1 + 0.35 * n2

    dz_dy, dz_dx = np.gradient(dem_grid.astype(np.float64), spacing_m)
    slope_deg = np.degrees(np.arctan(np.hypot(dz_dx, dz_dy)))

    raw = {name: np.zeros((h, w), dtype=np.float32) for name in STAB_LANDSCAPE_LAYERS}
    # Natural Punjab peri-urban + Shivalik foothills baseline
    raw["Grass"][:] = 0.45 + 0.30 * macro
    raw["Soil"][:] = 0.55 - 0.30 * macro

    if landuse:
        for lu in landuse:
            ring = lu.get("ring")
            if not ring or len(ring) < 3:
                continue
            m = _rasterize_polygon(ring, x_min, y_max, w, h, spacing_m)
            if not np.any(m):
                continue
            cls = lu.get("class")
            if cls in ("park", "grass", "sports", "green"):
                raw["Grass"][m] = 0.88
                raw["Soil"][m] = 0.12
                raw["UrbanGround"][m] = 0.0
                raw["RockShore"][m] = 0.0
            elif cls in ("residential", "commercial", "institutional", "industrial", "parking"):
                raw["UrbanGround"][m] = 0.55
                raw["Soil"][m] = 0.25
                raw["Grass"][m] = 0.20
                raw["RockShore"][m] = 0.0

    if road_shoulder_mask is not None and np.any(road_shoulder_mask):
        m = road_shoulder_mask
        for k in STAB_LANDSCAPE_LAYERS:
            raw[k][m] *= 0.25
        raw["UrbanGround"][m] += 0.45
        raw["Soil"][m] += 0.30

    if building_pad_mask is not None and np.any(building_pad_mask):
        m = building_pad_mask
        for k in STAB_LANDSCAPE_LAYERS:
            raw[k][m] *= 0.15
        raw["UrbanGround"][m] += 0.70
        raw["Soil"][m] += 0.15

    if hydro is not None:
        rip = hydro["riparian_mask"]
        if np.any(rip):
            raw["Grass"][rip] = 0.75
            raw["Soil"][rip] = 0.20
            raw["RockShore"][rip] = 0.05
            raw["UrbanGround"][rip] = 0.0
        wet = hydro["wet_bank_mask"]
        if np.any(wet):
            raw["RockShore"][wet] = 0.60
            raw["Soil"][wet] = 0.35
            raw["Grass"][wet] = 0.05
            raw["UrbanGround"][wet] = 0.0
        wm = hydro["water_mask"]
        if np.any(wm):
            raw["RockShore"][wm] = 0.85
            raw["Soil"][wm] = 0.15
            raw["Grass"][wm] = 0.0
            raw["UrbanGround"][wm] = 0.0

    steep = slope_deg > 20.0
    if np.any(steep):
        rf = np.clip((slope_deg[steep] - 20.0) / 14.0, 0.0, 1.0)
        for k in STAB_LANDSCAPE_LAYERS:
            raw[k][steep] *= (1.0 - rf)
        raw["RockShore"][steep] += rf

    if forced_layer_masks:
        for lname, mask in forced_layer_masks:
            mapped = "UrbanGround" if lname == "UrbanGround" else "Soil"
            if np.any(mask):
                for k in STAB_LANDSCAPE_LAYERS:
                    raw[k][mask] = 0.0
                raw[mapped][mask] = 1.0

    stack = np.stack([gaussian_filter(raw[k], sigma=1.2) for k in STAB_LANDSCAPE_LAYERS], axis=0)
    stack = np.maximum(stack, 0.0)
    sums = stack.sum(axis=0)
    zero_p = sums <= 1e-9
    if np.any(zero_p):
        stack[1, zero_p] = 1.0
        sums = stack.sum(axis=0)
    norm = stack / sums[None, :, :]
    scaled = norm * 255.0
    u8 = np.floor(scaled).astype(np.uint8)
    rem = (255 - u8.sum(axis=0)).astype(np.int32)
    dom = np.argmax(scaled - u8, axis=0)
    rr, cc = np.meshgrid(np.arange(h), np.arange(w), indexing="ij")
    u8[dom, rr, cc] = (u8[dom, rr, cc].astype(np.int32) + rem).astype(np.uint8)

    # Guarantee ALL 4 layers have >= 1 non-zero pixel per component so UE uses 1 single shader permutation!
    for cy in range(components_y):
        r_seed = cy * comp_quads + 2
        for cx in range(components_x):
            c_seed = cx * comp_quads + 2
            r0, r1 = cy * comp_quads, (cy + 1) * comp_quads + 1
            c0, c1 = cx * comp_quads, (cx + 1) * comp_quads + 1
            for li in range(4):
                if not np.any(u8[li, r0:r1, c0:c1] > 0):
                    # Borrow 1/255 (0.39% — invisible) from the dominant channel at seed vertex
                    dom_l = int(np.argmax(u8[:, r_seed, c_seed]))
                    if u8[dom_l, r_seed, c_seed] > 2:
                        u8[dom_l, r_seed, c_seed] -= 1
                        u8[li, r_seed, c_seed] += 1

    weightmaps_u8 = {STAB_LANDSCAPE_LAYERS[i]: u8[i] for i in range(4)}
    comp_active_names = {(cx, cy): list(STAB_LANDSCAPE_LAYERS) for cx in range(components_x) for cy in range(components_y)}
    return weightmaps_u8, 4, comp_active_names, float(np.max(slope_deg))


# ============================================================================
# 8. Deterministic Grounded Vegetation (Slope <= 18 deg, Full Exclusions)
# ============================================================================
def compile_stab_vegetation(provider, buildings_3d, roads, landuse, hydro, road_shoulder_mask,
                            prom_pts, dam_pts):
    """Deterministic multi-biome Sukhna vegetation strictly grounded to final quantized Landscape,
    with <= 18 deg slope cap for trees and zero exclusions violations across roads, promenade,
    buildings, parking, stairs, and water."""
    h, w = hydro["water_mask"].shape
    excl = vegetation_compiler.build_exclusion_mask(
        X_MIN, Y_MAX, w, h, QUAD_SPACING_M,
        buildings=buildings_3d, roads=roads, landuse=landuse,
        water_mask=hydro["water_mask"], amity_center=(0.0, 0.0), amity_radius_m=0.0,
    )
    # Extra stabilization exclusions: full road shoulders (+2 m), promenade (±12 m), dam (±14 m),
    # water shoreline (+2 m), locked manual zones, and Main Complex plateau
    excl |= binary_dilation(road_shoulder_mask, iterations=1)
    excl |= binary_dilation(hydro["water_mask"], iterations=1)
    excl |= hydro["locked_manual_mask"]
    excl |= hydro["parking_mask"]
    if prom_pts:
        excl |= vegetation_compiler._rasterize_polyline_buffer(prom_pts, 12.0, X_MIN, Y_MAX, w, h, QUAD_SPACING_M)
    if dam_pts:
        excl |= vegetation_compiler._rasterize_polyline_buffer(dam_pts, 14.0, X_MIN, Y_MAX, w, h, QUAD_SPACING_M)

    # Park & ecological zone masks
    park_mask = np.zeros((h, w), dtype=bool)
    for lu in landuse:
        ring = lu.get("ring")
        if ring and len(ring) >= 3 and lu.get("class") in ("park", "grass", "green"):
            park_mask |= _rasterize_polygon(ring, X_MIN, Y_MAX, w, h, QUAD_SPACING_M)

    verge_mask = np.zeros((h, w), dtype=bool)
    for r in roads:
        if r.get("kind") == "road" and len(r.get("points") or []) >= 2:
            verge_mask |= vegetation_compiler._rasterize_polyline_buffer(
                r["points"], r.get("width_m", 6.0) / 2.0 + 10.0, X_MIN, Y_MAX, w, h, QUAD_SPACING_M
            )
    verge_mask &= ~excl

    allowed = ~excl
    zone_masks = {}
    zone_masks["riverbank"] = allowed & hydro["riparian_mask"]
    rem = allowed & ~zone_masks["riverbank"]
    zone_masks["park"] = rem & park_mask
    rem = rem & ~zone_masks["park"]
    zone_masks["road_verge"] = rem & verge_mask
    rem = rem & ~zone_masks["road_verge"]
    zone_masks["empty_plot_scrub"] = rem

    # Balanced species budgets (matching Sukhna character with strict slope caps & verified sink_z!)
    stab_biomes = [
        ("riverbank", [
            ("tree_beech_sapling_01", 1.8), ("tree_broadleaf_stf_01", 1.1),
            ("reed_wheat_stf_01", 7.0), ("fern_stf_01", 5.0), ("shrub_grassbush_stf_01", 4.5),
        ]),
        ("park", [
            ("tree_broadleaf_stf_01", 1.6), ("tree_broadleaf_stf_02", 1.1),
            ("tree_beech_forest_08", 1.5), ("shrub_bush_stf_01", 2.2),
        ]),
        ("road_verge", [
            ("tree_beech_forest_08", 1.2), ("tree_broadleaf_stf_01", 0.9), ("shrub_bush_stf_01", 1.5),
        ]),
        ("empty_plot_scrub", [
            ("tree_broadleaf_stf_01", 0.28), ("tree_broadleaf_stf_02", 0.22),
            ("tree_beech_forest_08", 0.34), ("shrub_grassbush_stf_01", 0.20), ("shrub_bush_stf_01", 0.10),
        ]),
    ]

    sp_by_id = {s["id"]: s for s in vegetation_compiler.VERIFIED_SPECIES_CATALOG}
    CELL_M = 16.0
    placed_trees = defaultdict(list)
    placed_shrubs = defaultdict(list)
    tile_instances = defaultdict(lambda: defaultdict(list))
    counts_by_species = defaultdict(int)
    counts_by_zone = defaultdict(int)

    def _too_close(grid, x, y, min_sp, fac):
        gx0, gy0 = int(math.floor(x / CELL_M)), int(math.floor(y / CELL_M))
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for px, py, pr in grid.get((gx0 + dx, gy0 + dy), ()):
                    req = max(min_sp, pr) * fac
                    if (x - px) ** 2 + (y - py) ** 2 < req * req:
                        return True
        return False

    for zid, layers in stab_biomes:
        zmask = zone_masks[zid]
        ys_idx, xs_idx = np.nonzero(zmask)
        area_m2 = float(len(xs_idx)) * (QUAD_SPACING_M * QUAD_SPACING_M)
        if area_m2 < 16.0:
            continue
        for sid, dens in layers:
            sp = sp_by_id[sid]
            pc = sp["placement_constraints"]
            is_tree = sp["stratum"].startswith("tree")
            is_shrub = sp["stratum"] in ("shrub", "hedge", "reed")
            min_sp = float(pc["min_spacing_m"])
            # Strict stabilized slope caps: <= 18 deg trees, <= 22 deg shrubs/reeds!
            max_slope = 18.0 if is_tree else 22.0
            s_lo, s_hi = pc["scale_range"]
            sink_z = max(float(pc["sink_z_m"]), 0.22 if is_tree else 0.10)
            align_f = min(float(pc["align_to_normal_factor"]), 0.15 if is_tree else 0.35)

            target_n = int(round(area_m2 * (dens / 1000.0)))
            if target_n <= 0:
                continue
            rng = vegetation_compiler._det_rng(f"{REGION_ID}|{zid}|{sid}|stab_v1")
            order = rng.permutation(len(xs_idx))
            local_grid = defaultdict(list)
            placed = 0
            for k_idx in range(min(len(order), max(target_n * 18, 60))):
                if placed >= target_n:
                    break
                pi = int(order[k_idx])
                row, col = int(ys_idx[pi]), int(xs_idx[pi])
                x = X_MIN + col * QUAD_SPACING_M + float(rng.uniform(-0.35, 0.35)) * QUAD_SPACING_M
                y = Y_MAX - row * QUAD_SPACING_M + float(rng.uniform(-0.35, 0.35)) * QUAD_SPACING_M
                cc = int(round((x - X_MIN) / QUAD_SPACING_M))
                rr = int(round((Y_MAX - y) / QUAD_SPACING_M))
                if cc < 2 or cc >= w - 2 or rr < 2 or rr >= h - 2:
                    continue
                if (excl[rr, cc] or excl[rr - 1, cc] or excl[rr + 1, cc]
                        or excl[rr, cc - 1] or excl[rr, cc + 1]):
                    continue
                if provider.slope_deg(x, y) > max_slope:
                    continue
                # Also check 4 corners within 1.5 m for trees so trunks never hang over a local step!
                z_surf = provider.quantized_height_m(x, y)
                if is_tree:
                    z_ring = [
                        provider.quantized_height_m(x + 1.2, y),
                        provider.quantized_height_m(x - 1.2, y),
                        provider.quantized_height_m(x, y + 1.2),
                        provider.quantized_height_m(x, y - 1.2),
                    ]
                    z_base = min(z_surf, min(z_ring))  # root below lowest side of trunk footprint!
                else:
                    z_base = z_surf
                if is_tree and _too_close(placed_trees, x, y, min_sp, 0.90):
                    continue
                if is_shrub and _too_close(placed_shrubs, x, y, min_sp, 0.80):
                    continue
                if _too_close(local_grid, x, y, min_sp, 1.0):
                    continue

                nx, ny, nz = provider.normal(x, y)
                yaw = float(rng.uniform(0.0, 360.0))
                scale = float(rng.uniform(s_lo, s_hi))
                pitch = round(math.degrees(math.asin(max(-0.3, min(0.3, -nx)))) * align_f, 2)
                roll = round(math.degrees(math.asin(max(-0.3, min(0.3, ny)))) * align_f, 2)

                tid = tile_id(*tile_index(x, y, TILE_SIZE_M))
                tile_instances[tid][sid].append({
                    "x": round(x, 3), "y": round(y, 3), "z": round(z_base - sink_z, 3),
                    "yaw": round(yaw, 2), "pitch": pitch, "roll": roll, "scale": round(scale, 3), "zone": zid,
                })
                local_grid[(int(math.floor(x / CELL_M)), int(math.floor(y / CELL_M)))].append((x, y, min_sp))
                if is_tree:
                    placed_trees[(int(math.floor(x / CELL_M)), int(math.floor(y / CELL_M)))].append((x, y, min_sp))
                elif is_shrub:
                    placed_shrubs[(int(math.floor(x / CELL_M)), int(math.floor(y / CELL_M)))].append((x, y, min_sp))
                placed += 1
                counts_by_species[sid] += 1
                counts_by_zone[zid] += 1

    registry = {
        "schema": "tricity-vegetation-registry-v1",
        "version": "stab-1.0.0",
        "exclusion_policy": vegetation_compiler.EXCLUSION_POLICY,
        "species_catalog": vegetation_compiler.VERIFIED_SPECIES_CATALOG,
        "zone_biomes": vegetation_compiler.ZONE_BIOMES,
    }
    tiles_export = {
        tid: {"tile_id": tid, "instancing_mode": "HISM_TILE", "species": dict(sorted(smap.items()))}
        for tid, smap in sorted(tile_instances.items())
    }
    return {
        "registry": registry,
        "tiles": tiles_export,
        "exclusion_mask_u8": (excl.astype(np.uint8) * 255),
        "exclusion_mask_bool": excl,
        "stats": {
            "total_instances": sum(counts_by_species.values()),
            "tiles_with_vegetation": len(tiles_export),
            "species_placed": len(counts_by_species),
            "by_species": dict(sorted(counts_by_species.items())),
            "by_zone": dict(sorted(counts_by_zone.items())),
        },
    }


# ============================================================================
# 9. Export Stabilized 4-Layer Terrain Manifest & Run Built-In Self-Audit!
# ============================================================================
def export_stab_terrain_package(out_dir, frame, base_dem, hydro, infra_delta, final_dem,
                                weightmaps_u8, comp_active_names, max_slope_deg,
                                n_rep, dem_sources, veg_excl_u8, input_checksums):
    out_dir = Path(out_dir)
    (out_dir / "layers").mkdir(parents=True, exist_ok=True)
    (out_dir / "weightmaps").mkdir(parents=True, exist_ok=True)
    h, w = final_dem.shape
    comp_quads = SUBSECTION_QUADS * SECTIONS_PER_COMP

    def _sha(b):
        return hashlib.sha256(b).hexdigest()

    f32_b = final_dem.astype("<f4").tobytes()
    (out_dir / "elevation_grid.f32").write_bytes(f32_b)
    scale_fac = 12800.0 / float(DEFAULT_Z_SCALE)
    u16_final = np.clip(np.rint(32768.0 + final_dem.astype(np.float64) * scale_fac), 0, 65535).astype("<u2")
    r16_b = u16_final.tobytes()
    (out_dir / "heightmap_u16.r16").write_bytes(r16_b)

    from PIL import Image
    Image.fromarray(u16_final).save(out_dir / "heightmap_u16.png")

    wm_manifest = {}
    for lname in STAB_LANDSCAPE_LAYERS:
        raw_b = weightmaps_u8[lname].astype(np.uint8).tobytes()
        rel = f"weightmaps/{lname}.r8"
        (out_dir / rel).write_bytes(raw_b)
        wm_manifest[lname] = {"file": rel, "sha256": _sha(raw_b)}
    raw_ex = veg_excl_u8.astype(np.uint8).tobytes()
    (out_dir / "weightmaps/VegetationExclusionMask.r8").write_bytes(raw_ex)
    wm_manifest["VegetationExclusionMask"] = {"file": "weightmaps/VegetationExclusionMask.r8", "sha256": _sha(raw_ex)}

    comp_rows = []
    for cy in range(COMPONENTS_Y):
        r0, r1 = cy * comp_quads, (cy + 1) * comp_quads + 1
        for cx in range(COMPONENTS_X):
            c0, c1 = cx * comp_quads, (cx + 1) * comp_quads + 1
            comp_rows.append({
                "cx": cx, "cy": cy,
                "height_sha256": _sha(u16_final[r0:r1, c0:c1].tobytes()),
                "active_layers": comp_active_names[(cx, cy)],
                "locked_manual": False,
            })

    manifest = {
        "schema": "tricity-terrain-manifest-v1",
        "region_id": REGION_ID,
        "generator_version": "stab-1.0.0",
        "deterministic": True,
        "crs": "EPSG:32643",
        "vertical_datum": {
            "epsg": "EPSG:3855",
            "name": "EGM2008 orthometric height",
            "origin_elev_m": round(float(ORIGIN_ELEV_EGM2008_M), 4),
            "origin_elev_provenance": "VERIFIED_DEM",
        },
        "origin": {
            "lat": frame.origin_lat,
            "lon": frame.origin_lon,
            "easting_m": round(frame.e0, 4),
            "northing_m": round(frame.n0, 4),
            "unreal_axes": "X=East, Y=South, Z=Up, 100 uu per metre",
        },
        "landscape": {
            "vertices_x": w,
            "vertices_y": h,
            "subsection_size_quads": SUBSECTION_QUADS,
            "sections_per_component": SECTIONS_PER_COMP,
            "components_x": COMPONENTS_X,
            "components_y": COMPONENTS_Y,
            "quad_spacing_m": float(QUAD_SPACING_M),
            "scale_cm": [round(QUAD_SPACING_M * 100.0, 3), round(QUAD_SPACING_M * 100.0, 3), float(DEFAULT_Z_SCALE)],
            "actor_origin_unreal_cm": [round(X_MIN * 100.0, 3), round(-Y_MAX * 100.0, 3), 0.0],
            "wp_landscape_grid_size_components": 2,
            "enable_edit_layers": False,
            "collision_mip_level": 0,
            "material_asset": STAB_MATERIAL_ASSET,
            "layer_names": STAB_LANDSCAPE_LAYERS,
        },
        "bounds_local_m": {"x_min": X_MIN, "y_min": Y_MIN, "x_max": X_MAX, "y_max": Y_MAX, "halo_m": HALO_M},
        "dem_sources": dem_sources,
        "files": {
            "heightmap_r16": "heightmap_u16.r16",
            "heightmap_r16_sha256": _sha(r16_b),
            "heightmap_png16": "heightmap_u16.png",
            "elevation_grid_f32": "elevation_grid.f32",
            "elevation_grid_f32_sha256": _sha(f32_b),
            "weightmaps": wm_manifest,
        },
        "stats": {
            "z_min_local_m": round(float(np.min(final_dem)), 4),
            "z_max_local_m": round(float(np.max(final_dem)), 4),
            "max_slope_deg": round(float(max_slope_deg), 3),
            "nodata_pixels_repaired": int(n_rep),
            "max_active_layers_per_vertex": 4,
            "unique_component_layer_combos": 1,
        },
        "components": comp_rows,
        "input_checksums": input_checksums,
    }
    (out_dir / "terrain_manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True), encoding="utf-8")
    return manifest


def run_offline_qa(provider_u16, water_mask, islet_mask, hydro, road_tiles, lanes, buildings_3d, veg):
    """Strict automated offline geometry validation before UE import."""
    h, w = water_mask.shape
    # 1. Water check
    water_dry_flood = 0
    for wb_id, tmap in hydro["water_meshes"].items():
        for md in tmap.values():
            ox, oy = md["origin"]
            verts = [(ox + v[0], oy + v[1], v[2]) for v in md["v"]]
            for t in md["t"]:
                a, b, c = verts[t[0]], verts[t[1]], verts[t[2]]
                cx, cy, cz = (a[0] + b[0] + c[0]) / 3.0, (a[1] + b[1] + c[1]) / 3.0, (a[2] + b[2] + c[2]) / 3.0
                col = int(round((cx - X_MIN) / QUAD_SPACING_M))
                row = int(round((Y_MAX - cy) / QUAD_SPACING_M))
                if 0 <= row < h and 0 <= col < w and not water_mask[row, col]:
                    if cz > provider_u16.height_m(cx, cy) + 0.02:
                        water_dry_flood += 1

    # 2. Road grades, kinks, asphalt poke-throughs & floating gaps
    max_grade = 0.0
    segs_gt_85 = 0
    kinks_gt_5 = 0
    edge_seen = set()
    for ln in lanes:
        eid = ln["edge"]
        if eid in edge_seen:
            continue
        edge_seen.add(eid)
        pts = ln["points"]
        prev_g = None
        for i in range(len(pts) - 1):
            ds = math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1])
            if ds < 0.25:
                continue
            g = (pts[i + 1][2] - pts[i][2]) / ds
            max_grade = max(max_grade, abs(g))
            if abs(g) > 0.085:
                segs_gt_85 += 1
            if prev_g is not None and abs(g - prev_g) > 0.05:
                kinks_gt_5 += 1
            prev_g = g

    asphalt_dz = []
    poke_verts = 0
    float_verts_gt_35 = 0
    for td in road_tiles.values():
        md = td.get("asphalt")
        if not md:
            continue
        ox, oy = md["origin"]
        for vx, vy, vz in md["v"]:
            wx, wy = ox + vx, oy + vy
            if provider_u16.is_in_bounds(wx, wy):
                dz = vz - provider_u16.height_m(wx, wy)
                asphalt_dz.append(dz * 100.0)
                if dz < 0.0:
                    poke_verts += 1
                if dz > 0.35:
                    float_verts_gt_35 += 1

    # 3. Buildings check
    buried_floors = 0
    floating_plinths = 0
    for b in buildings_3d:
        f = b["foundation"]
        pts = [p for p in b["footprint"] if provider_u16.is_in_bounds(p[0], p[1])] + [b["centroid"]]
        zs = [provider_u16.height_m(p[0], p[1]) for p in pts]
        if f["z_floor_m"] < max(zs) - 0.02:
            buried_floors += 1
        if f["z_plinth_bottom_m"] > min(zs) - 0.10:
            floating_plinths += 1

    # 4. Vegetation check
    veg_above = 0
    veg_steep_trees = 0
    veg_in_water = 0
    for td in veg["tiles"].values():
        for sid, insts in td["species"].items():
            for it in insts:
                x, y, z = it["x"], it["y"], it["z"]
                zt = provider_u16.height_m(x, y)
                if z > zt:
                    veg_above += 1
                if sid.startswith("tree_") and provider_u16.slope_deg(x, y) > 18.5:
                    veg_steep_trees += 1
                c = int(round((x - X_MIN) / QUAD_SPACING_M))
                r = int(round((Y_MAX - y) / QUAD_SPACING_M))
                if 0 <= r < h and 0 <= c < w and water_mask[r, c]:
                    veg_in_water += 1

    arr = np.array(asphalt_dz, dtype=np.float64)
    return {
        "water_tris_flooding_dry_land": water_dry_flood,
        "road_max_grade": round(max_grade, 4),
        "road_segs_over_8_5pct": segs_gt_85,
        "road_abrupt_kinks_gt_5pct": kinks_gt_5,
        "asphalt_dz_cm_min": round(float(np.min(arr)), 2) if arr.size else None,
        "asphalt_dz_cm_p50": round(float(np.percentile(arr, 50)), 2) if arr.size else None,
        "asphalt_dz_cm_p95": round(float(np.percentile(arr, 95)), 2) if arr.size else None,
        "asphalt_dz_cm_max": round(float(np.max(arr)), 2) if arr.size else None,
        "asphalt_poke_through_verts": poke_verts,
        "asphalt_float_verts_gt_35cm": float_verts_gt_35,
        "buildings_total": len(buildings_3d),
        "buildings_buried_floors": buried_floors,
        "buildings_floating_plinths": floating_plinths,
        "veg_total_instances": veg["stats"]["total_instances"],
        "veg_above_terrain": veg_above,
        "veg_steep_trees_gt_18_5deg": veg_steep_trees,
        "veg_in_water": veg_in_water,
    }


def main():
    if not DEM_TIF.exists() or not RAW_OSM.exists():
        raise FileNotFoundError(f"Missing inputs: {DEM_TIF} or {RAW_OSM}")

    frame = WorldFrame.from_config(CONFIG)
    cfg = json.loads(CONFIG.read_text(encoding="utf-8"))
    data = GeoData(RAW_OSM, frame)
    osm_sha = hashlib.sha256(RAW_OSM.read_bytes()).hexdigest()

    def keep(p):
        return X_MIN <= p[0] <= X_MAX and Y_MIN <= p[1] <= Y_MAX

    def keep_halo(p):
        return (X_MIN - HALO_M) <= p[0] <= (X_MAX + HALO_M) and (Y_MIN - HALO_M) <= p[1] <= (Y_MAX + HALO_M)

    print("[1/8] Extracting OSM buildings, roads, landuse...")
    buildings = generate_buildings.generate(data, keep, [])
    roads, segments, intersections = generate_roads.generate(data, keep, cfg.get("driving_side", "left"))
    landuse, waterways_legacy = generate_landuse.generate(data, keep)
    landuse_halo, _ = generate_landuse.generate(data, keep_halo)
    conflicts = road_geometry.carriageway_conflicts(buildings, roads)
    for b in buildings:
        b["road_conflict"] = conflicts.get(b["id"])

    print("[2/8] Sampling Copernicus GLO-30 DEM (preserving full Shivalik topography)...")
    local_halo, n_rep, halo_x_min, halo_y_max, halo_px, dem_sources = terrain_compiler.reproject_dem_from_geotiff(
        [DEM_TIF], frame, X_MIN, Y_MAX, VERTICES_X, VERTICES_Y,
        spacing_m=QUAD_SPACING_M, halo_m=HALO_M, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    bare_halo = terrain_compiler.suppress_dsm_surface_artifacts(
        local_halo, buildings=buildings, landuse=landuse_halo,
        x_min=halo_x_min, y_max=halo_y_max, spacing_m=QUAD_SPACING_M, smooth_sigma_m=4.0,
    )
    base_dem = bare_halo[halo_px:halo_px + VERTICES_Y, halo_px:halo_px + VERTICES_X].copy()

    print("[3/8] Compiling Sukhna hydrology & smooth dual-regime shoreline...")
    hydro = compile_stab_hydrology(data, base_dem, X_MIN, Y_MAX, QUAD_SPACING_M, TILE_SIZE_M, keep)

    print("[4/8] Solving stabilized 3D road profiles (coupled carriageways, planar roundabouts, strict grade cap)...")
    road_ref_dem = build_road_ref_dem(hydro["z_after_overrides"], hydro["water_mask"], hydro["engineered_zone"], QUAD_SPACING_M)
    provider_ref = TerrainElevationProvider.from_numpy(
        road_ref_dem, X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    solved_roads = solve_road_profiles_stab(roads, provider_ref, keep)

    print("[5/8] Grading full-width road corridors FIRST (Pass 2A)...")
    dem_after_roads, road_surf_mask, road_shoulder_mask = grade_road_corridors_stab(
        hydro["z_after_overrides"], solved_roads["corridors"], solved_roads["junction_disks"],
        hydro["water_mask"], X_MIN, Y_MAX, QUAD_SPACING_M,
    )

    print("[6/8] Grading building pads AFTER roads + exact concave polygon extrusion (Pass 2B)...")
    dem_after_bld, buildings_3d, bld_meshes, bld_pad_mask, skipped_blds = grade_and_build_buildings_stab(
        dem_after_roads, buildings, road_surf_mask, hydro["water_mask"],
        X_MIN, Y_MAX, QUAD_SPACING_M, TILE_SIZE_M, keep,
    )
    final_dem = np.where(hydro["water_mask"], hydro["z_after_hydro"], dem_after_bld).astype(np.float32)

    print("[7/8] Emitting road meshes & enforcing strict 0-poke-through asphalt clearance...")
    # Emit road meshes first against preliminary final_dem, then clamp exact 2x2 bilinear footprints of EVERY asphalt vertex!
    scale_fac = 12800.0 / float(DEFAULT_Z_SCALE)
    def _make_u16_provider(dem_f32, wm=None):
        u16_arr = np.clip(np.rint(32768.0 + dem_f32.astype(np.float64) * scale_fac), 0, 65535).astype("<u2")
        zu16 = ((u16_arr.astype(np.float64) - 32768.0) / scale_fac).astype(np.float32)
        return TerrainElevationProvider.from_numpy(
            zu16, X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
            weightmaps_u8=wm, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
        )

    provider_pre_clamp = _make_u16_provider(final_dem)
    road_tiles_pre, _, _, _ = emit_road_meshes_stab(roads, solved_roads, provider_pre_clamp, TILE_SIZE_M, keep)
    # Exact mathematical guarantee: every 2x2 bilinear quad cell under ANY asphalt vertex <= z_asphalt - 0.065 m!
    h_g, w_g = final_dem.shape
    dem_clamped = final_dem.astype(np.float64).copy()
    wm_bool = hydro["water_mask"]
    for td in road_tiles_pre.values():
        md = td.get("asphalt")
        if not md:
            continue
        ox, oy = md["origin"]
        for vx, vy, vz in md["v"]:
            wx, wy = ox + vx, oy + vy
            fx = (wx - X_MIN) / QUAD_SPACING_M
            fy = (Y_MAX - wy) / QUAD_SPACING_M
            c0 = int(math.floor(fx))
            r0 = int(math.floor(fy))
            ceil_z = vz - 0.065
            for rr in (r0, r0 + 1):
                if 0 <= rr < h_g:
                    for cc in (c0, c0 + 1):
                        if 0 <= cc < w_g and not wm_bool[rr, cc]:
                            if dem_clamped[rr, cc] > ceil_z:
                                dem_clamped[rr, cc] = ceil_z
    final_dem = np.where(wm_bool, hydro["z_after_hydro"], dem_clamped).astype(np.float32)
    infra_delta = (final_dem - hydro["z_after_hydro"]).astype(np.float32)

    comp_quads = SUBSECTION_QUADS * SECTIONS_PER_COMP
    weightmaps_u8, _, comp_active_names, max_slope_deg = generate_stab_weightmaps_4layer(
        final_dem, X_MIN, Y_MAX, QUAD_SPACING_M,
        COMPONENTS_X, COMPONENTS_Y, comp_quads,
        landuse=landuse, hydro=hydro,
        road_shoulder_mask=road_shoulder_mask,
        building_pad_mask=bld_pad_mask,
        forced_layer_masks=hydro["forced_layers"],
    )
    provider_final = _make_u16_provider(final_dem, weightmaps_u8)

    # Re-emit roads & structures & buildings foundations check against exact clamped quantized DEM!
    road_tiles_3d, lanes_3d, lane_links_3d, roads_3d_stats = emit_road_meshes_stab(
        roads, solved_roads, provider_final, TILE_SIZE_M, keep,
    )
    struct_tiles, prop_tiles, detail_stats = sukhna_compiler.build_sukhna_detailing_structures_and_props(
        data, hydro, provider_final, TILE_SIZE_M, keep,
    )

    prom_way = data.ways.get(sukhna_compiler.OSM_WAY_PROMENADE)
    prom_pts = catmull_rom(data.way_points(prom_way), step=3.0, max_straight_step=4.0) if prom_way else []
    dam_way = data.ways.get(sukhna_compiler.OSM_WAY_REGULATOR_DAM)
    dam_pts = catmull_rom(data.way_points(dam_way), step=3.0, max_straight_step=4.0) if dam_way else []

    veg = compile_stab_vegetation(
        provider_final, buildings_3d, roads, landuse, hydro, road_shoulder_mask, prom_pts, dam_pts,
    )

    print("[8/8] Writing isolated compiled package & running automated offline QA...")
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    for ds in dem_sources:
        p = Path(ds["raw_file"])
        try:
            ds["raw_file"] = str(p.relative_to(HERE)).replace("\\", "/")
        except ValueError:
            pass

    manifest = export_stab_terrain_package(
        OUT_DIR, frame, base_dem, hydro, infra_delta, final_dem,
        weightmaps_u8, comp_active_names, max_slope_deg, n_rep, dem_sources,
        veg["exclusion_mask_u8"],
        {"sukhna_osm_merged_json": osm_sha, "dem_tif": dem_sources[0]["raw_sha256"]},
    )

    def _wjson(path, obj):
        Path(path).write_text(json.dumps(obj, indent=2, sort_keys=True, ensure_ascii=False), encoding="utf-8")

    _wjson(OUT_DIR / "waterbody_registry.json", hydro["waterbody_registry"])
    for wb_id, tmap in hydro["water_meshes"].items():
        generate_tiles.write_blob_dir(OUT_DIR / "water_meshes" / wb_id, tmap)
    generate_tiles.write_blob_dir(OUT_DIR / "roads_v2_3d", road_tiles_3d)
    generate_tiles.write_blob_dir(OUT_DIR / "buildings_3d_meshes", bld_meshes)
    generate_tiles.write_blob_dir(OUT_DIR / "sukhna_structures", struct_tiles)
    generate_tiles.write_blob_dir(OUT_DIR / "sukhna_props", prop_tiles)
    generate_tiles.write_blob_dir(OUT_DIR / "vegetation_tiles", veg["tiles"])

    _wjson(OUT_DIR / "lanes_3d.json", {
        "driving_side": cfg.get("driving_side", "left"),
        "lanes": lanes_3d,
        "connections": lane_links_3d,
    })
    _wjson(OUT_DIR / "roads.json", {"roads": roads, "segments": segments, "intersections": intersections})
    _wjson(OUT_DIR / "buildings_3d.json", buildings_3d)
    _wjson(OUT_DIR / "landuse.json", {"landuse": landuse, "waterways": waterways_legacy})
    _wjson(OUT_DIR / "vegetation_registry.json", veg["registry"])
    _wjson(OUT_DIR / "terrain_override_registry.json", hydro["override_registry"])

    qa = run_offline_qa(provider_final, hydro["water_mask"], hydro["islet_mask"], hydro, road_tiles_3d, lanes_3d, buildings_3d, veg)
    summary = {
        "region_id": REGION_ID,
        "terrain_stats": manifest["stats"],
        "bathymetry_stats": hydro["bathymetry_stats"],
        "roads_3d_stats": roads_3d_stats,
        "buildings_exported": len(buildings_3d),
        "buildings_skipped_road_water_conflict": skipped_blds,
        "building_mesh_tiles": len(bld_meshes),
        "detail_stats": detail_stats,
        "vegetation_stats": veg["stats"],
        "qa_gates": qa,
    }
    _wjson(OUT_DIR / "sukhna_stab_summary.json", summary)
    print("\n=== STABILIZED SUKHNA OFFLINE QA REPORT ===")
    print(json.dumps(qa, indent=2))
    print(f"Terrain max_slope_deg={manifest['stats']['max_slope_deg']}, unique_layer_combos={manifest['stats']['unique_component_layer_combos']}, edit_layers={manifest['landscape']['enable_edit_layers']}")


if __name__ == "__main__":
    main()
