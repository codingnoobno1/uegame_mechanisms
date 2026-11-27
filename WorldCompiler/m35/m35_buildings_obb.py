"""Oriented building boxes + road-clearance check (offline). Used by build_m35_playable_ue.py and build_freeroam_ue.py.

Why: the corridor builder placed each building as a cube scaled to the footprint's axis-aligned bounding box (yaw 0, min 5 m).
For rotated footprints that box spills metres onto adjacent roads (M35 editor drive 2026-11-26: the car hit the AABB of
ovt_6b1ca794 on the Amity campus lane, 2.84 m from the route, and stuck there for 30 min).

Here: each footprint -> minimum-area oriented rectangle (rotating calipers on the convex hull), no minimum size. The box is then
sampled on a 1 m grid (inset 0.3 m); if any sample lies on drivable road collision (all compiled collision chunks, i.e. the
free-roam road set, which contains the M35 set), the building is dropped and listed in the report (OSM/Overture building on a road).
Output: m35_buildings_obb.json  {"chunks": {file: [{id, cls, cx, cy, w, d, yaw_enu_deg, h, bz}]}, "dropped": [...], counts}
"""
import json
import math
import os

from m35_plan import CC, OUT, TriIndex

INSET = 0.3


def hull(pts):
    pts = sorted(set(map(tuple, pts)))
    if len(pts) < 3:
        return pts
    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo, up = [], []
    for p in pts:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], p) <= 0:
            lo.pop()
        lo.append(p)
    for p in reversed(pts):
        while len(up) >= 2 and cross(up[-2], up[-1], p) <= 0:
            up.pop()
        up.append(p)
    return lo[:-1] + up[:-1]


def min_rect(fp):
    h = hull(fp)
    best = None
    for a, b in zip(h, h[1:] + h[:1]):
        ang = math.atan2(b[1] - a[1], b[0] - a[0])
        c, s = math.cos(ang), math.sin(ang)
        us = [p[0] * c + p[1] * s for p in h]
        vs = [-p[0] * s + p[1] * c for p in h]
        area = (max(us) - min(us)) * (max(vs) - min(vs))
        if best is None or area < best[0]:
            um, vm = (max(us) + min(us)) / 2, (max(vs) + min(vs)) / 2
            best = (area, um * c - vm * s, um * s + vm * c, max(us) - min(us), max(vs) - min(vs), math.degrees(ang))
    return best[1:]


def main():
    idx = TriIndex()
    for f in sorted(os.listdir(os.path.join(CC, "collision_chunks"))):
        d = json.load(open(os.path.join(CC, "collision_chunks", f), encoding="utf-8-sig"))
        ox, oy = d["meta"]["origin_enu_m"]
        for ld in d.get("drivable_layers", {}).values():
            if not ld or not ld.get("t"):
                continue
            lox, loy = ld.get("origin", [ox, oy])
            v = [(p[0] + lox, p[1] + loy, p[2]) for p in ld["v"]]
            for t in ld["t"]:
                idx.add((v[t[0]], v[t[1]], v[t[2]]))
    out, dropped, kept, aabb_overlaps = {}, [], 0, 0
    for f in sorted(os.listdir(os.path.join(CC, "building_chunks_256m"))):
        d = json.load(open(os.path.join(CC, "building_chunks_256m", f), encoding="utf-8-sig"))
        lst = []
        for b in d.get("buildings") or []:
            fp = b["footprint"]
            fp = fp[0] if isinstance(fp[0][0], list) else fp
            fp = [p[:2] for p in fp]
            cx, cy, w, dd, yaw = min_rect(fp)
            w, dd = min(60.0, w), min(60.0, dd)
            c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            hits = 0
            nu, nv = max(2, int(w) + 1), max(2, int(dd) + 1)
            for i in range(nu + 1):
                for j in range(nv + 1):
                    u = -w / 2 + INSET + (w - 2 * INSET) * i / nu
                    v = -dd / 2 + INSET + (dd - 2 * INSET) * j / nv
                    if idx.z_at(cx + u * c - v * s, cy + u * s + v * c) is not None:
                        hits += 1
            # old-style AABB (min 5 m) for the report: how many would have touched a road
            xs, ys = [p[0] for p in fp], [p[1] for p in fp]
            ax, ay = max(5.0, min(60.0, max(xs) - min(xs))), max(5.0, min(60.0, max(ys) - min(ys)))
            mx, my = b["centroid"]
            if any(idx.z_at(mx + (i / 6 - 0.5) * ax, my + (j / 6 - 0.5) * ay) is not None for i in range(7) for j in range(7)):
                aabb_overlaps += 1
            rec = {"id": b.get("id"), "cls": b.get("class"), "cx": round(cx, 3), "cy": round(cy, 3), "w": round(w, 3), "d": round(dd, 3),
                   "yaw_enu_deg": round(yaw, 3), "h": float(b.get("height_m", 10.0)), "bz": float(b.get("base_z_m", 0.0))}
            if hits:
                dropped.append(rec | {"chunk": f, "road_samples": hits})
            else:
                lst.append(rec)
                kept += 1
        out[f] = lst
    doc = {"schema": "m35-buildings-obb-v1", "inset_m": INSET, "kept": kept, "dropped_on_road": len(dropped),
           "old_aabb_boxes_touching_road": aabb_overlaps, "chunks": out, "dropped": dropped}
    json.dump(doc, open(os.path.join(OUT, "m35_buildings_obb.json"), "w"), indent=0)
    print(json.dumps({k: doc[k] for k in ("kept", "dropped_on_road", "old_aabb_boxes_touching_road")}))


if __name__ == "__main__":
    main()
