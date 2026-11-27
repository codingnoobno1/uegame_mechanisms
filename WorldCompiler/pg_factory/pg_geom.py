"""Pure-Python mesh accumulator for the Tricity PG Factory (no Unreal import; Python 3.9+).

Geometry is built in METRES in building-local space (x = across the frontage, y = depth from the road,
z = up) and handed to Unreal as one vertex/triangle buffer per material slot. Every face gets its own
vertices (flat normals); UVs are world-scale box projection, 1 UV = 1 m, so tiling PBR materials can be
assigned later without touching geometry.

Winding: Unreal (left-handed) treats a triangle as front-facing when cross(b-a, c-a) points AGAINST the
outward normal (verified on the Roads V2 meshes, build_ue_world.py). quad() fixes winding automatically
from the outward normal, so callers never think about it.
"""
import math

V3 = tuple


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def norm(a):
    l = math.sqrt(dot(a, a))
    return (a[0] / l, a[1] / l, a[2] / l) if l > 1e-12 else (0.0, 0.0, 1.0)


def rot_yaw(p, yaw_deg):
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    return (p[0] * c - p[1] * s, p[0] * s + p[1] * c, p[2])


class Geo:
    """Triangle soup grouped by material name."""

    def __init__(self):
        self.parts = {}      # mat -> [verts, normals, tris]

    # ------------------------------------------------------------------ primitives
    def _p(self, mat):
        if mat not in self.parts:
            self.parts[mat] = [[], [], []]
        return self.parts[mat]

    def quad(self, mat, a, b, c, d, n):
        V, N, T = self._p(mat)
        i = len(V)
        V.extend((a, b, c, d))
        N.extend((n, n, n, n))
        if dot(cross(sub(b, a), sub(c, a)), n) < 0:
            T.append((i, i + 1, i + 2)); T.append((i, i + 2, i + 3))
        else:
            T.append((i, i + 2, i + 1)); T.append((i, i + 3, i + 2))

    def tri(self, mat, a, b, c, n):
        V, N, T = self._p(mat)
        i = len(V)
        V.extend((a, b, c))
        N.extend((n, n, n))
        T.append((i, i + 1, i + 2) if dot(cross(sub(b, a), sub(c, a)), n) < 0 else (i, i + 2, i + 1))

    def hexa(self, mat, P, skip=()):
        """8 corners: 0..3 bottom ring, 4..7 top ring (same order). skip: face names to omit."""
        ctr = mul((sum(p[0] for p in P), sum(p[1] for p in P), sum(p[2] for p in P)), 1 / 8.0)
        faces = {"bottom": (0, 1, 2, 3), "top": (4, 5, 6, 7), "s0": (0, 1, 5, 4), "s1": (1, 2, 6, 5),
                 "s2": (2, 3, 7, 6), "s3": (3, 0, 4, 7)}
        for name, (a, b, c, d) in faces.items():
            if name in skip:
                continue
            fc = mul(add(add(P[a], P[b]), add(P[c], P[d])), 0.25)
            n = norm(cross(sub(P[b], P[a]), sub(P[d], P[a])))
            if dot(n, sub(fc, ctr)) < 0:
                n = mul(n, -1)
            self.quad(mat, P[a], P[b], P[c], P[d], n)

    def box(self, mat, x0, y0, z0, x1, y1, z1, skip=()):
        if x1 < x0: x0, x1 = x1, x0
        if y1 < y0: y0, y1 = y1, y0
        if z1 < z0: z0, z1 = z1, z0
        if x1 - x0 < 1e-6 or y1 - y0 < 1e-6 or z1 - z0 < 1e-6:
            return
        P = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
             (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        self.hexa(mat, P, skip)

    def beam(self, mat, p0, p1, w, h, up=(0.0, 0.0, 1.0)):
        """Rectangular bar from p0 to p1 (any direction), w across, h along 'up'."""
        d = norm(sub(p1, p0))
        if abs(dot(d, norm(up))) > 0.98:
            up = (1.0, 0.0, 0.0)
        side = norm(cross(d, up))
        upv = norm(cross(side, d))
        sw, sh = mul(side, w / 2), mul(upv, h / 2)
        def c(p, a, b): return add(add(p, mul(sw, a)), mul(sh, b))
        P = [c(p0, -1, -1), c(p0, 1, -1), c(p0, 1, 1), c(p0, -1, 1),
             c(p1, -1, -1), c(p1, 1, -1), c(p1, 1, 1), c(p1, -1, 1)]
        self.hexa(mat, P)

    def cyl(self, mat, base, r, h, n=12, axis=(0.0, 0.0, 1.0), caps=True, r_top=None, start_cap=True):
        """Cylinder / truncated cone: base centre, axis direction, height h. Smooth sides, flat caps."""
        a = norm(axis)
        ref = (1.0, 0.0, 0.0) if abs(a[0]) < 0.9 else (0.0, 1.0, 0.0)
        u = norm(cross(a, ref)); v = cross(a, u)
        rt = r if r_top is None else r_top
        top = add(base, mul(a, h))
        ring = [(math.cos(2 * math.pi * i / n), math.sin(2 * math.pi * i / n)) for i in range(n)]
        V, N, T = self._p(mat)
        for i in range(n):
            c0, s0 = ring[i]; c1, s1 = ring[(i + 1) % n]
            d0 = add(mul(u, c0), mul(v, s0)); d1 = add(mul(u, c1), mul(v, s1))
            p00, p01 = add(base, mul(d0, r)), add(base, mul(d1, r))
            p10, p11 = add(top, mul(d0, rt)), add(top, mul(d1, rt))
            k = len(V)
            V.extend((p00, p01, p11, p10))
            N.extend((d0, d1, d1, d0))
            fn = norm(add(d0, d1))
            if dot(cross(sub(p01, p00), sub(p11, p00)), fn) < 0:
                T.append((k, k + 1, k + 2)); T.append((k, k + 2, k + 3))
            else:
                T.append((k, k + 2, k + 1)); T.append((k, k + 3, k + 2))
        if caps:
            for centre, rr, nn, on in ((base, r, mul(a, -1), start_cap), (top, rt, a, True)):
                if not on or rr <= 0:
                    continue
                pts = [add(centre, mul(add(mul(u, c), mul(v, s)), rr)) for c, s in ring]
                for i in range(n):
                    self.tri(mat, centre, pts[i], pts[(i + 1) % n], nn)

    def disc_ring(self, mat, centre, r_in, r_out, axis=(0, 0, 1), n=16):
        a = norm(axis)
        ref = (1.0, 0.0, 0.0) if abs(a[0]) < 0.9 else (0.0, 1.0, 0.0)
        u = norm(cross(a, ref)); v = cross(a, u)
        for i in range(n):
            t0, t1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
            d0 = add(mul(u, math.cos(t0)), mul(v, math.sin(t0)))
            d1 = add(mul(u, math.cos(t1)), mul(v, math.sin(t1)))
            self.quad(mat, add(centre, mul(d0, r_in)), add(centre, mul(d0, r_out)),
                      add(centre, mul(d1, r_out)), add(centre, mul(d1, r_in)), a)

    # ------------------------------------------------------------------ composition
    def add_geo(self, other, x=0.0, y=0.0, z=0.0, yaw=0.0, scale=1.0, remap=None):
        for mat, (V, N, T) in other.parts.items():
            m = (remap or {}).get(mat, mat)
            dv, dn, dt = self._p(m)
            k = len(dv)
            for p in V:
                q = rot_yaw((p[0] * scale, p[1] * scale, p[2] * scale), yaw)
                dv.append((q[0] + x, q[1] + y, q[2] + z))
            for n in N:
                dn.append(rot_yaw(n, yaw))
            for t in T:
                dt.append((t[0] + k, t[1] + k, t[2] + k))

    def tris(self):
        return sum(len(T) for _, _, T in self.parts.values())

    def bounds(self):
        xs, ys, zs = [], [], []
        for V, _, _ in self.parts.values():
            for p in V:
                xs.append(p[0]); ys.append(p[1]); zs.append(p[2])
        if not xs:
            return ((0, 0, 0), (0, 0, 0))
        return ((min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs)))

    def materials(self):
        return [m for m, (V, _, T) in self.parts.items() if T]

    def buffers(self, mat, scale=100.0):
        """Vertices (cm), normals, UV0 (world box projection, 1 UV per metre), triangles."""
        V, N, T = self.parts[mat]
        uv = []
        for p, n in zip(V, N):
            ax, ay, az = abs(n[0]), abs(n[1]), abs(n[2])
            if az >= ax and az >= ay:
                uv.append((p[0], p[1] if n[2] < 0 else -p[1]))
            elif ax >= ay:
                uv.append((p[1] if n[0] > 0 else -p[1], -p[2]))
            else:
                uv.append((-p[0] if n[1] > 0 else p[0], -p[2]))
        return [mul(p, scale) for p in V], list(N), uv, list(T)
