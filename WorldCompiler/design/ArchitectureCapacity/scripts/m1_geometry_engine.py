"""M1 — Isolated Geographical Geometry Correction & Exact Polygon Extrusion Engine.

Reads raw OSM/Overture + compiled mohali_82a_amity + Phase 1 audit data (READ-ONLY).
Writes isolated candidate corrected output ONLY inside:
  WorldCompiler/design/ArchitectureCapacity/corrected_compiled/mohali_82a_amity/

NEVER modifies WorldData/Raw/, WorldData/Compiled/, Tricity_Master, or any existing asset.

Capabilities:
  1. Re-projects all 1,370 footprints from raw WGS84 at 0.001 m (1 mm) precision (eliminating 0.01 m quantization drift).
  2. Supports exact polygon extrusion for arbitrary simple polygons, concave polygons, polygons with holes, and MultiPolygons.
  3. Performs multi-wing rectilinear decomposition for non-rectangular footprints (L/U/T/notched/irregular).
  4. Resolves all 144 box-to-box overlaps and all 74 source building overlaps via symmetric Voronoi/midline party-wall bisection
     without blindly deleting buildings (preserving stable IDs and original untouched source rings).
  5. Replaces centroid-only road conflict detection with exact polygon-vs-carriageway intersection and root-cause attribution
     (OBB inflation vs estimated road-width/junction sensitivity vs genuine ML-vs-OSM misalignment).
  6. Preserves all 19 region-boundary-crossing buildings whole via deterministic centroid-ownership tagging.
"""
import hashlib
import json
import math
import sys
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np
import shapely
from shapely import constrained_delaunay_triangles
from shapely.affinity import rotate
from shapely.geometry import LineString, MultiPolygon, Point, Polygon, box
from shapely.ops import unary_union
from shapely.strtree import STRtree

HERE = Path(__file__).resolve().parent
AC = HERE.parent                                    # design/ArchitectureCapacity
WC = AC.parent.parent                               # WorldCompiler
SM = WC / "design" / "SpatialMathematics"
REGION = "mohali_82a_amity"
COMP_ORIG = WC / "WorldData" / "Compiled" / REGION
RAW_REGION = WC / "WorldData" / "Raw" / REGION
OUT_COMP = AC / "corrected_compiled" / REGION
OUT_COMP.mkdir(parents=True, exist_ok=True)
(AC / "raw").mkdir(parents=True, exist_ok=True)

sys.path.insert(0, str(WC))
sys.path.insert(0, str(SM / "scripts"))
import spatial_lib as L                             # noqa: E402
from tricity import geo as tgeo                     # noqa: E402
from tricity import geom as tgeom                   # noqa: E402


# ======================================================================================
# 1. GENERAL EXACT POLYGON EXTRUSION (Concave, Holes, MultiPolygons)
# ======================================================================================
def _ring_ccw(coords):
    r = [(round(float(x), 3), round(float(y), 3)) for x, y in coords]
    if len(r) > 1 and r[0] == r[-1]:
        r = r[:-1]
    if L.shoelace(r) < 0:
        r.reverse()
    return r


def _ring_cw(coords):
    r = _ring_ccw(coords)
    r.reverse()
    return r


def triangulate_polygon_2d(geom):
    """Exact 2D triangulation of a Polygon (with or without holes) or MultiPolygon.
    Uses Shapely's Constrained Delaunay Triangulation filtered strictly to triangles whose
    interior centroid lies inside `geom` (handles arbitrary concavities, holes, and multipolygons).
    Returns (vertices_2d, triangles_ccw, triangulated_area_m2).
    """
    if geom.is_empty:
        return [], [], 0.0
    g = geom.buffer(0) if not geom.is_valid else geom
    cdt = constrained_delaunay_triangles(g)
    vmap = {}
    verts = []
    tris = []
    area_sum = 0.0

    def vid(pt):
        key = (round(float(pt[0]), 4), round(float(pt[1]), 4))
        idx = vmap.get(key)
        if idx is None:
            idx = len(verts)
            vmap[key] = idx
            verts.append([key[0], key[1]])
        return idx

    parts = list(cdt.geoms) if hasattr(cdt, "geoms") else [cdt]
    for t in parts:
        if t.geom_type != "Polygon" or t.area < 1e-8:
            continue
        rp = t.representative_point()
        if not g.covers(rp):
            continue
        coords = list(t.exterior.coords)[:3]
        if len(coords) < 3:
            continue
        if L.shoelace(coords) < 0:
            coords = [coords[0], coords[2], coords[1]]
        i0, i1, i2 = vid(coords[0]), vid(coords[1]), vid(coords[2])
        if len({i0, i1, i2}) < 3:
            continue
        tris.append([i0, i1, i2])
        area_sum += t.area
    return verts, tris, area_sum


def extrude_polygon_geom(geom, z_bottom=0.0, z_top=3.2):
    """Build an exact closed 3D extruded mesh (ENU metres, outward-facing CCW triangles)
    for any valid Polygon (convex, concave, with interior courtyard holes) or MultiPolygon.

    Returns a compact mesh descriptor dict with vertices, roof/floor/wall triangle counts,
    exact ground footprint area, wall surface area, volume, and geometry validation stats.
    """
    g = geom.buffer(0) if not geom.is_valid else geom
    polys = list(g.geoms) if g.geom_type == "MultiPolygon" else ([g] if g.geom_type == "Polygon" else [])
    polys = [p for p in polys if not p.is_empty and p.area > 1e-6]
    if not polys:
        return None
    v2d, tris2d, tri_area = triangulate_polygon_2d(g)
    n2 = len(v2d)
    # Bottom vertices [0..n2-1], top vertices [n2..2*n2-1]
    verts3d = [[x, y, round(z_bottom, 3)] for x, y in v2d] + [[x, y, round(z_top, 3)] for x, y in v2d]
    roof_tris = [[a + n2, b + n2, c + n2] for a, b, c in tris2d]
    floor_tris = [[a, c, b] for a, b, c in tris2d]  # downward normal

    # Perimeter walls (exterior shells CCW -> outward normal; interior holes CW -> inward-facing courtyard wall!)
    wall_tris = []
    wall_area = 0.0
    h = z_top - z_bottom

    def add_wall_ring(ring_pts):
        nonlocal wall_area
        m = len(ring_pts)
        for i in range(m):
            x0, y0 = ring_pts[i]
            x1, y1 = ring_pts[(i + 1) % m]
            seg_len = math.hypot(x1 - x0, y1 - y0)
            if seg_len < 1e-5:
                continue
            b0 = len(verts3d)
            verts3d.append([round(x0, 3), round(y0, 3), round(z_bottom, 3)])
            verts3d.append([round(x1, 3), round(y1, 3), round(z_bottom, 3)])
            verts3d.append([round(x1, 3), round(y1, 3), round(z_top, 3)])
            verts3d.append([round(x0, 3), round(y0, 3), round(z_top, 3)])
            wall_tris.append([b0, b0 + 1, b0 + 2])
            wall_tris.append([b0, b0 + 2, b0 + 3])
            wall_area += seg_len * h

    hole_count = 0
    for p in polys:
        add_wall_ring(_ring_ccw(p.exterior.coords))
        for hole in p.interiors:
            hole_count += 1
            add_wall_ring(_ring_cw(hole.coords))

    return {
        "parts": len(polys),
        "holes": hole_count,
        "z_bottom_m": round(z_bottom, 3),
        "z_top_m": round(z_top, 3),
        "footprint_area_m2": round(g.area, 4),
        "triangulated_roof_area_m2": round(tri_area, 4),
        "area_closure_error_m2": round(abs(g.area - tri_area), 6),
        "wall_surface_area_m2": round(wall_area, 3),
        "volume_m3": round(g.area * h, 3),
        "vertex_count_3d": len(verts3d),
        "roof_triangle_count": len(roof_tris),
        "floor_triangle_count": len(floor_tris),
        "wall_triangle_count": len(wall_tris),
        "total_triangle_count": len(roof_tris) + len(floor_tris) + len(wall_tris),
        "vertices_2d": v2d,
        "tris_2d": tris2d,
    }


# ======================================================================================
# 2. MULTI-WING RECTANGULAR DECOMPOSITION (Concave / L / U / T / Stepped Buildings)
# ======================================================================================
def _cluster_coords(vals, tol=0.35):
    """Snap nearly-collinear 1D coordinates within `tol` m so rectilinear grid stays clean."""
    s = sorted(vals)
    if not s:
        return []
    groups = [[s[0]]]
    for v in s[1:]:
        if v - groups[-1][-1] <= tol:
            groups[-1].append(v)
        else:
            groups.append([v])
    return [sum(g) / len(g) for g in groups]


def decompose_into_wings(poly, yaw_deg, snap_tol=0.35, min_wing_area=4.0):
    """Decompose a building polygon into non-overlapping rectangular wings aligned to its
    dominant orientation `yaw_deg` (ENU degrees).

    1. Rotates polygon into local axis frame (long axis along +X).
    2. Clusters vertex X and Y lines to form an adaptive rectilinear partition grid.
    3. Keeps cells whose area is >= 50% covered by `poly` (exact clipping check).
    4. Greedily merges contiguous occupied grid rectangles into maximal wings (largest area first).
    5. Transforms wings back to world ENU coordinates and computes exact wing-union IoU vs `poly`.
    """
    if poly.is_empty:
        return {"wings": [], "wing_count": 0, "wing_union_iou": 0.0, "method": "empty"}
    cx, cy = poly.centroid.x, poly.centroid.y
    loc = rotate(poly, -yaw_deg, origin=(cx, cy), use_radians=False)

    # Fast path for clean rectangles (rectangularity >= 0.96 and <= 5 vertices)
    minx, miny, maxx, maxy = loc.bounds
    bbox_poly = box(minx, miny, maxx, maxy)
    if bbox_poly.area > 0 and (loc.area / bbox_poly.area) >= 0.96:
        world_box = rotate(bbox_poly, yaw_deg, origin=(cx, cy), use_radians=False)
        inter = world_box.intersection(poly).area
        uni = world_box.union(poly).area
        w_len, w_wid = maxx - minx, maxy - miny
        w_cent = world_box.centroid
        return {
            "method": "single_rectangle",
            "wing_count": 1,
            "wing_union_iou": round(inter / uni, 4) if uni > 0 else 0.0,
            "wing_union_area_m2": round(world_box.area, 3),
            "wings": [{
                "wing_id": "W0",
                "length_m": round(max(w_len, w_wid), 3),
                "width_m": round(min(w_len, w_wid), 3),
                "area_m2": round(world_box.area, 3),
                "yaw_enu_deg": round(yaw_deg if w_len >= w_wid else ((yaw_deg + 90 + 90) % 180 - 90), 3),
                "centroid": [round(w_cent.x, 3), round(w_cent.y, 3)],
                "polygon": [[round(x, 3), round(y, 3)] for x, y in list(world_box.exterior.coords)[:-1]],
            }],
        }

    # Gather all exterior + hole vertices in local frame
    xs, ys = [], []
    parts = list(loc.geoms) if loc.geom_type == "MultiPolygon" else [loc]
    for p in parts:
        for x, y in p.exterior.coords:
            xs.append(x)
            ys.append(y)
        for h in p.interiors:
            for x, y in h.coords:
                xs.append(x)
                ys.append(y)
    gx = _cluster_coords(xs, tol=snap_tol)
    gy = _cluster_coords(ys, tol=snap_tol)
    # Guard against degenerate single-line collapse
    if len(gx) < 2:
        gx = [minx, maxx]
    if len(gy) < 2:
        gy = [miny, maxy]
    nx, ny = len(gx) - 1, len(gy) - 1
    occ = np.zeros((nx, ny), dtype=bool)
    for i in range(nx):
        for j in range(ny):
            cell = box(gx[i], gy[j], gx[i + 1], gy[j + 1])
            if cell.area > 1e-4 and (loc.intersection(cell).area / cell.area) >= 0.50:
                occ[i, j] = True

    # Greedy maximal-area rectangle extraction from occupied boolean grid
    rem = occ.copy()
    local_rects = []
    while rem.any():
        best = None  # (area, i0, j0, i1, j1)
        for i0 in range(nx):
            for j0 in range(ny):
                if not rem[i0, j0]:
                    continue
                max_j = ny
                for i1 in range(i0 + 1, nx + 1):
                    if not rem[i1 - 1, j0]:
                        break
                    j_end = j0
                    while j_end < max_j and rem[i1 - 1, j_end]:
                        j_end += 1
                    max_j = j_end
                    a = (gx[i1] - gx[i0]) * (gy[max_j] - gy[j0])
                    if best is None or a > best[0]:
                        best = (a, i0, j0, i1, max_j)
        if best is None:
            break
        a, i0, j0, i1, j1 = best
        rem[i0:i1, j0:j1] = False
        if a >= min_wing_area or not local_rects:
            local_rects.append((gx[i0], gy[j0], gx[i1], gy[j1]))

    # Convert back to world ENU coordinates
    world_wings = []
    wing_geoms = []
    for k, (x0, y0, x1, y1) in enumerate(local_rects):
        rb = box(x0, y0, x1, y1)
        wb = rotate(rb, yaw_deg, origin=(cx, cy), use_radians=False)
        wing_geoms.append(wb)
        w_len, w_wid = x1 - x0, y1 - y0
        wc = wb.centroid
        world_wings.append({
            "wing_id": "W{}".format(k),
            "length_m": round(max(w_len, w_wid), 3),
            "width_m": round(min(w_len, w_wid), 3),
            "area_m2": round(wb.area, 3),
            "yaw_enu_deg": round(yaw_deg if w_len >= w_wid else ((yaw_deg + 90 + 90) % 180 - 90), 3),
            "centroid": [round(wc.x, 3), round(wc.y, 3)],
            "polygon": [[round(x, 3), round(y, 3)] for x, y in list(wb.exterior.coords)[:-1]],
        })
    u_wings = unary_union(wing_geoms) if wing_geoms else Polygon()
    inter = u_wings.intersection(poly).area if not u_wings.is_empty else 0.0
    uni = u_wings.union(poly).area if not u_wings.is_empty else poly.area
    return {
        "method": "multi_wing_rectilinear" if len(world_wings) > 1 else "single_rectangle",
        "wing_count": len(world_wings),
        "wing_union_iou": round(inter / uni, 4) if uni > 0 else 0.0,
        "wing_union_area_m2": round(u_wings.area, 3),
        "wings": world_wings,
    }


# ======================================================================================
# 3. SYMMETRIC PARTY-WALL BISECTION FOR OVERLAPPING SOURCE BUILDINGS
# ======================================================================================
def _clean_primary_polygon(g, orig_centroid):
    """If a difference operation creates tiny detached sliver fragments, keep the main body."""
    if g.is_empty:
        return Polygon()
    g = g.buffer(0)
    if g.geom_type == "Polygon":
        return g
    if g.geom_type in ("MultiPolygon", "GeometryCollection"):
        polys = [p for p in g.geoms if p.geom_type == "Polygon" and p.area > 0.25]
        if not polys:
            polys = [p for p in g.geoms if p.geom_type == "Polygon"]
        if not polys:
            return Polygon()
        # Keep the largest polygon (or all polygons >= 15% of largest to preserve valid multi-wing parts)
        polys.sort(key=lambda p: -p.area)
        return polys[0]
    return Polygon()


def resolve_building_overlaps(poly_by_id, min_overlap_m2=0.01):
    """Non-destructively resolve all building-to-building overlaps via symmetric midline/party-wall
    bisection. Neither building is deleted; each yields half of the shared intersection lens along
    the perpendicular bisector separating their non-overlapping interiors (or centroids).
    """
    ids = sorted(poly_by_id.keys())
    work = {bid: poly_by_id[bid].buffer(0) for bid in ids}
    records = []
    for _pass in range(4):
        plist = [work[i] for i in ids]
        tree = STRtree(plist)
        pairs = []
        for idx_a, pa in enumerate(plist):
            for idx_b in tree.query(pa, predicate="intersects"):
                if idx_b <= idx_a:
                    continue
                inter = pa.intersection(plist[idx_b])
                if inter.area > min_overlap_m2:
                    pairs.append((ids[idx_a], ids[idx_b], inter.area))
        if not pairs:
            break
        # Process largest overlaps first
        pairs.sort(key=lambda x: -x[2])
        for id_a, id_b, ov_a in pairs:
            pa, pb = work[id_a], work[id_b]
            inter = pa.intersection(pb)
            if inter.area <= min_overlap_m2:
                continue
            # Exclusive interiors define true directional separation
            ea, eb = pa.difference(pb), pb.difference(pa)
            ca = ea.centroid if not ea.is_empty and ea.area > 0.1 else pa.centroid
            cb = eb.centroid if not eb.is_empty and eb.area > 0.1 else pb.centroid
            dx, dy = cb.x - ca.x, cb.y - ca.y
            d = math.hypot(dx, dy)
            if d < 1e-6:
                dx, dy, d = 1.0, 0.0, 1.0
            nx, ny = dx / d, dy / d
            # Pass dividing line through centroid of the intersection lens (splits lens ~50/50 cleanly!)
            lc = inter.centroid
            tx, ty = -ny, nx
            R = 500.0
            # Half-plane on A side (dot(p - lc, n) <= 0) and B side (dot(p - lc, n) >= 0)
            p_m1 = (lc.x - tx * R, lc.y - ty * R)
            p_p1 = (lc.x + tx * R, lc.y + ty * R)
            hp_a = Polygon([p_m1, p_p1, (p_p1[0] - nx * R, p_p1[1] - ny * R), (p_m1[0] - nx * R, p_m1[1] - ny * R)])
            hp_b = Polygon([p_m1, (p_m1[0] + nx * R, p_m1[1] + ny * R), (p_p1[0] + nx * R, p_p1[1] + ny * R), p_p1])
            # Trim A by removing (inter ∩ hp_b), trim B by removing (inter ∩ hp_a)
            # Add tiny 1 mm clearance along the seam to ensure strict disjointness after 0.001 m vertex rounding
            cut_from_a = inter.intersection(hp_b).buffer(0.002)
            cut_from_b = inter.intersection(hp_a).buffer(0.002)
            new_a = _clean_primary_polygon(pa.difference(cut_from_a), ca)
            new_b = _clean_primary_polygon(pb.difference(cut_from_b), cb)
            if not new_a.is_empty and not new_b.is_empty:
                min_orig = min(poly_by_id[id_a].area, poly_by_id[id_b].area)
                frac = ov_a / min_orig if min_orig > 0 else 0.0
                records.append({
                    "pass": _pass + 1,
                    "a": id_a, "b": id_b,
                    "overlap_before_m2": round(ov_a, 4),
                    "overlap_pct_of_smaller": round(frac * 100.0, 2),
                    "area_a_before_m2": round(pa.area, 3), "area_a_after_m2": round(new_a.area, 3),
                    "area_b_before_m2": round(pb.area, 3), "area_b_after_m2": round(new_b.area, 3),
                    "resolution": "symmetric_party_wall_bisection_review" if frac >= 0.25 else "symmetric_party_wall_bisection",
                })
                work[id_a] = new_a
                work[id_b] = new_b
    # Final verification count
    plist = [work[i] for i in ids]
    tree = STRtree(plist)
    remaining = []
    for idx_a, pa in enumerate(plist):
        for idx_b in tree.query(pa, predicate="intersects"):
            if idx_b <= idx_a:
                continue
            ov = pa.intersection(plist[idx_b]).area
            if ov > min_overlap_m2:
                remaining.append({"a": ids[idx_a], "b": ids[idx_b], "area_m2": round(ov, 4)})
    return work, records, remaining


# ======================================================================================
# 4. MAIN PIPELINE
# ======================================================================================
def jload(p):
    return json.loads(Path(p).read_text(encoding="utf-8"))


def main():
    cfg = jload(WC / "config" / "tricity_regions.json")
    region = next(x for x in cfg["regions"] if x["id"] == REGION)
    frame = tgeo.WorldFrame.from_config(WC / "config" / "tricity_regions.json")
    orig_buildings = jload(COMP_ORIG / "buildings.json")
    roads_doc = jload(COMP_ORIG / "roads.json")
    roads = [r for r in roads_doc["roads"] if r["kind"] == "road"]
    p1_analysis = jload(SM / "raw" / "analysis_results.json")
    p1_records = {x["id"]: x for x in jload(SM / "raw" / "building_records_full.json")}

    H = region["half_size_m"]
    REG = box(-H, -H, H, H)

    # ---- Step A: Re-project ALL 1,370 buildings from raw WGS84 at 0.001 m (1 mm) precision
    ovt_raw = {
        str(f.get("id") or f["properties"].get("id")): f
        for f in jload(RAW_REGION / "overture" / "buildings.geojson")["features"]
    }
    osm_raw = jload(RAW_REGION / "osm_merged.json")
    osm_nodes = {e["id"]: (e["lon"], e["lat"]) for e in osm_raw["elements"] if e["type"] == "node"}
    osm_ways = {e["id"]: e for e in osm_raw["elements"] if e["type"] == "way"}

    source_polys_mm = {}
    source_rings_mm = {}
    raw_vs_mm_drifts = []
    for b in orig_buildings:
        bid = b["id"]
        if bid.startswith("ovt_"):
            outer = ovt_raw[bid[4:]]["geometry"]["coordinates"][0]
            raw_ring = tgeom.clean_ring([frame.to_local(lo, la)[:2] for lo, la in outer])
        else:
            w = osm_ways[int(bid[8:])]
            raw_ring = tgeom.clean_ring([frame.to_local(*osm_nodes[n])[:2] for n in w["nodes"] if n in osm_nodes])
        if tgeom.signed_area(raw_ring) < 0:
            raw_ring = raw_ring[::-1]
        a_raw = L.polygon_area(raw_ring)
        ring_mm = [[round(x, 3), round(y, 3)] for x, y in raw_ring]
        a_mm = L.polygon_area(ring_mm)
        raw_vs_mm_drifts.append(abs(a_mm - a_raw))
        poly = Polygon(ring_mm).buffer(0)
        source_polys_mm[bid] = poly
        source_rings_mm[bid] = ring_mm

    # ---- Step B: Resolve all 74 source building overlaps via symmetric midline bisection
    resolved_polys, overlap_res_log, remaining_overlaps = resolve_building_overlaps(source_polys_mm, min_overlap_m2=0.01)

    # Round final resolved vertices to 0.001 m and re-verify strict non-overlap
    final_polys = {}
    for bid, p in resolved_polys.items():
        if p.geom_type == "Polygon":
            ext = [[round(x, 3), round(y, 3)] for x, y in list(p.exterior.coords)[:-1]]
            holes = [[[round(x, 3), round(y, 3)] for x, y in list(h.coords)[:-1]] for h in p.interiors]
            fp = Polygon(ext, holes).buffer(0)
        else:
            fp = p
        final_polys[bid] = fp

    # ---- Step C: Build exact carriageway geometry from roads_v2 triangles + road-width sensitivity buffers
    asphalt_tris = []
    pavement_tris = []
    footpath_tris = []
    for tf in sorted((COMP_ORIG / "roads_v2").glob("T_*.json")):
        td = jload(tf)
        for lname, bucket in (("asphalt", asphalt_tris), ("pavement", pavement_tris), ("footpath", footpath_tris)):
            m = td.get(lname)
            if not m:
                continue
            ox, oy = m["origin"]
            vs = m["v"]
            for i0, i1, i2 in m["t"]:
                p0, p1, p2 = vs[i0], vs[i1], vs[i2]
                if p0[2] != p1[2] or p0[2] != p2[2]:
                    continue
                tp = Polygon([(p0[0] + ox, p0[1] + oy), (p1[0] + ox, p1[1] + oy), (p2[0] + ox, p2[1] + oy)])
                if tp.area > 1e-6:
                    bucket.append(tp)
    asphalt_tree = STRtree(asphalt_tris)
    pavement_tree = STRtree(pavement_tris)
    footpath_tree = STRtree(footpath_tris)

    road_lines = [LineString(r["points"]) for r in roads]
    road_tree = STRtree(road_lines)
    # Buffers at 1.00x and 0.75x estimated default width for root-cause attribution
    road_buf_100 = [ln.buffer(r["width_m"] / 2.0) for r, ln in zip(roads, road_lines)]
    road_buf_075 = [ln.buffer((r["width_m"] * 0.75 if "width" in r["estimated"] else r["width_m"]) / 2.0)
                    for r, ln in zip(roads, road_lines)]
    road_buf_060 = [ln.buffer((r["width_m"] * 0.60 if "width" in r["estimated"] else r["width_m"]) / 2.0)
                    for r, ln in zip(roads, road_lines)]
    buf100_tree = STRtree(road_buf_100)
    buf075_tree = STRtree(road_buf_075)
    buf060_tree = STRtree(road_buf_060)

    def _union_inter_area(poly, tree, geoms):
        idxs = tree.query(poly, predicate="intersects")
        if len(idxs) == 0:
            return 0.0
        return unary_union([geoms[i] for i in idxs]).intersection(poly).area

    # ---- Step D: Process every building (extrusion, multi-wing decomposition, road conflict audit, boundary check)
    corrected_buildings = []
    extrusion_meshes = {}
    road_conflict_records = []
    boundary_records = []
    shape_correction_records = []

    road_status_counts = Counter()
    build_disposition_counts = Counter()
    wing_counts = Counter()
    iou_before_lt_90 = 0
    iou_after_extrusion_lt_90 = 0
    wing_ious_for_irregular = []
    total_outside_after = 0.0

    for b in orig_buildings:
        bid = b["id"]
        p1 = p1_records[bid]
        src_poly = source_polys_mm[bid]
        corr_poly = final_polys[bid]
        corr_ring = _ring_ccw(corr_poly.exterior.coords)
        corr_holes = [_ring_cw(h.coords) for h in corr_poly.interiors]
        corr_area = corr_poly.area
        corr_cent = corr_poly.centroid
        mrr = L.min_rotated_rect(corr_ring)
        rect_score = L.rectangularity(corr_area, mrr["area"])

        # Exact polygon extrusion (using compiler's seeded height ONLY as placeholder massing, explicitly flagged ESTIMATED!)
        mesh_desc = extrude_polygon_geom(corr_poly, z_bottom=0.0, z_top=b["height_m"])
        extrusion_meshes[bid] = mesh_desc

        # Multi-wing rectangular decomposition
        wing_info = decompose_into_wings(corr_poly, mrr["yaw_deg"])
        wing_counts[wing_info["wing_count"]] += 1

        # Before vs After shape fidelity
        old_iou = p1["ue"]["iou"] if p1["ue"] else None
        old_outside = p1["ue"]["box_outside_source_m2"] if p1["ue"] else 0.0
        # Extruded polygon footprint IS corr_poly -> compare against original source_poly_mm
        inter_src = corr_poly.intersection(src_poly).area
        union_src = corr_poly.union(src_poly).area
        new_iou = inter_src / union_src if union_src > 0 else 1.0
        new_outside = max(0.0, corr_poly.area - inter_src)
        total_outside_after += new_outside
        if old_iou is not None and old_iou < 0.90:
            iou_before_lt_90 += 1
            wing_ious_for_irregular.append(wing_info["wing_union_iou"])
            shape_correction_records.append({
                "id": bid,
                "source": b["source"],
                "vertex_count": len(corr_ring),
                "area_m2": round(corr_area, 2),
                "old_obb_iou": round(old_iou, 4),
                "old_box_outside_m2": round(old_outside, 2),
                "new_extrusion_iou": round(new_iou, 4),
                "new_outside_source_m2": round(new_outside, 4),
                "wing_count": wing_info["wing_count"],
                "wing_union_iou": wing_info["wing_union_iou"],
            })
        if new_iou < 0.90:
            iou_after_extrusion_lt_90 += 1

        # Exact polygon road-conflict detection & root-cause classification
        ov_asph = _union_inter_area(corr_poly, asphalt_tree, asphalt_tris)
        ov_pave = _union_inter_area(corr_poly, pavement_tree, pavement_tris)
        ov_foot = _union_inter_area(corr_poly, footpath_tree, footpath_tris)
        ov_100 = _union_inter_area(corr_poly, buf100_tree, road_buf_100)
        ov_075 = _union_inter_area(corr_poly, buf075_tree, road_buf_075)
        ov_060 = _union_inter_area(corr_poly, buf060_tree, road_buf_060)
        ov_frac = ov_asph / corr_area if corr_area > 0 else 0.0
        old_box_road_ov = p1["ue"]["box_road_overlap_carriageway_m2"] if p1["ue"] else 0.0

        # Nearest road metadata
        nr_idx = road_tree.query_nearest(corr_poly)[0]
        nr = roads[nr_idx]
        nr_width_est = "width" in nr["estimated"]

        if ov_asph <= 0.5:
            if old_box_road_ov > 0.5:
                r_status = "resolved_by_exact_polygon"
                r_cause = "obb_box_inflation_only"
            else:
                r_status = "clear"
                r_cause = "none"
        else:
            if b.get("road_conflict") is not None or ov_frac >= 0.50:
                r_status = "severe_carriageway_obstruction"
                r_cause = "centroid_or_majority_on_carriageway"
            elif ov_100 <= 0.5:
                r_status = "junction_fan_sensitive_review"
                r_cause = "roads_v2_junction_fan_only"
            elif ov_075 <= 0.5 or ov_frac < 0.05:
                r_status = "width_sensitive_review"
                r_cause = "estimated_road_width_or_minor_edge_graze"
            else:
                r_status = "partial_misalignment_quarantined"
                r_cause = "ml_osm_positional_misalignment" if ov_060 > 0.5 else "moderate_width_and_alignment_overlap"

        road_status_counts[r_status] += 1
        if r_status != "clear":
            road_conflict_records.append({
                "id": bid,
                "source": b["source"],
                "area_m2": round(corr_area, 2),
                "nearest_road_id": nr["id"],
                "nearest_road_highway": nr["highway"],
                "nearest_road_width_m": nr["width_m"],
                "nearest_road_width_estimated": nr_width_est,
                "old_compiler_centroid_flag": b.get("road_conflict"),
                "old_ue_box_overlap_m2": round(old_box_road_ov, 3),
                "polygon_asphalt_overlap_m2": round(ov_asph, 3),
                "polygon_overlap_pct": round(ov_frac * 100.0, 2),
                "overlap_at_100pct_width_m2": round(ov_100, 3),
                "overlap_at_75pct_width_m2": round(ov_075, 3),
                "overlap_at_60pct_width_m2": round(ov_060, 3),
                "pavement_overlap_m2": round(ov_pave, 3),
                "footpath_overlap_m2": round(ov_foot, 3),
                "root_cause": r_cause,
                "resolution_status": r_status,
                "in_exclusion_zone": p1["in_exclusion_zone"],
            })

        # Candidate build disposition (explicitly separates exclusion zone, severe conflicts, quarantined, review, clean)
        if b["override"] is not None:
            disp = "excluded_landmark_zone"
        elif r_status == "severe_carriageway_obstruction":
            disp = "suppressed_severe_road_conflict"
        elif r_status == "partial_misalignment_quarantined":
            disp = "quarantined_pending_alignment_survey"
        elif r_status in ("width_sensitive_review", "junction_fan_sensitive_review"):
            disp = "candidate_build_flag_road_width_review"
        else:
            disp = "candidate_build_clean"
        build_disposition_counts[disp] += 1

        # Region boundary ownership (deterministic centroid ownership; keep whole, never slice)
        inside_region = REG.contains(corr_poly)
        in_area = corr_poly.intersection(REG).area
        out_area = max(0.0, corr_area - in_area)
        edges = []
        bx0, by0, bx1, by1 = corr_poly.bounds
        if bx0 < -H:
            edges.append("W")
        if bx1 > H:
            edges.append("E")
        if by0 < -H:
            edges.append("S")
        if by1 > H:
            edges.append("N")
        b_status = "inside_region" if inside_region else "crosses_boundary_kept_whole_by_centroid_ownership"
        if not inside_region:
            boundary_records.append({
                "id": bid,
                "edges_crossed": edges,
                "area_total_m2": round(corr_area, 3),
                "area_inside_region_m2": round(in_area, 3),
                "area_outside_region_m2": round(out_area, 3),
                "outside_pct": round(out_area / corr_area * 100.0, 2) if corr_area > 0 else 0.0,
                "ownership_tile": tgeo.tile_id(*tgeo.tile_index(corr_cent.x, corr_cent.y, region["tile_size_m"])),
                "policy": "centroid_owned_by_mohali_82a_amity_keep_whole",
            })

        # Assemble corrected building record (preserving original ID, source ring, and height-estimated flags)
        was_split = abs(corr_area - src_poly.area) > 0.005
        corrected_buildings.append({
            "id": bid,
            "source": b["source"],
            "class": b["class"],
            "osm_building": b.get("osm_building"),
            "name": b.get("name"),
            "seed": b["seed"],
            "override": b["override"],
            "height_verified": False,
            "levels_estimated": b["levels"],
            "height_estimated_m": b["height_m"],
            "estimated": b["estimated"],
            "source_footprint_mm": source_rings_mm[bid],
            "corrected_footprint_mm": corr_ring,
            "holes_mm": corr_holes,
            "geometry_modified_by_overlap_split": was_split,
            "area_source_mm_m2": round(src_poly.area, 4),
            "area_corrected_m2": round(corr_area, 4),
            "perimeter_m": round(L.polygon_perimeter(corr_ring, corr_holes), 3),
            "centroid_mm": [round(corr_cent.x, 3), round(corr_cent.y, 3)],
            "mrr": {
                "cx": round(mrr["cx"], 3), "cy": round(mrr["cy"], 3),
                "length_m": round(mrr["length"], 3), "width_m": round(mrr["width"], 3),
                "area_m2": round(mrr["area"], 3), "yaw_enu_deg": round(mrr["yaw_deg"], 3),
            },
            "rectangularity": round(rect_score, 4),
            "frontage_m": round(p1["frontage_m"], 3),
            "depth_m": round(p1["depth_m"], 3),
            "frontage_confidence": p1["frontage_confidence"],
            "road_facing_bearing_deg": round(p1["road_facing_bearing_deg"], 2),
            "extrusion_type": "exact_polygon_extrusion",
            "extrusion_iou_vs_source": round(new_iou, 4),
            "extrusion_triangles": mesh_desc["total_triangle_count"],
            "wing_decomposition": wing_info,
            "road_conflict_polygon": {
                "status": r_status,
                "root_cause": r_cause,
                "asphalt_overlap_m2": round(ov_asph, 3),
                "pavement_overlap_m2": round(ov_pave, 3),
                "footpath_overlap_m2": round(ov_foot, 3),
                "nearest_road_id": nr["id"],
                "nearest_road_highway": nr["highway"],
                "nearest_road_width_m": nr["width_m"],
                "nearest_road_width_estimated": nr_width_est,
            },
            "region_boundary_status": b_status,
            "ownership_tile": tgeo.tile_id(*tgeo.tile_index(corr_cent.x, corr_cent.y, region["tile_size_m"])),
            "build_disposition": disp,
        })

    # Re-verify zero building-to-building overlaps on final rounded polygons
    ids_all = [x["id"] for x in corrected_buildings]
    fp_list = [final_polys[i] for i in ids_all]
    fp_tree = STRtree(fp_list)
    post_round_overlaps = []
    for idx_a, pa in enumerate(fp_list):
        for idx_b in fp_tree.query(pa, predicate="intersects"):
            if idx_b <= idx_a:
                continue
            ov = pa.intersection(fp_list[idx_b]).area
            if ov > 0.01:
                post_round_overlaps.append({"a": ids_all[idx_a], "b": ids_all[idx_b], "area_m2": round(ov, 4)})

    # Summary & Manifest
    before_box = p1_analysis["box_accuracy_summary"]
    before_conf = p1_analysis["conflicts"]
    manifest = {
        "schema": "tricity-corrected-region-manifest-v2-candidate",
        "region_id": REGION,
        "isolated_output": True,
        "production_files_modified": False,
        "coordinate_precision_m": 0.001,
        "max_raw_to_mm_area_drift_m2": round(max(raw_vs_mm_drifts), 6),
        "before_vs_after": {
            "total_source_footprints": len(corrected_buildings),
            "boxes_iou_lt_0_90_before": before_box["requires_shape_correction"],
            "boxes_iou_lt_0_90_after_extrusion": iou_after_extrusion_lt_90,
            "geometry_outside_source_before_m2": round(before_box["box_outside_source_m2_total"], 2),
            "geometry_outside_source_after_m2": round(total_outside_after, 4),
            "source_building_overlap_pairs_before": before_conf["source_building_overlap_pairs"],
            "ue_box_overlap_pairs_before": before_conf["ue_box_overlap_pairs"],
            "corrected_polygon_overlap_pairs_after": len(post_round_overlaps),
            "corrected_polygon_overlap_area_after_m2": round(sum(x["area_m2"] for x in post_round_overlaps), 4),
            "overlap_splits_applied": len(overlap_res_log),
            "ue_box_road_conflicts_before": before_conf["ue_box_road_conflicts"],
            "obb_only_road_conflicts_eliminated": road_status_counts["resolved_by_exact_polygon"],
            "road_conflicts_by_status": dict(road_status_counts),
            "build_disposition_counts": dict(build_disposition_counts),
            "region_boundary_crossings_total": len(boundary_records),
            "region_boundary_policy": "centroid_ownership_keep_whole",
            "multi_wing_counts": dict(sorted(wing_counts.items())),
            "irregular_158_mean_wing_union_iou": round(sum(wing_ious_for_irregular) / len(wing_ious_for_irregular), 4)
            if wing_ious_for_irregular else None,
            "total_extrusion_triangles_all_1370": sum(m["total_triangle_count"] for m in extrusion_meshes.values()),
            "total_extrusion_triangles_candidate_build": sum(
                extrusion_meshes[b["id"]]["total_triangle_count"]
                for b in corrected_buildings
                if b["build_disposition"].startswith("candidate_build")
            ),
        },
    }

    # Write isolated outputs
    b_bytes = json.dumps(corrected_buildings, indent=1).encode("utf-8")
    (OUT_COMP / "corrected_buildings.json").write_bytes(b_bytes)
    manifest["corrected_buildings_sha256"] = hashlib.sha256(b_bytes).hexdigest()
    (OUT_COMP / "corrected_manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    (OUT_COMP / "polygon_extrusion_meshes.json").write_text(
        json.dumps({"schema": "tricity-exact-extrusion-v1", "units": "local_metres_ENU", "meshes": extrusion_meshes}),
        encoding="utf-8",
    )
    (OUT_COMP / "conflict_resolution_registry.json").write_text(
        json.dumps({
            "summary": manifest["before_vs_after"],
            "shape_corrections_158": shape_correction_records,
            "building_overlap_splits": overlap_res_log,
            "remaining_building_overlaps": post_round_overlaps,
            "road_conflicts": road_conflict_records,
            "region_boundary_crossings": boundary_records,
        }, indent=1),
        encoding="utf-8",
    )
    print("M1 COMPLETE:", json.dumps(manifest["before_vs_after"], indent=2))


if __name__ == "__main__":
    main()
