"""WorldCompiler Phase 1 - geographical mathematics and building box capacity audit (READ-ONLY).

    WorldCompiler/.venv/Scripts/python.exe design/SpatialMathematics/scripts/analyze_world.py

Reads compiled region data, raw OSM / Overture / DEM, and the read-only Unreal dumps in ../raw/.
Writes machine-readable outputs into design/SpatialMathematics/ and an intermediate
raw/analysis_results.json + raw/layers.pkl consumed by the visualisation and report scripts.
Never writes outside design/SpatialMathematics/.
"""
import csv
import json
import math
import pickle
import statistics
import sys
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np
import shapely
from pyproj import Geod, Proj, Transformer
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import nearest_points, unary_union
from shapely.strtree import STRtree

HERE = Path(__file__).resolve().parent
SM = HERE.parent                                  # design/SpatialMathematics
WC = SM.parent.parent                             # WorldCompiler
RAW = SM / "raw"
sys.path.insert(0, str(WC))
sys.path.insert(0, str(HERE))
import spatial_lib as L                           # noqa: E402
from tricity import geo as tgeo                   # noqa: E402

REGION = "mohali_82a_amity"
COMP = WC / "WorldData" / "Compiled" / REGION
RAWD = WC / "WorldData" / "Raw" / REGION

# ------------------------------------------------------------------ configurable thresholds (documented in reports)
CFG = {
    "iou_accurate": 0.95, "iou_inaccurate": 0.90, "iou_severe": 0.75,
    "road_overlap_min_m2": 0.5, "building_overlap_min_m2": 0.01,
    "rect_rectangular": 0.90, "rect_near": 0.80, "square_ar": 1.25, "narrow_frontage_m": 6.0, "deep_ratio": 2.0,
    "frontage_conf_high_deg": 20.0, "frontage_conf_med_deg": 35.0,
    "floor_heights_m": [3.0, 3.2, 3.5],
    "pg": {"bw": 8.0, "bd": 14.0, "plot_w": 10.0, "plot_d": 20.0, "front": 5.0, "side": 1.0, "rear": 1.0,
           "rect_min": 0.85, "gate_track_outside_m": 3.6},
    "area_bins": [0, 25, 50, 75, 100, 125, 150, 200, 300, 500, 1000, float("inf")],
    "len_bins": [0, 4, 6, 8, 10, 12, 15, 20, 30, 50, float("inf")],
}
BIN_LABELS = ["<25", "25-50", "50-75", "75-100", "100-125", "125-150", "150-200", "200-300", "300-500", "500-1000",
              ">1000"]
LEN_LABELS = ["<4", "4-6", "6-8", "8-10", "10-12", "12-15", "15-20", "20-30", "30-50", ">50"]


def jload(p):
    return json.loads(Path(p).read_text(encoding="utf-8"))


def r(x, n=3):
    if x is None or (isinstance(x, float) and (math.isnan(x) or math.isinf(x))):
        return None
    return round(float(x), n)


def bin_of(v, edges, labels):
    for i in range(len(edges) - 1):
        if edges[i] <= v < edges[i + 1]:
            return labels[i]
    return labels[-1]


def pct(vals, ps=(1, 5, 10, 25, 50, 75, 90, 95, 99)):
    a = np.asarray([v for v in vals if v is not None], dtype=float)
    if a.size == 0:
        return {}
    return {"P{}".format(p): r(np.percentile(a, p), 3) for p in ps} | {"min": r(a.min()), "max": r(a.max()),
                                                                      "mean": r(a.mean()), "n": int(a.size)}


# =====================================================================================================
def main():
    cfg = jload(WC / "config" / "tricity_regions.json")
    region = next(x for x in cfg["regions"] if x["id"] == REGION)
    frame = tgeo.WorldFrame.from_config(WC / "config" / "tricity_regions.json")
    manifest = jload(COMP / "manifest.json")
    buildings = jload(COMP / "buildings.json")
    roads = jload(COMP / "roads.json")
    landuse = jload(COMP / "landuse.json")
    overrides = jload(WC / "config" / "landmark_overrides.json")
    ue = jload(RAW / "ue_dump.json")
    ue2 = jload(RAW / "ue_dump_pass2.json")
    H = region["half_size_m"]
    T = region["tile_size_m"]
    REG = box(-H, -H, H, H)
    res = {"config": CFG, "region": region}

    # =================================================================== 1. COORDINATE STANDARD
    coord = {}
    tr = Transformer.from_crs("EPSG:4326", "EPSG:32643", always_xy=True)
    o = cfg["world_origin"]
    e_py, n_py = tr.transform(o["lon"], o["lat"])
    coord["origin"] = {"lat": o["lat"], "lon": o["lon"], "elevation_m_config": o["elevation_m"],
                       "easting_tricity_geo": frame.e0, "northing_tricity_geo": frame.n0,
                       "easting_pyproj": e_py, "northing_pyproj": n_py,
                       "diff_mm": [r((frame.e0 - e_py) * 1000, 4), r((frame.n0 - n_py) * 1000, 4)]}
    # every raw Overture vertex through both projections
    ovt = jload(RAWD / "overture" / "buildings.geojson")
    lons, lats = [], []
    for f in ovt["features"]:
        for lon, lat in f["geometry"]["coordinates"][0]:
            lons.append(lon)
            lats.append(lat)
    E_py, N_py = tr.transform(np.array(lons), np.array(lats))
    E_tg = np.array([tgeo.lonlat_to_utm(lo, la)[0] for lo, la in zip(lons, lats)])
    N_tg = np.array([tgeo.lonlat_to_utm(lo, la)[1] for lo, la in zip(lons, lats)])
    dproj = np.hypot(E_py - E_tg, N_py - N_tg)
    coord["projection_crosscheck_overture_vertices"] = {"vertices": len(lons), "max_diff_mm": r(dproj.max() * 1000, 6),
                                                        "mean_diff_mm": r(dproj.mean() * 1000, 6)}
    # round trip
    rt = []
    for lo, la in zip(lons[::50], lats[::50]):
        e, n = tgeo.lonlat_to_utm(lo, la)
        lo2, la2 = tgeo.utm_to_lonlat(e, n)
        rt.append(max(abs(lo2 - lo), abs(la2 - la)))
    coord["round_trip_max_deg"] = max(rt)
    # stored footprints vs re-projection of raw Overture rings
    ovt_by_id = {str(f.get("id") or f["properties"].get("id")): f for f in ovt["features"]}
    errs = []
    for b in buildings:
        if not b["id"].startswith("ovt_"):
            continue
        f = ovt_by_id.get(b["id"][4:])
        ring = [frame.to_local(lo, la)[:2] for lo, la in f["geometry"]["coordinates"][0]]
        stored = b["footprint"]
        # nearest-vertex distance (orientation independent)
        for p in stored:
            errs.append(min(math.hypot(p[0] - q[0], p[1] - q[1]) for q in ring))
    coord["stored_vs_reprojected_overture"] = {"vertices": len(errs), "max_err_m": r(max(errs), 5),
                                               "mean_err_m": r(sum(errs) / len(errs), 5),
                                               "note": "stored footprints are rounded to 0.01 m; expected max 0.00707 m"}
    # OSM building vertices
    osm = jload(RAWD / "osm_merged.json")
    nodes = {e["id"]: (e["lon"], e["lat"]) for e in osm["elements"] if e["type"] == "node"}
    ways = {e["id"]: e for e in osm["elements"] if e["type"] == "way"}
    oerr = []
    for b in buildings:
        if not b["id"].startswith("osm_way_"):
            continue
        w = ways[int(b["id"][8:])]
        ring = [frame.to_local(*nodes[n])[:2] for n in w["nodes"] if n in nodes]
        for p in b["footprint"]:
            oerr.append(min(math.hypot(p[0] - q[0], p[1] - q[1]) for q in ring))
    coord["stored_vs_reprojected_osm"] = {"vertices": len(oerr), "max_err_m": r(max(oerr), 5)}
    # point scale factor and distance tests
    pj = Proj("EPSG:32643")
    fac = pj.get_factors(o["lon"], o["lat"])
    k = fac.meridional_scale
    R_E = 6371000.0
    dem_h = 300.0
    coord["scale"] = {"utm_point_scale_k_at_origin": k, "parallel_scale": fac.parallel_scale,
                      "meridian_convergence_deg": fac.meridian_convergence,
                      "grid_vs_ellipsoid_ppm": (k - 1) * 1e6, "grid_vs_ellipsoid_cm_per_km": (k - 1) * 1e5,
                      "assumed_orthometric_height_m": dem_h,
                      "elevation_factor": R_E / (R_E + dem_h),
                      "combined_factor": k * R_E / (R_E + dem_h),
                      "combined_cm_per_km": (k * R_E / (R_E + dem_h) - 1) * 1e5,
                      "note": "geoid undulation not applied (no offline geoid grid); its effect on the elevation factor is < 1e-5"}
    geod = Geod(ellps="WGS84")
    # actual Unreal building actor positions (used for UU distance)
    bld_actor = {a["label"][9:]: a for a in ue["master_actors"] if a["label"].startswith("TRC_Bldg_")}
    tests = []

    def dist_test(name, p_local, q_local, ue_pts=None):
        lo1, la1, _ = frame.to_geo(*p_local)
        lo2, la2, _ = frame.to_geo(*q_local)
        _, _, gd = geod.inv(lo1, la1, lo2, la2)
        grid = math.dist(p_local, q_local)
        rec = {"name": name, "p_local_m": [r(x, 3) for x in p_local], "q_local_m": [r(x, 3) for x in q_local],
               "geodesic_m": r(gd, 4), "utm_local_m": r(grid, 4), "grid_minus_geodesic_m": r(grid - gd, 5),
               "ppm": r((grid / gd - 1) * 1e6, 3)}
        if ue_pts:
            (X1, Y1), (X2, Y2) = ue_pts
            uu = math.hypot(X2 - X1, Y2 - Y1)
            rec["unreal_uu"] = r(uu, 3)
            rec["unreal_m"] = r(uu / 100.0, 5)
            rec["unreal_minus_local_m"] = r(uu / 100.0 - grid, 5)
        tests.append(rec)
    lm = manifest["landmarks_in_region"]
    dist_test("origin -> Sector_82A node", (0, 0), tuple(lm["Sector_82A"]["local_m"]))
    dist_test("origin -> Sector_83A node", (0, 0), tuple(lm["Sector_83A"]["local_m"]))
    dist_test("region SW corner -> NE corner", (-H, -H), (H, H))
    dist_test("region W edge -> E edge (y=0)", (-H, 0), (H, 0))
    dist_test("region S edge -> N edge (x=0)", (0, -H), (0, H))
    # far apart building actors: compare actor positions vs compiled OBB centres
    rep = sorted([b for b in buildings if b["id"] in bld_actor], key=lambda b: b["obb"]["cx"] + b["obb"]["cy"])
    for b1, b2 in ((rep[0], rep[-1]), (rep[len(rep) // 3], rep[2 * len(rep) // 3])):
        a1, a2 = bld_actor[b1["id"]], bld_actor[b2["id"]]
        dist_test("building actor {} -> {}".format(b1["id"][:16], b2["id"][:16]),
                  (b1["obb"]["cx"], b1["obb"]["cy"]), (b2["obb"]["cx"], b2["obb"]["cy"]),
                  ((a1["location"][0], a1["location"][1]), (a2["location"][0], a2["location"][1])))
    coord["distance_tests"] = tests
    coord["unreal"] = {"world_to_meters": ue["master_world_settings"]["world_to_meters"],
                       "game_mode_override": ue["master_world_settings"]["game_mode_override"],
                       "tile_size_m": T, "tile_size_uu": L.m_to_uu(T),
                       "engine": ue["engine"]}
    res["coordinates"] = coord

    # =================================================================== 2. UNREAL ACTOR INVENTORY + EXTENTS
    actors = ue["master_actors"]

    def cat(a):
        lb = a["label"]
        if lb.startswith("TRC_"):
            return lb[4:].split("_")[0]
        return a["class"]
    cats = Counter(cat(a) for a in actors)
    ext = {}
    for name, sel in (("all_actors", lambda a: True),
                      ("generated_content_excl_remote_markers", lambda a: cat(a) in ("Bldg", "RoadMesh", "Lane", "Land", "Ground")),
                      ("buildings", lambda a: cat(a) == "Bldg"), ("road_meshes", lambda a: cat(a) == "RoadMesh"),
                      ("lanes", lambda a: cat(a) == "Lane"), ("landuse_slabs", lambda a: cat(a) == "Land"),
                      ("ground_slab", lambda a: cat(a) == "Ground"), ("markers_labels", lambda a: cat(a) in ("Marker", "Label"))):
        mins, maxs = [1e18] * 3, [-1e18] * 3
        n = 0
        for a in actors:
            if not sel(a) or "world_aabb" not in a:
                continue
            oo, ee = a["world_aabb"]["origin"], a["world_aabb"]["extent"]
            if max(ee) > 1e7:          # sky/atmosphere infinite bounds
                continue
            n += 1
            for i in range(3):
                mins[i] = min(mins[i], oo[i] - ee[i])
                maxs[i] = max(maxs[i], oo[i] + ee[i])
        if n:
            ext[name] = {"n": n, "min_uu": [r(x, 2) for x in mins], "max_uu": [r(x, 2) for x in maxs],
                         "min_local_m": [r(mins[0] / 100, 3), r(-maxs[1] / 100, 3), r(mins[2] / 100, 3)],
                         "max_local_m": [r(maxs[0] / 100, 3), r(-mins[1] / 100, 3), r(maxs[2] / 100, 3)],
                         "size_m": [r((maxs[i] - mins[i]) / 100, 3) for i in range(3)]}
    ground = next(a for a in actors if cat(a) == "Ground")
    res["unreal_inventory"] = {"actor_counts": dict(cats), "wp_actor_descs": len(ue["master_actor_descs"]),
                               "wp_hlod_descs": sum(1 for d in ue["master_actor_descs"] if "HLOD" in d["class"]),
                               "extents": ext, "landscape_actors": sum(1 for a in actors if "Landscape" in a["class"]),
                               "ground_slab": {"location": ground["location"], "scale": ground["scale"],
                                               "size_m": [ground["scale"][0], ground["scale"][1], ground["scale"][2]],
                                               "top_z_uu": ground["location"][2] + ground["scale"][2] * 50}}

    # =================================================================== 3. TERRAIN (DEM, informational)
    terrain = {"tricity_master_landscape_actors": res["unreal_inventory"]["landscape_actors"]}
    try:
        import rasterio
        dem_p = WC / "WorldData" / "Raw" / "dem" / "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif"
        with rasterio.open(dem_p) as ds:
            xs = np.arange(-H + 5, H, 10.0)
            pts_ll = [frame.to_geo(x, y)[:2] for y in xs for x in xs]
            vals = np.array([v[0] for v in ds.sample(pts_ll)], dtype=float)
            terrain["dem"] = {"file": str(dem_p.relative_to(WC)).replace("\\", "/"), "product": "Copernicus GLO-30 DSM",
                              "vertical_datum": "EGM2008 (EPSG:3855)", "horizontal": "EPSG:4326",
                              "sample_spacing_m": 10.0, "samples": int(vals.size),
                              "min_m": r(vals.min()), "max_m": r(vals.max()), "mean_m": r(vals.mean()),
                              "p05_m": r(np.percentile(vals, 5)), "p50_m": r(np.percentile(vals, 50)),
                              "p95_m": r(np.percentile(vals, 95)), "relief_p05_p95_m": r(np.percentile(vals, 95) - np.percentile(vals, 5))}
            o_val = list(ds.sample([(o["lon"], o["lat"])]))[0][0]
            terrain["dem"]["origin_value_m"] = r(float(o_val))
            cents = [frame.to_geo(*b["centroid"])[:2] for b in buildings]
            bvals = [float(v[0]) for v in ds.sample(cents)]
            for b, v in zip(buildings, bvals):
                b["_dem"] = v
    except Exception as exc:
        terrain["dem_error"] = str(exc)
    res["terrain"] = terrain

    # =================================================================== 4. LAYERS (local metres)
    tri_layers = defaultdict(list)
    for f in sorted((COMP / "roads_v2").glob("T_*.json")):
        t = jload(f)
        for layer, m in t.items():
            ox, oy = m["origin"]
            v = m["v"]
            for a, b_, c in m["t"]:
                pa, pb, pc = v[a], v[b_], v[c]
                if pa[2] != pb[2] or pa[2] != pc[2]:
                    continue                                  # vertical kerb faces: no ground area
                poly = Polygon([(pa[0] + ox, pa[1] + oy), (pb[0] + ox, pb[1] + oy), (pc[0] + ox, pc[1] + oy)])
                if poly.area > 1e-6:
                    tri_layers[layer].append(poly)
    layers = {}
    tri_area_sum = {}
    for layer, polys in tri_layers.items():
        tri_area_sum[layer] = sum(p.area for p in polys)
        layers[layer] = unary_union(polys).buffer(0)
    lu_cls = defaultdict(list)
    for lu in landuse["landuse"]:
        lu_cls[lu["class"]].append(Polygon(lu["ring"]).buffer(0))
    for c, ps in lu_cls.items():
        layers["lu_" + c] = unary_union(ps)
    zones = []
    for z in overrides["exclusion_zones"]:
        zx, zy, _ = frame.to_local(z["center"]["lon"], z["center"]["lat"])
        zones.append({"id": z["id"], "center_local_m": [r(zx), r(zy)], "radius_m": z["radius_m"],
                      "geom": Point(zx, zy).buffer(z["radius_m"], 1024)})
    layers["exclusion"] = unary_union([z["geom"] for z in zones])
    bpolys = {b["id"]: Polygon(b["footprint"]) for b in buildings}
    layers["buildings_all"] = unary_union(list(bpolys.values()))

    # =================================================================== 5. BUILDING GEOMETRY + UNREAL BOXES
    asphalt_tris = tri_layers["asphalt"]
    asphalt_tree = STRtree(asphalt_tris)
    pave_tree = STRtree(tri_layers["pavement"]) if tri_layers.get("pavement") else None
    foot_tree = STRtree(tri_layers["footpath"]) if tri_layers.get("footpath") else None
    road_lines, road_meta = [], []
    for rd in roads["roads"]:
        if rd["kind"] != "road":
            continue
        road_lines.append(LineString(rd["points"]))
        road_meta.append(rd)
    road_tree = STRtree(road_lines)
    ids = [b["id"] for b in buildings]
    plist = [bpolys[i] for i in ids]
    btree = STRtree(plist)

    def overlap_area(poly, tree, geoms):
        idx = tree.query(poly, predicate="intersects")
        if len(idx) == 0:
            return 0.0
        return unary_union([geoms[i] for i in idx]).intersection(poly).area

    zone_geom = layers["exclusion"]
    recs = []
    box_polys = {}
    for i, b in enumerate(buildings):
        P = plist[i]
        ring = b["footprint"]
        A = L.polygon_area(ring)
        A_sh = P.area
        per = L.perimeter(ring)
        mrr = L.min_rotated_rect(ring)
        mrr_sh = P.minimum_rotated_rectangle
        hull_area = L.polygon_area(L.convex_hull(ring))
        cen = L.centroid(ring)
        rec = {"id": b["id"], "source": b["source"], "class_compiler": b["class"],
               "class_estimated": "class" in b["estimated"], "osm_building_tag": b.get("osm_building"),
               "name": b.get("name"), "confidence": b.get("confidence"),
               "vertex_count": len(ring), "polygon_parts": 1, "holes": 0,
               "area_m2": A, "area_shapely_m2": A_sh, "area_stored_m2": b["area_m2"], "perimeter_m": per,
               "centroid": cen, "mrr": mrr, "mrr_area_shapely": mrr_sh.area, "hull_area": hull_area,
               "obb_compiler": b["obb"], "override": b["override"]["zone"] if b["override"] else None,
               "road_conflict_compiler": b.get("road_conflict"), "levels_compiler": b["levels"],
               "height_compiler_m": b["height_m"], "estimated_fields": b["estimated"],
               "dem_dsm_m": b.get("_dem"), "in_region": REG.contains(P), "in_exclusion_zone": zone_geom.contains(Point(cen))}
        rec["aspect_ratio"] = L.aspect_ratio(mrr["length"], mrr["width"])
        rec["rectangularity"] = L.rectangularity(A, mrr["area"])
        rec["compactness"] = L.compactness(A, per)
        rec["convexity"] = A / hull_area if hull_area > 0 else None
        # ---- nearest road & frontage
        j = road_tree.query_nearest(P)[0]
        rd = road_meta[j]
        line = road_lines[j]
        d_centre = P.distance(line)
        pc = Point(cen)
        q = nearest_points(pc, line)[1]
        dx, dy = q.x - cen[0], q.y - cen[1]
        dn = math.hypot(dx, dy) or 1.0
        dx, dy = dx / dn, dy / dn
        yaw = math.radians(mrr["yaw_deg"])
        u = (math.cos(yaw), math.sin(yaw))          # long axis
        v = (-u[1], u[0])                            # short axis (normal to long sides)
        du, dv = dx * u[0] + dy * u[1], dx * v[0] + dy * v[1]
        if abs(dv) >= abs(du):        # road lies across a long side -> long side faces road
            frontage, depth = mrr["length"], mrr["width"]
            normal = (v[0] * math.copysign(1, dv), v[1] * math.copysign(1, dv))
            align = math.degrees(math.acos(min(1.0, abs(dv))))
        else:
            frontage, depth = mrr["width"], mrr["length"]
            normal = (u[0] * math.copysign(1, du), u[1] * math.copysign(1, du))
            align = math.degrees(math.acos(min(1.0, abs(du))))
        conf = "high" if align <= CFG["frontage_conf_high_deg"] else ("medium" if align <= CFG["frontage_conf_med_deg"] else "low")
        face_bearing = L.enu_yaw_to_bearing(math.degrees(math.atan2(normal[1], normal[0])))
        # road-facing edge length (edges whose outward normal is within 45 deg of the to-road direction)
        oring = ring if L.shoelace(ring) > 0 else ring[::-1]
        rf = 0.0
        for k2 in range(len(oring)):
            x1, y1 = oring[k2]
            x2, y2 = oring[(k2 + 1) % len(oring)]
            ex, ey = x2 - x1, y2 - y1
            el = math.hypot(ex, ey)
            if el < 1e-9:
                continue
            nx, ny = ey / el, -ex / el                 # outward normal for CCW ring
            if nx * dx + ny * dy >= math.cos(math.radians(45)):
                rf += el
        # nearest asphalt surface
        ai = asphalt_tree.query_nearest(P)[0]
        d_asphalt = P.distance(asphalt_tris[ai])
        rec.update({"nearest_road_id": rd["id"], "nearest_road_highway": rd["highway"],
                    "nearest_road_width_m": rd["width_m"], "nearest_road_width_estimated": "width" in rd["estimated"],
                    "dist_to_road_centreline_m": d_centre, "dist_to_carriageway_m": d_asphalt,
                    "frontage_m": frontage, "depth_m": depth, "frontage_alignment_deg": align,
                    "frontage_confidence": conf, "road_facing_bearing_deg": face_bearing,
                    "road_facing_edge_length_m": rf, "depth_over_frontage": depth / frontage if frontage else None})
        # ---- overlaps
        rec["road_overlap_carriageway_m2"] = overlap_area(P, asphalt_tree, asphalt_tris)
        rec["road_overlap_pavement_m2"] = overlap_area(P, pave_tree, tri_layers["pavement"]) if pave_tree else 0.0
        rec["road_overlap_footpath_m2"] = overlap_area(P, foot_tree, tri_layers["footpath"]) if foot_tree else 0.0
        nb = btree.query(P.buffer(50.0))
        nearest_d, nearest_id, ov = None, None, []
        within1 = within3 = 0
        for jj in nb:
            if jj == i:
                continue
            d = P.distance(plist[jj])
            if nearest_d is None or d < nearest_d:
                nearest_d, nearest_id = d, ids[jj]
            if d <= 1.0:
                within1 += 1
            if d <= 3.0:
                within3 += 1
            if d == 0.0:
                ia = P.intersection(plist[jj]).area
                if ia > CFG["building_overlap_min_m2"]:
                    ov.append({"id": ids[jj], "area_m2": r(ia, 3)})
        rec.update({"nearest_building_id": nearest_id, "nearest_building_dist_m": nearest_d,
                    "neighbours_within_1m": within1, "neighbours_within_3m": within3, "building_overlaps": ov})
        # ---- Unreal actor
        a = bld_actor.get(b["id"])
        if a:
            ext_ = a["mesh_local_bounds"]["box_extent"]
            org_ = a["mesh_local_bounds"]["origin"]
            sc = a["scale"]
            fp = L.unreal_box_ground_footprint(a["location"], a["rotation"]["yaw"], sc, ext_, org_)
            BX = Polygon(fp)
            box_polys[b["id"]] = BX
            h_mesh = 2 * ext_[2] * sc[2] / 100.0
            w_x, w_y = 2 * ext_[0] * sc[0] / 100.0, 2 * ext_[1] * sc[1] / 100.0
            foundation = (a["location"][2] + (org_[2] - ext_[2]) * sc[2]) / 100.0
            aabb = a["world_aabb"]
            aabb_area = (2 * aabb["extent"][0] / 100) * (2 * aabb["extent"][1] / 100)
            inter = BX.intersection(P).area
            union = BX.union(P).area
            bc = BX.centroid
            box_yaw_enu = L.unreal_yaw_to_enu(a["rotation"]["yaw"])
            box_long_yaw = box_yaw_enu if w_x >= w_y else box_yaw_enu + 90.0
            orient_err = L.axis_angle_diff(box_long_yaw, mrr["yaw_deg"], 180.0)
            if rec["aspect_ratio"] < 1.05:
                orient_err = L.axis_angle_diff(box_long_yaw, mrr["yaw_deg"], 90.0)
            rec["ue"] = {"label": a["label"], "location_uu": a["location"], "rotation": a["rotation"], "scale": sc,
                         "mesh": a["mesh"], "mesh_extent_uu": ext_,
                         "mesh_width_m": w_x, "mesh_depth_m": w_y, "mesh_height_m": h_mesh,
                         "foundation_z_m": foundation, "top_z_m": foundation + h_mesh,
                         "world_aabb_uu": aabb, "world_aabb_area_m2": aabb_area,
                         "box_footprint": [[r(x, 4), r(y, 4)] for x, y in fp],
                         "box_area_m2": BX.area, "area_abs_diff_m2": abs(BX.area - A),
                         "area_pct_diff": (BX.area - A) / A * 100.0, "intersection_m2": inter,
                         "box_outside_source_m2": BX.area - inter, "source_unrepresented_m2": A - inter,
                         "iou": L.iou(inter, union), "centroid_error_m": math.hypot(bc.x - cen[0], bc.y - cen[1]),
                         "orientation_error_deg": orient_err,
                         "transform_vs_compiler_obb": {
                             "dx_m": a["location"][0] / 100 - b["obb"]["cx"], "dy_m": -a["location"][1] / 100 - b["obb"]["cy"],
                             "dlen_m": sc[0] - b["obb"]["length"], "dwid_m": sc[1] - b["obb"]["width"],
                             "dheight_m": sc[2] - b["height_m"],
                             "dyaw_deg": ((-a["rotation"]["yaw"] - b["obb"]["yaw_deg"] + 180) % 360) - 180,
                             "pitch": a["rotation"]["pitch"], "roll": a["rotation"]["roll"]},
                         "box_road_overlap_carriageway_m2": overlap_area(BX, asphalt_tree, asphalt_tris)}
            rec["ue"]["status"] = ("accurate" if rec["ue"]["iou"] >= CFG["iou_accurate"] else
                                   "acceptable" if rec["ue"]["iou"] >= CFG["iou_inaccurate"] else
                                   "inaccurate" if rec["ue"]["iou"] >= CFG["iou_severe"] else "severely_inaccurate")
            rec["requires_shape_correction"] = rec["ue"]["iou"] < CFG["iou_inaccurate"]
        else:
            rec["ue"] = None
            rec["requires_shape_correction"] = None
            rec["not_built_reason"] = "+".join(x for x in (("exclusion_zone:" + rec["override"]) if rec["override"] else None,
                                                           "road_conflict_compiler" if rec["road_conflict_compiler"] else None) if x)
        recs.append(rec)
    layers["boxes_ue"] = unary_union(list(box_polys.values()))
    layers["buildings_represented"] = unary_union([bpolys[i] for i in box_polys])
    # box-box overlaps
    bx_ids = list(box_polys)
    bx_list = [box_polys[i] for i in bx_ids]
    bx_tree = STRtree(bx_list)
    box_box = []
    for i, Bp in enumerate(bx_list):
        for jj in bx_tree.query(Bp, predicate="intersects"):
            if jj <= i:
                continue
            ia = Bp.intersection(bx_list[jj]).area
            if ia > CFG["building_overlap_min_m2"]:
                box_box.append({"a": bx_ids[i], "b": bx_ids[jj], "area_m2": r(ia, 3)})
    res["box_box_overlaps"] = box_box

    # =================================================================== 6. AREA COVERAGE (unions, clipped to region)
    def clip(g):
        return g.intersection(REG)
    cover = {
        "buildings": clip(layers["buildings_all"]),
        "carriageway": clip(layers.get("asphalt", Polygon())),
        "kerb": clip(layers.get("kerb", Polygon())),
        "pavement": clip(layers.get("pavement", Polygon())),
        "footpath": clip(layers.get("footpath", Polygon())),
        "road_medians": Polygon(),
        "parking": clip(layers.get("lu_parking", Polygon())),
        "sports": clip(layers.get("lu_sports", Polygon())),
        "parks_green": clip(unary_union([layers.get("lu_park", Polygon()), layers.get("lu_grass", Polygon())])),
        "water": clip(layers.get("lu_water", Polygon())),
        "construction_sites": clip(layers.get("lu_construction", Polygon())),
        "scrub_open_land": clip(layers.get("lu_scrub", Polygon())),
    }
    order = list(cover)
    raw_area = {k: g.area for k, g in cover.items()}
    excl = {}
    taken = Polygon()
    excl_geom = {}
    for k in order:
        g = cover[k].difference(taken) if not taken.is_empty else cover[k]
        excl[k] = g.area
        excl_geom[k] = g
        taken = unary_union([taken, cover[k]])
    reg_area = REG.area
    unclassified = REG.difference(taken)
    overlaps = {}
    for a_i in range(len(order)):
        for b_i in range(a_i + 1, len(order)):
            ga, gb = cover[order[a_i]], cover[order[b_i]]
            if ga.is_empty or gb.is_empty:
                continue
            ia = ga.intersection(gb).area
            if ia > 0.01:
                overlaps["{} & {}".format(order[a_i], order[b_i])] = ia
    excl_zone = clip(layers["exclusion"])
    zoning = clip(layers.get("lu_residential", Polygon()))
    marking = clip(layers.get("marking", Polygon()))
    road_union = unary_union([cover["carriageway"], cover["kerb"], cover["pavement"]])
    coverage = {
        "region_area_m2": reg_area, "region_units": L.area_units(reg_area),
        "priority_order": order,
        "raw_union_area_m2": raw_area, "exclusive_area_m2": excl,
        "exclusive_pct": {k: v / reg_area * 100 for k, v in excl.items()},
        "unclassified_m2": unclassified.area, "unclassified_pct": unclassified.area / reg_area * 100,
        "classified_total_m2": taken.area, "sum_exclusive_plus_unclassified_m2": sum(excl.values()) + unclassified.area,
        "pairwise_overlaps_m2": overlaps,
        "road_surface_union_m2": road_union.area,
        "road_markings_on_carriageway_m2": marking.area,
        "triangle_area_sums_unclipped_m2": tri_area_sum,
        "manifest_roads_v2_area_m2": manifest["roads_v2"]["area_m2"],
        "exclusion_zone": {"zones": [{k2: v for k2, v in z.items() if k2 != "geom"} for z in zones],
                           "area_m2": excl_zone.area, "analytic_pi_r2_m2": sum(math.pi * z["radius_m"] ** 2 for z in zones),
                           "composition_m2": {k: excl_zone.intersection(g).area for k, g in excl_geom.items()},
                           "unclassified_inside_m2": excl_zone.intersection(unclassified).area},
        "residential_zoning_overlay": {"area_m2": zoning.area, "pct_of_region": zoning.area / reg_area * 100,
                                       "note": "landuse=residential zoning polygons describe zoning, not surface cover; not counted as classified land"},
        "classified_open_space_m2": excl["parks_green"] + excl["sports"] + excl["scrub_open_land"],
        "water_lines": [{"id": w["id"], "waterway": w["waterway"], "length_in_region_m":
                         LineString(w["points"]).intersection(REG).length, "width_m": None} for w in landuse["waterways"]],
        "buildings_ue_box_union_m2": clip(layers["boxes_ue"]).area,
        "buildings_represented_source_union_m2": clip(layers["buildings_represented"]).area,
        "tile_grid": {"tile_size_m": T, "tiles": len(manifest["tiles"]),
                      "ix_range": [min(t["ix"] for t in manifest["tiles"]), max(t["ix"] for t in manifest["tiles"])],
                      "iy_range": [min(t["iy"] for t in manifest["tiles"]), max(t["iy"] for t in manifest["tiles"])],
                      "road_mesh_tiles": len(list((COMP / "roads_v2").glob("T_*.json")))},
    }
    tx0 = coverage["tile_grid"]["ix_range"][0] * T
    tx1 = (coverage["tile_grid"]["ix_range"][1] + 1) * T
    ty0 = coverage["tile_grid"]["iy_range"][0] * T
    ty1 = (coverage["tile_grid"]["iy_range"][1] + 1) * T
    coverage["tile_grid"]["extent_local_m"] = [tx0, ty0, tx1, ty1]
    coverage["tile_grid"]["area_m2"] = (tx1 - tx0) * (ty1 - ty0)
    res["coverage"] = coverage

    # =================================================================== 7. HUMAN SCALE
    human = human_baseline(ue, ue2)
    res["human"] = human
    PH = human["canonical"]["standing_height_m"]
    CR = human["canonical"]["capsule_radius_m"]

    # =================================================================== 8. SHAPE CLASSES, RATIOS, GFA, CANDIDATES
    for rec in recs:
        rr = rec["rectangularity"]
        if rr >= CFG["rect_rectangular"]:
            sc_ = "rectangular"
        elif rec["vertex_count"] >= 6 and (rec["convexity"] or 1) < 0.95 and rr >= 0.55:
            sc_ = "L_or_notched"
        elif rr >= CFG["rect_near"]:
            sc_ = "near_rectangular"
        else:
            sc_ = "irregular"
        ar = rec["aspect_ratio"]
        prop_ = "square" if ar <= CFG["square_ar"] else ("standard" if ar <= 2.0 else ("elongated" if ar <= 3.0 else "very_elongated"))
        A = rec["area_m2"]
        size = ("tiny_<25" if A < 25 else "small_25-100" if A < 100 else "medium_100-300" if A < 300 else
                "large_300-1000" if A < 1000 else "very_large_>1000")
        rec["shape_class"] = sc_
        rec["proportion_class"] = prop_
        rec["size_band"] = size
        rec["narrow"] = rec["frontage_m"] < CFG["narrow_frontage_m"]
        rec["deep"] = rec["depth_m"] / rec["frontage_m"] >= CFG["deep_ratio"]
        rec["area_bin"] = bin_of(A, CFG["area_bins"], BIN_LABELS)
        rec["frontage_bin"] = bin_of(rec["frontage_m"], CFG["len_bins"], LEN_LABELS)
        rec["depth_bin"] = bin_of(rec["depth_m"], CFG["len_bins"], LEN_LABELS)
        # height evidence
        rec["source_height_m"] = None           # no source height/levels on any footprint (verified below)
        rec["height_known"] = False
        rec["ratios"] = L.human_ratios(rec["frontage_m"], rec["depth_m"], A, rec["source_height_m"], PH, CR)
        rec["ratios"]["ue_box_height_over_player_h"] = (rec["ue"]["mesh_height_m"] / PH) if rec["ue"] else None
        rec["gfa"] = {"G": A, "G+1": L.gross_floor_area(A, 2), "G+2": L.gross_floor_area(A, 3), "G+3": L.gross_floor_area(A, 4)}
        rec["floor_range_from_known_height"] = None
        rec["floor_range_from_ue_generated_height"] = (L.floor_range_from_height(rec["ue"]["mesh_height_m"], CFG["floor_heights_m"])
                                                       if rec["ue"] else None)
        rec["plot"] = {"known_plot_area_m2": None, "estimated_plot_polygon": None, "ground_coverage_pct": None,
                       "status": "unknown - no cadastral/property boundaries in OSM, Overture or any compiled data"}
        rec["candidates"] = candidates(rec)
    res["height_evidence"] = {
        "osm_buildings_with_height_or_levels_tag": sum(1 for w in ways.values() if "building" in w.get("tags", {}) and
                                                       ("height" in w["tags"] or "building:levels" in w["tags"])),
        "overture_features_with_height": sum(1 for f in ovt["features"] if f["properties"].get("height") is not None),
        "overture_features_with_num_floors": sum(1 for f in ovt["features"] if f["properties"].get("num_floors") is not None),
        "compiled_buildings_with_estimated_height": sum(1 for b in buildings if "height" in b["estimated"]),
        "compiled_buildings": len(buildings)}

    # =================================================================== 9. PG_001
    pg = pg001(recs, bpolys, ids, btree, plist, asphalt_tree, asphalt_tris, ue, ue2)
    res["pg_001"] = pg["summary"]

    # =================================================================== 10. DISTRIBUTIONS
    res["distribution"] = distributions(recs)
    res["box_accuracy_summary"] = box_summary(recs)
    res["shape_summary"] = {"shape_class": dict(Counter(x["shape_class"] for x in recs)),
                            "proportion_class": dict(Counter(x["proportion_class"] for x in recs)),
                            "size_band": dict(Counter(x["size_band"] for x in recs)),
                            "narrow": sum(1 for x in recs if x["narrow"]), "deep": sum(1 for x in recs if x["deep"]),
                            "vertex_count": dict(sorted(Counter(x["vertex_count"] for x in recs).items())),
                            "frontage_confidence": dict(Counter(x["frontage_confidence"] for x in recs))}
    res["candidate_summary"] = candidate_summary(recs)
    res["conflicts"] = conflicts_summary(recs, box_box, REG, bpolys)

    # =================================================================== OUTPUTS
    write_outputs(res, recs, pg)
    with open(RAW / "layers.pkl", "wb") as fh:
        pickle.dump({"layers": {k: shapely.to_wkb(v) for k, v in layers.items()},
                     "cover_excl": {k: shapely.to_wkb(v) for k, v in excl_geom.items()},
                     "unclassified": shapely.to_wkb(unclassified),
                     "roads": [(rd["id"], rd["highway"], rd["points"], rd["width_m"]) for rd in roads["roads"]],
                     "waterways": landuse["waterways"], "zones": [{k2: v for k2, v in z.items() if k2 != "geom"} for z in zones],
                     "pg_plots": pg["plots"]}, fh)
    (RAW / "analysis_results.json").write_text(json.dumps(res, indent=1, default=str), encoding="utf-8")
    slim = [{k: v for k, v in x.items()} for x in recs]
    (RAW / "building_records_full.json").write_text(json.dumps(slim, default=str), encoding="utf-8")
    print("OK buildings", len(recs), "ue boxes", len(box_polys))


# =====================================================================================================
def human_baseline(ue, ue2):
    chars = ue["characters"]
    verts = jload(RAW / "ue_skeletal_vertices.json")
    bones_all = ue2["character_bones_world"]
    out = {"game_modes": ue["game_modes"],
           "global_default_game_mode": "/Game/ThirdPerson/Blueprints/BP_ThirdPersonGameMode (Config/DefaultEngine.ini GlobalDefaultGameMode)",
           "tricity_master_game_mode_override": ue["master_world_settings"]["game_mode_override"],
           "characters": {}}
    for label, ckey, vkey in (("SK_Mannequin (BP_ThirdPersonCharacter default mesh)", "BP_ThirdPersonCharacter_default", "SK_Mannequin"),
                              ("SKM_Manny", "BP_ThirdPersonCharacter_as_Manny", "SKM_Manny"),
                              ("SKM_Quinn", "BP_ThirdPersonCharacter_as_Quinn", "SKM_Quinn")):
        c = chars[ckey]
        sk = ue2["skeletal_meshes"][vkey]
        vb = sk["vertex_bbox"]
        V = np.asarray(verts[vkey], dtype=float)
        bones = bones_all["SK_Mannequin_default" if vkey == "SK_Mannequin" else vkey]["bones"]
        cap_r = c["capsule"]["scaled_radius"]
        cap_hh = c["capsule"]["scaled_half_height"]
        mesh_z = c["mesh_component"]["relative_location"][2]
        floor_z = -cap_hh                        # capsule bottom = floor contact in actor space
        height_mesh = vb["max"][2] - vb["min"][2]
        top_above_floor = mesh_z + vb["max"][2] - floor_z
        sole_above_floor = mesh_z + vb["min"][2] - floor_z
        # asset space: X = lateral (left/right), Y = front/back, Z = up (character faces +Y in asset space)
        ul, ur = np.asarray(bones["upperarm_l"]), np.asarray(bones["upperarm_r"])
        biacromial = float(np.linalg.norm(ul[:2] - ur[:2]))
        # Breadth of the central (x = 0) vertex cluster in a 3 cm horizontal band; clusters split at gaps > 6 cm.
        z_sh_asset = float((ul[2] + ur[2]) / 2 - mesh_z)

        def central(zc):
            band = V[np.abs(V[:, 2] - zc) < 1.5]
            xs = np.sort(band[:, 0])
            segs = np.split(xs, np.where(np.diff(xs) > 6.0)[0] + 1)
            c = [s for s in segs if s.min() <= 0.0 <= s.max()]
            return (float(c[0].max() - c[0].min()) if c else None), len(segs)
        # shoulder breadth at the upper-arm joint height (deltoids attached to the torso in the A-pose)
        shoulder_band_breadth, _ = central(z_sh_asset)
        # torso (chest) breadth: first level below the shoulder joint where the arms separate from the torso
        chest_breadth, chest_level = None, None
        for dz in range(1, 45):
            br, nseg = central(z_sh_asset - dz)
            if nseg >= 3:
                chest_breadth, chest_level = br, z_sh_asset - dz
                break
        hand_drop = float(z_sh_asset - (np.asarray(bones["hand_l"])[2] - mesh_z))
        head = np.asarray(bones["head"])
        rec = {
            "skeletal_mesh": c["mesh_asset"], "vertex_count": vb["count"],
            "mesh_vertex_bbox_cm": vb, "asset_bounds_cm": sk["asset_bounds"],
            "standing_height_mesh_cm": height_mesh,
            "top_of_head_above_floor_cm": top_above_floor, "sole_above_capsule_bottom_cm": sole_above_floor,
            "mesh_lateral_span_ref_pose_cm": vb["max"][0] - vb["min"][0],
            "mesh_front_back_depth_cm": vb["max"][1] - vb["min"][1],
            "ref_pose_note": "A-pose reference pose (hand joints {:.1f} cm below the shoulder joints)".format(hand_drop),
            "shoulder_joint_height_above_floor_cm": z_sh_asset + mesh_z - floor_z,
            "biacromial_joint_distance_cm": biacromial,
            "shoulder_height_band_central_breadth_cm": shoulder_band_breadth,
            "chest_breadth_below_axilla_cm": chest_breadth,
            "chest_breadth_measured_at_asset_z_cm": chest_level,
            "head_bone_above_floor_cm": float(head[2] - floor_z),
            "capsule_radius_cm": cap_r, "capsule_diameter_cm": 2 * cap_r, "capsule_half_height_cm": cap_hh,
            "capsule_full_height_cm": 2 * cap_hh, "capsule_projected_area_m2": math.pi * (cap_r / 100) ** 2,
            "head_clearance_vs_capsule_top_cm": top_above_floor - 2 * cap_hh,
            "base_eye_height_cm_above_actor_origin": c["base_eye_height"],
            "eye_height_above_floor_cm": c["base_eye_height"] + cap_hh,
            "actor_scale": c["actor_scale"], "mesh_component": c["mesh_component"],
            "camera": c["cameras"], "spring_arm": c["spring_arms"], "movement": c["movement"],
            "use_controller_rotation_yaw": c["use_controller_rotation_yaw"]}
        arm = c["spring_arms"][0]
        cam = c["cameras"][0]
        rec["third_person_camera"] = {
            "pivot_height_above_floor_cm": arm["relative_location"][2] + cap_hh,
            "target_arm_length_cm": arm["target_arm_length"], "camera_relative_offset_along_arm_cm": cam["relative_location"][0],
            "effective_camera_distance_behind_pivot_cm": arm["target_arm_length"] - cam["relative_location"][0],
            "camera_height_above_floor_level_pitch0_cm": arm["relative_location"][2] + cap_hh,
            "fov_deg_horizontal": cam["field_of_view"], "probe_size_cm": arm["probe_size"],
            "note": "editor component values; runtime boom collision can shorten the arm"}
        mv = c["movement"]
        rec["clearance_kinematics"] = {
            "max_walk_speed_cm_s": mv["max_walk_speed"], "max_acceleration_cm_s2": mv["max_acceleration"],
            "braking_decel_walking_cm_s2": mv["braking_deceleration_walking"],
            "stopping_distance_from_max_walk_cm": mv["max_walk_speed"] ** 2 / (2 * mv["braking_deceleration_walking"]),
            "yaw_rotation_rate_deg_s": mv["rotation_rate"]["yaw"], "time_to_turn_180_s": 180.0 / mv["rotation_rate"]["yaw"],
            "max_step_height_cm": mv["max_step_height"], "walkable_floor_angle_deg": mv["walkable_floor_angle"],
            "crouched_half_height_cm": mv["crouched_half_height"], "crouched_full_height_cm": 2 * mv["crouched_half_height"],
            "jump_z_velocity_cm_s": mv["jump_z_velocity"], "gravity_scale": mv["gravity_scale"],
            "jump_apex_cm": mv["jump_z_velocity"] ** 2 / (2 * 980.0 * mv["gravity_scale"]),
            "min_corridor_width_capsule_cm": 2 * cap_r, "min_door_clear_height_capsule_cm": 2 * cap_hh}
        out["characters"][label] = rec
    fp = chars.get("BP_FirstPersonCharacter_default")
    if isinstance(fp, dict):
        out["first_person_character"] = {"capsule": fp["capsule"], "camera": fp["cameras"], "mesh": fp["mesh_asset"],
                                         "base_eye_height": fp["base_eye_height"], "used_by": "BP_FirstPersonGameMode only"}
    d = out["characters"]["SK_Mannequin (BP_ThirdPersonCharacter default mesh)"]
    out["canonical"] = {
        "source": "BP_ThirdPersonCharacter (default pawn of the global default game mode) with its default mesh SK_Mannequin",
        "standing_height_m": d["standing_height_mesh_cm"] / 100.0,
        "top_of_head_above_floor_m": d["top_of_head_above_floor_cm"] / 100.0,
        "capsule_radius_m": d["capsule_radius_cm"] / 100.0, "capsule_diameter_m": d["capsule_diameter_cm"] / 100.0,
        "capsule_full_height_m": d["capsule_full_height_cm"] / 100.0,
        "capsule_projected_area_m2": d["capsule_projected_area_m2"],
        "eye_height_m": d["eye_height_above_floor_cm"] / 100.0,
        "biacromial_m": d["biacromial_joint_distance_cm"] / 100.0,
        "shoulder_breadth_m": d["shoulder_height_band_central_breadth_cm"] / 100.0,
        "chest_breadth_m": d["chest_breadth_below_axilla_cm"] / 100.0,
        "body_width_ref_pose_m": d["mesh_lateral_span_ref_pose_cm"] / 100.0,
        "body_depth_m": d["mesh_front_back_depth_cm"] / 100.0,
        "max_step_height_m": d["movement"]["max_step_height"] / 100.0,
        "walk_speed_m_s": d["movement"]["max_walk_speed"] / 100.0}
    return out


# =====================================================================================================
def candidates(rec):
    """Inferred architectural POSSIBILITIES from geometry only. Never a claim of actual use."""
    A, F, D, R = rec["area_m2"], rec["frontage_m"], rec["depth_m"], rec["rectangularity"]
    road = rec["nearest_road_highway"]
    d = rec["dist_to_carriageway_m"]
    major = road in ("primary", "primary_link", "secondary", "tertiary", "tertiary_link")
    out = []

    def add(name, ok, conf, why):
        if ok:
            out.append({"category": name, "confidence": conf, "basis": why})
    add("small_shop", 9 <= A < 40 and F >= 2.5 and d <= 10 and R >= 0.75, "low", "9-40 m2, frontage>=2.5 m, <=10 m from carriageway")
    add("independent_small_house", 40 <= A < 100 and F >= 5 and R >= 0.70, "low", "40-100 m2, frontage>=5 m")
    add("standard_residential_house", 100 <= A < 250 and F >= 7 and D >= 9 and R >= 0.70, "low", "100-250 m2, F>=7, D>=9")
    add("narrow_pg", 60 <= A < 150 and 5 <= F < 8 and D >= 12 and R >= 0.80, "low", "60-150 m2, 5<=F<8, D>=12, rect>=0.8")
    add("standard_pg", 100 <= A < 250 and 8 <= F < 15 and 12 <= D < 25 and R >= 0.80, "low", "100-250 m2, 8<=F<15, 12<=D<25")
    add("large_pg", 250 <= A < 600 and F >= 12 and D >= 15 and R >= 0.75, "low", "250-600 m2, F>=12, D>=15")
    add("sco_candidate", 80 <= A < 300 and 5.5 <= F < 10 and 14 <= D < 30 and R >= 0.85 and d <= 15,
        "low-medium" if major else "low", "SCO-like strip 5.5-10 x 14-30 m, rect>=0.85, <=15 m from carriageway")
    add("office_candidate", 300 <= A < 2000 and F >= 12 and R >= 0.70, "low-medium" if major else "low", "300-2000 m2, F>=12")
    add("apartment_candidate", 300 <= A < 1500 and F >= 15 and D >= 12 and R >= 0.60, "low", "300-1500 m2, F>=15, D>=12")
    add("institutional_candidate", A >= 1000 or (rec["in_exclusion_zone"] and A >= 300), "low",
        ">=1000 m2, or >=300 m2 inside the Amity campus exclusion zone")
    add("warehouse_candidate", A >= 500 and R >= 0.85 and rec["aspect_ratio"] <= 4, "low", ">=500 m2 simple box, rect>=0.85")
    add("irregular_custom_architecture", R < 0.80 or rec["shape_class"] in ("irregular", "L_or_notched"), "high (geometric)",
        "rectangularity<0.80 or L/notched/irregular outline")
    verified = None
    if rec["osm_building_tag"] and rec["osm_building_tag"] != "yes":
        verified = "OSM building=" + rec["osm_building_tag"]
    if rec["source"] in ("Google Open Buildings", "Microsoft ML Buildings") and not rec["class_estimated"]:
        verified = "Overture class tag ({})".format(rec["class_compiler"])
    return {"inferred": out, "verified_use_tag": verified}


def candidate_summary(recs):
    cats = defaultdict(list)
    for x in recs:
        for c in x["candidates"]["inferred"]:
            cats[c["category"]].append(x)
    out = {}
    for c, xs in cats.items():
        out[c] = {"count": len(xs), "count_outside_exclusion_zone": sum(1 for x in xs if not x["in_exclusion_zone"]),
                  "frontage_m": pct([x["frontage_m"] for x in xs], (25, 50, 75)),
                  "depth_m": pct([x["depth_m"] for x in xs], (25, 50, 75)),
                  "area_m2": pct([x["area_m2"] for x in xs], (25, 50, 75)),
                  "rectangularity_median": r(statistics.median(x["rectangularity"] for x in xs)),
                  "near_major_road": sum(1 for x in xs if x["nearest_road_highway"] in
                                         ("primary", "primary_link", "secondary", "tertiary", "tertiary_link")),
                  "median_dist_to_carriageway_m": r(statistics.median(x["dist_to_carriageway_m"] for x in xs)),
                  "known_height": 0, "confidence": Counter(cc["confidence"] for x in xs for cc in x["candidates"]["inferred"]
                                                           if cc["category"] == c).most_common(1)[0][0]}
    out["_multi_label"] = dict(Counter(len(x["candidates"]["inferred"]) for x in recs))
    out["_no_candidate"] = sum(1 for x in recs if not x["candidates"]["inferred"])
    out["_verified_use_tags"] = [{"id": x["id"], "tag": x["candidates"]["verified_use_tag"], "name": x["name"]}
                                 for x in recs if x["candidates"]["verified_use_tag"]]
    return out


# =====================================================================================================
def distributions(recs):
    out = {"area_bins": {}, "percentiles": {}}
    for lab in BIN_LABELS:
        xs = [x for x in recs if x["area_bin"] == lab]
        if not xs:
            out["area_bins"][lab] = {"count": 0}
            continue
        areas = [x["area_m2"] for x in xs]
        quad = Counter(("N" if x["centroid"][1] >= 0 else "S") + ("E" if x["centroid"][0] >= 0 else "W") for x in xs)
        out["area_bins"][lab] = {
            "count": len(xs), "total_m2": sum(areas), "mean_m2": statistics.mean(areas), "median_m2": statistics.median(areas),
            "min_m2": min(areas), "max_m2": max(areas),
            "mean_frontage_m": statistics.mean(x["frontage_m"] for x in xs), "mean_depth_m": statistics.mean(x["depth_m"] for x in xs),
            "mean_aspect": statistics.mean(x["aspect_ratio"] for x in xs),
            "mean_rectangularity": statistics.mean(x["rectangularity"] for x in xs),
            "known_height": 0, "ue_generated_height_mean_m": (statistics.mean(x["ue"]["mesh_height_m"] for x in xs if x["ue"])
                                                              if any(x["ue"] for x in xs) else None),
            "quadrants": dict(quad), "in_exclusion_zone": sum(1 for x in xs if x["in_exclusion_zone"]),
            "mean_dist_from_origin_m": statistics.mean(math.hypot(*x["centroid"]) for x in xs),
            "by_source": dict(Counter(x["source"] for x in xs))}
    for key in ("area_m2", "frontage_m", "depth_m", "aspect_ratio", "rectangularity", "compactness", "perimeter_m"):
        out["percentiles"][key] = pct([x[key] for x in recs])
    out["percentiles"]["mrr_length_m"] = pct([x["mrr"]["length"] for x in recs])
    out["percentiles"]["mrr_width_m"] = pct([x["mrr"]["width"] for x in recs])
    out["percentiles"]["ue_box_height_m"] = pct([x["ue"]["mesh_height_m"] for x in recs if x["ue"]])
    out["frontage_bins"] = {lab: sum(1 for x in recs if x["frontage_bin"] == lab) for lab in LEN_LABELS}
    out["depth_bins"] = {lab: sum(1 for x in recs if x["depth_bin"] == lab) for lab in LEN_LABELS}
    out["ue_height_bins"] = dict(sorted(Counter(r(x["ue"]["mesh_height_m"], 2) for x in recs if x["ue"]).items()))
    areas = [x["area_m2"] for x in recs]
    out["totals"] = {"count": len(recs), "sum_area_m2": sum(areas), "mean_m2": statistics.mean(areas),
                     "median_m2": statistics.median(areas), "min_m2": min(areas), "max_m2": max(areas),
                     "min_id": min(recs, key=lambda x: x["area_m2"])["id"], "max_id": max(recs, key=lambda x: x["area_m2"])["id"],
                     "stdev_m2": statistics.pstdev(areas)}
    out["by_source"] = {s: {"count": sum(1 for x in recs if x["source"] == s),
                            "median_area_m2": statistics.median([x["area_m2"] for x in recs if x["source"] == s])}
                        for s in sorted({x["source"] for x in recs})}
    return out


def box_summary(recs):
    xs = [x for x in recs if x["ue"]]
    ious = [x["ue"]["iou"] for x in xs]
    tvc = [x["ue"]["transform_vs_compiler_obb"] for x in xs]
    return {
        "source_footprints": len(recs), "ue_boxes": len(xs), "not_built": len(recs) - len(xs),
        "not_built_reasons": dict(Counter(x.get("not_built_reason") for x in recs if not x["ue"])),
        "status": dict(Counter(x["ue"]["status"] for x in xs)),
        "iou_lt": {str(t): sum(1 for v in ious if v < t) for t in (0.99, 0.95, 0.90, 0.85, 0.80, 0.75, 0.6, 0.5)},
        "iou": pct(ious), "area_pct_diff": pct([x["ue"]["area_pct_diff"] for x in xs]),
        "box_outside_source_m2_total": sum(x["ue"]["box_outside_source_m2"] for x in xs),
        "source_unrepresented_m2_total": sum(x["ue"]["source_unrepresented_m2"] for x in xs),
        "source_area_total_m2": sum(x["area_m2"] for x in xs), "box_area_total_m2": sum(x["ue"]["box_area_m2"] for x in xs),
        "centroid_error_m": pct([x["ue"]["centroid_error_m"] for x in xs]),
        "orientation_error_deg": pct([x["ue"]["orientation_error_deg"] for x in xs]),
        "aabb_over_box_area": pct([x["ue"]["world_aabb_area_m2"] / x["ue"]["box_area_m2"] for x in xs]),
        "transform_vs_compiler_max_abs": {k: max(abs(t[k]) for t in tvc) for k in ("dx_m", "dy_m", "dlen_m", "dwid_m", "dheight_m", "dyaw_deg", "pitch", "roll")},
        "foundation_z_m": pct([x["ue"]["foundation_z_m"] for x in xs]),
        "requires_shape_correction": sum(1 for x in xs if x["requires_shape_correction"]),
        "oversized_rectangles_gt15pct": sum(1 for x in xs if x["ue"]["area_pct_diff"] > 15.0),
        "boxes_on_carriageway_gt_threshold": sum(1 for x in xs if x["ue"]["box_road_overlap_carriageway_m2"] > CFG["road_overlap_min_m2"]),
        "source_on_carriageway_gt_threshold": sum(1 for x in recs if x["road_overlap_carriageway_m2"] > CFG["road_overlap_min_m2"]),
        "worst_10": [{"id": x["id"], "iou": r(x["ue"]["iou"]), "area_m2": r(x["area_m2"], 1), "box_m2": r(x["ue"]["box_area_m2"], 1),
                      "vertex_count": x["vertex_count"]} for x in sorted(xs, key=lambda x: x["ue"]["iou"])[:10]],
    }


def conflicts_summary(recs, box_box, REG, bpolys):
    thr = CFG["road_overlap_min_m2"]
    src_road = [x for x in recs if x["road_overlap_carriageway_m2"] > thr]
    comp_flag = {x["id"] for x in recs if x["road_conflict_compiler"]}
    poly_flag = {x["id"] for x in src_road}
    bb = {}
    for x in recs:
        for o in x["building_overlaps"]:
            key = tuple(sorted((x["id"], o["id"])))
            bb[key] = o["area_m2"]
    return {
        "threshold_road_m2": thr,
        "source_footprint_road_conflicts": len(src_road),
        "source_footprint_road_conflicts_any_overlap": sum(1 for x in recs if x["road_overlap_carriageway_m2"] > 0),
        "source_footprint_pavement_overlaps": sum(1 for x in recs if x["road_overlap_pavement_m2"] > thr),
        "source_footprint_footpath_overlaps": sum(1 for x in recs if x["road_overlap_footpath_m2"] > thr),
        "compiler_centroid_flags": len(comp_flag),
        "compiler_flag_and_polygon_overlap": len(comp_flag & poly_flag),
        "compiler_flag_only": sorted(comp_flag - poly_flag), "polygon_overlap_only_count": len(poly_flag - comp_flag),
        "polygon_overlap_only_built_in_ue": sum(1 for x in src_road if x["id"] in (poly_flag - comp_flag) and x["ue"]),
        "ue_box_road_conflicts": sum(1 for x in recs if x["ue"] and x["ue"]["box_road_overlap_carriageway_m2"] > thr),
        "ue_box_road_conflicts_where_source_clear": sum(1 for x in recs if x["ue"] and x["ue"]["box_road_overlap_carriageway_m2"] > thr
                                                        and x["road_overlap_carriageway_m2"] <= thr),
        "ue_box_road_overlap_total_m2": sum(x["ue"]["box_road_overlap_carriageway_m2"] for x in recs if x["ue"]),
        "source_road_overlap_total_m2": sum(x["road_overlap_carriageway_m2"] for x in recs),
        "source_building_overlap_pairs": len(bb), "source_building_overlap_total_m2": sum(bb.values()),
        "ue_box_overlap_pairs": len(box_box), "ue_box_overlap_total_m2": sum(o["area_m2"] for o in box_box),
        "buildings_crossing_region_boundary": sum(1 for x in recs if not x["in_region"]),
        "buildings_in_exclusion_zone": sum(1 for x in recs if x["in_exclusion_zone"]),
        "override_flagged": sum(1 for x in recs if x["override"]),
        "touching_or_within_1m_neighbours": sum(1 for x in recs if x["neighbours_within_1m"] > 0),
    }


# =====================================================================================================
def rect_fits(P, w, d, angles):
    """Exact test whether a w x d rectangle fits inside polygon P at any position for each angle.
    Erosion: centres c with c+R inside P are P minus the union of (edge (+) R) over boundary edges (R symmetric).
    Returns (fits, best_angle, feasible_centre_region_area)."""
    coords = list(P.exterior.coords)
    best = (False, None, 0.0, None)
    for ang in angles:
        cr = L.rect_corners(0, 0, d, w, ang)         # d along angle (depth axis), w across
        pieces = []
        for (x1, y1), (x2, y2) in zip(coords, coords[1:]):
            pts = [(x1 + cx, y1 + cy) for cx, cy in cr] + [(x2 + cx, y2 + cy) for cx, cy in cr]
            pieces.append(shapely.convex_hull(shapely.MultiPoint(pts)))
        feas = P.difference(unary_union(pieces))
        if not feas.is_empty and feas.area > 1e-8:
            if feas.area > best[2]:
                best = (True, ang, feas.area, feas.representative_point())
    return best


def pg001(recs, bpolys, ids, btree, plist, asphalt_tree, asphalt_tris, ue, ue2):
    g = CFG["pg"]
    bw, bd = g["bw"], g["bd"]
    rows = []
    plots = []
    meshes = ue2["pg_001_meshes"]
    ext = meshes["SM_PG001_Exterior"]
    intr = meshes["SM_PG001_Interior"]
    site = meshes["SM_PG001_Site"]
    ib = intr["z_band_bboxes"]["0-60cm"]
    inner_w = (ib["max"][0] - ib["min"][0]) / 100
    inner_d = (ib["max"][1] - ib["min"][1]) / 100
    verified = {
        "source": "SM_PG001_Exterior / Interior / Site static meshes (vertex-exact, GeometryScript) + pg_001.py constants",
        "interior_inner_face_bbox_m": [inner_w, inner_d], "external_wall_m": 0.23,
        "wall_line_footprint_m": [inner_w + 2 * 0.23, inner_d + 2 * 0.23],
        "wall_line_origin_plot_m": [(ib["min"][0] / 100) - 0.23, (ib["min"][1] / 100) - 0.23],
        "exterior_envelope_m": [(ext["vertex_bbox"]["max"][i] - ext["vertex_bbox"]["min"][i]) / 100 for i in range(3)],
        "exterior_envelope_min_plot_m": [v / 100 for v in ext["vertex_bbox"]["min"]],
        "exterior_envelope_max_plot_m": [v / 100 for v in ext["vertex_bbox"]["max"]],
        "plinth_band_0_60cm_m": [(ext["z_band_bboxes"]["0-60cm"]["max"][i] - ext["z_band_bboxes"]["0-60cm"]["min"][i]) / 100 for i in range(2)],
        "parapet_top_m": ext["z_band_bboxes"]["965-1080cm"]["max"][2] / 100,
        "overall_top_m": ext["vertex_bbox"]["max"][2] / 100,
        "site_mesh_bbox_min_plot_m": [v / 100 for v in site["vertex_bbox"]["min"]],
        "site_mesh_bbox_max_plot_m": [v / 100 for v in site["vertex_bbox"]["max"]],
        "site_extends_beyond_plot_m": {"left_x": -site["vertex_bbox"]["min"][0] / 100,
                                       "right_x": site["vertex_bbox"]["max"][0] / 100 - g["plot_w"],
                                       "road_side_y": -site["vertex_bbox"]["min"][1] / 100,
                                       "rear_y": site["vertex_bbox"]["max"][1] / 100 - g["plot_d"]},
        "floor_levels_m": {"G": 0.45, "F1": 3.55, "F2": 6.65, "terrace": 9.75},
        "floors": 3,
        "footprint_area_m2": (inner_w + 0.46) * (inner_d + 0.46),
        "plot_area_m2": g["plot_w"] * g["plot_d"],
        "ground_coverage_pct_design": (inner_w + 0.46) * (inner_d + 0.46) / (g["plot_w"] * g["plot_d"]) * 100,
        "gfa_3_floors_m2": 3 * (inner_w + 0.46) * (inner_d + 0.46),
    }
    for i, x in enumerate(recs):
        P = plist[i]
        mrr = x["mrr"]
        row = {"id": x["id"], "area_m2": x["area_m2"], "frontage_m": x["frontage_m"], "depth_m": x["depth_m"],
               "rectangularity": x["rectangularity"], "mrr_length_m": mrr["length"], "mrr_width_m": mrr["width"],
               "in_exclusion_zone": x["in_exclusion_zone"], "built_in_ue": bool(x["ue"])}
        row["area_ok"] = x["area_m2"] >= bw * bd
        row["frontage_ok"] = x["frontage_m"] >= bw
        row["depth_ok"] = x["depth_m"] >= bd
        row["rectangularity_ok"] = x["rectangularity"] >= g["rect_min"]
        row["mrr_fit"] = mrr["length"] >= bd and mrr["width"] >= bw
        row["fit_frontage_aligned"] = False
        row["fit_any_rotation"] = False
        row["fit_angle_deg"] = None
        cand = row["area_ok"] and math.hypot(mrr["length"], mrr["width"]) >= math.hypot(bw, bd) - 1e-9
        if cand:
            # frontage-aligned: depth axis (14 m) perpendicular to the frontage side
            face = math.radians(90.0 - x["road_facing_bearing_deg"])        # ENU yaw of the road-facing normal
            ang_f = math.degrees(face)
            ok, a_best, _, cpt = rect_fits(P, bw, bd, [ang_f])
            row["fit_frontage_aligned"] = ok
            if ok:
                row["fit_any_rotation"], row["fit_angle_deg"] = True, ang_f
            else:
                angs = [mrr["yaw_deg"] + k for k in range(0, 180, 2)]
                ok2, a2, _, _ = rect_fits(P, bw, bd, angs)
                row["fit_any_rotation"], row["fit_angle_deg"] = ok2, a2
        row["building_fit"] = row["fit_any_rotation"]
        # hypothetical complete property test (only where the building fits frontage-aligned)
        row["plot_test"] = None
        if row["fit_frontage_aligned"]:
            face = math.radians(90.0 - x["road_facing_bearing_deg"])
            n_ = (math.cos(face), math.sin(face))                # toward road
            t_ = (-n_[1], n_[0])                                  # along frontage
            cx, cy = mrr["cx"], mrr["cy"]

            def rect(a0, a1, b0, b1):  # a along t_, b along n_ (relative to building centre)
                return Polygon([(cx + t_[0] * a + n_[0] * b, cy + t_[1] * a + n_[1] * b)
                                for a, b in ((a0, b0), (a1, b0), (a1, b1), (a0, b1))])
            hb, hd = bw / 2, bd / 2
            plot = rect(-hb - g["side"], hb + g["side"], -hd - g["rear"], hd + g["front"])
            court = rect(-hb - g["side"], hb + g["side"], hd, hd + g["front"])
            sides = unary_union([rect(-hb - g["side"], -hb, -hd - g["rear"], hd + g["front"]),
                                 rect(hb, hb + g["side"], -hd - g["rear"], hd + g["front"]),
                                 rect(-hb - g["side"], hb + g["side"], -hd - g["rear"], -hd)])
            gate_track = rect(-hb - g["side"] - g["gate_track_outside_m"], -hb - g["side"], hd + g["front"] - 0.3, hd + g["front"])

            def road_ov(geom):
                idx = asphalt_tree.query(geom, predicate="intersects")
                return unary_union([asphalt_tris[k] for k in idx]).intersection(geom).area if len(idx) else 0.0

            def bld_ov(geom):
                tot = 0.0
                for k in btree.query(geom, predicate="intersects"):
                    if k == i:
                        continue
                    tot += plist[k].intersection(geom).area
                return tot
            t = {"plot_road_overlap_m2": road_ov(plot), "plot_neighbour_overlap_m2": bld_ov(plot),
                 "court_road_overlap_m2": road_ov(court), "court_neighbour_overlap_m2": bld_ov(court),
                 "side_rear_strip_neighbour_overlap_m2": bld_ov(sides), "side_rear_strip_road_overlap_m2": road_ov(sides),
                 "gate_track_conflict_m2": bld_ov(gate_track) + road_ov(gate_track)}
            thr = 0.5
            t["overlaps_road"] = t["plot_road_overlap_m2"] > thr
            t["overlaps_neighbours"] = t["plot_neighbour_overlap_m2"] > thr
            t["parking_court_insufficient"] = (t["court_road_overlap_m2"] + t["court_neighbour_overlap_m2"]) > thr
            t["boundary_wall_strip_insufficient"] = (t["side_rear_strip_neighbour_overlap_m2"] + t["side_rear_strip_road_overlap_m2"]) > thr
            t["complete_property_fit_hypothetical"] = not (t["overlaps_road"] or t["overlaps_neighbours"])
            row["plot_test"] = t
            plots.append({"id": x["id"], "plot": list(plot.exterior.coords), "ok": t["complete_property_fit_hypothetical"]})
        rows.append(row)
    S = {"verified_dimensions": verified, "population": len(rows),
         "area_ge_112": sum(r_["area_ok"] for r_ in rows), "frontage_ge_8": sum(r_["frontage_ok"] for r_ in rows),
         "depth_ge_14": sum(r_["depth_ok"] for r_ in rows), "rectangularity_ge_min": sum(r_["rectangularity_ok"] for r_ in rows),
         "all_four_dimensional": sum(r_["area_ok"] and r_["frontage_ok"] and r_["depth_ok"] and r_["rectangularity_ok"] for r_ in rows),
         "mrr_fit": sum(r_["mrr_fit"] for r_ in rows),
         "polygon_fit_frontage_aligned": sum(r_["fit_frontage_aligned"] for r_ in rows),
         "polygon_fit_any_rotation": sum(r_["fit_any_rotation"] for r_ in rows),
         "polygon_fit_only_after_rotation": sum(r_["fit_any_rotation"] and not r_["fit_frontage_aligned"] for r_ in rows),
         "plot_tests": sum(1 for r_ in rows if r_["plot_test"]),
         "plot_overlaps_road": sum(1 for r_ in rows if r_["plot_test"] and r_["plot_test"]["overlaps_road"]),
         "plot_overlaps_neighbours": sum(1 for r_ in rows if r_["plot_test"] and r_["plot_test"]["overlaps_neighbours"]),
         "plot_overlaps_road_or_neighbours": sum(1 for r_ in rows if r_["plot_test"] and not r_["plot_test"]["complete_property_fit_hypothetical"]),
         "parking_court_insufficient": sum(1 for r_ in rows if r_["plot_test"] and r_["plot_test"]["parking_court_insufficient"]),
         "boundary_strip_insufficient": sum(1 for r_ in rows if r_["plot_test"] and r_["plot_test"]["boundary_wall_strip_insufficient"]),
         "gate_track_conflicts": sum(1 for r_ in rows if r_["plot_test"] and r_["plot_test"]["gate_track_conflict_m2"] > 0.5),
         "complete_property_fit_hypothetical": sum(1 for r_ in rows if r_["plot_test"] and r_["plot_test"]["complete_property_fit_hypothetical"]),
         "outside_exclusion_zone": {
             "polygon_fit_any_rotation": sum(r_["fit_any_rotation"] and not r_["in_exclusion_zone"] for r_ in rows),
             "polygon_fit_frontage_aligned": sum(r_["fit_frontage_aligned"] and not r_["in_exclusion_zone"] for r_ in rows),
             "complete_property_fit_hypothetical": sum(1 for r_ in rows if r_["plot_test"] and not r_["in_exclusion_zone"]
                                                       and r_["plot_test"]["complete_property_fit_hypothetical"])}}
    return {"summary": S, "rows": rows, "plots": plots}


# =====================================================================================================
def write_outputs(res, recs, pg):
    def f(v, n=3):
        return "" if v is None else (round(v, n) if isinstance(v, float) else v)
    cov = res["coverage"]
    # ---- world_area_summary.json
    was = {"region_id": REGION, "units": "SI canonical (m, m2); ft2/yd2 derived with exact constants",
           "constants": {"m2_per_ft2": L.M2_PER_FT2, "m2_per_yd2": L.M2_PER_YD2, "uu_per_m": L.UU_PER_M},
           "region_boundary": {"type": "square", "half_size_m": res["region"]["half_size_m"], "width_m": 2 * res["region"]["half_size_m"],
                               "length_m": 2 * res["region"]["half_size_m"], "area": L.area_units(cov["region_area_m2"])},
           "tile_grid": cov["tile_grid"] | {"area": L.area_units(cov["tile_grid"]["area_m2"])},
           "unreal_extents": res["unreal_inventory"]["extents"], "ground_slab": res["unreal_inventory"]["ground_slab"],
           "terrain": res["terrain"],
           "coverage_exclusive": {k: L.area_units(v) | {"pct_of_region": v / cov["region_area_m2"] * 100}
                                  for k, v in cov["exclusive_area_m2"].items()},
           "coverage_raw_union_m2": cov["raw_union_area_m2"],
           "unclassified": L.area_units(cov["unclassified_m2"]) | {"pct_of_region": cov["unclassified_pct"]},
           "classified_open_space": L.area_units(cov["classified_open_space_m2"]),
           "road_surface_union": L.area_units(cov["road_surface_union_m2"]),
           "pairwise_overlaps_m2": cov["pairwise_overlaps_m2"], "exclusion_zone": cov["exclusion_zone"],
           "residential_zoning_overlay": cov["residential_zoning_overlay"], "water_lines": cov["water_lines"],
           "closure_check_m2": {"region": cov["region_area_m2"], "exclusive_plus_unclassified": cov["sum_exclusive_plus_unclassified_m2"]}}
    (SM / "world_area_summary.json").write_text(json.dumps(was, indent=1, default=str), encoding="utf-8")

    # ---- building_geometry_registry.json
    reg = []
    for x in recs:
        reg.append({
            "id": x["id"], "source": x["source"], "source_confidence": x["confidence"], "name": x["name"],
            "measurements": {
                "1_geographical_footprint": {"polygon_local_m": None, "vertex_count": x["vertex_count"], "parts": 1, "holes": 0,
                                             "area_m2": f(x["area_m2"], 3), "perimeter_m": f(x["perimeter_m"], 3),
                                             "centroid_local_m": [f(c, 3) for c in x["centroid"]]},
                "2_min_rotated_rectangle": {"cx": f(x["mrr"]["cx"]), "cy": f(x["mrr"]["cy"]), "length_m": f(x["mrr"]["length"]),
                                            "width_m": f(x["mrr"]["width"]), "area_m2": f(x["mrr"]["area"]),
                                            "long_axis_yaw_enu_deg": f(x["mrr"]["yaw_deg"]),
                                            "long_axis_bearing_deg": f(L.enu_yaw_to_bearing(x["mrr"]["yaw_deg"]) % 180)},
                "3_generated_unreal_box": None if not x["ue"] else {
                    "actor_label": x["ue"]["label"], "location_uu": x["ue"]["location_uu"], "rotation": x["ue"]["rotation"],
                    "scale": x["ue"]["scale"], "mesh": x["ue"]["mesh"], "width_m": f(x["ue"]["mesh_width_m"]),
                    "depth_m": f(x["ue"]["mesh_depth_m"]), "height_m": f(x["ue"]["mesh_height_m"]),
                    "foundation_z_m": f(x["ue"]["foundation_z_m"]), "ground_footprint_local_m": x["ue"]["box_footprint"],
                    "ground_footprint_area_m2": f(x["ue"]["box_area_m2"]), "world_aabb_uu": x["ue"]["world_aabb_uu"]},
                "4_known_property_plot": None,
                "5_estimated_property_plot": None},
            "frontage": {"frontage_m": f(x["frontage_m"]), "depth_m": f(x["depth_m"]), "confidence": x["frontage_confidence"],
                         "alignment_deg": f(x["frontage_alignment_deg"], 2), "road_facing_bearing_deg": f(x["road_facing_bearing_deg"], 2),
                         "road_facing_edge_length_m": f(x["road_facing_edge_length_m"]), "method": "MRR side facing nearest road centreline (inferred)"},
            "context": {"nearest_road_id": x["nearest_road_id"], "nearest_road_class": x["nearest_road_highway"],
                        "dist_to_carriageway_m": f(x["dist_to_carriageway_m"]), "dist_to_road_centreline_m": f(x["dist_to_road_centreline_m"]),
                        "nearest_building_id": x["nearest_building_id"], "nearest_building_dist_m": f(x["nearest_building_dist_m"]),
                        "in_exclusion_zone": x["in_exclusion_zone"], "in_region": x["in_region"], "dem_dsm_egm2008_m": f(x["dem_dsm_m"], 2)},
            "height": {"source_reported_m": None, "known": False, "compiler_seeded_levels": x["levels_compiler"],
                       "compiler_seeded_height_m": x["height_compiler_m"], "compiler_estimated_fields": x["estimated_fields"],
                       "ue_box_height_m": f(x["ue"]["mesh_height_m"]) if x["ue"] else None},
            "status": {"built_in_ue": bool(x["ue"]), "not_built_reason": x.get("not_built_reason"),
                       "box_status": x["ue"]["status"] if x["ue"] else None, "requires_shape_correction": x["requires_shape_correction"]},
        })
        reg[-1]["measurements"]["1_geographical_footprint"]["polygon_local_m"] = jload_bfp(x["id"])
    (SM / "building_geometry_registry.json").write_text(json.dumps({"schema": "spatial-math-building-registry-v1",
                                                                   "frame": "local metres ENU from Amity origin; Unreal X=x*100, Y=-y*100",
                                                                   "buildings": reg}, indent=1), encoding="utf-8")

    def wcsv(name, header, rows):
        with open(SM / name, "w", newline="", encoding="utf-8") as fh:
            w = csv.writer(fh)
            w.writerow(header)
            w.writerows(rows)
    PH = res["human"]["canonical"]["standing_height_m"]
    wcsv("building_dimension_registry.csv",
         ["id", "source", "area_m2", "area_ft2", "area_yd2", "perimeter_m", "mrr_length_m", "mrr_width_m", "frontage_m", "depth_m",
          "frontage_confidence", "road_facing_bearing_deg", "road_facing_edge_m", "long_axis_bearing_deg", "nearest_road_id",
          "nearest_road_class", "dist_carriageway_m", "dist_centreline_m", "nearest_building_dist_m", "source_height_m",
          "compiler_seeded_height_m", "ue_box_width_m", "ue_box_depth_m", "ue_box_height_m", "foundation_z_m", "dem_dsm_m",
          "area_bin", "frontage_bin", "depth_bin", "w_over_playerH", "d_over_playerH", "h_over_playerH", "ueh_over_playerH",
          "area_over_playerH2", "area_over_capsule_area", "frontage_over_capsule_d",
          "gfa_G_m2", "gfa_G1_m2_hyp", "gfa_G2_m2_hyp", "gfa_G3_m2_hyp", "plot_area_m2", "ground_coverage_pct", "in_exclusion_zone", "built_in_ue"],
         [[x["id"], x["source"], f(x["area_m2"], 2), f(L.m2_to_ft2(x["area_m2"]), 1), f(L.m2_to_yd2(x["area_m2"]), 2), f(x["perimeter_m"], 2),
           f(x["mrr"]["length"]), f(x["mrr"]["width"]), f(x["frontage_m"]), f(x["depth_m"]), x["frontage_confidence"],
           f(x["road_facing_bearing_deg"], 1), f(x["road_facing_edge_length_m"], 2), f(L.enu_yaw_to_bearing(x["mrr"]["yaw_deg"]) % 180, 1),
           x["nearest_road_id"], x["nearest_road_highway"], f(x["dist_to_carriageway_m"], 2), f(x["dist_to_road_centreline_m"], 2),
           f(x["nearest_building_dist_m"], 2), "", x["height_compiler_m"],
           f(x["ue"]["mesh_width_m"]) if x["ue"] else "", f(x["ue"]["mesh_depth_m"]) if x["ue"] else "",
           f(x["ue"]["mesh_height_m"]) if x["ue"] else "", f(x["ue"]["foundation_z_m"]) if x["ue"] else "", f(x["dem_dsm_m"], 2),
           x["area_bin"], x["frontage_bin"], x["depth_bin"], f(x["ratios"]["width_over_player_h"]), f(x["ratios"]["depth_over_player_h"]),
           "", f(x["ratios"]["ue_box_height_over_player_h"]), f(x["ratios"]["area_over_player_h2"], 2),
           f(x["ratios"]["area_over_capsule_area"], 1), f(x["ratios"]["frontage_over_capsule_d"], 2),
           f(x["gfa"]["G"], 2), f(x["gfa"]["G+1"], 2), f(x["gfa"]["G+2"], 2), f(x["gfa"]["G+3"], 2), "unknown", "", x["in_exclusion_zone"],
           bool(x["ue"])] for x in recs])
    wcsv("building_shape_metrics.csv",
         ["id", "vertex_count", "area_shoelace_m2", "area_shapely_m2", "area_stored_m2", "perimeter_m", "mrr_area_m2", "mrr_area_shapely_m2",
          "hull_area_m2", "aspect_ratio", "rectangularity", "compactness", "convexity", "irregularity", "shape_class", "proportion_class",
          "size_band", "narrow", "deep", "depth_over_frontage"],
         [[x["id"], x["vertex_count"], f(x["area_m2"], 4), f(x["area_shapely_m2"], 4), x["area_stored_m2"], f(x["perimeter_m"], 3),
           f(x["mrr"]["area"], 4), f(x["mrr_area_shapely"], 4), f(x["hull_area"], 4), f(x["aspect_ratio"], 4), f(x["rectangularity"], 4),
           f(x["compactness"], 4), f(x["convexity"], 4), f(1 - x["rectangularity"], 4), x["shape_class"], x["proportion_class"],
           x["size_band"], x["narrow"], x["deep"], f(x["depth_over_frontage"], 3)] for x in recs])
    wcsv("building_box_accuracy.csv",
         ["id", "built_in_ue", "not_built_reason", "source_area_m2", "box_area_m2", "abs_diff_m2", "pct_diff", "intersection_m2",
          "box_outside_source_m2", "source_unrepresented_m2", "iou", "centroid_error_m", "orientation_error_deg", "aabb_area_m2",
          "aabb_over_box", "box_width_m", "box_depth_m", "box_height_m", "foundation_z_m", "box_road_overlap_m2", "source_road_overlap_m2",
          "status", "requires_shape_correction", "dx_vs_compiler_m", "dy_vs_compiler_m", "dyaw_vs_compiler_deg"],
         [[x["id"], bool(x["ue"]), x.get("not_built_reason", "")] +
          ([f(x["area_m2"], 3), f(x["ue"]["box_area_m2"], 3), f(x["ue"]["area_abs_diff_m2"], 3), f(x["ue"]["area_pct_diff"], 2),
            f(x["ue"]["intersection_m2"], 3), f(x["ue"]["box_outside_source_m2"], 3), f(x["ue"]["source_unrepresented_m2"], 3),
            f(x["ue"]["iou"], 4), f(x["ue"]["centroid_error_m"], 3), f(x["ue"]["orientation_error_deg"], 3),
            f(x["ue"]["world_aabb_area_m2"], 2), f(x["ue"]["world_aabb_area_m2"] / x["ue"]["box_area_m2"], 3),
            f(x["ue"]["mesh_width_m"]), f(x["ue"]["mesh_depth_m"]), f(x["ue"]["mesh_height_m"]), f(x["ue"]["foundation_z_m"]),
            f(x["ue"]["box_road_overlap_carriageway_m2"], 3), f(x["road_overlap_carriageway_m2"], 3), x["ue"]["status"],
            x["requires_shape_correction"], f(x["ue"]["transform_vs_compiler_obb"]["dx_m"], 4),
            f(x["ue"]["transform_vs_compiler_obb"]["dy_m"], 4), f(x["ue"]["transform_vs_compiler_obb"]["dyaw_deg"], 4)]
           if x["ue"] else [f(x["area_m2"], 3)] + [""] * 22) for x in recs])
    # ---- capacity candidates
    (SM / "building_capacity_candidates.json").write_text(json.dumps({
        "disclaimer": "Inferred architectural POSSIBILITIES from footprint geometry only. Not a claim of actual use. "
                      "No building heights, floor counts or plot boundaries are known.",
        "rules": {k: v for k, v in CFG.items() if k in ("rect_rectangular", "rect_near")},
        "summary": res["candidate_summary"],
        "buildings": [{"id": x["id"], "area_m2": f(x["area_m2"], 2), "frontage_m": f(x["frontage_m"]), "depth_m": f(x["depth_m"]),
                       "rectangularity": f(x["rectangularity"], 3), "shape_class": x["shape_class"],
                       "nearest_road_class": x["nearest_road_highway"], "dist_to_carriageway_m": f(x["dist_to_carriageway_m"], 2),
                       "verified_use_tag": x["candidates"]["verified_use_tag"], "inferred": x["candidates"]["inferred"],
                       "gfa_hypothetical_m2": {k: f(v, 1) for k, v in x["gfa"].items()}, "height_known": False}
                      for x in recs]}, indent=1), encoding="utf-8")
    # ---- human
    (SM / "human_scale_baseline.json").write_text(json.dumps(res["human"], indent=1, default=str), encoding="utf-8")
    # ---- PG_001
    wcsv("pg_001_compatible_footprints.csv",
         ["id", "area_m2", "frontage_m", "depth_m", "rectangularity", "mrr_length_m", "mrr_width_m", "area_ok", "frontage_ok", "depth_ok",
          "rectangularity_ok", "mrr_fit", "fit_frontage_aligned", "fit_any_rotation", "fit_angle_deg", "plot_road_overlap_m2",
          "plot_neighbour_overlap_m2", "court_road_overlap_m2", "court_neighbour_overlap_m2", "side_rear_neighbour_overlap_m2",
          "gate_track_conflict_m2", "overlaps_road", "overlaps_neighbours", "parking_court_insufficient", "boundary_strip_insufficient",
          "complete_property_fit_hypothetical", "in_exclusion_zone", "built_in_ue"],
         [[r_["id"], f(r_["area_m2"], 2), f(r_["frontage_m"]), f(r_["depth_m"]), f(r_["rectangularity"], 3), f(r_["mrr_length_m"]),
           f(r_["mrr_width_m"]), r_["area_ok"], r_["frontage_ok"], r_["depth_ok"], r_["rectangularity_ok"], r_["mrr_fit"],
           r_["fit_frontage_aligned"], r_["fit_any_rotation"], f(r_["fit_angle_deg"], 1)] +
          ([f(r_["plot_test"][k], 2) for k in ("plot_road_overlap_m2", "plot_neighbour_overlap_m2", "court_road_overlap_m2",
                                               "court_neighbour_overlap_m2", "side_rear_strip_neighbour_overlap_m2", "gate_track_conflict_m2")] +
           [r_["plot_test"][k] for k in ("overlaps_road", "overlaps_neighbours", "parking_court_insufficient",
                                         "boundary_wall_strip_insufficient", "complete_property_fit_hypothetical")]
           if r_["plot_test"] else [""] * 11) + [r_["in_exclusion_zone"], r_["built_in_ue"]]
          for r_ in pg["rows"] if r_["area_ok"] or r_["mrr_fit"] or r_["fit_any_rotation"]])
    # ---- conflicts
    conf = {"summary": res["conflicts"], "thresholds": {"road_m2": CFG["road_overlap_min_m2"], "building_m2": CFG["building_overlap_min_m2"]},
            "source_road_conflicts": [{"id": x["id"], "carriageway_overlap_m2": round(x["road_overlap_carriageway_m2"], 3),
                                       "area_m2": round(x["area_m2"], 2), "nearest_road": x["nearest_road_id"],
                                       "compiler_flag": x["road_conflict_compiler"], "built_in_ue": bool(x["ue"])}
                                      for x in recs if x["road_overlap_carriageway_m2"] > 0],
            "ue_box_road_conflicts": [{"id": x["id"], "box_overlap_m2": round(x["ue"]["box_road_overlap_carriageway_m2"], 3),
                                       "source_overlap_m2": round(x["road_overlap_carriageway_m2"], 3)}
                                      for x in recs if x["ue"] and x["ue"]["box_road_overlap_carriageway_m2"] > 0],
            "source_building_overlaps": [{"a": x["id"], "b": o["id"], "area_m2": o["area_m2"]} for x in recs for o in x["building_overlaps"]
                                         if x["id"] < o["id"]],
            "ue_box_overlaps": res["box_box_overlaps"],
            "crossing_region_boundary": [x["id"] for x in recs if not x["in_region"]],
            "compiler_flag_only": res["conflicts"]["compiler_flag_only"]}
    (SM / "geographical_conflicts.json").write_text(json.dumps(conf, indent=1), encoding="utf-8")


_BFP = None


def jload_bfp(bid):
    global _BFP
    if _BFP is None:
        _BFP = {b["id"]: b["footprint"] for b in jload(COMP / "buildings.json")}
    return _BFP[bid]


if __name__ == "__main__":
    main()
