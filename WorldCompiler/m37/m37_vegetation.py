"""M3.7C grass / ground cover / shrubs / trees / median planting (offline, deterministic, world-anchored).

    python -I m37/m37_vegetation.py <config>

Placement = jittered grid on WORLD cell indices (splitmix64 hash of seed, archetype, cell i, cell j): the same world position always
yields the same instance, whatever the crop, so the calibration slice and the corridor agree where they overlap and a profile change
only touches the archetype it edits. Every instance is tested against the EXACT paved triangles (V4 + kept legacy, STRtree dwithin
clearance), building footprints, water and kept legacy props. Output is partitioned in `cell_m` world cells (one HISM set per cell
in Unreal) with a content hash per cell and per archetype (incremental regeneration, see m37_manifest.py).
"""
import hashlib
import json
import math
import sys
from pathlib import Path

import numpy as np
import shapely
from scipy import ndimage as ndi
from scipy.spatial import cKDTree
from shapely.geometry import LineString, Polygon

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE.parent))
import m37_world as W  # noqa: E402

M64 = np.uint64(0xFFFFFFFFFFFFFFFF)


def splitmix(x):
    x = (x + np.uint64(0x9E3779B97F4A7C15)) & M64
    x = ((x ^ (x >> np.uint64(30))) * np.uint64(0xBF58476D1CE4E5B9)) & M64
    x = ((x ^ (x >> np.uint64(27))) * np.uint64(0x94D049BB133111EB)) & M64
    return x ^ (x >> np.uint64(31))


def hrand(seed, tag, gi, gj, k):
    """k uniform [0,1) values per (gi, gj) cell, deterministic from (seed, tag)."""
    base = np.uint64(int(hashlib.sha256(("%d|%s" % (seed, tag)).encode()).hexdigest()[:15], 16))
    h = splitmix(base ^ (gi.astype(np.int64).astype(np.uint64) * np.uint64(0x632BE59BD9B4E019)) ^
                 (gj.astype(np.int64).astype(np.uint64) * np.uint64(0x8CB92BA72F3D8DD7)))
    out = []
    for i in range(k):
        h = splitmix(h + np.uint64(i + 1))
        out.append((h >> np.uint64(11)).astype(np.float64) / float(1 << 53))
    return out


class Field:
    """bilinear sampler of a raster with pixel centres at (x0 + i*r, y1 - j*r)."""

    def __init__(self, arr, x0, y1, r):
        self.a, self.x0, self.y1, self.r = arr, x0, y1, r

    def __call__(self, x, y, order=1):
        return ndi.map_coordinates(self.a, [(self.y1 - y) / self.r, (x - self.x0) / self.r], order=order, mode="nearest")


def main(name):
    cfg = W.load_cfg(name)
    VP = cfg["prof"]["vegetation"]
    LP = cfg["prof"]["landscape"]
    wd = cfg["wd"]
    crop = W.crop_of(cfg)
    R = np.load(wd / "terrain/analysis_rasters.npz")
    tman = json.loads((wd / "terrain/terrain_manifest.json").read_text(encoding="utf-8"))
    vx, vy = tman["vertices_x"], tman["vertices_y"]
    sp = tman["spacing_m"]
    hm = (np.frombuffer((wd / "terrain/heightmap_u16.r16").read_bytes(), dtype="<u2").reshape(vy, vx).astype(np.float64) - 32768.0) / 64.0
    Zl = Field(hm, crop["x0"], crop["y1"], sp)
    wts = {n: np.frombuffer((wd / "terrain" / v["file"]).read_bytes(), np.uint8).reshape(vy, vx).astype(np.float32) / 255.0
           for n, v in tman["files"]["weightmaps"].items()}
    Fw = {n: Field(a, crop["x0"], crop["y1"], sp) for n, a in wts.items()}
    shape = R["paved"].shape
    Fd = Field(R["d_paved"].astype(np.float64), crop["x0"], crop["y1"], W.RES)
    Smed = np.where(np.isfinite(R["S"]), R["S"], 0.0).astype(np.float64)
    Fs = Field(Smed, crop["x0"], crop["y1"], W.RES)

    def pix(x, y, arr):
        i = np.clip(np.round((x - crop["x0"]) / W.RES).astype(int), 0, shape[1] - 1)
        j = np.clip(np.round((crop["y1"] - y) / W.RES).astype(int), 0, shape[0] - 1)
        return arr[j, i]
    parks = W.rasterize_polys([p["ring"] for p in W.osm_polygons([("leisure", "park"), ("leisure", "garden"), ("landuse", "grass")])], crop, shape)
    # exact exclusion geometry
    ptris = W.v4_triangles(cfg, W.V4_PAVED) + W.legacy_tris(cfg, W.LEGACY_PAVED | W.LEGACY_DECK)
    tri_geoms = [Polygon([(a[0], a[1]), (b[0], b[1]), (c[0], c[1])]) for a, b, c in ptris]
    tri_geoms = [g for g in tri_geoms if g.area > 1e-6]
    paved_tree = shapely.STRtree(tri_geoms)
    blds = json.loads((wd / "context/buildings.json").read_text(encoding="utf-8"))
    bld_tree = shapely.STRtree([Polygon(b["footprint"]).buffer(0) for b in blds]) if blds else None
    props = json.loads((wd / "context/props.json").read_text(encoding="utf-8"))
    prop_kd = cKDTree(np.array([[p["x"], p["y"]] for p in props])) if props else None
    # median centrelines (V4) for the hedge and median zoning
    med_lines, med_widths = [], []
    for seg in cfg["segments"]:
        docs = sorted([d for s, d in W.v4_chunks({"segments": [seg]}) if d.get("median_centre")], key=lambda d: d["g0"])
        pts, wids = [], []
        for d in docs:
            for p, w in zip(d["median_centre"], d["median_width_m"]):
                if not pts or math.dist(p[:2], pts[-1][:2]) > 0.05:
                    pts.append(p); wids.append(w)
        med_lines.append({"seg": seg, "pts": pts, "w": wids})
    med_union = shapely.union_all([LineString([p[:2] for p in m["pts"]]) for m in med_lines]) if med_lines else None
    hedge_half = VP["median"]["hedge"]["width_m"] / 2.0

    def exact_ok(x, y, clear):
        ok = np.ones(len(x), bool)
        if len(x) == 0:
            return ok
        pts = shapely.points(x, y)
        near = Fd(x, y) < clear + 1.0
        if near.any():
            idx = np.nonzero(near)[0]
            hits = paved_tree.query(pts[idx], predicate="dwithin", distance=clear)
            ok[idx[np.unique(hits[0])]] = False
        if bld_tree is not None:
            hits = bld_tree.query(pts, predicate="dwithin", distance=max(clear, VP["exclusion"]["buildings_buffer_m"]))
            ok[np.unique(hits[0])] = False
        if prop_kd is not None:
            dd, _ = prop_kd.query(np.c_[x, y])
            ok &= dd > VP["exclusion"]["legacy_prop_radius_m"] + clear * 0.5
        ok &= ~pix(x, y, R["water"]).astype(bool)
        return ok

    def zone_of(x, y):
        d = pix(x, y, R["d_paved"]); pk = pix(x, y, parks); med = pix(x, y, R["v4_median"])
        z = np.full(len(x), "", dtype=object)
        z[(d > 0) & pk] = "park"
        z[(d > 0) & ~pk & (d <= 3.0)] = "verge"
        z[(d > 3.0) & ~pk & (d <= 40.0)] = "roadside"
        z[(d > 40.0) & ~pk & (d <= 100.0)] = "far"
        z[med] = "median"
        return z, d
    lib = VP["asset_library"]
    seed = VP["seed"]
    cell = VP["cell_m"]
    cells = {}
    stats = {}

    def emit(arche, mesh, x, y, z, yaw, sx, sy, sz, var):
        for k in range(len(x)):
            cid = "C_%d_%d" % (math.floor(x[k] / cell), math.floor(y[k] / cell))
            cells.setdefault(cid, {}).setdefault(arche, {}).setdefault(mesh + ("|" + var[k] if var is not None else ""), []).append(
                [round(float(x[k]), 3), round(float(y[k]), 3), round(float(z[k]), 3), round(float(yaw[k]), 1), round(float(sx[k]), 3),
                 round(float(sy[k]), 3), round(float(sz[k]), 3)])
    # ------------------------------------------------------------------ archetypes on the jittered world grid
    for A in VP["archetypes"]:
        c = 1.0 / math.sqrt(A["density_per_m2"])
        gi0, gi1 = math.floor(crop["x0"] / c), math.floor(crop["x1"] / c)
        gj0, gj1 = math.floor(crop["y0"] / c), math.floor(crop["y1"] / c)
        GI, GJ = np.meshgrid(np.arange(gi0, gi1 + 1), np.arange(gj0, gj1 + 1))
        GI, GJ = GI.ravel(), GJ.ravel()
        u = hrand(seed, A["id"], GI, GJ, 8)
        x = (GI + u[0]) * c; y = (GJ + u[1]) * c
        inside = (x > crop["x0"] + 1) & (x < crop["x1"] - 1) & (y > crop["y0"] + 1) & (y < crop["y1"] - 1)
        zn, d = zone_of(x, y)
        b0, b1 = A["band_m"]
        keep = inside & np.isin(zn, A["zones"]) & (((d >= b0) & (d <= b1)) | (zn == "median"))
        cl = A.get("cluster")
        if cl:
            nseed = seed + int(hashlib.sha256(A["id"].encode()).hexdigest()[:6], 16) % 1000     # deterministic (never Python hash())
            nf = Field(W.value_noise(shape, W.RES, cl["wavelength_m"], nseed, 2, crop["x0"], crop["y1"]), crop["x0"], crop["y1"], W.RES)
            nv = nf(x, y)
            p = np.clip((1 - cl["strength"]) + cl["strength"] * 2.0 * nv, 0, 1)
            keep &= u[2] < p
        if A.get("on_layers"):
            lw = sum(Fw[n](x, y) for n in A["on_layers"])
            keep &= lw > 0.3
        idx = np.nonzero(keep)[0]
        x, y, zn = x[idx], y[idx], zn[idx]
        uu = [v[idx] for v in u]
        ok = exact_ok(x, y, A["clearance_m"])
        if med_union is not None:
            medpts = zn == "median"
            if medpts.any():
                dm = shapely.distance(med_union, shapely.points(x[medpts], y[medpts]))
                tmp = ok[medpts]; tmp &= dm > hedge_half + 0.12 + A["clearance_m"]; ok[medpts] = tmp
        if A.get("min_spacing_m") and ok.sum() > 1:
            sel = np.nonzero(ok)[0]
            order = sel[np.argsort(uu[3][sel])]
            kd = cKDTree(np.c_[x[order], y[order]])
            taken = np.zeros(len(order), bool); blocked = np.zeros(len(order), bool)
            for k in range(len(order)):
                if blocked[k]:
                    continue
                taken[k] = True
                for q in kd.query_ball_point([x[order[k]], y[order[k]]], A["min_spacing_m"]):
                    if q != k:
                        blocked[q] = True
            ok[:] = False; ok[order[taken]] = True
        idx = np.nonzero(ok)[0]
        x, y, zn = x[idx], y[idx], zn[idx]
        uu = [v[idx] for v in uu]
        zz = np.where(zn == "median", Fs(x, y), Zl(x, y)) - (0.02 if A["class"] in ("grass", "ground_cover") else 0.05)
        meshes = A["meshes"]
        mi = np.minimum((uu[4] * len(meshes)).astype(int), len(meshes) - 1)
        yaw = uu[5] * 360.0
        sxy = A["scale_xy"][0] + (A["scale_xy"][1] - A["scale_xy"][0]) * uu[6]
        szz = A["scale_z"][0] + (A["scale_z"][1] - A["scale_z"][0]) * uu[7]
        var = None
        if A["colour"] == "by_dry_weight":
            g, dr = Fw["GrassGreen"](x, y), Fw["GrassDry"](x, y) + 0.5 * Fw["RoadsideDust"](x, y)
            frac = dr / np.maximum(1e-3, g + dr)
            var = np.where(uu[2] * 0.6 + 0.2 < frac, "dry", "green")
        for k, m in enumerate(meshes):
            s = mi == k
            if s.any():
                emit(A["id"], m, x[s], y[s], zz[s], yaw[s], sxy[s], sxy[s] * (0.9 + 0.2 * uu[3][s]), szz[s], var[s] if var is not None else None)
        dmin = None
        if len(x):
            pts_ = shapely.points(x, y)
            dmin = float(shapely.distance(paved_tree.geometries.take(paved_tree.nearest(pts_)), pts_).min())
        zc = {zz_: int((zn == zz_).sum()) for zz_ in set(zn)}
        stats[A["id"]] = {"instances": int(len(x)), "by_zone": zc, "min_dist_to_paved_m": round(dmin, 3) if dmin is not None else None,
                          "clearance_m": A["clearance_m"], "dry_fraction": round(float((var == "dry").mean()), 3) if var is not None and len(x) else None,
                          "profile_sha": W.sha_json(A)}
        print("%-20s %7d  %s  min_d_paved=%s" % (A["id"], len(x), zc, stats[A["id"]]["min_dist_to_paved_m"]))
    # ------------------------------------------------------------------ avenue trees (V4 roadside anchors)
    AV = VP["avenue_trees"]
    ax, ay, ayaw, asc = [], [], [], []
    for seg in cfg["segments"]:
        for p in json.loads((W.V4 / seg / "roadside.json").read_text(encoding="utf-8"))["layers"].get("avenue_trees", []):
            ax.append(p["pos"][0]); ay.append(p["pos"][1]); ayaw.append(p["yaw_deg"]); asc.append(p.get("scale", 1.0))
    ax, ay = np.array(ax), np.array(ay)
    if len(ax):
        ok = exact_ok(ax, ay, AV["clearance_from_paved_m"])
        GI = np.round(ax * 10).astype(np.int64); GJ = np.round(ay * 10).astype(np.int64)
        u = hrand(seed, "AVENUE", GI, GJ, 3)
        ms = AV["meshes"]
        mi = np.minimum((u[0] * len(ms)).astype(int), len(ms) - 1)
        for k, m in enumerate(ms):
            s = ok & (mi == k)
            if not s.any():
                continue
            hgt = lib[m]["size_m"][2]
            tgt = AV["target_height_m"][0] + (AV["target_height_m"][1] - AV["target_height_m"][0]) * u[1][s]
            sc = tgt / hgt
            emit("TR_AVENUE", m, ax[s], ay[s], Zl(ax[s], ay[s]) - 0.05, np.array(ayaw)[s], sc, sc, sc * (0.95 + 0.1 * u[2][s]), None)
        stats["TR_AVENUE"] = {"anchors": int(len(ax)), "instances": int(ok.sum()), "rejected_by_clearance": int((~ok).sum()), "profile_sha": W.sha_json(AV)}
    # ------------------------------------------------------------------ median hedge (core boxes + foliage shell) and flowering groups
    H = VP["median"]["hedge"]
    hedge = {"core": [], "shell": [], "flowering": []}
    lamps = []
    for seg in cfg["segments"]:
        lamps += [p["pos"][:2] for p in json.loads((W.V4 / seg / "roadside.json").read_text(encoding="utf-8"))["layers"].get("median_lights", [])]
    lamp_kd = cKDTree(np.array(lamps)) if lamps else None
    for ml in med_lines:
        P = np.array([p[:2] for p in ml["pts"]]); Wd = np.array(ml["w"])
        if len(P) < 2:
            continue
        seglen = np.r_[0, np.cumsum(np.hypot(*np.diff(P, axis=0).T))]
        Ltot = seglen[-1]
        s0, s1 = H["end_sightline_setback_m"], Ltot - H["end_sightline_setback_m"]
        step = 2.0
        s = s0
        while s < s1 - 0.5:
            e = min(s + step, s1)
            sm = (s + e) / 2
            x = np.interp(sm, seglen, P[:, 0]); y = np.interp(sm, seglen, P[:, 1])
            xa, ya = np.interp(s, seglen, P[:, 0]), np.interp(s, seglen, P[:, 1])
            xb, yb = np.interp(e, seglen, P[:, 0]), np.interp(e, seglen, P[:, 1])
            wmed = float(np.interp(sm, seglen, Wd))
            gap = lamp_kd is not None and lamp_kd.query([x, y])[0] < H["gap_at_lamp_m"] + (e - s) / 2
            if not gap and wmed >= H["width_m"] + 0.6:
                z = float(Fs(np.array([x]), np.array([y]))[0])
                yaw = math.degrees(math.atan2(yb - ya, xb - xa))
                hedge["core"].append({"c": [round(x, 3), round(y, 3), round(z, 3)], "len": round(e - s, 3), "yaw": round(yaw, 2),
                                      "w": H["width_m"] * 0.86, "h": H["core_height_m"] * 0.92})
            s = e
        # shell instances every shell_spacing along the hedge, two staggered rows
        GI = np.arange(int(s0 / H["shell_spacing_m"]), int(s1 / H["shell_spacing_m"]))
        for row, off in ((0, -0.22), (1, 0.22)):
            u = hrand(seed, "HEDGE_%s_%d" % (ml["seg"], row), GI, np.zeros_like(GI), 5)
            ss = (GI + 0.5 * row + 0.3 * u[0]) * H["shell_spacing_m"]
            xs = np.interp(ss, seglen, P[:, 0]); ys = np.interp(ss, seglen, P[:, 1])
            tx = np.interp(ss + 0.5, seglen, P[:, 0]) - np.interp(ss - 0.5, seglen, P[:, 0])
            ty = np.interp(ss + 0.5, seglen, P[:, 1]) - np.interp(ss - 0.5, seglen, P[:, 1])
            tl = np.hypot(tx, ty); nx_, ny_ = -ty / tl, tx / tl
            xs, ys = xs + nx_ * off, ys + ny_ * off
            ok = np.ones(len(xs), bool)
            if lamp_kd is not None:
                ok &= lamp_kd.query(np.c_[xs, ys])[0] > H["gap_at_lamp_m"]
            ok &= np.interp(ss, seglen, Wd) >= H["width_m"] + 0.6
            zs = Fs(xs, ys)
            for k in np.nonzero(ok)[0]:
                sxy = H["shell_scale_xy"][0] + (H["shell_scale_xy"][1] - H["shell_scale_xy"][0]) * u[1][k]
                hedge["shell"].append([round(float(xs[k]), 3), round(float(ys[k]), 3), round(float(zs[k]) - 0.03, 3), round(float(u[2][k] * 360), 1),
                                       round(float(sxy), 3), round(float(sxy), 3),
                                       round(float(H["shell_scale_z"][0] + (H["shell_scale_z"][1] - H["shell_scale_z"][0]) * u[3][k]), 3)])
        FG = VP["median"]["flowering_groups"]
        k0 = math.ceil((s0 - FG["phase_m"]) / FG["every_m"])
        while FG["phase_m"] + k0 * FG["every_m"] < s1:
            sg = FG["phase_m"] + k0 * FG["every_m"]
            for j in range(FG["count"]):
                sj = sg + (j - (FG["count"] - 1) / 2) * 1.3
                x = float(np.interp(sj, seglen, P[:, 0])); y = float(np.interp(sj, seglen, P[:, 1]))
                if lamp_kd is not None and lamp_kd.query([x, y])[0] < 2.0:
                    continue
                hedge["flowering"].append([round(x, 3), round(y, 3), round(float(Fs(np.array([x]), np.array([y]))[0]) + H["core_height_m"] * 0.55, 3),
                                           round((k0 * 73 + j * 151) % 360, 1), FG["scale"][0], FG["scale"][0], FG["scale"][1]])
            k0 += 1
    stats["MEDIAN_HEDGE"] = {"core_pieces": len(hedge["core"]), "core_length_m": round(sum(c["len"] for c in hedge["core"]), 1), "shell_instances": len(hedge["shell"]),
                             "flowering": len(hedge["flowering"]), "profile_sha": W.sha_json(VP["median"])}
    # ------------------------------------------------------------------ write
    vdir = wd / "vegetation"
    (vdir / "cells").mkdir(parents=True, exist_ok=True)
    for f in (vdir / "cells").glob("*.json"):
        f.unlink()
    index = {}
    for cid in sorted(cells):
        txt = json.dumps(cells[cid], sort_keys=True, separators=(",", ":"))
        (vdir / "cells" / (cid + ".json")).write_text(txt, encoding="utf-8")
        index[cid] = {"sha": hashlib.sha256(txt.encode()).hexdigest(),
                      "per_archetype_sha": {a: W.sha_json(v) for a, v in cells[cid].items()},
                      "instances": sum(len(l) for a in cells[cid].values() for l in a.values())}
    (vdir / "hedge.json").write_text(json.dumps(hedge, separators=(",", ":")), encoding="utf-8")
    rep = {"schema": "tricity-m37-vegetation-v1", "config": name, "profile": {"id": VP["id"], "version": VP["version"], "sha": W.sha_json(VP)},
           "inputs_sha": {"terrain_manifest": W.sha_file(wd / "terrain/terrain_manifest.json"), "buildings": W.sha_file(wd / "context/buildings.json")},
           "cell_m": cell, "cells": index, "stats": stats, "total_instances": sum(v["instances"] for v in index.values()),
           "hedge_sha": W.sha_file(vdir / "hedge.json")}
    (vdir / "vegetation_index.json").write_text(json.dumps(rep, indent=1), encoding="utf-8")
    print("total instances %d in %d cells; hedge core %.0f m, shell %d" % (rep["total_instances"], len(index), stats["MEDIAN_HEDGE"]["core_length_m"], len(hedge["shell"])))


if __name__ == "__main__":
    main(sys.argv[1])
