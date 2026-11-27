"""Tricity parametric architecture kit (Phase 3A). Pure Python (runs offline and inside Unreal editor Python).

Builds one building from its prepared spec record (pilot_prepared.json / construction_prepared.json):
exact corrected footprint = envelope; wall loop = footprint inset on facade edges (projections stay inside the
footprint); party / blind stretches get no openings. Geometry in metres; callers emit Unreal cm through pg_geom.

Modules: structural walls + floor plates, configurable bays, doors / windows / ventilators, stair cores (real
flights), balconies (open rail / solid parapet / recessed), parapets, mumty, water tanks, solar heaters, AC units,
shopfronts (rolling shutters + signage band), boundary walls + gates, generic interiors (partitions, slabs, stairs),
construction stages 3-9, context massing. LOD 0..3 per building from the same parameters (silhouette preserved).

Coordinates: spec local ENU (x east, y north, relative to the centroid). Unreal local = (x, -y, z).
"""
import math

try:
    import pg_geom
except ImportError:  # pragma: no cover
    import sys, os
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pg_factory"))
    import pg_geom

PLINTH, PLINTH_SHOP, FTF, FTF_SHOP, SLAB = 0.45, 0.15, 3.1, 3.6, 0.15
WALL_T, PART_T, PARAPET = 0.23, 0.115, 1.0
COMMERCIAL = ("shop_kiosk", "commercial_sco", "mixed_use")
PALETTES = {  # family -> 3 plaster variants (linear rgb); neighbourhood-coherent, FICTIONAL. Shared by near MIs and far vertex colour.
    "warm_cream_plaster": [(0.78, 0.70, 0.55), (0.82, 0.74, 0.58), (0.74, 0.66, 0.52)],
    "off_white_with_terracotta_band": [(0.84, 0.82, 0.77), (0.80, 0.79, 0.74), (0.86, 0.84, 0.80)],
    "pale_grey_with_stone_cladding": [(0.62, 0.62, 0.60), (0.66, 0.66, 0.63), (0.58, 0.58, 0.57)],
    "sand_beige_exposed_brick_accent": [(0.72, 0.62, 0.47), (0.76, 0.66, 0.50), (0.69, 0.59, 0.45)],
    "white_with_dark_grey_frames": [(0.86, 0.86, 0.85), (0.83, 0.83, 0.82), (0.88, 0.88, 0.86)],
    "peach_plaster": [(0.86, 0.62, 0.48), (0.84, 0.66, 0.52), (0.88, 0.60, 0.46)],
    "light_yellow_lime": [(0.86, 0.80, 0.50), (0.84, 0.78, 0.54), (0.88, 0.83, 0.56)],
    "grey_stone_tile_cladding": [(0.50, 0.50, 0.49), (0.54, 0.53, 0.51), (0.47, 0.47, 0.46)],
}
MATERIALS = ["Plaster", "Accent", "Concrete", "Glass", "Frame", "Railing", "Tank", "Solar", "Shutter", "Signage",
             "Door", "Terrace", "Brick", "Interior", "Floor", "Stair", "Soil", "Formwork",
             "WallInner", "GlassClear"]   # wall ownership v2 (PG_Streaming_V3 doc 04): only buildings with wall_ownership == "v2" use them
REVEAL_SPLIT = 0.08   # frame/glass plane depth from the outer face: outer reveal = exterior paint, inner reveal = interior side


def U(p):
    return (p[0], -p[1], p[2])


def Un(n):
    return (n[0], -n[1], n[2])


def h32(*a):
    s = "|".join(map(str, a))
    v = 2166136261
    for ch in s:
        v = ((v ^ ord(ch)) * 16777619) & 0xFFFFFFFF
    return v


def pip(pt, poly):
    x, y = pt
    inside = False
    n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]
        x2, y2 = poly[(i + 1) % n]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1 + 1e-12) + x1:
            inside = not inside
    return inside


class Kit:
    """Thin wrapper: everything is given in local ENU metres and converted on emission."""

    def __init__(self):
        self.g = pg_geom.Geo()

    def hexa8(self, mat, P, skip=()):
        self.g.hexa(mat, [U(p) for p in P], skip)

    def obox(self, mat, A, u, n, s0, s1, t0, t1, z0, z1, skip=()):
        """Box in an edge frame: s along u from A, t along outward normal n, z up.
        face names: s0 = t0 side, s1 = s1 end, s2 = t1 side, s3 = s0 end, top, bottom."""
        if s1 - s0 < 1e-4 or abs(t1 - t0) < 1e-4 or z1 - z0 < 1e-4:
            return
        def P(s, t, z):
            return (A[0] + u[0] * s + n[0] * t, A[1] + u[1] * s + n[1] * t, z)
        self.hexa8(mat, [P(s0, t0, z0), P(s1, t0, z0), P(s1, t1, z0), P(s0, t1, z0),
                         P(s0, t0, z1), P(s1, t0, z1), P(s1, t1, z1), P(s0, t1, z1)], skip)

    def abox(self, mat, x0, y0, z0, x1, y1, z1):
        self.obox(mat, (x0, y0), (1.0, 0.0), (0.0, 1.0), 0.0, x1 - x0, 0.0, y1 - y0, z0, z1)

    def cyl(self, mat, base, r, hgt, n=12):
        self.g.cyl(mat, U(base), r, hgt, n=n)

    def cap(self, mat, tris, z, up=True, offset=(0.0, 0.0)):
        v, t = tris["v"], tris["t"]
        nrm = (0.0, 0.0, 1.0) if up else (0.0, 0.0, -1.0)
        for a, b, c in t:
            pa, pb, pc = [(v[k][0] + offset[0], v[k][1] + offset[1], z) for k in (a, b, c)]
            self.g.tri(mat, U(pa), U(pb), U(pc), Un(nrm))

    def quad(self, mat, a, b, c, d, n):
        self.g.quad(mat, U(a), U(b), U(c), U(d), Un(n))


def edge_frames(loop):
    """CCW loop (ENU) -> list of (A, B, L, u, n_out)."""
    out = []
    for k in range(len(loop)):
        A, B = loop[k], loop[(k + 1) % len(loop)]
        L = math.hypot(B[0] - A[0], B[1] - A[1])
        if L < 1e-6:
            out.append((A, B, 0.0, (1.0, 0.0), (0.0, -1.0)))
            continue
        u = ((B[0] - A[0]) / L, (B[1] - A[1]) / L)
        out.append((A, B, L, u, (u[1], -u[0])))
    return out


def local_loop(rec, key="wall_loop_enu"):
    c = rec["centroid_enu"]
    return [(p[0] - c[0], p[1] - c[1]) for p in rec[key]]


def overlaps(a0, a1, ivs):
    return any(a0 < b1 and b0 < a1 for b0, b1 in ivs)


class Building:
    def __init__(self, rec, palette=None):
        self.r = rec
        self.cat = rec["category"]
        self.loop = local_loop(rec)
        self.frames = edge_frames(self.loop)
        self.edges = rec.get("wall_edges") or [{"party": False, "front": False, "blind": [], "src": None}] * len(self.loop)
        self.floors = max(0, int(rec.get("floors") or 1))
        self.commercial = self.cat in COMMERCIAL
        self.plinth = PLINTH_SHOP if self.commercial else PLINTH
        self.ftf0 = FTF_SHOP if self.commercial else FTF
        self.H = self.plinth + self.ftf0 + max(0, self.floors - 1) * FTF if self.floors else self.plinth
        self.seed = rec.get("seed", 0)
        self.inset = rec.get("edge_inset_m") or []
        self.interior = rec.get("interior")
        self.enterable = rec.get("enterable", "exterior_only")
        fam = rec.get("palette_family") or "warm_cream_plaster"
        self.plaster_rgb = PALETTES.get(fam, PALETTES["warm_cream_plaster"])[int(rec.get("palette_variant") or 0) % 3]
        self.neutral = rec.get("detail") == "neutral_massing" or self.cat in ("unknown_neutral_shell", "unallocated_quarantined", "unallocated_suppressed")

    # ------------------------------------------------------------------ helpers
    def zf(self, f):
        return self.plinth + (0 if f == 0 else self.ftf0 + (f - 1) * FTF)

    def fh(self, f):
        return self.ftf0 if f == 0 else FTF

    def edge_inset(self, k):
        src = self.edges[k].get("src")
        if src is None or src >= len(self.inset):
            return 0.3 if not self.edges[k].get("party") else 0.0
        return self.inset[src]

    def openings(self, k, f, lod):
        """[(s0, s1, z0, z1, kind)] for wall edge k on floor f."""
        A, B, L, u, n = self.frames[k]
        e = self.edges[k]
        if self.neutral or e.get("party") or L < 1.6 or self.floors == 0:
            return []
        blind = e.get("blind") or []
        front = e.get("front")
        nb = max(1, int(L / 3.2 + 0.5))
        bw = L / nb
        z0 = self.zf(f)
        out = []
        door_bay = None
        du = None
        if front and f == 0 and not self.commercial:
            if self.interior and self.interior.get("front_door_u_m") is not None and self.interior.get("front_wall_index") == k:
                du = self.interior["front_door_u_m"]
            door_bay = min(nb - 1, max(0, int(du / bw))) if du is not None else nb // 2
        bal_bay = nb // 2 if (front and f >= 1 and self.r.get("balcony_front")) else None
        for b in range(nb):
            s_mid = (b + 0.5) * bw
            if self.cat == "utility" or self.cat == "park_pavilion_or_neutral":
                if front and f == 0 and b == nb // 2:
                    w = min(0.95, bw - 0.4)
                    if w > 0.6 and not overlaps(s_mid - w / 2, s_mid + w / 2, blind):
                        out.append((s_mid - w / 2, s_mid + w / 2, z0, z0 + 2.05, "door"))
                elif b % 2 == 1:
                    out.append((s_mid - 0.3, s_mid + 0.3, z0 + 1.7, z0 + 2.15, "vent"))
                continue
            if self.cat == "warehouse_industrial":
                if front and f == 0:
                    w = min(3.0, bw - 0.6)
                    out.append((s_mid - w / 2, s_mid + w / 2, z0, z0 + 3.0, "shutter"))
                else:
                    out.append((s_mid - 0.6, s_mid + 0.6, z0 + 2.2, z0 + 2.8, "vent"))
                continue
            if self.commercial and f == 0 and front:
                w = max(1.6, bw - 0.5)
                if w > L - 0.3:
                    w = L - 0.3
                out.append((s_mid - w / 2, s_mid + w / 2, z0, z0 + 2.8, "shutter"))
                continue
            if b == door_bay:
                w = 1.0
                c = s_mid
                if du is not None:   # door on the corridor centre (was: bay centre, which could open into a bedroom)
                    lo, hi = b * bw + w / 2 + 0.1, (b + 1) * bw - w / 2 - 0.1
                    c = min(max(du, lo), hi) if lo <= hi else s_mid
                out.append((c - w / 2, c + w / 2, z0, z0 + 2.15, "door"))
                continue
            if b == bal_bay:
                out.append((s_mid - 0.45, s_mid + 0.45, z0, z0 + 2.1, "balcony_door"))
                continue
            wmax = 1.5 if front else (1.2 if (h32(self.seed, k) % 2) else 1.0)
            w = min(wmax, bw - 0.8)
            if w < 0.6:
                out.append((s_mid - 0.3, s_mid + 0.3, z0 + 1.7, z0 + 2.15, "vent"))
                continue
            out.append((s_mid - w / 2, s_mid + w / 2, z0 + 0.9, z0 + 2.25, "window"))
        return [o for o in out if not overlaps(o[0], o[1], blind) and o[0] >= 0.15 and o[1] <= L - 0.15]

    # ------------------------------------------------------------------ main
    def build(self, lod=0):
        K = Kit()
        if self.neutral:
            self._massing(K, lod)
            return K.g
        if lod >= 2:
            import arch_far
            return arch_far.far_building(self, lod)      # baked facade atlas, 1 material slot
        inner_faces = self.enterable != "exterior_only" and lod == 0
        # wall ownership v2 (opt-in per building; every other building keeps byte-identical geometry): inner faces + inner reveals
        # in their own slot (never the exterior palette), jambs/sills/heads emitted (no open wall cavity), clear double-sided glass
        self._v2 = inner_faces and self.r.get("wall_ownership") == "v2"
        H = self.H
        # plinth
        for k, (A, B, L, u, n) in enumerate(self.frames):
            if L < 1e-3:
                continue
            K.obox("Concrete", A, u, n, 0.0, L, -WALL_T, 0.02, 0.0, self.plinth, skip=("s1", "s3"))
        # walls per floor with openings
        for k, (A, B, L, u, n) in enumerate(self.frames):
            if L < 1e-3:
                continue
            skip = ("s1", "s3") if inner_faces else ("s0", "s1", "s3")
            if lod >= 2:
                K.obox("Plaster", A, u, n, 0.0, L, -WALL_T, 0.0, self.plinth, H, skip=skip + ("bottom", "top"))
                for f in range(self.floors):
                    for (s0, s1, z0, z1, kind) in self.openings(k, f, lod):
                        mat = "Shutter" if kind == "shutter" else ("Door" if kind in ("door", "balcony_door") else "Glass")
                        K.obox(mat, A, u, n, s0, s1, 0.0, 0.015, z0, z1, skip=("s0",))
                continue
            for f in range(self.floors):
                z0, z1 = self.zf(f), self.zf(f) + self.fh(f)
                ops = sorted(self.openings(k, f, lod))
                if self._v2:
                    self._wall_v2(K, A, u, n, L, ops, z0, z1, lod, k, f)
                    continue
                s = 0.0
                for (o0, o1, oz0, oz1, kind) in ops:
                    K.obox("Plaster", A, u, n, s, o0, -WALL_T, 0.0, z0, z1, skip=skip + ("bottom", "top"))
                    K.obox("Plaster", A, u, n, o0, o1, -WALL_T, 0.0, z0, oz0, skip=skip + ("bottom", "s1", "s3"))
                    K.obox("Plaster", A, u, n, o0, o1, -WALL_T, 0.0, oz1, z1, skip=skip + ("top", "s1", "s3"))
                    self._opening(K, A, u, n, o0, o1, oz0, oz1, kind, lod, k, f)
                    s = o1
                K.obox("Plaster", A, u, n, s, L, -WALL_T, 0.0, z0, z1, skip=skip + ("bottom", "top"))
            # floor bands + top band (accent), only where the wall is inset (stays inside the footprint)
            if self.edge_inset(k) >= 0.25 and not self.edges[k].get("party"):
                for f in range(1, self.floors + 1):
                    zb = self.zf(f) if f < self.floors else H
                    K.obox("Accent", A, u, n, 0.0, L, 0.0, 0.04, zb - 0.12, zb + 0.04, skip=("s0", "s1", "s3"))
        # parapet + roof
        self._parapet(K, lod)
        self._roof(K, lod)
        self._balconies(K, lod)
        if lod <= 1:
            self._ac_units(K, lod)
        self._signage(K, lod)
        self._boundary_wall(K, lod)
        if lod == 0 and self.interior and self.interior.get("slabs"):
            # ground-floor slab belongs to the exterior (contract); partitions, upper slabs, stairs live in the interior level
            K.cap("Floor", self.interior["slabs"][0], self.zf(0), up=True)
        return K.g

    def build_interior(self):
        """Interior level geometry in the same building-local frame as the exterior (doc 11): partitions, upper slabs,
        stairs, shop counter. Empty for exterior-only buildings."""
        K = Kit()
        if self.interior and not self.neutral:
            self._interior(K, include_ground=False)
        return K.g

    # ------------------------------------------------------------------ wall ownership v2
    def _wall_v2(self, K, A, u, n, L, ops, z0, z1, lod, k, f):
        """One wall strip (one floor) with explicit face ownership:
        outer face = Plaster (exterior package), inner face = WallInner (shell primer; interior finishing lines it, doc 03),
        jambs / sill / head split at REVEAL_SPLIT into outer reveal (Plaster) and inner reveal (WallInner)."""
        out_only = ("s0", "s1", "s3")            # Plaster: outer face (s2) + allowed top/bottom
        in_only = ("s1", "s2", "s3", "top", "bottom")   # WallInner: inner face (s0) only

        def solid(s_a, s_b, za, zb, extra):
            if s_b - s_a < 1e-4 or zb - za < 1e-4:
                return
            K.obox("Plaster", A, u, n, s_a, s_b, -WALL_T, 0.0, za, zb, skip=out_only + extra)
            K.obox("WallInner", A, u, n, s_a, s_b, -WALL_T, 0.0, za, zb, skip=in_only)

        def P(s, t, z):
            return (A[0] + u[0] * s + n[0] * t, A[1] + u[1] * s + n[1] * t, z)

        def reveal_h(s_a, s_b, z, up):       # horizontal reveal (sill top: up, head underside: down)
            nz = (0.0, 0.0, 1.0 if up else -1.0)
            K.quad("WallInner", P(s_a, -WALL_T, z), P(s_b, -WALL_T, z), P(s_b, -REVEAL_SPLIT, z), P(s_a, -REVEAL_SPLIT, z), nz)
            K.quad("Plaster", P(s_a, -REVEAL_SPLIT, z), P(s_b, -REVEAL_SPLIT, z), P(s_b, 0.0, z), P(s_a, 0.0, z), nz)

        def reveal_v(s, za, zb, sign):       # vertical jamb at s, facing sign*u (into the opening)
            nv = (u[0] * sign, u[1] * sign, 0.0)
            K.quad("WallInner", P(s, -WALL_T, za), P(s, -REVEAL_SPLIT, za), P(s, -REVEAL_SPLIT, zb), P(s, -WALL_T, zb), nv)
            K.quad("Plaster", P(s, -REVEAL_SPLIT, za), P(s, 0.0, za), P(s, 0.0, zb), P(s, -REVEAL_SPLIT, zb), nv)

        s = 0.0
        for (o0, o1, oz0, oz1, kind) in ops:
            solid(s, o0, z0, z1, ("bottom", "top"))
            solid(o0, o1, z0, oz0, ("bottom",))          # below the opening; its top face is replaced by the split sill
            solid(o0, o1, oz1, z1, ("top",))             # above the opening; its bottom face is replaced by the split head
            if oz0 - z0 > 1e-3:
                reveal_h(o0, o1, oz0, True)
            reveal_h(o0, o1, oz1, False)
            reveal_v(o0, oz0, oz1, +1.0)
            reveal_v(o1, oz0, oz1, -1.0)
            self._opening(K, A, u, n, o0, o1, oz0, oz1, kind, lod, k, f)
            s = o1
        solid(s, L, z0, z1, ("bottom", "top"))

    # ------------------------------------------------------------------ openings
    def _opening(self, K, A, u, n, o0, o1, oz0, oz1, kind, lod, k, f):
        rec_d = 0.08
        v2 = getattr(self, "_v2", False)
        fs = () if v2 else ("s0",)                       # v2: frames closed on the room side too
        if kind in ("window", "vent"):
            if v2:   # clear glass, visible from both sides (real world seen through the window, doc 06)
                K.obox("GlassClear", A, u, n, o0, o1, -rec_d - 0.01, -rec_d, oz0, oz1, skip=("s1", "s3", "top", "bottom"))
            else:
                K.obox("Glass", A, u, n, o0, o1, -rec_d - 0.01, -rec_d, oz0, oz1, skip=("s0", "s1", "s3", "top", "bottom"))
            if lod == 0:
                fw = 0.05
                K.obox("Frame", A, u, n, o0, o1, -rec_d, -rec_d + 0.05, oz0, oz0 + fw, skip=fs)
                K.obox("Frame", A, u, n, o0, o1, -rec_d, -rec_d + 0.05, oz1 - fw, oz1, skip=fs)
                K.obox("Frame", A, u, n, o0, o0 + fw, -rec_d, -rec_d + 0.05, oz0, oz1, skip=fs)
                K.obox("Frame", A, u, n, o1 - fw, o1, -rec_d, -rec_d + 0.05, oz0, oz1, skip=fs)
                if kind == "window" and o1 - o0 > 0.9:
                    m = (o0 + o1) / 2
                    K.obox("Frame", A, u, n, m - 0.025, m + 0.025, -rec_d, -rec_d + 0.05, oz0, oz1, skip=fs)
                if kind == "window" and (f <= 1 or h32(self.seed, "grill") % 3 == 0):
                    s = o0 + 0.12
                    while s < o1 - 0.06:
                        K.obox("Railing", A, u, n, s - 0.008, s + 0.008, -0.03, -0.014, oz0, oz1, skip=("s0",))
                        s += 0.12
            elif lod == 1:
                K.obox("Frame", A, u, n, o0, o1, -rec_d, -rec_d + 0.04, oz0, oz0 + 0.05, skip=("s0",))
            # chajja (sunshade) inside the footprint
            depth = min(self.edge_inset(k), 0.45)
            if kind == "window" and depth >= 0.25:
                K.obox("Concrete", A, u, n, o0 - 0.15, o1 + 0.15, 0.0, depth, oz1 + 0.05, oz1 + 0.13)
        elif kind in ("door", "balcony_door"):
            open_leaf = self.enterable != "exterior_only" and (kind == "balcony_door" or f == 0)
            if open_leaf and lod == 0:
                K.obox("Door", A, u, n, o0, o0 + 0.045, -1.0, -0.1, oz0, oz1 - 0.02)
            else:
                K.obox("Door", A, u, n, o0, o1, -0.12, -0.08, oz0, oz1 - 0.02, skip=("s0",))
            if kind == "door":
                depth = min(self.edge_inset(k), 0.9)
                if depth >= 0.3 and lod <= 1:
                    steps = max(1, int(round(self.plinth / 0.15)))
                    for i in range(steps):
                        t1 = depth * (steps - i) / steps
                        K.obox("Concrete", A, u, n, o0 - 0.2, o1 + 0.2, 0.0, t1, 0.0, self.plinth - i * 0.15)
                if depth >= 0.25:
                    K.obox("Concrete", A, u, n, o0 - 0.3, o1 + 0.3, 0.0, min(depth, 0.6), oz1 + 0.05, oz1 + 0.15)
        elif kind == "shutter":
            open_shutter = self.enterable == "selectively_enterable_ground_floor"
            if open_shutter:
                K.obox("Shutter", A, u, n, o0, o1, -0.06, 0.02, oz1 - 0.35, oz1)          # rolled-up drum
            else:
                K.obox("Shutter", A, u, n, o0, o1, -0.06, -0.02, oz0, oz1, skip=("s0",))
                if lod == 0:
                    z = oz0 + 0.1
                    while z < oz1:
                        K.obox("Shutter", A, u, n, o0, o1, -0.02, -0.005, z, z + 0.02, skip=("s0",))
                        z += 0.1

    # ------------------------------------------------------------------ roof
    def _parapet(self, K, lod):
        H = self.H
        style = self.r.get("parapet") or "plain"
        for k, (A, B, L, u, n) in enumerate(self.frames):
            if L < 1e-3:
                continue
            if style == "steel_rail" and lod <= 1 and not self.edges[k].get("party"):
                K.obox("Plaster", A, u, n, 0.0, L, -0.15, 0.0, H, H + 0.45, skip=("s1", "s3", "bottom"))
                K.obox("Railing", A, u, n, 0.0, L, -0.1, -0.05, H + 0.95, H + 1.0, skip=("s1", "s3"))
                s = 0.0
                while s <= L:
                    K.obox("Railing", A, u, n, max(0, s - 0.02), min(L, s + 0.02), -0.1, -0.06, H + 0.45, H + 0.95)
                    s += 1.5
            elif style == "jaali_panel" and lod == 0 and not self.edges[k].get("party") and L > 2.0:
                K.obox("Plaster", A, u, n, 0.0, L, -0.15, 0.0, H, H + 0.3, skip=("s1", "s3", "bottom"))
                K.obox("Plaster", A, u, n, 0.0, L, -0.15, 0.0, H + 0.85, H + PARAPET, skip=("s1", "s3"))
                s = 0.0
                while s < L - 0.05:
                    K.obox("Accent", A, u, n, s, min(L, s + 0.1), -0.12, -0.03, H + 0.3, H + 0.85)
                    s += 0.25
            else:
                K.obox("Plaster", A, u, n, 0.0, L, -0.15, 0.0, H, H + PARAPET, skip=("s1", "s3", "bottom"))
            if lod <= 1:
                K.obox("Concrete", A, u, n, 0.0, L, -0.18, 0.03, H + PARAPET if style != "steel_rail" else H + 0.45,
                       (H + PARAPET if style != "steel_rail" else H + 0.45) + 0.05, skip=("s1", "s3", "bottom"))

    def _roof(self, K, lod):
        H = self.H
        roof = self.interior["slabs"][-1] if (self.interior and lod == 0 and self.interior.get("slabs")) else self.r["roof_tris"]
        K.cap("Terrace", roof, H, up=True)
        core = self.r.get("stair_core")
        c = self.r["centroid_enu"]
        if core and self.floors >= 2:
            pts = [(p[0] - c[0], p[1] - c[1]) for p in core["corners_enu"]]
            mh = 2.7
            fr = edge_frames(pts if self._ccw(pts) else pts[::-1])
            door_side = 0
            for k, (A, B, L, u, n) in enumerate(fr):
                if lod <= 1 and k == door_side:
                    open_door = self.enterable != "exterior_only"
                    o0, o1 = L / 2 - 0.45, L / 2 + 0.45
                    K.obox("Plaster", A, u, n, 0, o0, -0.15, 0.0, H, H + mh, skip=("s1", "s3", "bottom"))
                    K.obox("Plaster", A, u, n, o1, L, -0.15, 0.0, H, H + mh, skip=("s1", "s3", "bottom"))
                    K.obox("Plaster", A, u, n, o0, o1, -0.15, 0.0, H + 2.1, H + mh, skip=("s1", "s3"))
                    if not open_door:
                        K.obox("Door", A, u, n, o0, o1, -0.1, -0.06, H, H + 2.08, skip=("s0",))
                else:
                    K.obox("Plaster", A, u, n, 0, L, -0.15, 0.0, H, H + mh, skip=("s1", "s3", "bottom"))
            cx = sum(p[0] for p in pts) / 4
            cy = sum(p[1] for p in pts) / 4
            tri = {"v": [[p[0], p[1]] for p in pts], "t": [[0, 1, 2], [0, 2, 3]]}
            K.cap("Concrete", tri, H + mh + 0.12, up=True)
            K.cap("Concrete", tri, H + mh, up=False)
            if self.r.get("water_tanks"):
                ntank = 1 + h32(self.seed, "tank") % 2
                for t in range(ntank):
                    off = (t - (ntank - 1) / 2) * 1.2
                    ax = fr[0][3]
                    base = (cx + ax[0] * off, cy + ax[1] * off, H + mh + 0.12)
                    K.cyl("Tank", base, 0.55, 1.15, n=12 if lod == 0 else (8 if lod == 1 else 6))
                    if lod == 0:
                        K.cyl("Tank", (base[0], base[1], base[2] + 1.15), 0.18, 0.08, n=8)
            if self.r.get("solar_heater") and lod <= 2:
                ax = fr[1][3] if len(fr) > 1 else (1.0, 0.0)
                sx, sy = cx - ax[0] * 3.2, cy - ax[1] * 3.2
                if pip((sx, sy), self.loop):
                    self._solar(K, (sx, sy), ax, H, lod)
        elif self.floors >= 1 and self.r.get("water_tanks") and self.cat not in ("utility", "shop_kiosk"):
            p = (sum(x for x, _ in self.loop) / len(self.loop), sum(y for _, y in self.loop) / len(self.loop))
            if pip(p, self.loop):
                K.cyl("Tank", (p[0], p[1], H), 0.5, 1.0, n=10 if lod == 0 else 6)

    @staticmethod
    def _ccw(pts):
        a = 0.0
        for i in range(len(pts)):
            x1, y1 = pts[i]; x2, y2 = pts[(i + 1) % len(pts)]
            a += x1 * y2 - x2 * y1
        return a > 0

    def _solar(self, K, p, ax, H, lod):
        n = (-ax[1], ax[0])
        A = (p[0] - ax[0] * 0.9, p[1] - ax[1] * 0.9)
        if lod >= 2:
            K.obox("Solar", A, ax, n, 0, 1.8, -0.6, 0.6, H, H + 1.0)
            return
        for i in range(10 if lod == 0 else 4):
            s = 0.1 + i * 0.17 if lod == 0 else 0.2 + i * 0.4
            K.obox("Solar", A, ax, n, s, s + 0.06, -0.6, 0.6, H + 0.3, H + 0.38)
        K.obox("Railing", A, ax, n, 0, 1.8, 0.55, 0.65, H, H + 1.05)
        K.cyl("Tank", (A[0] + ax[0] * 0.9 + n[0] * 0.6, A[1] + ax[1] * 0.9 + n[1] * 0.6, H + 1.0), 0.2, 0.2, n=8)

    # ------------------------------------------------------------------ balconies, AC, signage, boundary wall
    def _balconies(self, K, lod):
        if not self.r.get("balcony_front") or self.floors < 2:
            return
        btype = self.r.get("balcony_type") or "open_rail"
        for k, (A, B, L, u, n) in enumerate(self.frames):
            e = self.edges[k]
            if not e.get("front"):
                continue
            depth = self.edge_inset(k)
            if depth < 0.6:
                continue
            for f in range(1, self.floors):
                z = self.zf(f)
                K.obox("Concrete", A, u, n, 0.2, L - 0.2, 0.0, depth, z - 0.15, z, skip=("s0",))
                if btype == "solid_parapet" or lod >= 2:
                    K.obox("Plaster", A, u, n, 0.2, L - 0.2, depth - 0.1, depth, z, z + 0.95, skip=("bottom",))
                else:
                    K.obox("Railing", A, u, n, 0.2, L - 0.2, depth - 0.06, depth - 0.02, z + 0.95, z + 1.0)
                    if lod == 0:
                        K.obox("Railing", A, u, n, 0.2, L - 0.2, depth - 0.06, depth - 0.02, z + 0.45, z + 0.48)
                        s = 0.2
                        while s <= L - 0.2:
                            K.obox("Railing", A, u, n, s, s + 0.03, depth - 0.07, depth - 0.02, z, z + 0.95)
                            s += 0.12 if btype == "open_rail" else 1.0
                    else:
                        K.obox("Railing", A, u, n, 0.2, L - 0.2, depth - 0.05, depth - 0.03, z, z + 0.95)
                if self.r.get("attached") or btype == "recessed":
                    for s0 in (0.2, L - 0.35):
                        K.obox("Plaster", A, u, n, s0, s0 + 0.15, 0.0, depth, z, z + FTF - 0.15)

    def _ac_units(self, K, lod):
        cnt = int(self.r.get("ac_units_front") or 0)
        if cnt <= 0 or self.floors < 1:
            return
        placed = 0
        for k, (A, B, L, u, n) in enumerate(self.frames):
            if self.edge_inset(k) < 0.3 or self.edges[k].get("party"):
                continue
            for f in range(1, self.floors) if self.floors > 1 else [0]:
                for (o0, o1, oz0, oz1, kind) in self.openings(k, f, lod):
                    if kind != "window" or placed >= cnt or h32(self.seed, k, f, o0) % 3:
                        continue
                    m = (o0 + o1) / 2
                    K.obox("Frame", A, u, n, m - 0.42, m + 0.42, 0.02, 0.3, oz0 - 0.65, oz0 - 0.1)
                    if lod == 0:
                        K.cyl("Railing", (A[0] + u[0] * m + n[0] * 0.31, A[1] + u[1] * m + n[1] * 0.31, oz0 - 0.6), 0.2, 0.01, n=10)
                    placed += 1

    def _signage(self, K, lod):
        if not self.commercial or self.floors < 1:
            return
        for k, (A, B, L, u, n) in enumerate(self.frames):
            if self.edges[k].get("front") and L > 1.0:
                z = self.zf(0) + 2.9
                K.obox("Signage", A, u, n, 0.1, L - 0.1, 0.0, 0.08, z, z + 0.6)

    def _boundary_wall(self, K, lod):
        bw = self.r.get("boundary_wall")
        if not bw or lod >= 2:
            return
        c = self.r["centroid_enu"]
        p0 = (bw["p0_enu"][0] - c[0], bw["p0_enu"][1] - c[1])
        p1 = (bw["p1_enu"][0] - c[0], bw["p1_enu"][1] - c[1])
        L = math.dist(p0, p1)
        if L < 3.0:
            return
        u = ((p1[0] - p0[0]) / L, (p1[1] - p0[1]) / L)
        n = (u[1], -u[0])
        hgt, g = bw["height_m"], min(bw["gate_width_m"], L - 1.5)
        g0, g1 = L / 2 - g / 2, L / 2 + g / 2
        for s0, s1 in ((0.0, g0), (g1, L)):
            K.obox("Plaster", p0, u, n, s0, s1, -0.115, 0.115, 0.0, hgt)
            K.obox("Concrete", p0, u, n, s0, s1, -0.14, 0.14, hgt, hgt + 0.06)
        for s in (0.0, g0 - 0.35, g1, L - 0.35):
            K.obox("Accent", p0, u, n, s, s + 0.35, -0.18, 0.18, 0.0, hgt + 0.25)
        if lod == 0 and self.enterable != "exterior_only":
            # enterable building: the gate stands OPEN (one leaf swung 90 deg toward the house) so the entrance is reachable;
            # a closed bar gate blocked the walk into the house (verify_20261126_0351_extract W2)
            mid = (p0[0] + u[0] * L / 2, p0[1] + u[1] * L / 2)
            sgn = 1.0 if (n[0] * -mid[0] + n[1] * -mid[1]) > 0 else -1.0      # +n points toward the building origin?
            t_far = sgn * (g - 0.05)
            t_lo, t_hi = min(0.0, t_far), max(0.0, t_far)
            t = t_lo + 0.05
            while t < t_hi - 0.04:
                K.obox("Railing", p0, u, n, g0 + 0.03, g0 + 0.05, t, t + 0.02, 0.05, hgt + 0.1)
                t += 0.15
            K.obox("Railing", p0, u, n, g0 + 0.02, g0 + 0.06, t_lo, t_hi, hgt + 0.05, hgt + 0.1)
        elif lod == 0:
            s = g0 + 0.05
            while s < g1 - 0.04:
                K.obox("Railing", p0, u, n, s, s + 0.02, -0.02, 0.02, 0.05, hgt + 0.1)
                s += 0.15
            K.obox("Railing", p0, u, n, g0, g1, -0.03, 0.03, hgt + 0.05, hgt + 0.1)
        else:
            K.obox("Railing", p0, u, n, g0, g1, -0.02, 0.02, 0.05, hgt + 0.1)
        if bw.get("side_returns"):
            for pa in (p0, p1):
                inward = (-n[0], -n[1])
                K.obox("Plaster", pa, inward, u, 0.0, 1.5, -0.115, 0.115, 0.0, hgt)

    # ------------------------------------------------------------------ interiors (enterable, LOD0 only)
    def _interior(self, K, include_ground=True):
        I = self.interior
        nfl = I["floors_enterable"]
        slabs = I["slabs"]
        for f in range(nfl + 1):
            if f == 0 and not include_ground:
                continue
            z = self.zf(f) if f < self.floors else self.H
            if f < len(slabs):
                K.cap("Floor" if f < nfl else "Terrace", slabs[f], z, up=True)
                if f >= 1:
                    K.cap("Interior", slabs[f], z - SLAB, up=False)
        top = self.floors if self.enterable == "fully_enterable" else 1
        for f in range(min(nfl, top)):
            z0 = self.zf(f)
            z1 = z0 + self.fh(f) - SLAB
            for x0, y0, x1, y1 in I["partitions"]:
                L = math.hypot(x1 - x0, y1 - y0)
                if L < 0.2:
                    continue
                u = ((x1 - x0) / L, (y1 - y0) / L)
                n = (u[1], -u[0])
                K.obox("Interior", (x0, y0), u, n, 0.0, L, -PART_T / 2, PART_T / 2, z0, z1)
        if I.get("shop_counter"):
            k = I["front_wall_index"]
            A, B, L, u, n = self.frames[k]
            K.obox("Accent", A, u, n, L * 0.2, L * 0.8, -2.0, -1.4, self.plinth, self.plinth + 0.95)
        st = I.get("stair")
        if st and self.enterable == "fully_enterable":
            o = st["origin"]; rv = st["run_vec"]; wv = st["width_vec"]
            la = math.hypot(*rv); lb = math.hypot(*wv)
            ua = (rv[0] / la, rv[1] / la); ub = (wv[0] / lb, wv[1] / lb)
            levels = list(range(self.floors)) + ([self.floors] if st.get("to_roof") else [])
            for f in levels[:-1] + ([levels[-1]] if st.get("to_roof") else []):
                if f >= self.floors and not st.get("to_roof"):
                    break
                z0 = self.zf(f) if f < self.floors else None
                if z0 is None:
                    break
                zt = self.zf(f + 1) if f + 1 < self.floors else self.H
                rise = zt - z0
                half = rise / 2
                nr = max(4, int(round(half / st["riser_m"])))
                run = la - st["landing_m"] - 0.05
                tread = run / nr
                for i in range(nr):
                    K.obox("Stair", o, ua, ub, i * tread, (i + 1) * tread, 0.0, lb / 2 - 0.05, z0, z0 + (i + 1) * half / nr)
                K.obox("Stair", o, ua, ub, la - st["landing_m"], la, 0.0, lb, z0, z0 + half)
                for i in range(nr):
                    s1 = la - st["landing_m"] - i * tread
                    K.obox("Stair", o, ua, ub, s1 - tread, s1, lb / 2 + 0.05, lb, z0, z0 + half + (i + 1) * half / nr)
                if f + 1 > self.floors - 1:
                    break

    # ------------------------------------------------------------------ LOD3 / neutral massing
    def _massing(self, K, lod):
        H = self.H if self.floors else 3.0
        top = H + (PARAPET if not self.neutral else 0.0)
        for k, (A, B, L, u, n) in enumerate(self.frames):
            if L < 1e-3:
                continue
            K.quad("Plaster", (A[0], A[1], 0.0), (B[0], B[1], 0.0), (B[0], B[1], top), (A[0], A[1], top), (n[0], n[1], 0.0))
            if not self.neutral:
                for f in range(self.floors):
                    for (o0, o1, oz0, oz1, kind) in self.openings(k, f, 2)[:1] and [(0.3, L - 0.3, self.zf(f) + 0.9, self.zf(f) + 2.2, "band")]:
                        if L > 1.2:
                            def P(s, z, t=0.02):
                                return (A[0] + u[0] * s + n[0] * t, A[1] + u[1] * s + n[1] * t, z)
                            K.quad("Glass", P(o0, oz0), P(o1, oz0), P(o1, oz1), P(o0, oz1), (n[0], n[1], 0.0))
        K.cap("Terrace" if not self.neutral else "Plaster", self.r["roof_tris"], top, up=True)
        core = self.r.get("stair_core")
        if core and self.floors >= 2 and not self.neutral:
            c = self.r["centroid_enu"]
            pts = [(p[0] - c[0], p[1] - c[1]) for p in core["corners_enu"]]
            K.hexa8("Plaster", [(x, y, top) for x, y in pts] + [(x, y, H + 2.7) for x, y in pts], skip=("bottom",))


# ------------------------------------------------------------------ construction stages (FICTIONAL stages)
class Construction(Building):
    """Construction stages 3-9 (FICTIONAL stages). Per-element LOD rules:
    rebar LOD0 only | columns: LOD0-1 boxes, LOD2 perimeter only (4 faces), LOD3 corners only (4 faces)
    beams: LOD0-1 boxes, LOD2 outer+bottom faces, LOD3 outer face | slabs: LOD0-1 top+bottom, LOD2-3 top only
    scaffolding: LOD0 tubes, LOD1 thin boxes every 4 m, LOD2 one net quad per facade, LOD3 none
    brickwork: LOD0-1 with openings, LOD2 one quad per edge per floor, LOD3 one quad per edge (full height)."""

    def build(self, lod=0):
        st = self.r.get("construction_stage") or 0
        if st == 0:                      # no construction evidence -> ordinary (exterior-only) building
            return Building.build(self, lod)
        floors = 2 + h32(self.seed, "target_floors") % 2     # FICTIONAL target G+1 / G+2
        self.floors, self.plinth, self.ftf0 = floors, 0.6, FTF
        self.H = self.plinth + floors * FTF
        if st >= 9:
            self.r = dict(self.r, water_tanks=False, ac_units_front=0, solar_heater=False)
            return Building.build(self, lod)
        K = Kit()
        if st == 3:
            self._pit(K)
            return K.g
        cols = self._column_points()
        corners = list(self.loop)
        perim = [c for c in cols if any(math.dist(c, q) < 0.01 for q in corners)]
        side_skip = ("top", "bottom")
        # plinth beam / plinth wall
        for k, (A, B, L, u, n) in enumerate(self.frames):
            if L < 1e-3:
                continue
            if lod <= 1:
                K.obox("Concrete", A, u, n, 0.0, L, -0.23, 0.0, -0.3, 0.6, skip=("s1", "s3", "bottom"))
            else:
                K.quad("Concrete", (A[0], A[1], 0.0), (B[0], B[1], 0.0), (B[0], B[1], 0.6), (A[0], A[1], 0.6), (n[0], n[1], 0.0))
        if st == 4 and lod == 0:
            for (x, y) in cols:
                for dx in (-0.08, 0.08):
                    for dy in (-0.08, 0.08):
                        K.cyl("Railing", (x + dx, y + dy, 0.6), 0.008, 1.2, n=4)
        if st >= 5:
            lv = floors if st >= 6 else floors - 1
            top = 0.6 + floors * FTF if st >= 6 else 0.6 + (floors - 0.4) * FTF
            use = cols if lod <= 1 else (perim if lod == 2 else corners)
            for (x, y) in use:
                K.abox("Concrete", x - 0.115, y - 0.15, 0.6, x + 0.115, y + 0.15, top) if lod <= 1 else \
                    K.obox("Concrete", (x - 0.115, y - 0.15), (1.0, 0.0), (0.0, 1.0), 0.0, 0.23, 0.0, 0.30, 0.6, top, skip=side_skip)
                if lod == 0:
                    for dx in (-0.08, 0.08):
                        K.cyl("Railing", (x + dx, y, top), 0.008, 0.8, n=4)
            for f in range(1, lv + 1):
                z = 0.6 + f * FTF
                for k, (A, B, L, u, n) in enumerate(self.frames):
                    if L < 1e-3:
                        continue
                    if lod <= 1:
                        K.obox("Concrete", A, u, n, 0.0, L, -0.23, 0.0, z - 0.45, z, skip=("s1", "s3"))
                    elif lod == 2:
                        K.obox("Concrete", A, u, n, 0.0, L, -0.23, 0.0, z - 0.45, z, skip=("s0", "s1", "s3", "top"))
                    else:
                        K.quad("Concrete", (A[0], A[1], z - 0.45), (B[0], B[1], z - 0.45), (B[0], B[1], z), (A[0], A[1], z), (n[0], n[1], 0.0))
        if st >= 6:
            done = floors - 1 if st == 6 else floors
            for f in range(1, done + 1):
                z = 0.6 + f * FTF
                K.cap("Concrete", self.r["roof_tris"], z, up=True)
                if lod <= 1:
                    K.cap("Formwork" if (st == 6 and f == done) else "Concrete", self.r["roof_tris"], z - 0.15, up=False)
            if st == 6 and done >= 1 and lod == 0:
                for (x, y) in cols[::2]:
                    p = (x + 0.6, y + 0.6)
                    if pip(p, self.loop):
                        K.cyl("Railing", (p[0], p[1], 0.6 + (done - 1) * FTF), 0.03, FTF - 0.15, n=4)
        if st >= 7:
            nfl = floors if st >= 8 else max(1, floors - 1)
            for k, (A, B, L, u, n) in enumerate(self.frames):
                if L < 1e-3:
                    continue
                if lod == 3:
                    z1 = 0.6 + nfl * FTF - 0.45
                    mat = "Brick" if st == 7 else "Plaster"
                    K.quad(mat, (A[0], A[1], 0.6), (B[0], B[1], 0.6), (B[0], B[1], z1), (A[0], A[1], z1), (n[0], n[1], 0.0))
                    continue
                for f in range(nfl):
                    z0 = 0.6 + f * FTF
                    mat = "Plaster" if (st >= 8 and f == 0) else "Brick"
                    if lod == 2:
                        K.quad(mat, (A[0], A[1], z0), (B[0], B[1], z0), (B[0], B[1], z0 + FTF - 0.45), (A[0], A[1], z0 + FTF - 0.45), (n[0], n[1], 0.0))
                        continue
                    s = 0.0
                    for (o0, o1, oz0, oz1, kind) in sorted(self.openings(k, f, 1)):
                        K.obox(mat, A, u, n, s, o0, -0.23, 0.0, z0, z0 + FTF - 0.45, skip=("s1", "s3", "top", "bottom"))
                        K.obox(mat, A, u, n, o0, o1, -0.23, 0.0, z0, max(z0 + 0.01, oz0), skip=("s1", "s3", "bottom"))
                        s = o1
                    K.obox(mat, A, u, n, s, L, -0.23, 0.0, z0, z0 + FTF - 0.45, skip=("s1", "s3", "top", "bottom"))
        if st == 8 and lod <= 2:
            self._scaffold(K, floors, lod)
        return K.g

    def _scaffold(self, K, floors, lod):
        for k, (A, B, L, u, n) in enumerate(self.frames):
            if not self.edges[k].get("front") or L < 2:
                continue
            top = 0.6 + floors * FTF + 1.0
            if lod == 2:
                def P(s, z):
                    return (A[0] + u[0] * s + n[0] * 0.8, A[1] + u[1] * s + n[1] * 0.8, z)
                K.quad("Formwork", P(0, 0), P(L, 0), P(L, top), P(0, top), (n[0], n[1], 0.0))
                continue
            step = 2.0 if lod == 0 else 4.0
            s = 0.0
            while s <= L + 1e-6:
                for t in (0.35, 1.25):
                    if lod == 0:
                        K.cyl("Railing", (A[0] + u[0] * s + n[0] * t, A[1] + u[1] * s + n[1] * t, 0.0), 0.024, top, n=4)
                    else:
                        K.obox("Railing", A, u, n, max(0, s - 0.03), s + 0.03, t - 0.03, t + 0.03, 0.0, top, skip=("top", "bottom"))
                s += step
            z = 2.0
            while z < top:
                for t in (0.35, 1.25):
                    K.obox("Railing", A, u, n, 0.0, L, t - 0.024, t + 0.024, z - 0.024, z + 0.024, skip=("s1", "s3"))
                K.obox("Formwork", A, u, n, 0.0, L, 0.3, 1.3, z + 0.025, z + 0.06, skip=("s1", "s3"))
                z += 2.0

    def _column_points(self):
        pts = list(self.loop)
        xs = [p[0] for p in self.loop]; ys = [p[1] for p in self.loop]
        A, B, L, u, n = max(self.frames, key=lambda f: f[2])
        step = 3.6
        for i in range(-20, 21):
            for j in range(-20, 21):
                p = (u[0] * i * step + n[0] * j * step, u[1] * i * step + n[1] * j * step)
                if min(xs) < p[0] < max(xs) and min(ys) < p[1] < max(ys) and pip(p, self.loop):
                    pts.append(p)
        out = []
        for p in pts:
            if all(math.dist(p, q) > 1.5 for q in out):
                out.append(p)
        return out

    def _pit(self, K):
        tri = self.r["roof_tris"]
        K.cap("Soil", tri, -1.2, up=True)
        for k, (A, B, L, u, n) in enumerate(self.frames):
            K.quad("Soil", (A[0], A[1], 0.0), (B[0], B[1], 0.0), (B[0] - n[0] * 0.4, B[1] - n[1] * 0.4, -1.2),
                   (A[0] - n[0] * 0.4, A[1] - n[1] * 0.4, -1.2), (-n[0], -n[1], 0.3))

