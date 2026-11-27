"""Sweep a (possibly chainage-varying) Section along a RoadLine -> meshes, markings, median, lanes.

World position of lateral t at local chainage s on a carriageway:
    P(s, t) = C(s) + R(s) * (t - centre_offset(s)),   Z = Zref(s) + dz(s, t) - dz(s, centre_offset)
R = horizontal unit vector from the median side to the outer edge = LEFT normal of the travel direction
(left-hand traffic: median on the right of travel). Polylines are always given in travel direction.
UV0: u = global chainage / tile, v = lateral t / tile (flat) or -dz / tile (vertical faces): continuous across chunks,
     independent of world orientation (fixes road_solver_v3's world-aligned UVs).
UV1 (asphalt): (global chainage m, t m) for lane-relative tyre-wear / edge-dust masks.
"""
import math
from typing import Callable, Dict, List, Sequence, Tuple

from .frames import RoadLine
from .section import Section

Vec = Tuple[float, float, float]
EXPECTED_FACE = {"median_kerb_face": 1.0, "outer_kerb_face": -1.0, "footpath_edge": 1.0}


class MeshBuf:
    def __init__(self):
        self.v: List[Vec] = []
        self.n: List[Vec] = []
        self.uv: List[Tuple[float, float]] = []
        self.uv1: List[Tuple[float, float]] = []
        self.t: List[Tuple[int, int, int]] = []

    def add_grid(self, rows, uvs, uv1s=None):
        base = len(self.v)
        ni, nj = len(rows), len(rows[0])
        for i in range(ni):
            for j in range(nj):
                self.v.append(rows[i][j]); self.uv.append(uvs[i][j])
                self.uv1.append(uv1s[i][j] if uv1s else (0.0, 0.0)); self.n.append((0.0, 0.0, 1.0))
        for i in range(ni - 1):
            for j in range(nj - 1):
                a = base + i * nj + j
                b, c = a + 1, a + nj
                d = c + 1
                self.t += [(a, c, b), (b, c, d)]

    def recompute_normals(self):
        acc = [[0.0, 0.0, 0.0] for _ in self.v]
        for (a, b, c) in self.t:
            A, B, C = self.v[a], self.v[b], self.v[c]
            ux, uy, uz = B[0] - A[0], B[1] - A[1], B[2] - A[2]
            vx, vy, vz = C[0] - A[0], C[1] - A[1], C[2] - A[2]
            nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
            for k in (a, b, c):
                acc[k][0] += nx; acc[k][1] += ny; acc[k][2] += nz
        self.n = []
        for x, y, z in acc:
            L = math.sqrt(x * x + y * y + z * z) or 1.0
            self.n.append((x / L, y / L, z / L))

    def orient(self, want):
        self.recompute_normals()
        if not self.n:
            return
        k = len(self.n)
        m = (sum(n[0] for n in self.n) / k, sum(n[1] for n in self.n) / k, sum(n[2] for n in self.n) / k)
        if m[0] * want[0] + m[1] * want[1] + m[2] * want[2] < 0:
            self.t = [(a, c, b) for (a, b, c) in self.t]
            self.recompute_normals()

    def merge(self, src: "MeshBuf"):
        base = len(self.v)
        self.v += src.v; self.n += src.n; self.uv += src.uv; self.uv1 += src.uv1
        self.t += [(a + base, b + base, c + base) for (a, b, c) in src.t]

    def to_json(self, prec=4):
        r = lambda q: [round(x, prec) for x in q]
        return {"v": [r(p) for p in self.v], "n": [r(p) for p in self.n], "uv": [r(p) for p in self.uv], "uv1": [r(p) for p in self.uv1], "t": self.t}


def _strip_dz(strip_pts, t):
    for (ta, za), (tb, zb) in zip(strip_pts, strip_pts[1:]):
        if min(ta, tb) - 1e-9 <= t <= max(ta, tb) + 1e-9:
            f = 0.0 if tb == ta else (t - ta) / (tb - ta)
            return za + (zb - za) * f
    return None


class Carriageway:
    def __init__(self, cw_id: str, line: RoadLine, section_at: Callable[[float], Section], lanes_meta=None):
        self.id = cw_id
        self.line = line
        self.section_at = section_at              # local chainage -> Section (same strip layout everywhere)
        self.meta = lanes_meta or {}

    def frame(self, s):
        p, tg, n, z = self.line.frame(s)
        return p, tg, (-tg[1], tg[0]), z            # R = left normal of travel

    def dz(self, s, t):
        sec = self.section_at(s)
        for st in sec.strips:
            if st.uv == "flat":
                v = _strip_dz(st.pts, t)
                if v is not None:
                    return v
        raise ValueError("t=%.3f outside paved section" % t)

    def point(self, s, t, dz):
        sec = self.section_at(s)
        p, tg, R, z = self.frame(s)
        off = t - sec.centre_offset
        return (p[0] + R[0] * off, p[1] + R[1] * off, z + dz - self.dz(s, sec.centre_offset))

    def gs(self, s):
        return self.line.s0 + s


def sweep_carriageway(cw: Carriageway, stations: Sequence[float]) -> Dict[str, MeshBuf]:
    """one MeshBuf per material for the given local stations (one chunk) + '__collision__'."""
    out: Dict[str, MeshBuf] = {}
    coll = MeshBuf()
    _, _, Rmid, _ = cw.frame(stations[len(stations) // 2])
    nstrips = len(cw.section_at(stations[0]).strips)
    for k in range(nstrips):
        rows, uvs, uv1s = [], [], []
        st0 = None
        for s in stations:
            st = cw.section_at(s).strips[k]
            st0 = st0 or st
            row, uvr, uv1r = [], [], []
            for (t, dz) in st.pts:
                row.append(cw.point(s, t, dz))
                uvr.append((cw.gs(s) / st.tile_m, (t if st.uv == "flat" else -dz) / st.tile_m))
                uv1r.append((cw.gs(s), t))
            rows.append(row); uvs.append(uvr); uv1s.append(uv1r)
        tmp = MeshBuf()
        tmp.add_grid(rows, uvs, uv1s if st0.material == "asphalt" else None)
        if st0.uv == "flat":
            tmp.orient((0.0, 0.0, 1.0))
        else:
            sg = EXPECTED_FACE.get(st0.band, 1.0)
            tmp.orient((Rmid[0] * sg, Rmid[1] * sg, 0.0))
        out.setdefault(st0.material, MeshBuf()).merge(tmp)
        if st0.collision:
            coll.merge(tmp)
    out["__collision__"] = coll
    return out


def median_fill(cwa: Carriageway, cwb: Carriageway, stations_a: Sequence[float]):
    """planted median between the median-kerb back lines of two opposite carriageways: A's vertices at A's stations,
    B's side = closest point on B's dense kerb-back polyline (no cracks)."""
    def back(cw, s):
        sec = cw.section_at(s)
        return cw.point(s, sec.median_back_t, sec.median_top_dz)
    sb = [k * 0.5 for k in range(int(cwb.line.length / 0.5) + 1)] + [cwb.line.length]
    bline = [back(cwb, s) for s in sb]
    rows, uvs, widths = [], [], []
    for s in stations_a:
        A = back(cwa, s)
        best, bd = None, 1e18
        for P, Q in zip(bline, bline[1:]):
            dx, dy = Q[0] - P[0], Q[1] - P[1]
            L2 = dx * dx + dy * dy or 1e-12
            f = max(0.0, min(1.0, ((A[0] - P[0]) * dx + (A[1] - P[1]) * dy) / L2))
            X = (P[0] + dx * f, P[1] + dy * f, P[2] + (Q[2] - P[2]) * f)
            d = (X[0] - A[0]) ** 2 + (X[1] - A[1]) ** 2
            if d < bd:
                bd, best = d, X
        w = math.sqrt(bd)
        widths.append(w)
        rows.append([A, best]); uvs.append([(cwa.gs(s) / 2.0, 0.0), (cwa.gs(s) / 2.0, w / 2.0)])
    m = MeshBuf()
    m.add_grid(rows, uvs)
    m.orient((0.0, 0.0, 1.0))
    centre = [((r[0][0] + r[1][0]) / 2, (r[0][1] + r[1][1]) / 2, (r[0][2] + r[1][2]) / 2) for r in rows]
    return m, centre, widths


def dash_intervals(g_lo: float, g_hi: float, dash, gap, phase0: float = 0.0):
    """global-chainage dash intervals inside [g_lo, g_hi], pattern anchored at phase0 -> phase continuous across chunks."""
    if dash is None:
        return [(g_lo, g_hi)] if g_hi - g_lo > 1e-6 else []
    period = dash + gap
    k = math.floor((g_lo - phase0) / period)
    out = []
    while True:
        a = phase0 + k * period
        if a >= g_hi:
            break
        lo, hi = max(a, g_lo), min(a + dash, g_hi)
        if hi - lo > 1e-6:
            out.append((lo, hi))
        k += 1
    return out


def marking_ribbons(cw: Carriageway, t_of_s: Callable[[float], float], width: float, intervals, surface_stations, offset, mb: MeshBuf):
    """ribbons on the pavement following curvature, Z and cross-slope; vertices at the exact interval ends + every surface
    station inside, so each dash lies on the same chords as the surface (<= chord tolerance) + `offset` above it."""
    for (g0, g1) in intervals:
        if g1 - g0 < 1e-3:
            continue
        s0, s1 = g0 - cw.line.s0, g1 - cw.line.s0
        st = [s0] + [s for s in surface_stations if s0 + 1e-4 < s < s1 - 1e-4] + [s1]
        rows, uvs = [], []
        for s in st:
            tc = t_of_s(s)
            row, uvr = [], []
            for tt in (tc - width / 2, tc + width / 2):
                row.append(cw.point(s, tt, cw.dz(s, tt) + offset))
                uvr.append((cw.gs(s), (tt - tc) / width + 0.5))
            rows.append(row); uvs.append(uvr)
        tmp = MeshBuf()
        tmp.add_grid(rows, uvs)
        tmp.orient((0.0, 0.0, 1.0))
        mb.merge(tmp)
