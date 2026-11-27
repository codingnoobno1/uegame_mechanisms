"""M3.7 offline world compiler: legacy context, Landscape Engine V2, road envelope / exclusion masks.

    python -I m37/m37_world.py <config> context|terrain|all        (config = slice | corridor, see profiles/build_configs_m37.json)

Inputs (read only): compiled V4 segments (WorldData/M37/Compiled_v4/<seg>), v3 corridor data (visual/collision/building/foliage chunks,
terrain), OSM snapshot, M3.7 profiles. Outputs go to <workdir> (WorldData/M37/<config>/), each stage writes a small JSON report with the
content hash of its outputs and the hashes of its inputs (see m37_manifest.py for the dependency graph / incremental regeneration).
World frame unchanged: local metres x = east, y = north (EPSG:32643, origin Amity 82A); Unreal X = x*100, Y = -y*100.
"""
import array
import glob
import hashlib
import json
import math
import sys
from pathlib import Path

import numpy as np
from scipy import ndimage as ndi

HERE = Path(__file__).resolve().parent
WC = HERE.parent
sys.path.insert(0, str(WC))
CORR = WC / "WorldData/Compiled_v3_corridor/corridor_82a_sukhna"
V4 = WC / "WorldData/M37/Compiled_v4"
OSM = WC / "WorldData/Raw/corridor_amity_sukhna/osm_corridor_arterials_landuse.json"
PROF = HERE / "profiles"
RES = 0.5                     # analysis raster (m); landscape vertices are every (spacing/RES) pixels

LEGACY_PAVED = {"asphalt", "marking", "kerb", "pavement", "median_kerb", "median_cap", "footpath", "cycleway"}
LEGACY_DECK = {"bridge_deck"}
V4_PAVED = {"asphalt", "gutter_concrete", "kerb_concrete", "kerb_painted", "footpath"}
V4_MEDIAN = {"median_soil"}
FOLIAGE_WORDS = ("foliage", "tree", "bush", "grass", "hedge", "palm", "shrub", "plant", "flower")


def sha_file(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def sha_json(obj):
    return hashlib.sha256(json.dumps(obj, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def load_cfg(name):
    """M37_PROFILE_DIR / M37_WORKDIR (optional env overrides) let the incremental-regeneration test run a modified profile set into a
    separate work directory without touching the real outputs."""
    import os
    prof = Path(os.environ["M37_PROFILE_DIR"]) if os.environ.get("M37_PROFILE_DIR") else PROF
    c = json.loads((PROF / "build_configs_m37.json").read_text(encoding="utf-8"))["configs"][name]
    c["name"] = name
    c["wd"] = Path(os.environ["M37_WORKDIR"]) if os.environ.get("M37_WORKDIR") else WC / c["workdir"]
    c["wd"].mkdir(parents=True, exist_ok=True)
    c["prof"] = {k: json.loads((prof / v).read_text(encoding="utf-8")) for k, v in c["profiles"].items() if (prof / v).exists()}
    return c


def v4_chunks(cfg):
    for seg in cfg["segments"]:
        for f in sorted((V4 / seg / "chunks").glob("*.json")):
            yield seg, json.loads(f.read_text(encoding="utf-8"))


def v4_triangles(cfg, layers):
    out = []
    for seg, c in v4_chunks(cfg):
        for k, m in c["visual"].items():
            if k in layers:
                V = m["v"]
                out += [(V[a], V[b], V[cc]) for a, b, cc in m["t"]]
    return out


# ------------------------------------------------------------------------------------------------ geometry helpers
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


class Rings:
    def __init__(self, rings):
        self.rings = rings

    def within(self, x, y, grow):
        return any(r.within(x, y, grow) for r in self.rings)


def footprint_rings(cfg):
    rings = []
    for seg in cfg["segments"]:
        foot = json.loads((V4 / seg / "footprint.json").read_text(encoding="utf-8"))["outer_edges"]
        rings.append(Ring(foot[0] + foot[1]))
    return Rings(rings)


def _bary_z(P3, x, y):
    (x1, y1, z1), (x2, y2, z2), (x3, y3, z3) = P3
    den = (y2 - y3) * (x1 - x3) + (x3 - x2) * (y1 - y3)
    if abs(den) < 1e-12:
        return (z1 + z2 + z3) / 3
    l1 = ((y2 - y3) * (x - x3) + (x3 - x2) * (y - y3)) / den
    l2 = ((y3 - y1) * (x - x3) + (x1 - x3) * (y - y3)) / den
    return l1 * z1 + l2 * z2 + (1 - l1 - l2) * z3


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


def crop_of(cfg):
    xs, ys = [], []
    for seg, c in v4_chunks(cfg):
        for m in c["visual"].values():
            xs += [v[0] for v in m["v"]]; ys += [v[1] for v in m["v"]]
    mg = cfg["crop_margin_m"]
    sp = cfg["prof"]["landscape"]["grid"]["spacing_m"]
    q = cfg["prof"]["landscape"]["grid"]["component_quads"] * cfg["prof"]["landscape"]["grid"]["sections_per_component"]
    x0 = math.floor((min(xs) - mg) / 4.0) * 4.0          # on the 4 m DEM lattice
    y1 = math.ceil((max(ys) + mg) / 4.0) * 4.0
    cx = int(math.ceil((max(xs) + mg - x0) / sp / q)); cy = int(math.ceil((y1 - (min(ys) - mg)) / sp / q))
    return {"x0": x0, "y1": y1, "spacing": sp, "comps_x": cx, "comps_y": cy, "quads_per_comp": q,
            "vx": cx * q + 1, "vy": cy * q + 1, "x1": x0 + cx * q * sp, "y0": y1 - cy * q * sp}


# ------------------------------------------------------------------------------------------------ stage: context
def stage_context(cfg):
    """legacy v3 context inside the crop, clipped by the V4 footprints (same method as M3.6, generalised to N windows)."""
    crop = crop_of(cfg)
    x0, y0, x1, y1 = crop["x0"], crop["y0"], crop["x1"], crop["y1"]
    rings = footprint_rings(cfg)
    wide = []
    for seg in cfg["segments"]:
        foot = json.loads((V4 / seg / "footprint.json").read_text(encoding="utf-8"))["outer_edges"]
        out = []
        for k, edge in enumerate(foot):
            other = foot[1 - k]
            for p in edge:
                q = min(other, key=lambda o: (o[0] - p[0]) ** 2 + (o[1] - p[1]) ** 2)
                dx, dy = p[0] - q[0], p[1] - q[1]; L = math.hypot(dx, dy) or 1.0
                out.append([p[0] + dx / L * 4.0, p[1] + dy / L * 4.0])
        wide.append(Ring(out))
    wide = Rings(wide)
    import shapely
    from shapely.geometry import Polygon
    POLY_ROAD = [Polygon(r.r).buffer(0) for r in rings.rings]
    POLY_WIDE = [Polygon(r.r).buffer(0) for r in wide.rings]
    clipped_new = [0]
    ctx = cfg["wd"] / "context"
    ctx.mkdir(parents=True, exist_ok=True)
    for f in ctx.glob("*.json"):
        f.unlink()
    rep = {"visual": [], "collision": [], "props_kept": 0, "props_dropped_v4_zone": 0, "props_dropped_foliage": 0,
           "buildings": 0, "buildings_dropped": 0, "crop": crop}
    ROADWAY = {"asphalt", "bridge_deck", "marking", "median_kerb", "median_cap"}
    for kind in ("visual", "collision"):
        for f in sorted((CORR / (kind + "_chunks")).glob("*.json")):
            d = json.loads(f.read_text(encoding="utf-8"))
            b = d["meta"]["bounds_enu_m"]
            if b[2] < x0 or b[0] > x1 or b[3] < y0 or b[1] > y1:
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
                    rg = rings if ln in ROADWAY else wide
                    polys = POLY_ROAD if ln in ROADWAY else POLY_WIDE
                    for t in ld["t"]:
                        pts = [(V[k][0] + lox, V[k][1] + loy) for k in t]
                        if kind == "visual":
                            # M3.7: EXACT clipping. Triangles fully inside a V4 footprint are dropped, triangles straddling its edge are
                            # cut along it and re-triangulated (z from the original triangle plane), so no hole is left at window ends.
                            tri = Polygon(pts)
                            if tri.area < 1e-6:
                                keep.append(t); continue
                            hit = [P for P in polys if P.intersects(tri)]
                            if not hit:
                                keep.append(t); continue
                            rest = tri
                            for P in hit:
                                rest = rest.difference(P)
                            removed += 1
                            if rest.is_empty or rest.area < 1e-4:
                                continue
                            P3 = [(V[k][0] + lox, V[k][1] + loy, V[k][2]) for k in t]
                            for piece in shapely.get_parts(shapely.constrained_delaunay_triangles(rest)):
                                c = list(piece.exterior.coords)[:3]
                                if Polygon(c).area < 1e-6:
                                    continue
                                base = len(V)
                                for (x, y) in c:
                                    V.append([round(x - lox, 4), round(y - loy, 4), round(_bary_z(P3, x, y), 4)])
                                keep.append([base, base + 1, base + 2]); clipped_new[0] += 1
                        else:
                            drop = all(rg.within(p[0], p[1], 0.0) for p in pts)
                            if drop:
                                removed += 1
                            else:
                                keep.append(t)
                    ld["t"] = keep
            (ctx / ("%s_%s" % (kind, f.name))).write_text(json.dumps(d), encoding="utf-8")
            rep[kind].append({"chunk": f.stem, "tris_removed": removed})
    props = []
    for f in sorted((CORR / "foliage_chunks").glob("*.json")):
        for p in json.loads(f.read_text(encoding="utf-8")).get("props") or []:
            if not (x0 <= p["x"] <= x1 and y0 <= p["y"] <= y1):
                continue
            if any(w in p["mesh"].lower() for w in FOLIAGE_WORDS):
                rep["props_dropped_foliage"] += 1; continue          # M3.7 vegetation grammar owns all vegetation in the crop
            if rings.within(p["x"], p["y"], 9.0):
                rep["props_dropped_v4_zone"] += 1; continue          # V4 street grammar owns the V4 windows
            props.append(p)
    # v3 defect: some legacy lamps stand on carriageway asphalt. Nothing may stand in a lane (brief), so props whose base is on legacy or
    # V4 asphalt are dropped, except drain grates (they belong in the gutter/asphalt edge).
    import shapely as _sh
    from shapely.geometry import Polygon as _Pg
    asph = []
    for f in sorted(ctx.glob("visual_*.json")):
        dd = json.loads(f.read_text(encoding="utf-8"))
        ld = dd["layers"].get("asphalt")
        if ld and ld.get("t"):
            ox, oy = ld.get("origin", dd["meta"]["origin_enu_m"]); V = ld["v"]
            asph += [_Pg([(V[k][0] + ox, V[k][1] + oy) for k in t]) for t in ld["t"]]
    asph += [_Pg([(a[0], a[1]), (b[0], b[1]), (c[0], c[1])]) for a, b, c in v4_triangles(cfg, {"asphalt"})]
    asph = [g for g in asph if g.area > 1e-6]
    if asph and props:
        tr = _sh.STRtree(asph)
        on = set(np.unique(tr.query(_sh.points([p["x"] for p in props], [p["y"] for p in props]), predicate="intersects")[0]).tolist())
        drop = set(i for i in on if "draingrate" not in props[i]["mesh"].lower())
        # v3 'roadside_barrier' blockers are large walls; within 3 m of a carriageway they stand in or across lanes (seen at the
        # sector-road crossing in the first corridor review) -> dropped as well
        bar = [i for i, p in enumerate(props) if p.get("channel") == "roadside_barrier" or "blocker" in p["mesh"].lower()]
        if bar:
            near = tr.query(_sh.points([props[i]["x"] for i in bar], [props[i]["y"] for i in bar]), predicate="dwithin", distance=3.0)
            nb = set(bar[k] for k in np.unique(near[0]).tolist())
            rep["barriers_dropped_near_carriageway"] = len(nb - drop)
            drop |= nb
        rep["props_dropped_on_carriageway"] = len(drop)
        props = [p for i, p in enumerate(props) if i not in set(drop)]
    rep["props_kept"] = len(props)
    blds = []
    for f in sorted((CORR / "building_chunks_256m").glob("*.json")):
        for b in json.loads(f.read_text(encoding="utf-8")).get("buildings") or []:
            cx_, cy_ = b["centroid"]
            if not (x0 + 10 <= cx_ <= x1 - 10 and y0 + 10 <= cy_ <= y1 - 10):
                continue
            if any(rings.within(x, y, 8.0) for x, y in b["footprint"]) or rings.within(cx_, cy_, 8.0):
                rep["buildings_dropped"] += 1; continue
            _, ox_, oy_, w, dd, yaw = obb(b["footprint"])
            blds.append({"id": b["id"], "footprint": b["footprint"], "centroid": b["centroid"], "obb": [round(ox_, 3), round(oy_, 3), round(w, 3), round(dd, 3), round(yaw, 3)],
                         "base_z_m": b.get("base_z_m", 0.0), "height_m": b.get("height_m", 10.0), "class": b.get("class", "residential"),
                         "source": b.get("source"), "chunk": f.stem})
    blds.sort(key=lambda b: b["id"])
    rep["buildings"] = len(blds)
    (ctx / "props.json").write_text(json.dumps(props), encoding="utf-8")
    (ctx / "buildings.json").write_text(json.dumps(blds), encoding="utf-8")
    rep["removed_tris"] = {k: sum(c["tris_removed"] for c in rep[k]) for k in ("visual", "collision")}
    rep["clip_pieces_added"] = clipped_new[0]
    (ctx / "context_report.json").write_text(json.dumps(rep, indent=1), encoding="utf-8")
    print("context:", json.dumps({k: (len(v) if isinstance(v, list) else v) for k, v in rep.items() if k != "crop"}))
    return rep


# ------------------------------------------------------------------------------------------------ rasters
def raster_grid(crop):
    nx = int(round((crop["x1"] - crop["x0"]) / RES)) + 1
    ny = int(round((crop["y1"] - crop["y0"]) / RES)) + 1
    return nx, ny


def raster_tris(tris, crop, shape, mode="min", fill=np.inf, min_xy_area=1e-4):
    """per pixel-centre z of covering triangles (min or max); pixel (j,i) = (x0 + i*RES, y1 - j*RES)."""
    ny, nx = shape
    out = np.full(shape, fill, dtype=np.float64)
    x0, y1 = crop["x0"], crop["y1"]
    for a, b, c in tris:
        den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(den) < min_xy_area:
            continue
        i0 = max(0, int(math.floor((min(a[0], b[0], c[0]) - x0) / RES))); i1 = min(nx - 1, int(math.ceil((max(a[0], b[0], c[0]) - x0) / RES)))
        j0 = max(0, int(math.floor((y1 - max(a[1], b[1], c[1])) / RES))); j1 = min(ny - 1, int(math.ceil((y1 - min(a[1], b[1], c[1])) / RES)))
        if i1 < i0 or j1 < j0:
            continue
        X = x0 + np.arange(i0, i1 + 1) * RES
        Y = y1 - np.arange(j0, j1 + 1) * RES
        XX, YY = np.meshgrid(X, Y)
        l1 = ((b[1] - c[1]) * (XX - c[0]) + (c[0] - b[0]) * (YY - c[1])) / den
        l2 = ((c[1] - a[1]) * (XX - c[0]) + (a[0] - c[0]) * (YY - c[1])) / den
        l3 = 1 - l1 - l2
        inside = (l1 >= -1e-6) & (l2 >= -1e-6) & (l3 >= -1e-6)
        if not inside.any():
            continue
        z = l1 * a[2] + l2 * b[2] + l3 * c[2]
        sub = out[j0:j1 + 1, i0:i1 + 1]
        if mode == "min":
            np.minimum(sub, np.where(inside, z, np.inf), out=sub)
        else:
            np.maximum(sub, np.where(inside, z, -np.inf), out=sub)
    return out


def legacy_tris(cfg, layers):
    out = []
    for f in sorted((cfg["wd"] / "context").glob("visual_*.json")):
        d = json.loads(f.read_text(encoding="utf-8"))
        for ln, ld in d["layers"].items():
            if ln not in layers or not ld or not ld.get("t"):
                continue
            ox, oy = ld.get("origin", d["meta"]["origin_enu_m"]); V = ld["v"]
            out += [tuple((V[k][0] + ox, V[k][1] + oy, V[k][2]) for k in t) for t in ld["t"]]
    return out


def osm_polygons(kinds):
    """OSM closed ways by tag kinds [(key, value)], as lists of local xy rings."""
    from tricity.geo import WorldFrame
    d = json.loads(OSM.read_text(encoding="utf-8-sig"))
    wf = WorldFrame.from_config(WC / "config/tricity_regions.json")
    nodes = {e["id"]: wf.to_local(e["lon"], e["lat"])[:2] for e in d["elements"] if e["type"] == "node"}
    out = []
    for e in d["elements"]:
        if e["type"] != "way" or e["nodes"][0] != e["nodes"][-1]:
            continue
        t = e.get("tags", {})
        for k, v in kinds:
            if t.get(k) == v:
                pts = [nodes[n] for n in e["nodes"] if n in nodes]
                if len(pts) >= 4:
                    out.append({"id": e["id"], "kind": "%s=%s" % (k, v), "ring": pts})
                break
    return out


def rasterize_polys(polys, crop, shape):
    from rasterio.features import rasterize
    from rasterio.transform import Affine
    from shapely.geometry import Polygon
    tr = Affine(RES, 0, crop["x0"] - RES / 2, 0, -RES, crop["y1"] + RES / 2)
    geoms = []
    for p in polys:
        g = Polygon(p)
        if not g.is_valid:
            g = g.buffer(0)
        if not g.is_empty:
            geoms.append((g, 1))
    if not geoms:
        return np.zeros(shape, bool)
    return rasterize(geoms, out_shape=shape, transform=tr, fill=0, dtype="uint8").astype(bool)


def value_noise(shape, res_m, wavelength_m, seed, octaves=1, x0=0.0, y1=0.0):
    """deterministic world-anchored fBm value noise in [0,1] on a raster with pixel size res_m (anchored at world coords, so a
    different crop of the same world gives the same values)."""
    ny, nx = shape
    tot = np.zeros(shape); amp, norm = 1.0, 0.0
    for o in range(octaves):
        wl = wavelength_m / (2 ** o)
        gx0 = math.floor(x0 / wl) - 2; gy0 = math.floor(-y1 / wl) - 2
        gnx = int(nx * res_m / wl) + 6; gny = int(ny * res_m / wl) + 6
        rng = np.random.default_rng([seed, o, gx0 & 0xFFFFFFFF, gy0 & 0xFFFFFFFF])
        lat = rng.random((gny, gnx))
        jj, ii = np.mgrid[0:ny, 0:nx]
        cx = (x0 + ii * res_m) / wl - gx0
        cy = (-y1 + jj * res_m) / wl - gy0
        tot += amp * ndi.map_coordinates(lat, [cy, cx], order=3, mode="nearest")
        norm += amp; amp *= 0.5
    return np.clip(tot / norm, 0, 1)


# ------------------------------------------------------------------------------------------------ stage: terrain (Landscape Engine V2)
def stage_terrain(cfg):
    P = cfg["prof"]["landscape"]
    LY = {l["id"]: l for l in P["layers_in_order"]}
    G = LY["L2_road_grading"]
    crop = crop_of(cfg)
    nx, ny = raster_grid(crop)
    shape = (ny, nx)
    step = int(round(crop["spacing"] / RES))
    wd = cfg["wd"]
    # ---- L0 regional DEM (bicubic from the 4 m corridor heightmap)
    tm = json.loads((CORR / "terrain/terrain_manifest.json").read_text(encoding="utf-8-sig"))
    VX, VY = tm["vertices_x"], tm["vertices_y"]
    HM = np.frombuffer((CORR / "terrain" / tm["files"]["heightmap_r16"]).read_bytes(), dtype="<u2").reshape(VY, VX)
    BX0, BY1 = tm["bounds_local_m"]["x_min"], tm["bounds_local_m"]["y_max"]
    jj, ii = np.mgrid[0:ny, 0:nx]
    X = crop["x0"] + ii * RES; Y = crop["y1"] - jj * RES
    dem = (ndi.map_coordinates(HM.astype(np.float64), [(BY1 - Y) / 4.0, (X - BX0) / 4.0], order=3, mode="nearest") - 32768.0) / 64.0
    dem_raw = dem
    lp = LY.get("L0b_dsm_relief_filter")
    if lp and lp.get("enabled"):
        dem = ndi.gaussian_filter(dem, lp["sigma_m"] / RES, mode="nearest")
    # ---- paved surfaces (V4 + kept legacy), V4 median, legacy decks
    t_v4p = v4_triangles(cfg, V4_PAVED)
    t_v4m = v4_triangles(cfg, V4_MEDIAN)
    t_lgp = legacy_tris(cfg, LEGACY_PAVED)
    t_deck = legacy_tris(cfg, LEGACY_DECK)
    S_v4 = raster_tris(t_v4p + t_v4m, crop, shape)
    S_lg = raster_tris(t_lgp, crop, shape)
    S = np.minimum(S_v4, S_lg)
    deck = raster_tris(t_deck, crop, shape) if (G.get("respect_bridge_decks") and t_deck) else np.full(shape, np.inf)
    paved = np.isfinite(S)
    v4_paved = np.isfinite(raster_tris(t_v4p, crop, shape))
    v4_median = np.isfinite(raster_tris(t_v4m, crop, shape)) & ~v4_paved
    lg_paved = np.isfinite(S_lg) & ~np.isfinite(S_v4)
    # distance to paving + height of the nearest paved pixel
    dist_px, (nj, ni) = ndi.distance_transform_edt(~paved, return_indices=True)
    d_paved = dist_px * RES
    z_edge = np.where(paved, S, S[nj, ni])
    # ---- L1 micro relief (faded near paving)
    L1 = LY["L1_micro_relief"]
    mr = (value_noise(shape, RES, L1["wavelength_m"], L1["seed"], L1["octaves"], crop["x0"], crop["y1"]) - 0.5) * 2 * L1["amplitude_m"]
    f0, f1 = L1["fade_from_paved_m"]
    fade = np.clip((d_paved - f0) / (f1 - f0), 0, 1)
    z = dem + mr * fade
    # ---- L2 road grading
    clr = G["clearance_below_paved_m"]; verge = G["verge_width_m"]; fall = G["verge_fall_pct"] / 100.0
    zt = z_edge - clr - fall * np.minimum(d_paved, verge)
    F = G["falloff"]
    L = np.clip(np.abs(zt - z) * F["embankment_h_per_v"], F["min_m"], F["max_m"])
    u = np.clip((d_paved - verge) / L, 0, 1)
    w = 1 - u * u * (3 - 2 * u)
    z = np.where(d_paved <= verge, zt, z + (zt - z) * w)
    # hard guarantee: every vertex within the clearance band of any paved pixel stays below the lowest paved surface nearby
    R = int(math.ceil(G["clearance_band_m"] / RES))
    yy, xx = np.mgrid[-R:R + 1, -R:R + 1]
    disk = (xx * xx + yy * yy) <= R * R
    Smin = ndi.minimum_filter(np.where(paved, S, np.inf), footprint=disk, mode="nearest")
    near = np.isfinite(Smin)
    z = np.where(near, np.minimum(z, Smin - clr), z)
    z = np.where(paved, np.minimum(z, S - G["bury_below_paved_m"]), z)
    # bridge decks: terrain may stay natural but must clear the deck
    if np.isfinite(deck).any():
        z = np.where(np.isfinite(deck), np.minimum(z, deck - G["bridge_clearance_m"]), z)
    # ---- L5 water
    water = np.zeros(shape, bool)
    if LY.get("L5_water", {}).get("enabled"):
        wp = [p["ring"] for p in osm_polygons([("natural", "water")])]
        water = rasterize_polys(wp, crop, shape) & ~paved & (d_paved > 3)
        z = np.where(water, z - LY["L5_water"]["depth_m"], z)
    # ---- L4/L6 polygon overrides (none in v1; mechanism: {"ring": [...], "set_z_m" | "offset_m"})
    for lid in ("L4_construction_overrides", "L6_manual_corrections"):
        for it in LY.get(lid, {}).get("items", []):
            m = rasterize_polys([it["ring"]], crop, shape) & ~paved
            z = np.where(m, it["set_z_m"] if "set_z_m" in it else z + it.get("offset_m", 0.0), z)
    # ---- landscape vertices
    zl = z[::step, ::step][:crop["vy"], :crop["vx"]]
    assert zl.shape == (crop["vy"], crop["vx"]), (zl.shape, crop)
    hm = np.clip(np.round(zl * 64.0 + 32768.0), 0, 65535).astype("<u2")
    tdir = wd / "terrain"
    tdir.mkdir(parents=True, exist_ok=True)
    (tdir / "heightmap_u16.r16").write_bytes(hm.tobytes())
    # ---- weightmaps
    wl = weights(cfg, crop, shape, step, dict(paved=paved, v4_paved=v4_paved, v4_median=v4_median, lg_paved=lg_paved, d_paved=d_paved,
                                               water=water, z=z))
    wfiles = {}
    for name, arr in wl.items():
        fn = "weightmap_%s.r8" % name
        (tdir / fn).write_bytes(arr.astype(np.uint8).tobytes()); wfiles[name] = {"file": fn}
    # ---- analysis rasters for the vegetation / validation stages
    np.savez_compressed(wd / "terrain/analysis_rasters.npz", z_ground=z.astype(np.float32), S=np.where(paved, S, np.nan).astype(np.float32),
                        paved=paved, v4_paved=v4_paved, v4_median=v4_median, lg_paved=lg_paved, d_paved=d_paved.astype(np.float32), water=water,
                        dem=dem.astype(np.float32), dem_raw=dem_raw.astype(np.float32))
    org_cm = [crop["x0"] * 100.0, -crop["y1"] * 100.0, tm["landscape"]["actor_origin_unreal_cm"][2]]
    man = {"schema": "tricity-terrain-manifest-v1", "region": "m37_%s" % cfg["name"], "generator": "m37_world.py stage_terrain (Landscape Engine V2)",
           "profile": {"id": P["id"], "version": P["version"], "sha": sha_json(P)},
           "bounds_local_m": {"x_min": crop["x0"], "x_max": crop["x1"], "y_min": crop["y0"], "y_max": crop["y1"]},
           "landscape": {"actor_origin_unreal_cm": org_cm, "component_size_quads": crop["quads_per_comp"],
                         "components_x": crop["comps_x"], "components_y": crop["comps_y"],
                         "scale_cm": [crop["spacing"] * 100.0, crop["spacing"] * 100.0, P["grid"]["z_scale_cm"]],
                         "sections_per_component": P["grid"]["sections_per_component"], "subsection_size_quads": P["grid"]["component_quads"],
                         "vertices_x": crop["vx"], "vertices_y": crop["vy"], "collision_mip_level": 0},
           "origin_elev_m": tm["origin_elev_m"], "spacing_m": crop["spacing"], "vertices_x": crop["vx"], "vertices_y": crop["vy"],
           "z_scale": P["grid"]["z_scale_cm"], "files": {"heightmap_r16": "heightmap_u16.r16", "weightmaps": wfiles},
           "layers_applied": [l["id"] for l in P["layers_in_order"] if l.get("enabled", True) and (l["kind"] != "polygons" or l.get("items"))]}
    zd = zl - dem[::step, ::step][:crop["vy"], :crop["vx"]]
    man["stats"] = {"vertices": int(zl.size), "changed_by_grading_gt_1cm": int((np.abs(zd) > 0.01).sum()), "max_cut_m": round(float(-zd.min()), 3),
                    "max_fill_m": round(float(zd.max()), 3), "paved_fraction": round(float(paved.mean()), 4),
                    "dem_range_m": [round(float(dem.min()), 2), round(float(dem.max()), 2)],
                    "dsm_filter_change_m": {"max_abs": round(float(np.abs(dem - dem_raw).max()), 3), "p95_abs": round(float(np.percentile(np.abs(dem - dem_raw), 95)), 3)},
                    "micro_relief_amplitude_m": LY["L1_micro_relief"]["amplitude_m"]}
    man["outputs_sha"] = {f: sha_file(tdir / f) for f in ["heightmap_u16.r16"] + [v["file"] for v in wfiles.values()]}
    (tdir / "terrain_manifest.json").write_text(json.dumps(man, indent=1), encoding="utf-8")
    print("terrain:", json.dumps(man["stats"]), "verts", crop["vx"], "x", crop["vy"])
    return man


def weights(cfg, crop, shape, step, M):
    P = cfg["prof"]["landscape"]
    W = P["weight_rules"]
    names = [l["name"] for l in P["material_layers"]]
    acc = {n: np.zeros(shape) for n in names}

    def add(mask_w, mix):
        for k, v in mix.items():
            acc[k] += mask_w * v
    paved, d = M["paved"], M["d_paved"]
    parks = rasterize_polys([p["ring"] for p in osm_polygons([("leisure", "park"), ("leisure", "garden"), ("landuse", "grass")])], crop, shape)
    blds = json.loads((cfg["wd"] / "context/buildings.json").read_text(encoding="utf-8"))
    bmask = rasterize_polys([b["footprint"] for b in blds], crop, shape)
    d_b = ndi.distance_transform_edt(~bmask) * RES if bmask.any() else np.full(shape, 1e9)
    v0, v1 = W["verge_m"]
    in_verge = (~paved) & (d > v0) & (d <= v1)
    open_ = (~paved) & ~in_verge
    add(paved.astype(float), W["under_paved"])
    add((in_verge & ~parks).astype(float), W["verge_mix"])
    add(((in_verge | open_) & parks).astype(float), W["park_mix"])
    add((open_ & ~parks).astype(float), W["open_ground_mix"])
    # patch noise: coherent green/dry and bare-soil patches, drier with distance from the maintained road edge, seasonal dryness
    pn = W["patch_noise"]
    n1 = value_noise(shape, RES, pn["wavelength_m"], W["seed"], pn["octaves"], crop["x0"], crop["y1"])
    n2 = value_noise(shape, RES, pn["wavelength_m"] * 0.6, W["seed"] + 1, 2, crop["x0"], crop["y1"])
    fb0, fb1 = pn["dry_bias_far_m"]
    far = np.clip((d - fb0) / (fb1 - fb0), 0, 1)
    dry = np.clip(W["season"]["dryness"] + (n1 - 0.5) * pn["contrast"] + 0.25 * far, 0, 1)
    move = acc["GrassGreen"] * dry * 0.8
    acc["GrassGreen"] -= move; acc["GrassDry"] += move
    soilp = np.clip((n2 - 0.62) * 5, 0, 1) * (~paved) * (1 - in_verge * 0.7)
    for k in ("GrassGreen", "GrassDry"):
        mv = acc[k] * soilp * 0.7; acc[k] -= mv; acc["Soil"] += mv
    # roadside dust next to every paved edge
    r0, r1 = W["roadside_dust_band_m"]
    dust = np.clip(1 - (d - r0) / (r1 - r0), 0, 1) * (~paved) * 0.65
    for k in list(acc):
        acc[k] *= (1 - dust)
    acc["RoadsideDust"] += dust
    # gravel shoulder along kept legacy roads (their v3 edges have no footpath)
    if M["lg_paved"].any():
        dl = ndi.distance_transform_edt(~M["lg_paved"]) * RES
        gv = np.clip(1 - dl / W["legacy_shoulder_gravel_m"], 0, 1) * (~paved) * 0.5
        for k in list(acc):
            acc[k] *= (1 - gv)
        acc["Gravel"] += gv
    # building aprons
    ap = np.clip(1 - d_b / W["building_apron_m"], 0, 1) * (~paved)
    for k in list(acc):
        acc[k] *= (1 - ap)
    add(ap, W["building_apron_mix"])
    # slope rock
    gy, gx = np.gradient(M["z"], RES)
    slope = np.degrees(np.arctan(np.hypot(gx, gy)))
    s0, s1 = W["slope_rock_deg"]
    rk = np.clip((slope - s0) / (s1 - s0), 0, 1) * (~paved)
    for k in list(acc):
        acc[k] *= (1 - rk)
    acc["Rock"] += rk
    # sample at landscape vertices + normalise to 255
    st = np.stack([acc[n][::step, ::step][:crop["vy"], :crop["vx"]] for n in names], 0)
    st = np.maximum(st, 0)
    tot = st.sum(0); tot[tot <= 0] = 1
    q = np.floor(st / tot * 255.0)
    rem = (255 - q.sum(0)).astype(int)
    am = st.argmax(0)
    for k in range(len(names)):
        q[k] += np.where(am == k, rem, 0)
    return {n: q[k] for k, n in enumerate(names)}


if __name__ == "__main__":
    cfg = load_cfg(sys.argv[1])
    what = sys.argv[2] if len(sys.argv) > 2 else "all"
    if what in ("context", "all"):
        stage_context(cfg)
    if what in ("terrain", "all"):
        stage_terrain(cfg)
