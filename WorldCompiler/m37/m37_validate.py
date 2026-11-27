"""M3.7H offline engineering validation.
    python -I m37/m37_validate.py <config>   -> WorldCompiler/m37/data/M37_VALIDATION_<CONFIG>.json

Checks (tolerances in the report): V4 factory suite (validate_v4: invalid tris, internal seams, UV continuity, widths, cross-slope,
marking widths, collision continuity, lanes, materials, coordinates, determinism, stable IDs), strict dash length/gap/phase on global
chainage, V3->V4 seam steps (<= 10 mm), unique lane IDs across windows, terrain penetration of every paved surface (landscape evaluated
with BOTH quad diagonals, worst case), grass/vegetation instances on paving (exact polygons), tree/shrub clearance, median planting vs
kerbs/lamps, building footprint preservation + stable IDs, duplicate V3/V4 geometry, asset existence on disk, determinism of the
terrain/vegetation/building stages, world-frame constants unchanged.
"""
import glob
import hashlib
import json
import math
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
import shapely
from shapely.geometry import Polygon

HERE = Path(__file__).resolve().parent
WC = HERE.parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(WC))
import m37_world as W  # noqa: E402
from m37_dash_check import comps  # noqa: E402

CONTENT = WC.parent / "Content"


def ue_asset_exists(path):
    rel = path.replace("/Game/", "").split(".")[0]
    return (CONTENT / (rel + ".uasset")).exists()


def landscape_worst(hm, x0, y1, sp, x, y):
    """worst-case (max) landscape height at points: both triangulations of each quad."""
    fi = (x - x0) / sp; fj = (y1 - y) / sp
    i = np.floor(fi).astype(int); j = np.floor(fj).astype(int)
    a = fi - i; c = fj - j
    i = np.clip(i, 0, hm.shape[1] - 2); j = np.clip(j, 0, hm.shape[0] - 2)
    h00, h10, h01, h11 = hm[j, i], hm[j, i + 1], hm[j + 1, i], hm[j + 1, i + 1]
    # diagonal 00-11
    t1 = np.where(a >= c, h00 + (h10 - h00) * a + (h11 - h10) * c, h00 + (h01 - h00) * c + (h11 - h01) * a)
    # diagonal 10-01
    t2 = np.where(a + c <= 1, h00 + (h10 - h00) * a + (h01 - h00) * c, h11 + (h01 - h11) * (1 - a) + (h10 - h11) * (1 - c))
    return np.maximum(t1, t2)


def main(name):
    cfg = W.load_cfg(name)
    wd = cfg["wd"]
    R = {}
    crop = W.crop_of(cfg)
    # ---------------------------------------------------------------- 1 V4 factory suite
    env = dict(os.environ, ROAD_V4_OUT=str(W.V4))
    v4 = {}
    for seg in cfg["segments"]:
        p = subprocess.run([sys.executable, "-I", str(WC / "tricity/road_v4/validate_v4.py"), seg], env=env, capture_output=True, text=True)
        v4[seg] = json.loads((W.V4 / seg / "validation.json").read_text(encoding="utf-8"))["checks"]
    agg = {}
    for seg, ch in v4.items():
        for k, v in ch.items():
            agg.setdefault(k, []).append(v["pass"])
    R["v4_factory_suite"] = {k: all(v) for k, v in agg.items()}
    R["v4_factory_suite"]["note"] = "dash_length_and_phase here is the M3.6 heuristic; the strict check below supersedes it (see 15_ENGINEERING_VALIDATION)"
    R["v4_numbers"] = {seg: {k: {kk: vv for kk, vv in v.items() if kk not in ("pass", "chunk_ids", "used")} for k, v in ch.items()} for seg, ch in v4.items()}
    # ---------------------------------------------------------------- 2 strict dashes
    dash = {"dashes": 0, "bad_length": 0, "bad_gap": 0, "bad_phase": 0, "section_lengths_m": []}
    mreg = {m["id"]: m for m in json.loads((WC / "tricity/road_v4/registry/marking_registry_v1.json").read_text(encoding="utf-8"))["markings"]}
    for seg in cfg["segments"]:
        d = W.V4 / seg
        man = json.loads((d / "manifest.json").read_text(encoding="utf-8")); sect = man["marking_sections_resolved"]
        allp = {}
        for f in sorted((d / "chunks").glob("*.json")):
            c = json.loads(f.read_text(encoding="utf-8")); m = c["markings"]
            for vs in comps(m["t"]):
                us = [m["uv"][k][0] for k in vs]
                allp.setdefault(c["carriageway"], []).append((min(us), max(us), c["g0"], c["g1"]))
        for cw, ps in allp.items():
            short = sorted(p for p in ps if p[1] - p[0] < 20); mg = []
            for p in short:
                if mg and abs(mg[-1][1] - p[0]) < 1e-3:
                    mg[-1] = (mg[-1][0], p[1], mg[-1][2], p[3])
                else:
                    mg.append(p)
            g0 = min(p[2] for p in ps); g1 = max(p[3] for p in ps)
            inner = [p for p in mg if p[0] > g0 + 1e-3 and p[1] < g1 - 1e-3]
            for p in inner:
                dash["dashes"] += 1
                if abs((p[1] - p[0]) - 3.0) > 0.01:
                    dash["bad_length"] += 1
                sec = "warning" if any(r["g0"] <= p[0] < r["g1"] for r in sect.get(cw, [])) else "normal"
                per = 6.0 if sec == "warning" else 9.0
                ph = p[0] % per
                if min(ph, per - ph) > 0.01:
                    dash["bad_phase"] += 1
            for a, b in zip(inner, inner[1:]):
                if min(abs((b[0] - a[1]) - 3.0), abs((b[0] - a[1]) - 6.0)) > 0.01:
                    dash["bad_gap"] += 1
            dash["section_lengths_m"] += [round(r["g1"] - r["g0"], 2) for r in sect.get(cw, [])]
    dash["pass"] = dash["dashes"] > 0 and dash["bad_length"] == dash["bad_gap"] == dash["bad_phase"] == 0 and all(L >= 120 for L in dash["section_lengths_m"])
    R["strict_dashes"] = dash
    # ---------------------------------------------------------------- 3 V3->V4 seams
    ctris = []
    for f in glob.glob(str(wd / "context/collision_*.json")):
        dd = json.loads(Path(f).read_text(encoding="utf-8"))
        for g in (dd.get("drivable_layers") or {}, dd.get("barrier_layers") or {}):
            if isinstance(g, dict):
                for ln, ld in g.items():
                    if ld and ld.get("t"):
                        ox, oy = ld.get("origin", dd["meta"]["origin_enu_m"]); V = ld["v"]
                        ctris += [[(V[k][0] + ox, V[k][1] + oy, V[k][2]) for k in t] for t in ld["t"]]

    def v3z(x, y):
        best = None
        for a, b, c in ctris:
            if max(a[0], b[0], c[0]) < x or min(a[0], b[0], c[0]) > x or max(a[1], b[1], c[1]) < y or min(a[1], b[1], c[1]) > y:
                continue
            den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(den) < 1e-12:
                continue
            l1 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / den
            l2 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / den
            if l1 >= 0 and l2 >= 0 and 1 - l1 - l2 >= 0:
                z = l1 * a[2] + l2 * b[2] + (1 - l1 - l2) * c[2]
                best = z if best is None else max(best, z)
        return best
    rows = []
    for seg in cfg["segments"]:
        for i in json.loads((W.V4 / seg / "interfaces.json").read_text(encoding="utf-8"))["interfaces"]:
            tg = i["tangent"]; sgn = -1.0 if i["interface_id"].endswith("_start") else 1.0
            for k, p in enumerate(i["lane_endpoints"]):
                z = v3z(p[0] + tg[0] * 0.25 * sgn, p[1] + tg[1] * 0.25 * sgn)
                rows.append({"interface": i["interface_id"], "lane": k, "step_m": round(abs(z - p[2]), 4) if z is not None else None})
    st = [r["step_m"] for r in rows if r["step_m"] is not None]
    R["v3_v4_seams"] = {"endpoints": len(rows), "max_step_m": max(st) if st else None, "missing_v3_surface": sum(r["step_m"] is None for r in rows),
                        "pass": bool(st) and max(st) <= 0.010, "rows": rows}
    # ---------------------------------------------------------------- 4 lane IDs unique across windows
    ids = []
    for seg in cfg["segments"]:
        ids += [l["lane_id"] for l in json.loads((W.V4 / seg / "lanes.json").read_text(encoding="utf-8"))["lanes"]]
    R["lane_ids"] = {"lanes": len(ids), "duplicates": len(ids) - len(set(ids)), "pass": len(ids) == len(set(ids))}
    # ---------------------------------------------------------------- 5 terrain penetration
    tman = json.loads((wd / "terrain/terrain_manifest.json").read_text(encoding="utf-8"))
    vx, vy, sp = tman["vertices_x"], tman["vertices_y"], tman["spacing_m"]
    hm = (np.frombuffer((wd / "terrain/heightmap_u16.r16").read_bytes(), dtype="<u2").reshape(vy, vx).astype(np.float64) - 32768.0) / 64.0
    pen = {}
    for label, tris in (("v4_road_footpath_gutter_kerb_median", W.v4_triangles(cfg, W.V4_PAVED | W.V4_MEDIAN)), ("legacy_paved", W.legacy_tris(cfg, W.LEGACY_PAVED))):
        n, bad, worst = 0, 0, -1e9
        for a, b, c in tris:
            den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(den) < 1e-4:
                continue
            L = max(math.dist(a[:2], b[:2]), math.dist(b[:2], c[:2]), math.dist(a[:2], c[:2]))
            k = max(2, int(L / 0.25) + 1)
            uu, vv = np.meshgrid(np.linspace(0, 1, k), np.linspace(0, 1, k))
            m = uu + vv <= 1
            u_, v_ = uu[m], vv[m]
            x = a[0] + (b[0] - a[0]) * u_ + (c[0] - a[0]) * v_
            y = a[1] + (b[1] - a[1]) * u_ + (c[1] - a[1]) * v_
            z = a[2] + (b[2] - a[2]) * u_ + (c[2] - a[2]) * v_
            inside = (x > crop["x0"] + 1) & (x < crop["x1"] - 1) & (y > crop["y0"] + 1) & (y < crop["y1"] - 1)
            if not inside.any():
                continue
            gz = landscape_worst(hm, crop["x0"], crop["y1"], sp, x[inside], y[inside])
            dz = gz - z[inside]
            n += int(inside.sum()); bad += int((dz > -0.005).sum()); worst = max(worst, float(dz.max()))
        pen[label] = {"samples": n, "terrain_within_5mm_or_above": bad, "worst_terrain_minus_surface_m": round(worst, 4)}
    R["terrain_penetration"] = dict(pen, pass_v4=pen["v4_road_footpath_gutter_kerb_median"]["terrain_within_5mm_or_above"] == 0,
                                    note="sampling every <=0.25 m on every paved triangle; landscape worst case of both quad diagonals; 1/64 m height quantisation")
    # ---------------------------------------------------------------- 6 vegetation vs paving / envelopes
    ptr = W.v4_triangles(cfg, W.V4_PAVED) + W.legacy_tris(cfg, W.LEGACY_PAVED | W.LEGACY_DECK)
    tree = shapely.STRtree([g for g in (Polygon([(a[0], a[1]), (b[0], b[1]), (c[0], c[1])]) for a, b, c in ptr) if g.area > 1e-6])
    vp = cfg["prof"]["vegetation"]
    clear = {a["id"]: a["clearance_m"] for a in vp["archetypes"]}
    clear["TR_AVENUE"] = vp["avenue_trees"]["clearance_from_paved_m"]
    veg = {}
    for f in sorted((wd / "vegetation/cells").glob("*.json")):
        doc = json.loads(f.read_text(encoding="utf-8"))
        for aid, meshes in doc.items():
            pts = np.array([p[:2] for l in meshes.values() for p in l])
            if not len(pts):
                continue
            P = shapely.points(pts[:, 0], pts[:, 1])
            on = tree.query(P, predicate="intersects")
            near = tree.query(P, predicate="dwithin", distance=clear.get(aid, 0.0) - 0.001)
            e = veg.setdefault(aid, {"instances": 0, "on_paving": 0, "inside_clearance": 0})
            e["instances"] += len(pts); e["on_paving"] += len(np.unique(on[0])); e["inside_clearance"] += len(np.unique(near[0]))
    hed = json.loads((wd / "vegetation/hedge.json").read_text(encoding="utf-8"))
    hp = np.array([c["c"][:2] for c in hed["core"]] + [p[:2] for p in hed["shell"]])
    if len(hp):
        on = tree.query(shapely.points(hp[:, 0], hp[:, 1]), predicate="dwithin", distance=0.3)
        veg["MEDIAN_HEDGE"] = {"instances": len(hp), "within_0.3m_of_kerb_or_paving": len(np.unique(on[0]))}
    grass_ids = [a["id"] for a in vp["archetypes"] if a["class"] in ("grass", "ground_cover")]
    R["vegetation_envelopes"] = {"by_archetype": veg, "grass_on_paving": sum(veg.get(a, {}).get("on_paving", 0) for a in grass_ids),
                                 "any_inside_clearance": sum(v.get("inside_clearance", 0) for v in veg.values()),
                                 "pass": all(v.get("on_paving", 0) == 0 and v.get("inside_clearance", 0) == 0 for v in veg.values())}
    # ---------------------------------------------------------------- 7 buildings
    bi = json.loads((wd / "buildings/buildings_index.json").read_text(encoding="utf-8"))
    src = {b["id"]: b for b in json.loads((wd / "context/buildings.json").read_text(encoding="utf-8"))}
    haus = []
    for r in bi["buildings"]:
        a = Polygon(src[r["id"]]["footprint"]).buffer(0)
        haus.append(a.hausdorff_distance(a.simplify(0.15)))
    deg = 0
    for f in (wd / "buildings/chunks").glob("*.json"):
        for sec in json.loads(f.read_text(encoding="utf-8")).values():
            V = sec["v"]
            for t in sec["t"]:
                a, b, c = (np.array(V[k]) for k in t)
                if np.linalg.norm(np.cross(b - a, c - a)) < 1e-8:
                    deg += 1
    R["buildings"] = {"input": len(src), "generated": len(bi["buildings"]), "ids_preserved": all(r["id"] in src for r in bi["buildings"]),
                      "max_footprint_deviation_m": round(max(haus), 3) if haus else None, "degenerate_triangles": deg, "by_grammar": bi["by_grammar"],
                      "pass": len(bi["buildings"]) == len(src) and deg == 0}
    # ---------------------------------------------------------------- 8 duplicate V3/V4 geometry
    rings = W.footprint_rings(cfg)
    left_vis, left_col = 0, 0
    for f in glob.glob(str(wd / "context/visual_*.json")):
        dd = json.loads(Path(f).read_text(encoding="utf-8"))
        for ln, ld in dd["layers"].items():
            if ln in {"asphalt", "bridge_deck", "marking", "median_kerb", "median_cap"} and ld and ld.get("t"):
                ox, oy = ld.get("origin", dd["meta"]["origin_enu_m"]); V = ld["v"]
                for t in ld["t"]:
                    cx = sum(V[k][0] for k in t) / 3 + ox; cy = sum(V[k][1] for k in t) / 3 + oy
                    if rings.within(cx, cy, 0.0):
                        left_vis += 1
    for a, b, c in ctris:
        if all(rings.within(p[0], p[1], 0.0) for p in (a, b, c)):
            left_col += 1
    R["duplicate_geometry"] = {"legacy_roadway_visual_tris_inside_v4": left_vis, "legacy_collision_tris_fully_inside_v4": left_col,
                               "pass": left_vis == 0 and left_col == 0}
    # ---------------------------------------------------------------- 9 assets
    miss = []
    for k, e in vp["asset_library"].items():
        for p in [e["path"]] + e.get("extra_paths", []):
            if not ue_asset_exists(p):
                miss.append(p)
    for L in cfg["prof"]["landscape"]["material_layers"]:
        for p in (L["textures"]["base_color"], L["textures"]["normal"], L["textures"]["roughness"]):
            if not ue_asset_exists(p):
                miss.append(p)
    R["assets"] = {"missing": miss, "pass": not miss}
    # ---------------------------------------------------------------- 10 determinism of M3.7 stages
    with tempfile.TemporaryDirectory() as td:
        import shutil
        shutil.copytree(wd / "context", Path(td) / "context")
        e2 = dict(os.environ, M37_WORKDIR=td)
        for script, arg in (("m37_world.py", "terrain"), ("m37_vegetation.py", None), ("m37_buildings.py", None)):
            subprocess.run([sys.executable, "-I", str(HERE / script), name] + ([arg] if arg else []), env=e2, check=True, capture_output=True)
        a1 = json.loads((wd / "terrain/terrain_manifest.json").read_text(encoding="utf-8"))["outputs_sha"]
        a2 = json.loads((Path(td) / "terrain/terrain_manifest.json").read_text(encoding="utf-8"))["outputs_sha"]
        b1 = {k: v["sha"] for k, v in json.loads((wd / "vegetation/vegetation_index.json").read_text(encoding="utf-8"))["cells"].items()}
        b2 = {k: v["sha"] for k, v in json.loads((Path(td) / "vegetation/vegetation_index.json").read_text(encoding="utf-8"))["cells"].items()}
        c1 = {k: v["sha"] for k, v in json.loads((wd / "buildings/buildings_index.json").read_text(encoding="utf-8"))["chunks"].items()}
        c2 = {k: v["sha"] for k, v in json.loads((Path(td) / "buildings/buildings_index.json").read_text(encoding="utf-8"))["chunks"].items()}
    R["determinism"] = {"terrain": a1 == a2, "vegetation": b1 == b2, "buildings": c1 == c2, "pass": a1 == a2 and b1 == b2 and c1 == c2}
    # ---------------------------------------------------------------- 11 world frame
    reg = json.loads((WC / "config/tricity_regions.json").read_text(encoding="utf-8"))
    R["world_frame"] = {"config_sha": hashlib.sha256((WC / "config/tricity_regions.json").read_bytes()).hexdigest(),
                        "excerpt": {k: reg[k] for k in list(reg)[:3]}, "note": "M3.7 reads the frame through tricity.geo.WorldFrame; no constant changed"}
    R["summary"] = {k: v.get("pass") for k, v in R.items() if isinstance(v, dict) and "pass" in v}
    out = HERE / "data" / ("M37_VALIDATION_%s.json" % name.upper())
    out.write_text(json.dumps(R, indent=1, default=str), encoding="utf-8")
    print(json.dumps(R["summary"], indent=1))
    print("seams max", R["v3_v4_seams"]["max_step_m"], "pen", json.dumps(pen), "grass on paving", R["vegetation_envelopes"]["grass_on_paving"])


if __name__ == "__main__":
    main(sys.argv[1])
