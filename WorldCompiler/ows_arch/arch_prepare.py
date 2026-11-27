"""Phase 3A offline preparation: triangulations + interior layouts, so the Unreal-side generator stays pure Python.

  .venv/Scripts/python.exe ows_arch/arch_prepare.py
Adds to every building in pilot_spec.json / construction_spec.json:
  roof_tris        constrained Delaunay of the wall loop (local ENU metres relative to the centroid)
  interior         (enterable only) per-floor slabs with stair opening, partition segments with door gaps,
                   front door position, stair flight layout, light points
Writes *_prepared.json next to the specs. Pure geometry; no Unreal, no production files.
"""
import json
import math
import os

import shapely
from shapely.geometry import Polygon, LineString, Point, box
from shapely.ops import unary_union
from shapely import affinity

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(HERE), "design", "OpenWorldStreaming", "phase3a")
WALL_T, PART_T = 0.23, 0.115
DOOR_W = {"room": 0.9, "bath": 0.8, "main": 1.0}
PLINTH, FTF, FTF_SHOP, SLAB = 0.45, 3.1, 3.6, 0.15


def r3(v):
    return round(float(v), 3)


def local(pts, c):
    return [(x - c[0], y - c[1]) for x, y in pts]


def _largest(g):
    if g.geom_type == "Polygon":
        return g
    polys = [p for p in getattr(g, "geoms", []) if p.geom_type in ("Polygon", "MultiPolygon")]
    polys = [q for p in polys for q in (getattr(p, "geoms", None) or [p])]
    return max(polys, key=lambda q: q.area) if polys else g


def _cdt(poly):
    tries = [lambda: poly,
             lambda: _largest(shapely.make_valid(poly)),
             lambda: _largest(shapely.make_valid(poly.simplify(0.01, preserve_topology=True))),
             lambda: _largest(shapely.make_valid(poly)).buffer(0.001, join_style=2).buffer(-0.001, join_style=2),
             lambda: shapely.set_precision(_largest(shapely.make_valid(poly)), 0.005)]
    for mk in tries:
        try:
            p = mk()
            if p.is_empty or p.geom_type != "Polygon":
                continue
            return p, shapely.constrained_delaunay_triangles(p).geoms
        except Exception:
            continue
    raise RuntimeError("triangulation failed")


def tris_of(poly):
    out_v, out_t, idx = [], [], {}
    poly, tri_geoms = _cdt(poly)
    for t in tri_geoms:
        if not poly.buffer(1e-6).contains(t.representative_point()):
            continue
        tri = []
        for x, y in list(t.exterior.coords)[:3]:
            k = (round(x, 4), round(y, 4))
            if k not in idx:
                idx[k] = len(out_v)
                out_v.append([r3(x), r3(y)])
            tri.append(idx[k])
        out_t.append(tri)
    return {"v": out_v, "t": out_t, "area": r3(sum(Polygon([out_v[a], out_v[b], out_v[c]]).area for a, b, c in out_t))}


def frame_from_front(wall, front_src_edge, rec):
    """u = along the front wall, d = inward depth direction (both unit, local ENU)."""
    we = rec["wall_edges"]
    k = next((n for n, w in enumerate(we) if w["front"]), None)
    if k is None:
        k = max(range(len(we)), key=lambda n: we[n]["len_m"])
    a, b = wall[k], wall[(k + 1) % len(wall)]
    L = math.hypot(b[0] - a[0], b[1] - a[1])
    u = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
    d = (-u[1], u[0])                      # CCW ring: interior on the left
    return k, a, b, u, d


def interior_layout(rec, c):
    wall = local(rec["wall_loop_enu"], c)
    W = Polygon(wall)
    inner = W.buffer(-WALL_T, join_style=2)
    if inner.geom_type != "Polygon":
        inner = max(inner.geoms, key=lambda g: g.area)
    k, a, b, u, d = frame_from_front(wall, rec["front_edge"], rec)
    core = Polygon(local(rec["stair_core"]["corners_enu"], c)) if rec.get("stair_core") else None
    shop = rec["category"] == "shop_kiosk"
    floors = 1 if shop else rec["floors"]
    ftf0 = FTF_SHOP if rec["category"] in ("shop_kiosk", "commercial_sco", "mixed_use") else FTF
    # project inner polygon onto the (u, d) frame
    def to_ud(p):
        return ((p[0] - a[0]) * u[0] + (p[1] - a[1]) * u[1], (p[0] - a[0]) * d[0] + (p[1] - a[1]) * d[1])

    def from_ud(s, t):
        return (a[0] + u[0] * s + d[0] * t, a[1] + u[1] * s + d[1] * t)

    us = [to_ud(p)[0] for p in inner.exterior.coords]
    ds = [to_ud(p)[1] for p in inner.exterior.coords]
    umin, umax, dmin, dmax = min(us), max(us), min(ds), max(ds)
    corridor_w = 1.45 if rec["category"] in ("attached_pg", "detached_pg") else 1.2
    Lfront = math.dist(a, b)
    # corridor centre = door position: centre of the inner span, clamped INSIDE the front wall edge [0.7, L - 0.7]
    ucen = min(max((umin + umax) / 2.0, 0.7 + corridor_w / 2), Lfront - 0.7 - corridor_w / 2) if Lfront > 2.2 + corridor_w else Lfront / 2.0
    parts = []
    door_front_u = None
    if shop:
        dd = dmin + 0.7 * (dmax - dmin)
        seg = LineString([from_ud(umin - 1, dd), from_ud(umax + 1, dd)]).intersection(inner)
        gap = box(*Point(from_ud(ucen, dd)).buffer(DOOR_W["room"] / 2).bounds)
        parts.append(seg.difference(gap))
        door_front_u = None                   # shop: the raised shutter is the entrance
    else:
        c0, c1 = ucen - corridor_w / 2, ucen + corridor_w / 2
        corridor = Polygon([from_ud(c0, dmin - 1), from_ud(c1, dmin - 1), from_ud(c1, dmax + 1), from_ud(c0, dmax + 1)])
        # corridor side walls with one door per room
        room_lines = []
        t = dmin + 3.6
        while t < dmax - 2.0:
            room_lines.append(t)
            t += 3.6
        bounds_d = [dmin] + room_lines + [dmax]
        for side in (c0, c1):
            line = LineString([from_ud(side, dmin), from_ud(side, dmax)]).intersection(inner)
            gaps = []
            for j in range(len(bounds_d) - 1):
                mid = (bounds_d[j] + bounds_d[j + 1]) / 2
                gaps.append(Point(from_ud(side, mid)).buffer(DOOR_W["room"] / 2))
            parts.append(line.difference(unary_union(gaps)))
        for t in room_lines:
            for s0, s1 in ((umin - 1, c0), (c1, umax + 1)):
                parts.append(LineString([from_ud(s0, t), from_ud(s1, t)]).intersection(inner))
        door_front_u = ucen
    if core is not None:
        hole = core.buffer(0.05, join_style=2)
        parts = [p.difference(hole) for p in parts]
        # core walls on 3 sides; the side nearest the corridor centre line stays open
        cc = list(core.exterior.coords)[:4]
        sides = [LineString([cc[n], cc[(n + 1) % 4]]) for n in range(4)]
        open_side = min(range(4), key=lambda n: abs(to_ud(sides[n].centroid.coords[0])[0] - ucen) + to_ud(sides[n].centroid.coords[0])[1] * 0.01)
        for n, sline in enumerate(sides):
            if n != open_side:
                parts.append(sline.intersection(inner))
    segs = []
    for p in parts:
        for g in (getattr(p, "geoms", None) or [p]):
            if g.geom_type == "LineString" and g.length >= 0.3:
                (x0, y0), (x1, y1) = g.coords[0], g.coords[-1]
                segs.append([r3(x0), r3(y0), r3(x1), r3(y1)])
    slabs = []
    for f in range(floors + 1):        # f = floors -> roof slab
        poly = W
        if core is not None and f >= 1 and not shop:
            poly = W.difference(core)
        slabs.append(tris_of(poly))
    stair = None
    if core is not None and not shop:
        cc = list(core.exterior.coords)[:4]
        L01 = math.dist(cc[0], cc[1]); L12 = math.dist(cc[1], cc[2])
        if L01 >= L12:
            o, ax, bx = cc[0], (cc[1][0] - cc[0][0], cc[1][1] - cc[0][1]), (cc[3][0] - cc[0][0], cc[3][1] - cc[0][1])
        else:
            o, ax, bx = cc[1], (cc[2][0] - cc[1][0], cc[2][1] - cc[1][1]), (cc[0][0] - cc[1][0], cc[0][1] - cc[1][1])
        stair = {"origin": [r3(o[0]), r3(o[1])], "run_vec": [r3(ax[0]), r3(ax[1])], "width_vec": [r3(bx[0]), r3(bx[1])],
                 "riser_m": 0.165, "landing_m": 1.0, "to_roof": True}
    lights = []
    for f in range(floors):
        z = PLINTH + f * ftf0 + (ftf0 - SLAB) - 0.25
        for frac in (0.3, 0.75):
            p = from_ud(ucen, dmin + frac * (dmax - dmin))
            if inner.contains(Point(p)) and (core is None or not core.buffer(0.3).contains(Point(p))):
                lights.append([r3(p[0]), r3(p[1]), r3(z)])
    return {"floors_enterable": floors if not shop else 1, "ground_ftf_m": ftf0, "partitions": segs, "slabs": slabs,
            "front_wall_index": k, "front_door_u_m": r3(door_front_u - min(0.0, 0.0)) if door_front_u is not None else None,
            "stair": stair, "lights": lights, "shop_counter": shop,
            "note": "rooms are a generic bay layout for gameplay testing (FICTIONAL); no furniture generated"}


def prepare(path_in, path_out, interiors=True):
    S = json.load(open(path_in))
    for rec in S["buildings"]:
        c = rec["centroid_enu"]
        wall = Polygon(local(rec["wall_loop_enu"], c))
        rec["roof_tris"] = tris_of(wall)
        rec["footprint_tris"] = tris_of(Polygon(local(rec["footprint_enu"], c)))
        if interiors and rec.get("enterable", "exterior_only") != "exterior_only":
            rec["interior"] = interior_layout(rec, c)
    json.dump(S, open(path_out, "w"))
    return S


if __name__ == "__main__":
    P = prepare(os.path.join(OUT, "pilot_spec.json"), os.path.join(OUT, "pilot_prepared.json"))
    C = prepare(os.path.join(OUT, "construction_spec.json"), os.path.join(OUT, "construction_prepared.json"), interiors=False)
    bad = [r["id"] for r in P["buildings"] + C["buildings"] if abs(r["roof_tris"]["area"] - Polygon(r["wall_loop_enu"]).area) > 0.05]
    ent = {r["id"]: (len(r["interior"]["partitions"]), len(r["interior"]["slabs"]), bool(r["interior"]["stair"]), len(r["interior"]["lights"]))
           for r in P["buildings"] if "interior" in r}
    print("roof triangulation area mismatches:", bad)
    print("enterable (partitions, slabs, stair, lights):", ent)


def prepare_context_and_parks():
    """Context massing (absolute ENU, NON-production) + OSM park/green overlays, triangulated."""
    ctx = json.load(open(os.path.join(OUT, "context_spec.json")))
    for b in ctx["buildings"]:
        b["roof_tris"] = tris_of(Polygon(b["ring_enu"]))
    lu = json.load(open(os.path.join(os.path.dirname(HERE), "WorldData", "Compiled", "mohali_82a_amity", "landuse.json")))["landuse"]
    region = box(-1100, -1100, 1100, 1100)
    parks = []
    for l in lu:
        if l["class"] not in ("park", "grass", "sports", "scrub"):
            continue
        g = Polygon(l["ring"])
        if not g.is_valid:
            g = g.buffer(0)
        g = g.intersection(region)
        for p in (getattr(g, "geoms", None) or [g]):
            if p.geom_type == "Polygon" and p.area > 10:
                parks.append({"id": l["id"], "class": l["class"], "ring_enu": [[r3(x), r3(y)] for x, y in p.exterior.coords][:-1],
                              "tris": tris_of(p)})
    ctx["parks"] = parks
    json.dump(ctx, open(os.path.join(OUT, "context_prepared.json"), "w"))
    print("context buildings", len(ctx["buildings"]), "park/green/scrub polygons", len(parks))


if __name__ == "__main__":
    prepare_context_and_parks()
