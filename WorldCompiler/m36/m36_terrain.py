"""M3.6 pilot terrain: crop of the corridor heightmap around the pilot (same world frame), then
 - under the v4 road footprint: terrain lowered 0.30 m below the road surface (never pokes through the road meshes);
 - outside: smooth blend from the footpath outer edge height (-0.05 m) back to the original terrain over 10 m.
Writes WorldData/M36/terrain/{heightmap_u16.r16, weightmap_*.r8, terrain_manifest.json}.
    python -I m36_terrain.py PURV_MARG_PILOT_A
"""
import array
import glob
import json
import math
import sys
from pathlib import Path

WC = Path(__file__).resolve().parents[1]
SRC = WC / "WorldData/Compiled_v3_corridor/corridor_82a_sukhna/terrain"
OUT = WC / "WorldData/M36/terrain"
HALF = 420.0          # crop half-size (m)
BURY = 0.30
BLEND = 10.0


def main(seg):
    tm = json.loads((SRC / "terrain_manifest.json").read_text(encoding="utf-8-sig"))
    VX, VY = tm["vertices_x"], tm["vertices_y"]
    X0, Y1 = tm["bounds_local_m"]["x_min"], tm["bounds_local_m"]["y_max"]
    HM = array.array("H"); HM.frombytes((SRC / tm["files"]["heightmap_r16"]).read_bytes())
    d = WC / "WorldData/Compiled_v4_highway" / seg
    docs = [json.loads(Path(f).read_text(encoding="utf-8")) for f in sorted(glob.glob(str(d / "chunks" / "*.json")))]
    tris, edge = [], []
    for doc in docs:
        for mat, m in doc["visual"].items():
            V = m["v"]
            tris += [(V[a], V[b], V[c]) for (a, b, c) in m["t"]]
        fp = doc["visual"].get("footpath")
        if fp:
            # outer edge of the footpath strip = vertices with the largest lateral t per row: use every 2nd vertex (strip has 2 laterals)
            V = fp["v"]
            edge += [V[i + 1] for i in range(0, len(V) - 1, 2)]
    xs = [p[0] for t in tris for p in t]; ys = [p[1] for t in tris for p in t]
    cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    i0 = int(math.floor((cx - HALF - X0) / 4.0)); j0 = int(math.floor((Y1 - (cy + HALF)) / 4.0))
    comps = int(math.ceil(2 * HALF / 4.0 / 63.0)); nv = comps * 63 + 1
    CE0, CN1 = X0 + i0 * 4.0, Y1 - j0 * 4.0
    grid = {}
    for k, (a, b, c) in enumerate(tris):
        for gx in range(int(math.floor(min(a[0], b[0], c[0]) / 8)), int(math.floor(max(a[0], b[0], c[0]) / 8)) + 1):
            for gy in range(int(math.floor(min(a[1], b[1], c[1]) / 8)), int(math.floor(max(a[1], b[1], c[1]) / 8)) + 1):
                grid.setdefault((gx, gy), []).append(k)
    # legacy v3 road surfaces kept in the pilot map (clipped context): the blend must never rise through them
    ltris = []
    for f in sorted(glob.glob(str(WC / "WorldData/M36/context/collision_*.json"))):
        cj = json.loads(Path(f).read_text(encoding="utf-8"))
        for g in (cj.get("drivable_layers") or {}, cj.get("barrier_layers") or {}):
            if not isinstance(g, dict):
                continue
            for ld in g.values():
                if not ld or not ld.get("t"):
                    continue
                ox, oy = ld.get("origin", cj["meta"]["origin_enu_m"]); V = ld["v"]
                ltris += [tuple((V[k][0] + ox, V[k][1] + oy, V[k][2]) for k in t) for t in ld["t"]]
    lgrid = {}
    for k, (a, b, c) in enumerate(ltris):
        for gx in range(int(math.floor(min(a[0], b[0], c[0]) / 8)), int(math.floor(max(a[0], b[0], c[0]) / 8)) + 1):
            for gy in range(int(math.floor(min(a[1], b[1], c[1]) / 8)), int(math.floor(max(a[1], b[1], c[1]) / 8)) + 1):
                lgrid.setdefault((gx, gy), []).append(k)
    egrid = {}
    for p in edge:
        egrid.setdefault((int(p[0] // 12), int(p[1] // 12)), []).append(p)

    def under(x, y, G=None, T=None):
        G = grid if G is None else G; T = tris if T is None else T
        best = None
        for k in G.get((int(math.floor(x / 8)), int(math.floor(y / 8))), ()):
            a, b, c = T[k]
            den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(den) < 1e-12:
                continue
            l1 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / den
            l2 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / den
            if l1 >= -0.05 and l2 >= -0.05 and 1 - l1 - l2 >= -0.05:
                z = l1 * a[2] + l2 * b[2] + (1 - l1 - l2) * c[2]
                best = z if best is None else min(best, z)
        return best

    def nearest_edge(x, y):
        gx, gy = int(x // 12), int(y // 12)
        best, bz = 1e9, None
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for p in egrid.get((gx + dx, gy + dy), ()):
                    dd = math.hypot(p[0] - x, p[1] - y)
                    if dd < best:
                        best, bz = dd, p[2]
        return best, bz

    OUT.mkdir(parents=True, exist_ok=True)
    out = array.array("H", [0]) * (nv * nv)
    changed, maxdz, legacy_clamped = 0, 0.0, 0
    for j in range(nv):
        for i in range(nv):
            src = HM[(j0 + j) * VX + (i0 + i)]
            x, y = CE0 + i * 4.0, CN1 - j * 4.0
            z0 = (src - 32768) / 64.0
            zr = under(x, y)
            if zr is not None:
                z1 = min(z0, zr - BURY)
            else:
                de, ze = nearest_edge(x, y)
                if ze is not None and de < BLEND:
                    w = 1 - de / BLEND
                    w = w * w * (3 - 2 * w)
                    z1 = z0 + ((ze - 0.05) - z0) * w
                    zl = under(x, y, lgrid, ltris)
                    if zl is not None:
                        z1 = min(z1, zl - 0.10)
                        legacy_clamped += 1
                else:
                    z1 = z0
            if abs(z1 - z0) > 1e-4:
                changed += 1; maxdz = max(maxdz, abs(z1 - z0))
            out[j * nv + i] = max(0, min(65535, int(round(z1 * 64.0 + 32768))))
    (OUT / "heightmap_u16.r16").write_bytes(out.tobytes())
    wms = {}
    for name, ent in tm["files"]["weightmaps"].items():
        raw = (SRC / ent["file"]).read_bytes()
        o = bytearray(nv * nv)
        for j in range(nv):
            row = (j0 + j) * VX + i0
            o[j * nv:(j + 1) * nv] = raw[row:row + nv]
        (OUT / ent["file"]).write_bytes(bytes(o)); wms[name] = {"file": ent["file"]}
    man = {"schema": "tricity-terrain-manifest-v1", "region": "m36_purv_marg_pilot",
           "bounds_local_m": {"x_min": CE0, "x_max": CE0 + (nv - 1) * 4.0, "y_min": CN1 - (nv - 1) * 4.0, "y_max": CN1},
           "landscape": dict(tm["landscape"], actor_origin_unreal_cm=[CE0 * 100.0, -CN1 * 100.0, tm["landscape"]["actor_origin_unreal_cm"][2]],
                             components_x=comps, components_y=comps, vertices_x=nv, vertices_y=nv),
           "origin_elev_m": tm["origin_elev_m"], "spacing_m": 4.0, "vertices_x": nv, "vertices_y": nv, "z_scale": tm["z_scale"],
           "files": {"heightmap_r16": "heightmap_u16.r16", "weightmaps": wms},
           "source": "crop of corridor_82a_sukhna terrain; buried under the v4 road, blended 10 m beyond the footpath edge",
           "stats": {"vertices_changed": changed, "blend_vertices_clamped_under_legacy_road": legacy_clamped, "max_change_m": round(maxdz, 3), "crop_centre": [round(cx, 2), round(cy, 2)]}}
    (OUT / "terrain_manifest.json").write_text(json.dumps(man, indent=1), encoding="utf-8")
    print(json.dumps(man["stats"]), nv)


if __name__ == "__main__":
    main(sys.argv[1])
