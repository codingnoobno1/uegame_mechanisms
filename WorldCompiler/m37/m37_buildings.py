"""M3.7E building context (offline): real footprints -> facade-grammar exterior meshes, merged per `chunk_m` world cell.

    python -I m37/m37_buildings.py <config>

Per building: grammar chosen from registry class + height + area (profile `grammar_order`), base on the M3.7 landscape, walls (incl.
parapet upstand), inner parapet faces, parapet cap, flat roof (constrained Delaunay of the real footprint), optional compound wall.
UVs: UV0 = (metres from the edge centre, metres above ground) -> window grid in the facade material; UV1 = (eave height above ground,
per-building random); UV2 = (edge half length, storey height). Stable building IDs and chunk ownership are written to buildings_index.json.
"""
import hashlib
import json
import math
import sys
from pathlib import Path

import numpy as np
import shapely
from shapely.geometry import LineString, Polygon
from shapely.geometry.polygon import orient

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE.parent))
import m37_world as W  # noqa: E402
from m37_vegetation import Field  # noqa: E402


class Buf:
    def __init__(self):
        self.v, self.t, self.uv, self.uv1, self.uv2 = [], [], [], [], []

    def quad(self, a, b, c, d, uva, uvb, uvc, uvd, uv1, uv2):
        k = len(self.v)
        self.v += [a, b, c, d]; self.uv += [uva, uvb, uvc, uvd]; self.uv1 += [uv1] * 4; self.uv2 += [uv2] * 4
        self.t += [[k, k + 1, k + 2], [k, k + 2, k + 3]]

    def tris(self, pts3, tris, uvs, uv1, uv2):
        k = len(self.v)
        self.v += pts3; self.uv += uvs; self.uv1 += [uv1] * len(pts3); self.uv2 += [uv2] * len(pts3)
        self.t += [[k + a, k + b, k + c] for a, b, c in tris]

    def json(self):
        r = lambda L: [[round(x, 3) for x in p] for p in L]
        return {"v": r(self.v), "t": self.t, "uv": r(self.uv), "uv1": r(self.uv1), "uv2": r(self.uv2)}


def tri_polygon(poly, z, flip=False):
    """constrained Delaunay of a polygon (with holes) at height z; returns (pts3, tris) with upward winding (UE: Y is flipped later,
    the builder recomputes normals, winding is made consistent here: CCW seen from +Z in local ENU)."""
    pts3, tris = [], []
    for tri in shapely.get_parts(shapely.constrained_delaunay_triangles(poly)):
        c = list(tri.exterior.coords)[:3]
        a, b, cc = c
        cross = (b[0] - a[0]) * (cc[1] - a[1]) - (b[1] - a[1]) * (cc[0] - a[0])
        if abs(cross) < 1e-9:
            continue
        if (cross < 0) != flip:
            b, cc = cc, b
        k = len(pts3)
        pts3 += [[a[0], a[1], z], [b[0], b[1], z], [cc[0], cc[1], z]]
        tris.append([k, k + 1, k + 2])
    return pts3, tris


def walls(buf, ring, z0, z1, zg, h_eave, rnd, storey, inward=False):
    """one quad per edge, outward facing for a CCW ring (inward=True for parapet inner faces)."""
    n = len(ring)
    for i in range(n):
        a, b = ring[i], ring[(i + 1) % n]
        L = math.dist(a, b)
        if L < 0.05:
            continue
        if inward:
            a, b = b, a
        hl = L / 2
        buf.quad([a[0], a[1], z0], [b[0], b[1], z0], [b[0], b[1], z1], [a[0], a[1], z1],
                 [-hl, z0 - zg], [hl, z0 - zg], [hl, z1 - zg], [-hl, z1 - zg], [h_eave, rnd], [hl, storey])


def grammar_for(b, P, area):
    for gid in P["grammar_order"]:
        m = P["grammars"][gid]["match"]
        if "class" in m and (b["class"] or "").lower() not in m["class"]:
            continue
        if "max_height_m" in m and b["height_m"] > m["max_height_m"]:
            continue
        if "min_height_m" in m and b["height_m"] < m["min_height_m"]:
            continue
        if "max_area_m2" in m and area > m["max_area_m2"]:
            continue
        return gid
    return P["fallback"]


def main(name):
    cfg = W.load_cfg(name)
    P = cfg["prof"]["buildings"]
    wd = cfg["wd"]
    crop = W.crop_of(cfg)
    tman = json.loads((wd / "terrain/terrain_manifest.json").read_text(encoding="utf-8"))
    vx, vy, sp = tman["vertices_x"], tman["vertices_y"], tman["spacing_m"]
    hm = (np.frombuffer((wd / "terrain/heightmap_u16.r16").read_bytes(), dtype="<u2").reshape(vy, vx).astype(np.float64) - 32768.0) / 64.0
    Zl = Field(hm, crop["x0"], crop["y1"], sp)
    R = np.load(wd / "terrain/analysis_rasters.npz")
    Fd = Field(R["d_paved"].astype(np.float64), crop["x0"], crop["y1"], W.RES)
    blds = json.loads((wd / "context/buildings.json").read_text(encoding="utf-8"))
    ptris = W.v4_triangles(cfg, W.V4_PAVED | W.V4_MEDIAN) + W.legacy_tris(cfg, W.LEGACY_PAVED | W.LEGACY_DECK)
    paved_tree = shapely.STRtree([g for g in (Polygon([(a[0], a[1]), (b[0], b[1]), (c[0], c[1])]) for a, b, c in ptris) if g.area > 1e-6])
    fps = [orient(Polygon(b["footprint"]).buffer(0), 1.0) for b in blds]
    bld_tree = shapely.STRtree(fps)
    chunks, index = {}, []
    BW = P["boundary_walls"]
    for b, fp in zip(blds, fps):
        if fp.is_empty or fp.area < 4.0:
            continue
        if fp.geom_type != "Polygon":
            fp = max(fp.geoms, key=lambda g: g.area)
        fp = orient(fp.simplify(0.15), 1.0)
        ring = list(fp.exterior.coords)[:-1]
        gid = grammar_for(b, P, fp.area)
        G = P["grammars"][gid]
        xs = np.array([p[0] for p in ring] + [fp.centroid.x]); ys = np.array([p[1] for p in ring] + [fp.centroid.y])
        zg = float(Zl(xs, ys).min())
        h = max(3.0, float(b["height_m"]))
        z0 = zg - P["base"]["bury_m"]
        z1 = zg + h
        rnd = int(hashlib.sha256(b["id"].encode()).hexdigest()[:8], 16) / 0xFFFFFFFF
        cid = "B_%d_%d" % (math.floor(fp.centroid.x / P["chunk_m"]), math.floor(fp.centroid.y / P["chunk_m"]))
        ch = chunks.setdefault(cid, {})
        wb = ch.setdefault("wall_" + gid, Buf())
        par = gid != "CHD_UTILITY" and fp.area > 25.0
        ph = P["parapet"]["height_m"] if par else 0.0
        walls(wb, ring, z0, z1 + ph, zg, h, rnd, G["storey_m"])
        roof = ch.setdefault("roof", Buf())
        if par:
            inner = fp.buffer(-P["parapet"]["thickness_m"], join_style=2)
            if inner.is_empty or inner.geom_type != "Polygon":
                inner = None
        else:
            inner = None
        if inner is not None:
            inner = orient(inner, 1.0)
            iring = list(inner.exterior.coords)[:-1]
            walls(roof, iring, z1, z1 + ph, zg, h, rnd, G["storey_m"], inward=True)
            cap = fp.difference(inner)
            for part in shapely.get_parts(cap):
                p3, tr = tri_polygon(part, z1 + ph)
                roof.tris(p3, tr, [[p[0], p[1]] for p in p3], [h, rnd], [0, 0])
            p3, tr = tri_polygon(inner, z1)
        else:
            p3, tr = tri_polygon(fp, z1 + ph)
        roof.tris(p3, tr, [[p[0], p[1]] for p in p3], [h, rnd], [0, 0])
        rec = {"id": b["id"], "source": b.get("source"), "class": b["class"], "grammar": gid, "chunk": cid, "height_m": round(h, 2),
               "storeys": max(1, int(round(h / G["storey_m"]))), "ground_z_m": round(zg, 3), "registry_base_z_m": b.get("base_z_m"),
               "footprint_area_m2": round(fp.area, 1), "tint_index": int(rnd * len(G["tints"])) % len(G["tints"]),
               "band_m": round(float(Fd(np.array([fp.centroid.x]), np.array([fp.centroid.y]))[0]), 1)}
        # compound wall (plausible reconstruction)
        if BW["enabled"] and gid in BW["classes"] and rec["band_m"] <= BW["max_band_m"]:
            _, cx, cy, w, d, yaw = W.obb(ring)
            rect = shapely.affinity.rotate(shapely.box(cx - w / 2 - BW["offset_m"], cy - d / 2 - BW["offset_m"], cx + w / 2 + BW["offset_m"], cy + d / 2 + BW["offset_m"]),
                                           yaw, origin=(cx, cy))
            rect = orient(rect, 1.0)
            rr = list(rect.exterior.coords)[:-1]
            mids = [((rr[i][0] + rr[(i + 1) % 4][0]) / 2, (rr[i][1] + rr[(i + 1) % 4][1]) / 2) for i in range(4)]
            dm = Fd(np.array([m[0] for m in mids]), np.array([m[1] for m in mids]))
            gate_edge = int(np.argmin(dm))
            bwb = ch.setdefault("compound_wall", Buf())
            pieces = 0
            for i in range(4):
                a, c = rr[i], rr[(i + 1) % 4]
                L = math.dist(a, c); n = max(1, int(L / 3.0))
                for k in range(n):
                    f0, f1 = k / n, (k + 1) / n
                    if i == gate_edge and abs((f0 + f1) / 2 - 0.5) * L < BW["gate_w_m"] / 2 + 0.01:
                        continue
                    p0 = (a[0] + (c[0] - a[0]) * f0, a[1] + (c[1] - a[1]) * f0); p1 = (a[0] + (c[0] - a[0]) * f1, a[1] + (c[1] - a[1]) * f1)
                    seg = LineString([p0, p1]).buffer(BW["thickness_m"] / 2, cap_style=2)
                    if paved_tree.query(seg, predicate="dwithin", distance=0.5).size:
                        continue
                    hits = bld_tree.query(seg, predicate="intersects")
                    if hits.size:
                        continue
                    zz = float(Zl(np.array([(p0[0] + p1[0]) / 2]), np.array([(p0[1] + p1[1]) / 2]))[0])
                    sq = orient(seg, 1.0); sr = list(sq.exterior.coords)[:-1]
                    walls(bwb, sr, zz - 0.3, zz + BW["height_m"], zz, BW["height_m"], rnd, 3.0)
                    p3, tr = tri_polygon(sq, zz + BW["height_m"])
                    bwb.tris(p3, tr, [[p[0], p[1]] for p in p3], [BW["height_m"], rnd], [0, 0])
                    pieces += 1
            rec["compound_wall_pieces"] = pieces
        index.append(rec)
    bdir = wd / "buildings"
    (bdir / "chunks").mkdir(parents=True, exist_ok=True)
    for f in (bdir / "chunks").glob("*.json"):
        f.unlink()
    cidx = {}
    for cid, secs in sorted(chunks.items()):
        doc = {k: v.json() for k, v in sorted(secs.items()) if v.t}
        txt = json.dumps(doc, separators=(",", ":"))
        (bdir / "chunks" / (cid + ".json")).write_text(txt, encoding="utf-8")
        cidx[cid] = {"sha": hashlib.sha256(txt.encode()).hexdigest(), "sections": list(doc), "tris": sum(len(v["t"]) for v in doc.values())}
    import collections
    rep = {"schema": "tricity-m37-buildings-v1", "config": name, "profile": {"id": P["id"], "version": P["version"], "sha": W.sha_json(P)},
           "inputs_sha": {"buildings": W.sha_file(wd / "context/buildings.json"), "terrain": W.sha_file(wd / "terrain/heightmap_u16.r16")},
           "buildings": index, "chunks": cidx, "by_grammar": dict(collections.Counter(r["grammar"] for r in index)),
           "total_tris": sum(c["tris"] for c in cidx.values())}
    (bdir / "buildings_index.json").write_text(json.dumps(rep, indent=1), encoding="utf-8")
    print("buildings %d in %d chunks, tris %d, grammars %s" % (len(index), len(cidx), rep["total_tris"], rep["by_grammar"]))


if __name__ == "__main__":
    import shapely.affinity  # noqa: F401
    main(sys.argv[1])
