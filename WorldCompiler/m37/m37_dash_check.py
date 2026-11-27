"""Strict dash check (M3.7): marking triangles -> connected components (shared vertex index, per chunk) -> u-range (UV0.u = global
chainage) and mean lateral position; pieces touching at a chunk boundary are re-joined; each re-joined dash is then compared with the
IRC pattern of the marking section it lies in (LM02 normal 3/6 m, LM12 warning 3/3 m) incl. dash phase on global chainage.
    python -I m37/m37_dash_check.py <segment> [...]   (reads WorldData/M37/Compiled_v4)"""
import json, math, sys
from pathlib import Path
WC = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(WC))
from tricity.road_v4.section import load_markings

def comps(t):
    par = {}
    def f(a):
        while par.setdefault(a, a) != a:
            par[a] = par[par[a]]; a = par[a]
        return a
    for a, b, c in t:
        ra, rb, rc = f(a), f(b), f(c); par[rb] = ra; par[f(c)] = ra
    out = {}
    for tri in t:
        out.setdefault(f(tri[0]), set()).update(tri)
    return list(out.values())

def check(seg):
    d = (WC / "WorldData/M37/Compiled_v4" / seg) if (WC / "WorldData/M37/Compiled_v4" / seg).exists() else (WC / "WorldData/Compiled_v4_highway" / seg)
    man = json.loads((d / "manifest.json").read_text(encoding="utf-8"))
    mreg = {m["id"]: m for m in load_markings()["markings"]}
    rule = next(r for r in load_markings()["application_rules"] if r["id"] == "R_DIVIDED_URBAN_4_6_LANE")
    import numpy as np
    from scipy.spatial import cKDTree
    lanes = json.loads((d / "lanes.json").read_text(encoding="utf-8"))["lanes"]
    ref = {l["carriageway"]: cKDTree(np.array([p[:2] for p in l["centreline"]])) for l in lanes if l["lane_id"].endswith("_K0")}
    by = {}
    for f in sorted((d / "chunks").glob("*.json")):
        c = json.loads(f.read_text(encoding="utf-8"))
        m = c["markings"]
        for vs in comps(m["t"]):
            us = [m["uv"][k][0] for k in vs]
            # lateral of a ribbon: distance of its centroid from chunk asphalt median edge is not stored; use uv.v range midpoint as id
            cx = sum(m["v"][k][0] for k in vs) / len(vs); cy = sum(m["v"][k][1] for k in vs) / len(vs)
            lat = round(ref[c["carriageway"]].query([cx, cy])[0] * 2) / 2      # distance from the kerbside lane centreline, 0.5 m bins
            by.setdefault((c["carriageway"], lat), []).append([min(us), max(us), c["g0"], c["g1"]])
    res = {"seg": seg, "dashes": 0, "bad_len": 0, "bad_phase": 0, "max_dev_m": 0.0, "lines": 0}
    sect = man.get("marking_sections_resolved", {})
    for (cw, lat), ps in by.items():
        ps.sort()
        mg = []
        for p in ps:
            if mg and abs(mg[-1][1] - p[0]) < 1e-3 and (abs(p[0] - p[2]) < 1e-3):
                mg[-1][1] = p[1]; mg[-1][3] = p[3]
            else:
                mg.append(list(p))
        if max(q[1] - q[0] for q in mg) > 20:
            continue                     # continuous edge line
        res["lines"] += 1
        g0 = min(q[2] for q in ps); g1 = max(q[3] for q in ps)
        for u0, u1, a, b in mg:
            if u0 <= g0 + 1e-3 or u1 >= g1 - 1e-3:
                continue                 # clipped by the window end
            mid = (u0 + u1) / 2
            sec = "normal"
            for r in sect.get(cw, []):
                if r["g0"] <= mid < r["g1"]:
                    sec = r["section"]
            mk = mreg[rule[sec]["lane_line"]]
            per = mk["dash_m"] + mk["gap_m"]
            L = u1 - u0
            res["dashes"] += 1
            # a dash cut by a section boundary is legitimately shorter
            cut = any(abs(u1 - r["g0"]) < 0.01 or abs(u0 - r["g0"]) < 0.01 or abs(u1 - r["g1"]) < 0.01 for r in sect.get(cw, []))
            dev = abs(L - mk["dash_m"])
            if dev > 0.01 and not cut:
                res["bad_len"] += 1; res["max_dev_m"] = max(res["max_dev_m"], dev)
            ph = (u0 % per)
            if min(ph, per - ph) > 0.01 and not cut:
                res["bad_phase"] += 1
    res["pass"] = res["bad_len"] == 0 and res["bad_phase"] == 0 and res["dashes"] > 0
    return res

if __name__ == "__main__":
    out = [check(s) for s in sys.argv[1:]]
    print(json.dumps(out, indent=1))
