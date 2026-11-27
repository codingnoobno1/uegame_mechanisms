"""Phase 3A runtime test specs (UTricityDriveTestSubsystem). Offline; writes JSON specs only.

  .venv/Scripts/python.exe ows_arch/ows_tests.py <run_dir>
Outputs in <run_dir>: spec_views.json (fixed-camera distance series), spec_drive.json (vehicle routes),
spec_walk.json (on-foot), routes.json (route geometry, revalidated for the APPROVED southern pilot).
Identical camera settings everywhere: FOV 60, 1920x1080 (runner), fixed exposure (map PPV), fixed sun.
"""
import heapq
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
WC = os.path.dirname(HERE)
P3A = os.path.join(WC, "design", "OpenWorldStreaming", "phase3a")
ROADS = json.load(open(os.path.join(WC, "WorldData", "Compiled", "mohali_82a_amity", "roads.json")))["roads"]
PILOT = (50.0, -550.0, 300.0, -300.0)
CM = 100.0
DIST = [5, 10, 25, 50, 100, 200, 300, 500, 750, 1000, 1500, 2000]
EXTENT = 1088.0
RANK = {"primary": 4, "primary_link": 4, "tertiary": 3, "tertiary_link": 3, "residential": 2, "unclassified": 2, "service": 1}

spec = json.load(open(os.path.join(P3A, "pilot_prepared.json")))
by = {b["id"]: b for b in spec["buildings"]}


def ue(x, y, z):
    return [round(x * CM, 1), round(-y * CM, 1), round(z * CM, 1)]


def height(rec):
    fl = max(1, rec["floors"] or 1)
    base = 0.15 if rec["category"] in ("shop_kiosk", "commercial_sco", "mixed_use") else 0.45
    return base + (3.6 if base == 0.15 else 3.1) + (fl - 1) * 3.1 + 1.0


def front_normal(rec):
    c = rec["centroid_enu"]
    w = [(p[0] - c[0], p[1] - c[1]) for p in rec["wall_loop_enu"]]
    k = next((i for i, e in enumerate(rec["wall_edges"]) if e["front"]), max(range(len(w)), key=lambda i: math.dist(w[i], w[(i + 1) % len(w)])))
    a, b = w[k], w[(k + 1) % len(w)]
    L = math.dist(a, b)
    u = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
    return (u[1], -u[0]), ((a[0] + b[0]) / 2 + c[0], (a[1] + b[1]) / 2 + c[1])


def views():
    out = []
    for label, bid in spec["representative_lod_set"].items():
        rec = by[bid]
        n, mid = front_normal(rec)
        H = height(rec)
        tx, ty, tz = mid[0], mid[1], H * 0.5
        for d in DIST:
            z = 1.7 if d <= 50 else 40.0
            cx, cy = tx + n[0] * d, ty + n[1] * d
            out.append({"name": "%s_%04dm%s" % (label, d, "" if z < 2 else "_elev40"), "loc": ue(cx, cy, z), "look_at": ue(tx, ty, tz),
                        "fov": 60.0, "settle_s": 5.0, "measure_s": 3.0,
                        "_meta": {"building": bid, "distance_m": d, "camera_z_m": z, "inside_loaded_extent": abs(cx) < EXTENT and abs(cy) < EXTENT}})
    pcx, pcy = (PILOT[0] + PILOT[2]) / 2, (PILOT[1] + PILOT[3]) / 2
    for name, (cx, cy, cz) in {"overview_south_300m_elev60": (pcx, pcy - 300, 60), "overview_east_750m_elev80": (pcx + 750, pcy + 50, 80),
                               "overview_northwest_1500m_elev120": (pcx - 1060, pcy + 1060, 120), "rooftop_pg_enterable": None}.items() if False else []:
        pass
    for name, v in {"overview_south_300m_elev60": (pcx, pcy - 300, 60), "overview_east_750m_elev80": (pcx + 750, pcy + 50, 80),
                    "overview_northwest_1500m_elev120": (pcx - 1060, pcy + 1060, 120), "rooftop_pg_enterable": None}.items():
        if v is not None:
            cx, cy, cz = v
        if name == "rooftop_pg_enterable":
            rec = by[spec["enterable"]["attached_pg"]]
            c = rec["centroid_enu"]
            out.append({"name": name, "loc": ue(c[0], c[1], height(rec) + 1.7), "look_at": ue(pcx, pcy - 120, 6.0), "fov": 60.0, "settle_s": 5.0, "measure_s": 3.0})
            continue
        out.append({"name": name, "loc": ue(cx, cy, cz), "look_at": ue(pcx, pcy, 5.0), "fov": 60.0, "settle_s": 6.0, "measure_s": 3.0})
    # reference street: eye-level views along the street, both directions
    import shapely.geometry as sg
    ref = next(r for r in ROADS if r["id"] == spec["reference_street"])
    ln = sg.LineString(ref["points"]).intersection(sg.box(PILOT[0] - 20, PILOT[1] - 20, PILOT[2] + 20, PILOT[3] + 20))
    if ln.geom_type != "LineString":
        ln = max(ln.geoms, key=lambda g: g.length)
    for i, f in enumerate((0.15, 0.5, 0.85)):
        p = ln.interpolate(ln.length * f)
        for sgn in (+1, -1):
            q = ln.interpolate(min(ln.length, max(0.0, ln.length * f + sgn * 30)))
            out.append({"name": "refstreet_%d_%s" % (i, "fwd" if sgn > 0 else "back"), "loc": ue(p.x, p.y, 1.7), "look_at": ue(q.x, q.y, 3.0),
                        "fov": 60.0, "settle_s": 4.0, "measure_s": 2.0})
    out.append({"name": "refstreet_aerial", "loc": ue(ln.interpolate(ln.length / 2).x - 60, ln.interpolate(ln.length / 2).y - 60, 45.0),
                "look_at": ue(ln.interpolate(ln.length / 2).x, ln.interpolate(ln.length / 2).y, 2.0), "fov": 60.0, "settle_s": 5.0, "measure_s": 2.0})
    con = json.load(open(os.path.join(P3A, "construction_prepared.json")))
    cx0, cy0, cx1, cy1 = con["window_enu"]
    out.append({"name": "construction_window_aerial", "loc": ue((cx0 + cx1) / 2 + 90, (cy0 + cy1) / 2 - 110, 55.0),
                "look_at": ue((cx0 + cx1) / 2, (cy0 + cy1) / 2, 2.0), "fov": 60.0, "settle_s": 5.0, "measure_s": 2.0})
    for key, bid in spec["enterable"].items():
        rec = by[bid]
        mid, n = door(rec)                  # real door point; n points out of the building
        z = 1.6 + (0.15 if key == "shop" else 0.45)
        # just inside the front door, looking into the building (was: centroid looking +X, usually into a partition)
        out.append({"name": "interior_%s_ground" % key, "loc": ue(mid[0] - n[0] * 1.0, mid[1] - n[1] * 1.0, z),
                    "look_at": ue(mid[0] - n[0] * 8.0, mid[1] - n[1] * 8.0, z - 0.2), "fov": 80.0, "settle_s": 4.0, "measure_s": 2.0})
        out.append({"name": "interior_%s_doorway_from_street" % key, "loc": ue(mid[0] + n[0] * 4.0, mid[1] + n[1] * 4.0, 1.7),
                    "look_at": ue(mid[0] - n[0] * 3.0, mid[1] - n[1] * 3.0, 1.4), "fov": 70.0, "settle_s": 4.0, "measure_s": 2.0})
    return out


# ------------------------------------------------------------------ road graph (directed, clipped to the region)
G, XY = {}, {}
for r in ROADS:
    if r.get("highway") not in RANK or r.get("status", "open") != "open":
        continue
    for k in range(len(r["nodes"]) - 1):
        a, b = r["nodes"][k], r["nodes"][k + 1]
        pa, pb = r["points"][k], r["points"][k + 1]
        if max(abs(pa[0]), abs(pa[1]), abs(pb[0]), abs(pb[1])) > 1050:
            continue
        XY[a], XY[b] = pa, pb
        w = math.dist(pa, pb)
        G.setdefault(a, {})[b] = (w, r["id"], r["highway"])
        if not r.get("oneway"):
            G.setdefault(b, {})[a] = (w, r["id"], r["highway"])


def nearest(x, y, k=6, inside=None):
    pool = [n for n in XY if inside is None or (inside[0] <= XY[n][0] < inside[2] and inside[1] <= XY[n][1] < inside[3])]
    return sorted(pool, key=lambda n: (XY[n][0] - x) ** 2 + (XY[n][1] - y) ** 2)[:k]


def dij(s, t):
    dist, prev, pq = {s: 0.0}, {}, [(0.0, s)]
    while pq:
        d, u = heapq.heappop(pq)
        if u == t:
            break
        if d > dist.get(u, 1e18):
            continue
        for v, (w, _, _) in G.get(u, {}).items():
            if d + w < dist.get(v, 1e18):
                dist[v], prev[v] = d + w, u
                heapq.heappush(pq, (d + w, v))
    if t not in dist:
        return None
    p = [t]
    while p[-1] != s:
        p.append(prev[p[-1]])
    return p[::-1]


def route(name, wps, kph, inside=None):
    cands = [nearest(x, y, 6, inside) for x, y in wps]
    path = [cands[0][0]]
    for nxt in cands[1:]:
        best = None
        for b in nxt:
            seg = dij(path[-1], b)
            if seg and (best is None or len(seg) < len(best)):
                best = seg
        if best is None:
            return {"name": name, "error": "no legal path"}
        path += best[1:]
    # collapse dead-end spurs (A -> B -> A): waypoints that snap onto a cul-de-sac made 180-degree reversals a car cannot drive
    changed = True
    while changed:
        changed = False
        for i in range(1, len(path) - 1):
            if path[i - 1] == path[i + 1]:
                del path[i:i + 2]
                changed = True
                break
    pts = [XY[n] for n in path]
    length = sum(math.dist(pts[i], pts[i + 1]) for i in range(len(pts) - 1))
    return {"name": name, "length_m": round(length, 1), "nodes": len(path), "points_enu": [[round(x, 2), round(y, 2)] for x, y in pts],
            "roads": list(dict.fromkeys(G[a][b][1] for a, b in zip(path, path[1:]))), "kph": kph,
            "cells256_crossed": len({(math.floor((x + 1024) / 256), math.floor((y + 1024) / 256)) for x, y in pts}),
            "cells128_crossed": len({(math.floor((x + 1024) / 128), math.floor((y + 1024) / 128)) for x, y in pts})}


px0, py0, px1, py1 = PILOT
pcx, pcy = (px0 + px1) / 2, (py0 + py1) / 2
ROUTES = [
    route("R1_pilot_loop", [(px0 + 25, py0 + 25), (px1 - 25, py0 + 25), (px1 - 25, py1 - 25), (px0 + 25, py1 - 25), (px0 + 25, py0 + 25)], 25, inside=PILOT),
    route("R2_west_east", [(-990, pcy), (990, pcy)], 50),
    route("R3_high_speed", [(-900, -900), (990, 160), (520, 990)], 80),
    route("R4_pilot_to_amity_frontage", [(pcx, pcy), (0.0, -250.0)], 40),
    route("R6_direction_change", [(pcx, pcy), (pcx + 420, pcy + 40), (pcx, pcy)], 40),
]


def yaw_of(p0, p1):
    return round(-math.degrees(math.atan2(p1[1] - p0[1], p1[0] - p0[0])), 2)


def turn_deg(a, b, c):
    h1 = math.atan2(b[1] - a[1], b[0] - a[0])
    h2 = math.atan2(c[1] - b[1], c[0] - b[0])
    return abs(math.degrees((h2 - h1 + math.pi) % (2 * math.pi) - math.pi))


def densify(pts, kph, step=3.0):
    """Points every <= step m along the road polyline (the harness steers at a 5-18 m look-ahead point; with 30-50 m
    vertex spacing it aimed corner-to-corner and cut across plots), slowing to 12-15 kph within 20 m of sharp turns."""
    corners = []
    for i in range(1, len(pts) - 1):
        t = turn_deg(pts[i - 1], pts[i], pts[i + 1])
        if t > 35:
            corners.append((pts[i], 12.0 if t > 60 else 15.0))
    out = [(pts[0][0], pts[0][1], kph)]
    for a, b in zip(pts, pts[1:]):
        n = max(1, int(math.ceil(math.dist(a, b) / step)))
        for k in range(1, n + 1):
            x, y = a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n
            v = kph
            for c, ck in corners:
                if math.dist((x, y), c) < 20.0:
                    v = min(v, ck)
            out.append((x, y, v))
    return out


def scenario(r, settle=3.0):
    pts = r["points_enu"]
    dense = densify(pts, r["kph"])
    # loops: the harness ends a run within 4 m of the last point, so a route that returns to its start ended at t=0 (R6)
    while len(dense) > 2 and math.dist(dense[-1][:2], dense[0][:2]) < 30.0:
        dense.pop()
    # time budget from the per-point target speeds (corners are 12-15 km/h), x1.5 for acceleration + 20 s
    ideal = sum(math.dist(a[:2], b[:2]) / (max(b[2], 5.0) / 3.6) for a, b in zip(dense, dense[1:]))
    dur = ideal * 1.5 + 20
    return {"name": r["name"], "start": ue(pts[0][0], pts[0][1], 1.0), "yaw": yaw_of(pts[0], pts[1]), "settle_s": settle,
            "duration_s": round(dur, 1), "stop_s": 4.0, "fps_cap": 0, "hide_hud": True,
            "path": [[round(x * CM, 1), round(-y * CM, 1), round(v, 1)] for x, y, v in dense[1:]],
            "shots": [{"t": round(dur * f, 1), "name": "%s_%02d" % (r["name"], int(f * 100))} for f in (0.25, 0.5, 0.75)]}


def door(rec):
    """Real front-door point (interior layout: front_wall_index + front_door_u_m along the wall loop) and the outward normal."""
    import shapely.geometry as sg
    it = rec.get("interior") or {}
    w = rec["wall_loop_enu"]
    i = it.get("front_wall_index")
    if i is None:
        n, mid = front_normal(rec)
        return mid, n
    a, b = w[i], w[(i + 1) % len(w)]
    L = math.dist(a, b)
    u = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
    du = it.get("front_door_u_m")
    t = min(max(float(du) if du is not None else L / 2, 0.0), L)
    p = (a[0] + u[0] * t, a[1] + u[1] * t)
    # outward = right-hand side of a counter-clockwise loop (a point test near the door is ambiguous: the wall loop is
    # inset ~1 m inside the footprint, so points 1 m either side of the door are both inside the footprint)
    ccw = sg.LinearRing(w).is_ccw
    n = (u[1], -u[0]) if ccw else (-u[1], u[0])
    return p, n


def walk():
    """W1-W3: start 12 m outside the real door of each enterable building, walk in through the doorway and on into the interior.
    Pass = the character ends inside the footprint (verify_report.py); interiors have no scripted doors (open doorways)."""
    out = []
    for k, (key, label) in enumerate((("attached_pg", "pg"), ("residential_house", "house"), ("shop", "shop")), start=1):
        bid = spec["enterable"].get(key)
        if not bid:
            continue
        rec = by[bid]
        p, n = door(rec)
        sx, sy = p[0] + n[0] * 12, p[1] + n[1] * 12
        bw = rec.get("boundary_wall")
        if bw:   # walk in through the (fictional) boundary-wall gate: start on the door->gate line, 6 m beyond the gate
            gx, gy = (bw["p0_enu"][0] + bw["p1_enu"][0]) / 2, (bw["p0_enu"][1] + bw["p1_enu"][1]) / 2
            dx, dy = gx - p[0], gy - p[1]
            L = math.hypot(dx, dy) or 1.0
            sx, sy = gx + dx / L * 6.0, gy + dy / L * 6.0
        nm = "W%d_walk_into_%s" % (k, label)
        out.append({"name": nm, "building_id": bid, "door_enu": [round(p[0], 2), round(p[1], 2)], "use_player_start": False,
                    "start": ue(sx, sy, 1.2), "yaw": yaw_of((sx, sy), p), "settle_s": 3.0, "duration_s": 16.0, "stop_s": 1.0,
                    "fps_cap": 0, "hide_hud": True, "keys": [{"key": "W", "t0": 1.0, "t1": 9.0}],
                    "shots": [{"t": 1.5, "name": nm + "_approach"}, {"t": 4.0, "name": nm + "_doorway"}, {"t": 10.0, "name": nm + "_inside"}]})
    return out


if __name__ == "__main__":
    run = sys.argv[1]
    os.makedirs(run, exist_ok=True)
    common = {"out_dir": run.replace("\\", "/"), "warmup_s": 12.0, "block_physical_input": True, "lod_mesh_prefix": "SM_OWS"}
    json.dump(dict(common, label="ows_views", probe_only=True, views=views()), open(os.path.join(run, "spec_views.json"), "w"), indent=1)
    drv = [scenario(r) for r in ROUTES if not r.get("error")]
    json.dump(dict(common, label="ows_drive", out_dir=common["out_dir"] + "/drive", scenarios=drv), open(os.path.join(run, "spec_drive.json"), "w"), indent=1)
    json.dump(dict(common, label="ows_walk", out_dir=common["out_dir"] + "/walk", scenarios=walk()), open(os.path.join(run, "spec_walk.json"), "w"), indent=1)
    json.dump({"routes": ROUTES}, open(os.path.join(run, "routes.json"), "w"), indent=1)
    print(json.dumps([{k: r.get(k) for k in ("name", "length_m", "nodes", "cells256_crossed", "cells128_crossed", "error")} for r in ROUTES], indent=0))
    print("views", len(views()))
