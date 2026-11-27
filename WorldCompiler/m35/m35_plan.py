"""M35 offline planner: route-band chunk selection + collision-coverage audit + junction patches + arrival pad.

Inputs (read-only): WorldData/Compiled_v3_corridor/{route_m31_verified.json, corridor_82a_sukhna/*}
Output: WorldCompiler/m35/m35_selection.json (consumed by build_m35_playable_ue.py) + M35_ROUTE_COVERAGE.json

Coverage test: the route is densified to 2 m; every sample and every route junction is tested point-in-triangle (XY) against the
compiled collision triangles (drivable layers); the hit gives the real road Z. Holes are reported as runs and as junction
patches (only where a junction point itself is uncovered). Distances use the polyline, not waypoints.
"""
import json
import math
import os
from collections import defaultdict

WC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CD = os.path.join(WC, "WorldData", "Compiled_v3_corridor")
CC = os.path.join(CD, "corridor_82a_sukhna")
OUT = os.path.dirname(os.path.abspath(__file__))
BANDS = {"road_m": 150.0, "foliage_m": 100.0, "building_m": 1000.0}   # B0+junction boost / B1 / B3 (initial targets)
STEP = 2.0
import sys as _sys
FREEROAM = "--all" in _sys.argv           # free-roam arcade map: every compiled chunk, not just the route bands
if FREEROAM:
    BANDS = {"road_m": 1e9, "foliage_m": 1e9, "building_m": 1e9}
SEL_NAME = "freeroam_selection.json" if FREEROAM else "m35_selection.json"
COV_NAME = "FREEROAM_ROUTE_COVERAGE.json" if FREEROAM else "M35_ROUTE_COVERAGE.json"
CELL = 8.0


def seg_dist(p, a, b):
    ax, ay = a; bx, by = b
    dx, dy = bx - ax, by - ay
    L = dx * dx + dy * dy
    t = 0.0 if L == 0 else max(0.0, min(1.0, ((p[0] - ax) * dx + (p[1] - ay) * dy) / L))
    return math.hypot(p[0] - ax - t * dx, p[1] - ay - t * dy)


def bbox_dist_to_route(b, route):
    # distance from an axis-aligned box to the route polyline (0 if the route crosses it)
    x0, y0, x1, y1 = b
    best = 1e18
    for a, c in zip(route, route[1:]):
        if min(a[0], c[0]) <= x1 and max(a[0], c[0]) >= x0 and min(a[1], c[1]) <= y1 and max(a[1], c[1]) >= y0:
            return 0.0
        for q in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)):
            best = min(best, seg_dist(q, a, c))
        for q in (a, c):
            dx = max(x0 - q[0], 0, q[0] - x1); dy = max(y0 - q[1], 0, q[1] - y1)
            best = min(best, math.hypot(dx, dy))
    return best


def densify(wps, step):
    out = []
    for a, b in zip(wps, wps[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        n = max(1, int(L // step))
        for i in range(n):
            t = i / n
            out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
    out.append(tuple(wps[-1][:2]))
    return out


class TriIndex:
    def __init__(self):
        self.grid = defaultdict(list)

    def add(self, tri):
        xs = [p[0] for p in tri]; ys = [p[1] for p in tri]
        for gx in range(int(min(xs) // CELL), int(max(xs) // CELL) + 1):
            for gy in range(int(min(ys) // CELL), int(max(ys) // CELL) + 1):
                self.grid[(gx, gy)].append(tri)

    def z_at(self, x, y):
        best = None
        for (ax, ay, az), (bx, by, bz), (cx, cy, cz) in self.grid.get((int(x // CELL), int(y // CELL)), ()):
            d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
            if abs(d) < 1e-9:
                continue
            l1 = ((by - cy) * (x - cx) + (cx - bx) * (y - cy)) / d
            l2 = ((cy - ay) * (x - cx) + (ax - cx) * (y - cy)) / d
            l3 = 1 - l1 - l2
            if l1 >= -1e-6 and l2 >= -1e-6 and l3 >= -1e-6:
                z = l1 * az + l2 * bz + l3 * cz
                best = z if best is None else max(best, z)     # top-most surface (bridges)
        return best


def main():
    route_doc = json.load(open(os.path.join(CD, "route_m31_verified.json"), encoding="utf-8-sig"))
    wps = route_doc["waypoints_enu_m"]
    route = [tuple(w[:2]) for w in wps]
    samples = densify(wps, STEP)
    # return trip (Sukhna -> 82A): one-way-legal graph route from m35_reverse_route.json (divided roads use other carriageways)
    rev_doc = json.load(open(os.path.join(OUT, "m35_reverse_route.json"), encoding="utf-8"))
    rev_route = [tuple(w[:2]) for w in rev_doc["waypoints_enu_xyz"]]
    rev_samples = densify(rev_doc["waypoints_enu_xyz"], STEP)
    both = [route, rev_route]

    sel = {"visual": [], "collision": [], "foliage": [], "buildings": []}
    idx = TriIndex()
    for kind, sub, key in (("visual", "visual_chunks", None), ("collision", "collision_chunks", None)):
        for f in sorted(os.listdir(os.path.join(CC, sub))):
            d = json.load(open(os.path.join(CC, sub, f), encoding="utf-8-sig"))
            b = d["meta"]["bounds_enu_m"]
            dist = min(bbox_dist_to_route(b, r) for r in both)
            if dist <= BANDS["road_m"]:
                sel[kind].append({"file": f, "chunk_id": d["meta"]["chunk_id"], "dist_m": round(dist, 1)})
            if kind == "collision" and dist <= BANDS["road_m"]:
                ox, oy = d["meta"]["origin_enu_m"]
                for ld in d.get("drivable_layers", {}).values():
                    if not ld or not ld.get("t"):
                        continue
                    lox, loy = ld.get("origin", [ox, oy])
                    v = [(p[0] + lox, p[1] + loy, p[2]) for p in ld["v"]]
                    for t in ld["t"]:
                        idx.add((v[t[0]], v[t[1]], v[t[2]]))
    for f in sorted(os.listdir(os.path.join(CC, "foliage_chunks"))):
        d = json.load(open(os.path.join(CC, "foliage_chunks", f), encoding="utf-8-sig"))
        props = d.get("props") or []
        if props:
            xs = [p["x"] for p in props]; ys = [p["y"] for p in props]
            dist = min(bbox_dist_to_route((min(xs), min(ys), max(xs), max(ys)), r) for r in both)
            if dist <= BANDS["foliage_m"]:
                sel["foliage"].append({"file": f, "dist_m": round(dist, 1), "props": len(props)})
    for f in sorted(os.listdir(os.path.join(CC, "building_chunks_256m"))):
        d = json.load(open(os.path.join(CC, "building_chunks_256m", f), encoding="utf-8-sig"))
        bl = d.get("buildings") or []
        if bl:
            xs = [b["centroid"][0] for b in bl]; ys = [b["centroid"][1] for b in bl]
            dist = min(bbox_dist_to_route((min(xs), min(ys), max(xs), max(ys)), r) for r in both)
            if dist <= BANDS["building_m"]:
                sel["buildings"].append({"file": f, "dist_m": round(dist, 1), "buildings": len(bl)})

    # ---- collision coverage along the densified route
    holes, run, covered, zs = [], None, 0, []
    for i, (x, y) in enumerate(samples):
        z = idx.z_at(x, y)
        if z is None:
            run = run or {"start_index": i, "start_enu": [round(x, 1), round(y, 1)]}
        else:
            covered += 1
            zs.append(z)
            if run:
                run.update(end_index=i - 1, length_m=round((i - run["start_index"]) * STEP, 1), end_enu=[round(x, 1), round(y, 1)])
                holes.append(run); run = None
    if run:
        run.update(end_index=len(samples) - 1, length_m=round((len(samples) - run["start_index"]) * STEP, 1)); holes.append(run)

    rev_cov = sum(1 for (x, y) in rev_samples if idx.z_at(x, y) is not None)
    rev_holes = [[round(x, 1), round(y, 1)] for (x, y) in rev_samples if idx.z_at(x, y) is None]

    # ---- junction patches where the junction point itself has no drivable collision
    patches = []
    for j in route_doc["junctions"]:
        x, y = j["enu_m"]
        z = idx.z_at(x, y)
        if z is None:
            ring = [idx.z_at(x + r * math.cos(a), y + r * math.sin(a)) for r in (6, 10, 14) for a in [k * math.pi / 6 for k in range(12)]]
            ring = [v for v in ring if v is not None]
            patches.append({"osm_node_id": j["osm_node_id"], "enu_m": [x, y], "chainage_m": j["chainage_m"], "degree": j["degree"],
                            "z_m": round(sum(ring) / len(ring), 3) if ring else None, "radius_m": 12.0, "ring_samples": len(ring)})

    # ---- start, goal, arrival pad (Z from real collision, never hard-coded)
    sx, sy = route_doc["start_enu_m"][:2]
    gx, gy = route_doc["goal_enu_m"][:2]
    start_z = idx.z_at(sx, sy)
    goal_z = idx.z_at(gx, gy)
    (ax, ay), (bx, by) = route[-2], route[-1]
    heading = math.degrees(math.atan2(by - ay, bx - ax))
    pad = {"center_enu_m": [gx, gy], "z_m": round(goal_z, 3) if goal_z is not None else None, "size_m": [30.0, 20.0],
           "heading_enu_deg": round(heading, 2), "note": "collision-enabled arrival/stopping pad at the route goal, seated on road Z"}
    xs = [p[0] for tri in (t for cell in idx.grid.values() for t in cell) for p in tri]
    ys = [p[1] for tri in (t for cell in idx.grid.values() for t in cell) for p in tri]
    plan = {"schema": "m35-selection-v1", "freeroam": FREEROAM,
            "drivable_extent_enu_m": [round(min(xs), 1), round(min(ys), 1), round(max(xs), 1), round(max(ys), 1)], "bands_m": BANDS, "route_length_m": route_doc["total_length_m"],
            "counts": {k: len(v) for k, v in sel.items()}, "selection": sel,
            "start": {"enu_m": [sx, sy], "z_m": round(start_z, 3) if start_z is not None else None,
                      "heading_enu_deg": round(math.degrees(math.atan2(route[1][1] - route[0][1], route[1][0] - route[0][0])), 2)},
            "goal": {"enu_m": [gx, gy], "z_m": round(goal_z, 3) if goal_z is not None else None}, "arrival_pad": pad,
            "junction_patches": patches,
            # return trip: spawn on the Sukhna pad facing the first reverse segment; arrival pad at the end of the reverse route (Amity 82A)
            "reverse_start": {"enu_m": list(rev_route[0]), "z_m": round(idx.z_at(*rev_route[0]), 3),
                              "heading_enu_deg": round(math.degrees(math.atan2(rev_route[1][1] - rev_route[0][1], rev_route[1][0] - rev_route[0][0])), 2)},
            "reverse_arrival_pad": {"center_enu_m": list(rev_route[-1]), "z_m": round(idx.z_at(*rev_route[-1]), 3), "size_m": [30.0, 20.0],
                                    "heading_enu_deg": round(math.degrees(math.atan2(rev_route[-1][1] - rev_route[-2][1], rev_route[-1][0] - rev_route[-2][0])), 2),
                                    "note": "Amity 82A arrival pad for the Sukhna -> 82A trip (also the forward spawn area)"},
            "reverse_route": {"length_m": rev_doc["length_m"], "samples": len(rev_samples), "covered": rev_cov,
                              "fraction": round(rev_cov / len(rev_samples), 5), "uncovered_points_first": rev_holes[:20],
                              "start_z_m": idx.z_at(*rev_route[0]), "end_z_m": idx.z_at(*rev_route[-1])},
            "coverage": {"samples": len(samples), "covered": covered, "fraction": round(covered / len(samples), 5),
                         "holes": holes, "hole_total_m": round(sum(h["length_m"] for h in holes), 1),
                         "z_min_m": round(min(zs), 2) if zs else None, "z_max_m": round(max(zs), 2) if zs else None}}
    json.dump(plan, open(os.path.join(OUT, SEL_NAME), "w"), indent=1)
    json.dump(plan["coverage"] | {"junction_patches_needed": len(patches), "route_junctions": len(route_doc["junctions"]),
                                  "start": plan["start"], "goal": plan["goal"]},
              open(os.path.join(OUT, COV_NAME), "w"), indent=1)
    print(json.dumps({"counts": plan["counts"], "coverage_fraction": plan["coverage"]["fraction"],
                      "reverse_fraction": plan["reverse_route"]["fraction"], "reverse_len": plan["reverse_route"]["length_m"], "holes": len(holes),
                      "hole_total_m": plan["coverage"]["hole_total_m"], "junction_patches": len(patches),
                      "start": plan["start"], "goal": plan["goal"], "z_range": [plan["coverage"]["z_min_m"], plan["coverage"]["z_max_m"]]}, indent=1))
    for h in holes[:12]:
        print("hole", h)


if __name__ == "__main__":
    main()
