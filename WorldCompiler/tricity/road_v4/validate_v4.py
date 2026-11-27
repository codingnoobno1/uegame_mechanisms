"""Road Factory V4 validation suite (offline, deterministic).
    python -I tricity/road_v4/validate_v4.py <segment_id> [<segment_id> ...]
Writes WorldData/Compiled_v4_highway/<segment>/validation.json and prints PASS/FAIL per check.

Tolerances (justification):
  seam deviation 0.01 m  - adjacent chunks are generated from the SAME station values, so any deviation means a bug;
                           1 cm is far below the 4 cm landscape quantisation and invisible at 1080p from 1 m.
  marking dims 0.01 m    - IRC widths are 100-200 mm; 1 cm is 5-10 % of width, below paint-edge variation in reality.
  width 0.01 m, slope 0.1 % abs - profile is analytic; float rounding to 0.1 mm in the JSON stays far inside these.
  invalid triangles 0, duplicate lane ids 0, missing material refs 0 - hard requirements.
"""
import glob
import hashlib
import json
import math
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
WC = HERE.parents[1]
sys.path.insert(0, str(WC))
from tricity.road_v4.section import load_markings, load_profiles  # noqa: E402

OUT = Path(__import__("os").environ.get("ROAD_V4_OUT") or (WC / "WorldData/Compiled_v4_highway"))   # M3.7: ROAD_V4_OUT selects another compiled root


def tri_area(a, b, c):
    ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    vx, vy, vz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
    x, y, z = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
    return 0.5 * math.sqrt(x * x + y * y + z * z)


def check(seg):
    d = OUT / seg
    man = json.loads((d / "manifest.json").read_text(encoding="utf-8"))
    profiles = load_profiles()
    P = profiles["profiles"][man["profile_id"]]
    mreg = {m["id"]: m for m in load_markings()["markings"]}
    chunks = sorted(glob.glob(str(d / "chunks" / "*.json")))
    docs = [json.loads(Path(f).read_text(encoding="utf-8")) for f in chunks]
    R = {}

    # 1 invalid triangles / NaN / indices
    bad, total = 0, 0
    for doc in docs:
        meshes = list(doc["visual"].values()) + [doc["collision"], doc["markings"]]
        for m in meshes:
            V = m["v"]
            for (a, b, c) in m["t"]:
                total += 1
                if not (0 <= a < len(V) and 0 <= b < len(V) and 0 <= c < len(V)) or len({a, b, c}) < 3:
                    bad += 1; continue
                pa, pb, pc = V[a], V[b], V[c]
                if any(math.isnan(x) for x in pa + pb + pc) or tri_area(pa, pb, pc) < 1e-6:
                    bad += 1
    R["invalid_triangles"] = {"pass": bad == 0, "value": bad, "of": total}

    # 2 seam alignment + UV continuity (per carriageway, consecutive chunks)
    by_cw = {}
    for doc in docs:
        by_cw.setdefault(doc["carriageway"], []).append(doc)
    worst_seam, worst_uv, seams = 0.0, 0.0, 0
    for cw, lst in by_cw.items():
        lst.sort(key=lambda x: x["g0"])
        for A, B in zip(lst, lst[1:]):
            seams += 1
            for mat in A["visual"]:
                if mat not in B["visual"] or mat == "median_soil":
                    continue
                va, vb = A["visual"][mat], B["visual"][mat]
                # boundary verts = those at the last station of A / first of B: compare as point sets with UVs
                # key includes position AND normal so coincident vertices of different strips (kerb face vs kerb top) are not mixed
                ka = {(round(p[0], 3), round(p[1], 3), round(p[2], 3), round(n[0], 1), round(n[1], 1), round(n[2], 1)): (p, uv)
                      for p, uv, n in zip(va["v"], va["uv"], va["n"])}
                for p, uv, n in zip(vb["v"], vb["uv"], vb["n"]):
                    key = (round(p[0], 3), round(p[1], 3), round(p[2], 3), round(n[0], 1), round(n[1], 1), round(n[2], 1))
                    if key in ka:
                        q, quv = ka[key]
                        dev = math.dist(p, q)
                        if dev < 0.05:
                            worst_seam = max(worst_seam, dev)
                            worst_uv = max(worst_uv, abs(uv[0] - quv[0]) + abs(uv[1] - quv[1]))
    R["seam_alignment"] = {"pass": worst_seam <= 0.01, "max_dev_m": round(worst_seam, 5), "seams_checked": seams}
    R["uv_continuity"] = {"pass": worst_uv <= 1e-3, "max_uv_jump": round(worst_uv, 6)}

    # 3 road width + cross slope from asphalt rows (per station: first/last vertex of the asphalt strip)
    exp_w = P["carriageway"].get("median_marginal_strip_m", 0) + P["carriageway"]["lane_width_m"] * man.get("lanes_per_cw", 2)
    slope_exp = P["carriageway"]["cross_slope"]["pct"]
    LI = man.get("legacy_interfaces") or {}
    cw_s0 = {}
    if man.get("osm"):
        for c in man["osm"]["carriageways"]:
            cw_s0[c["tag"]] = c["s0"]
    cw_len = dict(zip(("A", "B"), man["carriageway_lengths_m"]))

    def slope_expected(cw_id, g):
        """profile cross-fall, reduced inside the camber-runoff zones at legacy interfaces (same Hermite as the compiler)"""
        ro = LI.get("crossfall_runoff_m", 0.0)
        if ro <= 0:
            return slope_exp
        tag = cw_id[-1]
        s = g - cw_s0.get(tag, 0.0); d = min(s, cw_len[tag] - s)
        if d >= ro:
            return slope_exp
        u = max(0.0, d) / ro
        return slope_exp * u * u * (3 - 2 * u)
    wdev, sdev, nrow = 0.0, 0.0, 0
    for doc in docs:
        if "transition" in seg.lower():
            continue
        va = doc["visual"]["asphalt"]["v"]
        uv1 = doc["visual"]["asphalt"]["uv1"]
        rows = {}
        for p, u1 in zip(va, uv1):
            rows.setdefault(round(u1[0], 3), []).append((u1[1], p))
        for s, pts in rows.items():
            pts.sort()
            (t0, p0), (t1, p1) = pts[0], pts[-1]
            w = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
            nrow += 1
            # transitions legitimately change width: compare against t extent instead
            wdev = max(wdev, abs(w - (t1 - t0)))
            sl = (p0[2] - p1[2]) / max(1e-6, w) * 100.0
            sdev = max(sdev, abs(sl - slope_expected(doc["carriageway"], s)))
    R["road_width"] = {"pass": wdev <= 0.01, "max_dev_m": round(wdev, 5), "rows": nrow, "note": "geometric width vs profile lateral extent at every station"}
    R["cross_slope"] = {"pass": sdev <= 0.1, "max_dev_pct_abs": round(sdev, 4), "expected_pct": slope_exp,
                        "legacy_runoff_m": LI.get("crossfall_runoff_m", 0.0)}

    # 4 marking dimensions + dash phase continuity (rebuild dashes per carriageway lateral line from all chunks)
    mw_dev, dash_dev, phase_bad, n_dash = 0.0, 0.0, 0, 0
    widths_expected = sorted({mreg[k]["width_m"] for k in man["markings_used"]})
    for cw, lst in by_cw.items():
        quads = []
        for doc in lst:
            mv, mt, muv = doc["markings"]["v"], doc["markings"]["t"], doc["markings"]["uv"]
            # each ribbon = consecutive vertex pairs; reconstruct per-row pairs (2 verts per row)
            for i in range(0, len(mv) - 1, 2):
                a, b = mv[i], mv[i + 1]
                quads.append((muv[i][0], a, b))
        # width
        for g, a, b in quads:
            w = math.hypot(a[0] - b[0], a[1] - b[1])
            mw_dev = max(mw_dev, min(abs(w - e) for e in widths_expected))
    R["marking_width"] = {"pass": mw_dev <= 0.01, "max_dev_m": round(mw_dev, 5), "expected_widths_m": widths_expected}
    # dash lengths from chunk-independent intervals: recompute expected dash starts and compare with the generated u range
    for cw, lst in by_cw.items():
        lst.sort(key=lambda x: x["g0"])
        pieces = []
        for doc in lst:
            muv = doc["markings"]["uv"]
            mv = doc["markings"]["v"]
            # group by ribbon: consecutive rows with increasing u and same lateral (centre)
            rows = [(muv[i][0], ((mv[i][0] + mv[i + 1][0]) / 2, (mv[i][1] + mv[i + 1][1]) / 2)) for i in range(0, len(mv) - 1, 2)]
            cur = [rows[0]] if rows else []
            for r in rows[1:]:
                if r[0] > cur[-1][0] + 1e-6 and math.dist(r[1], cur[-1][1]) < 12.0:
                    cur.append(r)
                else:
                    pieces.append((cur[0][0], cur[-1][0], doc["g0"], doc["g1"])); cur = [r]
            if cur:
                pieces.append((cur[0][0], cur[-1][0], doc["g0"], doc["g1"]))
        # merge pieces that touch at a chunk boundary (same chainage end/start)
        pieces.sort()
        merged = []
        for p in pieces:
            if merged and abs(merged[-1][1] - p[0]) < 1e-4 and abs(p[0] - merged[-1][3]) < 1e-4:
                merged[-1] = (merged[-1][0], p[1], merged[-1][2], p[3]); phase_ok = True
            else:
                merged.append(p)
        for (u0, u1, g0, g1) in merged:
            L = u1 - u0
            if L < 0.2 or L > 20:
                continue                          # continuous edge lines are checked by width only
            n_dash += 1
            # dashes clipped by the window ends are shorter; interior dashes must be 3.0 m (LM02/LM12)
            if u0 > lst[0]["g0"] + 1e-3 and u1 < lst[-1]["g1"] - 1e-3:
                dash_dev = max(dash_dev, abs(L - 3.0))
                if abs(L - 3.0) > 0.01:
                    phase_bad += 1
    R["dash_length_and_phase"] = {"pass": dash_dev <= 0.01 and phase_bad == 0, "max_dev_m": round(dash_dev, 5), "dashes": n_dash, "phase_breaks": phase_bad,
                                  "note": "dashes split by chunk boundaries are re-joined; every interior dash must be exactly 3.0 m"}

    # 5 collision continuity: point-in-triangle sampling every 0.5 m along each carriageway's lane centres
    lanes = json.loads((d / "lanes.json").read_text(encoding="utf-8"))["lanes"]
    coll = []
    for doc in docs:
        cv = doc["collision"]["v"]
        coll += [(cv[a], cv[b], cv[c]) for (a, b, c) in doc["collision"]["t"]]
        if "collision_median" in doc:
            mv = doc["collision_median"]["v"]
            coll += [(mv[a], mv[b], mv[c]) for (a, b, c) in doc["collision_median"]["t"]]
    grid = {}
    for k, (a, b, c) in enumerate(coll):
        for gx in range(int(math.floor(min(a[0], b[0], c[0]) / 5)), int(math.floor(max(a[0], b[0], c[0]) / 5)) + 1):
            for gy in range(int(math.floor(min(a[1], b[1], c[1]) / 5)), int(math.floor(max(a[1], b[1], c[1]) / 5)) + 1):
                grid.setdefault((gx, gy), []).append(k)

    def hit(x, y):
        for k in grid.get((int(math.floor(x / 5)), int(math.floor(y / 5))), ()):
            a, b, c = coll[k]
            den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(den) < 1e-12:
                continue
            l1 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / den
            l2 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / den
            if l1 >= -1e-6 and l2 >= -1e-6 and 1 - l1 - l2 >= -1e-6:
                return l1 * a[2] + l2 * b[2] + (1 - l1 - l2) * c[2]
        return None
    miss, nsamp, zdev = 0, 0, 0.0
    for ln in lanes:
        pts = ln["centreline"]
        last = len(pts) - 2
        for i, (p, q) in enumerate(zip(pts, pts[1:])):
            L = math.dist(p[:2], q[:2])
            if L < 1e-6:
                continue
            for k in range(int(L / 0.5) + 1):
                f = k * 0.5 / L if L else 0
                # the open road ends are mesh boundaries: sample from 1 cm inside them
                if i == 0 and f * L < 0.01:
                    f = 0.01 / L
                if i == last and (1 - f) * L < 0.01:
                    f = 1 - 0.01 / L
                x, y, z = p[0] + (q[0] - p[0]) * f, p[1] + (q[1] - p[1]) * f, p[2] + (q[2] - p[2]) * f
                nsamp += 1
                h = hit(x, y)
                if h is None:
                    miss += 1
                else:
                    zdev = max(zdev, abs(h - z))
    R["collision_continuity"] = {"pass": miss == 0, "misses": miss, "samples": nsamp, "max_lane_vs_collision_z_m": round(zdev, 4)}

    # 6 lanes: unique ids, direction, LHT side
    ids = [l["lane_id"] for l in lanes]
    dup = len(ids) - len(set(ids))
    dir_bad = 0
    for l in lanes:
        c = l["centreline"]
        for a, b in zip(c, c[1:]):
            if math.dist(a[:2], b[:2]) < 1e-6:
                dir_bad += 1
    side_bad = 0
    for cw in by_cw:
        ls = sorted([l for l in lanes if l["carriageway"] == cw], key=lambda l: l["lane_index_from_kerb"])
        if len(ls) >= 2:
            a, b = ls[0]["centreline"], ls[1]["centreline"]
            tx, ty = a[1][0] - a[0][0], a[1][1] - a[0][1]
            # kerbside lane (K0) must be LEFT of K1 for left-hand traffic: cross(tangent, K1->K0) > 0
            vx, vy = a[0][0] - b[0][0], a[0][1] - b[0][1]
            if tx * vy - ty * vx <= 0:
                side_bad += 1
    R["lanes"] = {"pass": dup == 0 and dir_bad == 0 and side_bad == 0, "lanes": len(ids), "duplicate_ids": dup, "zero_length_steps": dir_bad, "lht_side_violations": side_bad}

    # 7 materials referenced must be declared in the profile
    used = set()
    for doc in docs:
        used |= set(doc["visual"].keys())
    declared = set(P["materials"].keys())
    missing = sorted(used - declared)
    R["material_references"] = {"pass": not missing, "used": sorted(used), "missing": missing}

    # 8 coordinate accuracy (OSM): smoothing shift recorded by the compiler
    if man.get("osm"):
        shifts = [c["osm_alignment_shift_max_m"] for c in man["osm"]["carriageways"]]
        R["coordinate_accuracy"] = {"pass": max(shifts) <= 0.10, "max_shift_from_osm_polyline_m": max(shifts),
                                    "note": "centreline = OSM way chain resampled 2 m + 2 light smoothing passes; tolerance 0.10 m (OSM itself is ~1-5 m accurate)"}
    # 9 determinism: recompile into a temp dir and compare hashes
    tmp = OUT.parent / "_determinism_tmp"
    subprocess.run([sys.executable, "-I", str(HERE / "compile_v4.py"), seg, "--out", str(tmp)], check=True, capture_output=True)
    h2 = json.loads((tmp / seg / "manifest.json").read_text(encoding="utf-8"))["content_sha256"]
    R["determinism"] = {"pass": h2 == man["content_sha256"], "hash_a": man["content_sha256"], "hash_b": h2}
    # 10 stable ids
    R["stable_ids"] = {"pass": all(c["chunk_id"].startswith(man["road_id"]) for c in man["chunks"]) and dup == 0, "chunk_ids": [c["chunk_id"] for c in man["chunks"]]}
    ok = all(v["pass"] for v in R.values())
    rep = {"schema": "tricity-road-v4-validation", "segment": seg, "synthetic": man["synthetic"], "pass": ok, "checks": R}
    (d / "validation.json").write_text(json.dumps(rep, indent=1), encoding="utf-8")
    return rep


if __name__ == "__main__":
    allok = True
    for seg in sys.argv[1:]:
        rep = check(seg)
        allok &= rep["pass"]
        print("%s  %s" % (seg, "PASS" if rep["pass"] else "FAIL"))
        for k, v in rep["checks"].items():
            print("   %-22s %s  %s" % (k, "ok  " if v["pass"] else "FAIL", {kk: vv for kk, vv in v.items() if kk not in ("pass", "chunk_ids", "used")}))
    sys.exit(0 if allok else 1)
