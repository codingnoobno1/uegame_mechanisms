"""M3.6 pilot plan (offline): start points, drive paths, camera views, legacy-clip polygon, context selection.
    python -I m36_prep.py  -> WorldData/M36/pilot_plan.json
Everything is derived from the compiled v4 segment (lanes.json, footprint.json) + the v3 corridor data; world frame unchanged.
"""
import glob
import json
import math
import sys
from pathlib import Path

WC = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(WC))
from tricity.road_v4.compile_v4 import Elevation  # noqa: E402

SEG = WC / "WorldData/Compiled_v4_highway/PURV_MARG_PILOT_A"
OUT = WC / "WorldData/M36/pilot_plan.json"


def ue(p):
    return [round(p[0] * 100.0, 1), round(-p[1] * 100.0, 1), round(p[2] * 100.0, 1)]


def main():
    lanes = {l["lane_id"]: l for l in json.loads((SEG / "lanes.json").read_text(encoding="utf-8"))["lanes"]}
    foot = json.loads((SEG / "footprint.json").read_text(encoding="utf-8"))["outer_edges"]
    terr = json.loads((WC / "WorldData/M36/terrain/terrain_manifest.json").read_text(encoding="utf-8"))
    el = Elevation()
    b = terr["bounds_local_m"]
    el.load_area(b["x_min"], b["y_min"], b["x_max"], b["y_max"])
    A0 = lanes["LN_COR_CHD_PURV_MARG_A_K0"]["centreline"]      # NE-bound kerbside lane (t 3.8-7.3 from the median kerb face)
    B0 = lanes["LN_COR_CHD_PURV_MARG_B_K0"]["centreline"]      # SW-bound kerbside lane

    def extend(cl, before, after):
        (x0, y0, _), (x1, y1, _) = cl[0], cl[1]
        L = math.hypot(x1 - x0, y1 - y0); tx, ty = (x1 - x0) / L, (y1 - y0) / L
        (xa, ya, _), (xb, yb, _) = cl[-2], cl[-1]
        L2 = math.hypot(xb - xa, yb - ya); ux, uy = (xb - xa) / L2, (yb - ya) / L2
        pts = []
        for d in range(int(before), 0, -10):
            x, y = x0 - tx * d, y0 - ty * d
            pts.append((x, y, (el.asphalt_z(x, y) or el.terrain_z(x, y) or cl[0][2])))
        pts += [tuple(p) for p in cl]
        for d in range(10, int(after) + 1, 10):
            x, y = xb + ux * d, yb + uy * d
            pts.append((x, y, (el.asphalt_z(x, y) or el.terrain_z(x, y) or cl[-1][2])))
        return pts, (tx, ty)

    pathA, dirA = extend(A0, 150, 120)
    pathB, dirB = extend(B0, 150, 120)
    yawA = -math.degrees(math.atan2(dirA[1], dirA[0]))
    yawB = -math.degrees(math.atan2(dirB[1], dirB[0]))
    starts = {"M36_Approach": {"pos": ue((pathA[0][0], pathA[0][1], pathA[0][2] + 1.2)), "yaw": round(yawA, 2)},
              "M36_ApproachSW": {"pos": ue((pathB[0][0], pathB[0][1], pathB[0][2] + 1.2)), "yaw": round(yawB, 2)}}
    # camera views (local metres): driver eye, pedestrian on footpath, elevated, near-orthographic top-down, asphalt close-up,
    # kerb+gutter close-up, chunk-boundary close-up, long distance, night, wet
    mid = A0[len(A0) // 2]
    tA = dirA
    nA = (-tA[1], tA[0])                  # left of NE travel = outer edge side of carriageway A
    # surface height lookup: v4 visual triangles (road, kerbs, footpath), else v3 asphalt / terrain
    stris = []
    for f in glob.glob(str(SEG / "chunks" / "*.json")):
        d = json.loads(Path(f).read_text(encoding="utf-8"))
        for m in d["visual"].values():
            V = m["v"]; stris += [(V[a], V[b], V[c]) for (a, b, c) in m["t"]]

    def surf_z(x, y):
        best = None
        for a, b, c in stris:
            if max(a[0], b[0], c[0]) < x or min(a[0], b[0], c[0]) > x or max(a[1], b[1], c[1]) < y or min(a[1], b[1], c[1]) > y:
                continue
            den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(den) < 1e-12:
                continue
            l1 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / den
            l2 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / den
            if l1 >= -1e-6 and l2 >= -1e-6 and 1 - l1 - l2 >= -1e-6:
                z = l1 * a[2] + l2 * b[2] + (1 - l1 - l2) * c[2]
                best = z if best is None else max(best, z)
        if best is None:
            best = el.asphalt_z(x, y) or el.terrain_z(x, y)
        return best

    def P(base, along, left, up):
        x, y = base[0] + tA[0] * along + nA[0] * left, base[1] + tA[1] * along + nA[1] * left
        return (x, y, surf_z(x, y) + up)
    st = A0[0]
    # chunk boundary of carriageway A nearest the middle: global chainage multiple of 50 m -> find from chunk files
    ch = sorted(json.loads(Path(f).read_text(encoding="utf-8"))["g0"] for f in glob.glob(str(SEG / "chunks" / "*_A_c*.json")))
    s0A = ch[0]
    bnd = next(g for g in ch if g > s0A + 60)
    bnd_local = bnd - s0A
    views = [
        ("driver_eye", P(st, 40, 0.0, 1.25), P(st, 120, -1.0, 1.0), 70),
        ("pedestrian_footpath", P(st, 70, 3.4, 1.65), P(st, 110, 2.0, 1.0), 75),
        ("elevated_30m", P(st, 20, 25, 30), P(st, 110, -6, 0), 60),
        ("top_down_near_ortho", P(mid, 0, -4, 380), P(mid, 0.5, -4, 0), 18),
        ("asphalt_closeup", P(st, 90, 1.0, 1.1), P(st, 93, 0.2, 0), 60),
        ("kerb_gutter_closeup", P(st, 95, 1.0, 1.0), P(st, 99, 2.4, 0.1), 60),
        ("chunk_boundary_closeup", P(st, bnd_local - 3, 1.6, 1.4), P(st, bnd_local + 2, 0.2, 0), 65),
        ("long_distance", P(st, -120, 0.5, 1.3), P(st, 220, -1.5, 1.0), 55),
    ]
    vout = []
    for name, cam, look, fov in views:
        vout.append({"name": name, "loc": ue(cam), "look_at": ue(look), "fov": fov, "settle_s": 6.0, "measure_s": 4.0})
    vout.append({"name": "night_driver_eye", "loc": vout[0]["loc"], "look_at": vout[0]["look_at"], "fov": 70, "settle_s": 10.0, "measure_s": 3.0,
                 "console_cmds": ["tricity.time 21.0"]})
    vout.append({"name": "wet_driver_eye", "loc": vout[0]["loc"], "look_at": vout[0]["look_at"], "fov": 70, "settle_s": 10.0, "measure_s": 3.0,
                 "console_cmds": ["tricity.wetness 1.0 0.5"]})
    # legacy clip polygon: A outer edge + B outer edge (B runs the other way -> closed ring), grown 0.6 m
    ring = foot[0] + foot[1]
    plan = {"schema": "m36-pilot-plan-v1", "segment": "PURV_MARG_PILOT_A", "starts": starts,
            "drive_paths_local": {"A_NE": [list(p) for p in pathA], "B_SW": [list(p) for p in pathB]},
            "views": vout, "legacy_clip_ring_local": ring, "terrain_manifest": "WorldData/M36/terrain/terrain_manifest.json",
            "crop_local": [b["x_min"], b["y_min"], b["x_max"], b["y_max"]],
            "chunk_boundary_view_at_global_chainage": bnd}
    OUT.write_text(json.dumps(plan, indent=1), encoding="utf-8")
    print(json.dumps({"starts": starts, "views": [v["name"] for v in vout], "pathA_pts": len(pathA), "boundary": bnd}, indent=1))


if __name__ == "__main__" and len(sys.argv) == 1:
    main()


# ---------------------------------------------------------------- legacy context (v3 corridor) around the pilot, clipped by the v4 footprint
CORR = WC / "WorldData/Compiled_v3_corridor/corridor_82a_sukhna"
CTX = WC / "WorldData/M36/context"


class Ring:
    def __init__(self, ring):
        self.r = [(p[0], p[1]) for p in ring]
        xs = [p[0] for p in self.r]; ys = [p[1] for p in self.r]
        self.bb = (min(xs), min(ys), max(xs), max(ys))

    def inside(self, x, y):
        c = False; r = self.r; n = len(r)
        for i in range(n):
            (x1, y1), (x2, y2) = r[i], r[(i + 1) % n]
            if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
                c = not c
        return c

    def dist(self, x, y):
        best = 1e18; r = self.r; n = len(r)
        for i in range(n):
            (x1, y1), (x2, y2) = r[i], r[(i + 1) % n]
            dx, dy = x2 - x1, y2 - y1; L2 = dx * dx + dy * dy
            u = 0.0 if L2 == 0 else max(0.0, min(1.0, ((x - x1) * dx + (y - y1) * dy) / L2))
            best = min(best, (x1 + u * dx - x) ** 2 + (y1 + u * dy - y) ** 2)
        return math.sqrt(best)

    def within(self, x, y, grow):
        b = self.bb
        if x < b[0] - grow or x > b[2] + grow or y < b[1] - grow or y > b[3] + grow:
            return False
        return self.inside(x, y) or self.dist(x, y) <= grow


def obb(fp):
    best = None
    for i in range(len(fp)):
        (x1, y1), (x2, y2) = fp[i], fp[(i + 1) % len(fp)]
        a = math.atan2(y2 - y1, x2 - x1); c, s = math.cos(a), math.sin(a)
        us = [x * c + y * s for x, y in fp]; vs = [-x * s + y * c for x, y in fp]
        area = (max(us) - min(us)) * (max(vs) - min(vs))
        if best is None or area < best[0]:
            uc, vc = (max(us) + min(us)) / 2, (max(vs) + min(vs)) / 2
            best = (area, uc * c - vc * s, uc * s + vc * c, max(us) - min(us), max(vs) - min(vs), math.degrees(a))
    return best


def wide_ring(foot, d):
    """outer edges pushed d metres further out (away from the other carriageway's edge); ends keep their chainage"""
    out = []
    for k, edge in enumerate(foot):
        other = foot[1 - k]
        for p in edge:
            q = min(other, key=lambda o: (o[0] - p[0]) ** 2 + (o[1] - p[1]) ** 2)
            dx, dy = p[0] - q[0], p[1] - q[1]; L = math.hypot(dx, dy) or 1.0
            out.append([p[0] + dx / L * d, p[1] + dy / L * d])
    return out


ROADWAY_LAYERS = {"asphalt", "bridge_deck", "marking", "median_kerb", "median_cap"}


def context(plan):
    ring = Ring(plan["legacy_clip_ring_local"])
    foot = json.loads((SEG / "footprint.json").read_text(encoding="utf-8"))["outer_edges"]
    wide = Ring(wide_ring(foot, 4.0))
    x0, y0, x1, y1 = plan["crop_local"]
    CTX.mkdir(parents=True, exist_ok=True)
    for f in CTX.glob("*.json"):
        f.unlink()
    rep = {"visual": [], "collision": [], "props": 0, "props_dropped": 0, "buildings": 0, "buildings_dropped": 0}

    def chunk_in_crop(meta):
        b = meta["bounds_enu_m"]
        return not (b[2] < x0 or b[0] > x1 or b[3] < y0 or b[1] > y1)

    for kind, key in (("visual", "layers"), ("collision", None)):
        for f in sorted((CORR / (kind + "_chunks")).glob("*.json")):
            d = json.loads(f.read_text(encoding="utf-8"))
            if not chunk_in_crop(d["meta"]):
                continue
            groups = [d["layers"]] if kind == "visual" else [d.get("drivable_layers", {}), d.get("barrier_layers", {})]
            removed = 0
            for g in groups:
                if not isinstance(g, dict):
                    continue
                for ln, ld in g.items():
                    if not ld or not ld.get("t"):
                        continue
                    lox, loy = ld.get("origin", d["meta"]["origin_enu_m"])
                    V = ld["v"]; keep = []
                    rg = ring if ln in ROADWAY_LAYERS else wide
                    for t in ld["t"]:
                        pts = [(V[k][0] + lox, V[k][1] + loy) for k in t]
                        if kind == "visual":      # centroid inside the v4 footprint (+0.6 m) -> replaced by v4
                            cxx = sum(p[0] for p in pts) / 3; cyy = sum(p[1] for p in pts) / 3
                            drop = rg.within(cxx, cyy, 0.6)
                        else:                     # collision: only triangles fully covered by v4 -> no holes at the seams
                            drop = all(rg.within(p[0], p[1], 0.0) for p in pts)
                        if drop:
                            removed += 1
                        else:
                            keep.append(t)
                    ld["t"] = keep
            (CTX / ("%s_%s" % (kind, f.name))).write_text(json.dumps(d), encoding="utf-8")
            rep[kind].append({"chunk": f.stem, "origin": d["meta"]["origin_enu_m"], "tris_removed": removed})
    props = []
    for f in sorted((CORR / "foliage_chunks").glob("*.json")):
        for p in json.loads(f.read_text(encoding="utf-8")).get("props") or []:
            if not (x0 <= p["x"] <= x1 and y0 <= p["y"] <= y1):
                continue
            if ring.within(p["x"], p["y"], 9.0):     # v4 roadside grammar owns the pilot window (median + footpath + verge)
                rep["props_dropped"] += 1; continue
            props.append(p)
    rep["props"] = len(props)
    blds = []
    for f in sorted((CORR / "building_chunks_256m").glob("*.json")):
        for b in json.loads(f.read_text(encoding="utf-8")).get("buildings") or []:
            cx_, cy_ = b["centroid"]
            if not (x0 + 20 <= cx_ <= x1 - 20 and y0 + 20 <= cy_ <= y1 - 20):
                continue
            if any(ring.within(x, y, 8.0) for x, y in b["footprint"]) or ring.within(cx_, cy_, 8.0):
                rep["buildings_dropped"] += 1; continue
            _, ox_, oy_, w, dd, yaw = obb(b["footprint"])
            blds.append({"cx": round(ox_, 3), "cy": round(oy_, 3), "w": round(w, 3), "d": round(dd, 3), "yaw_enu_deg": round(yaw, 3),
                         "bz": b.get("base_z_m", 0.0), "h": b.get("height_m", 10.0), "cls": b.get("class", "residential")})
    rep["buildings"] = len(blds)
    (CTX / "props.json").write_text(json.dumps(props), encoding="utf-8")
    (CTX / "buildings.json").write_text(json.dumps(blds), encoding="utf-8")
    (CTX / "context_report.json").write_text(json.dumps(rep, indent=1), encoding="utf-8")
    print(json.dumps({k: (len(v) if isinstance(v, list) else v) for k, v in rep.items()}),
          "removed vis", sum(c["tris_removed"] for c in rep["visual"]), "col", sum(c["tris_removed"] for c in rep["collision"]))


if __name__ == "__main__" and len(sys.argv) > 1 and sys.argv[1] == "context":
    context(json.loads(OUT.read_text(encoding="utf-8")))
