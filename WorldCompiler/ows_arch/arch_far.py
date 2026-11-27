"""Baked distant-building representation (LOD2 / LOD3) for the Tricity architecture kit.

One shared 1024 x 1024 facade atlas (OWS_FacadeAtlas.png), one material slot ("FacadeFar"), per-building plaster colour in
VERTEX COLOUR (atlas alpha = tint mask). Windows, floor divisions, balcony bands, parapet, mumty and tanks are kept as
texture + silhouette instead of geometry, so distant meshes are a few dozen quads and draw in one section.

Tile unit = one bay (3.2 m) x one floor (3.1 m) = 128 x 128 px. Pure Python for the geometry part (runs in Unreal);
make_atlas() needs Pillow (offline only).
"""
import math

TILE = 128
ATLAS = 1024
# single-bay tiles (col, row)
T = {"window": (0, 0), "window_narrow": (1, 0), "vent": (2, 0), "blank": (3, 0), "door": (4, 0), "shutter": (5, 0),
     "balcony_door": (6, 0), "balcony_window": (7, 0),
     "parapet": (0, 1), "plinth": (1, 1), "terrace": (2, 1), "tank": (3, 1), "mumty": (4, 1), "solar": (5, 1), "concrete": (6, 1),
     "brick": (7, 1)}
# 4-bay strips (start col, row)
STRIP = {"window": (0, 2), "window_narrow": (4, 2), "balcony": (0, 3), "shutter": (4, 3)}
PAD = 3


def tile_uv(name):
    c, r = T[name]
    u0, v0 = (c * TILE + PAD) / ATLAS, (r * TILE + PAD) / ATLAS
    u1, v1 = ((c + 1) * TILE - PAD) / ATLAS, ((r + 1) * TILE - PAD) / ATLAS
    return u0, v0, u1, v1


def strip_uv(name, nbays):
    c, r = STRIP[name]
    nb = max(1, min(4, nbays))
    u0, v0 = (c * TILE + PAD) / ATLAS, (r * TILE + PAD) / ATLAS
    u1, v1 = ((c + nb) * TILE - PAD) / ATLAS, ((r + 1) * TILE - PAD) / ATLAS
    return u0, v0, u1, v1


class AtlasGeo:
    """Single-material mesh with explicit UVs + vertex colours (same winding rule as pg_geom.Geo)."""
    material = "FacadeFar"

    def __init__(self, color=(0.8, 0.75, 0.65)):
        self.V, self.N, self.UV, self.C, self.T = [], [], [], [], []
        self.color = color

    def quad(self, a, b, c, d, n, uv, color=None):
        """a..d in Unreal-local metres, counter/clockwise around the face; uv = (u0, v0, u1, v1) with a=(u0,v1) b=(u1,v1)
        c=(u1,v0) d=(u0,v0) i.e. a,b bottom edge left->right as seen from outside, c,d top edge."""
        col = color or self.color
        i = len(self.V)
        u0, v0, u1, v1 = uv
        self.V += [a, b, c, d]
        self.N += [n] * 4
        self.UV += [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]
        self.C += [col] * 4
        cr = _cross(_sub(b, a), _sub(c, a))
        if _dot(cr, n) < 0:
            self.T += [(i, i + 1, i + 2), (i, i + 2, i + 3)]
        else:
            self.T += [(i, i + 2, i + 1), (i, i + 3, i + 2)]

    def tri(self, a, b, c, n, uvp, color=None):
        col = color or self.color
        i = len(self.V)
        self.V += [a, b, c]
        self.N += [n] * 3
        self.UV += [uvp] * 3
        self.C += [col] * 3
        cr = _cross(_sub(b, a), _sub(c, a))
        self.T.append((i, i + 1, i + 2) if _dot(cr, n) < 0 else (i, i + 2, i + 1))

    def tris(self):
        return len(self.T)

    def materials(self):
        return [self.material] if self.T else []

    def bounds(self):
        if not self.V:
            return ((0, 0, 0), (0, 0, 0))
        xs, ys, zs = zip(*self.V)
        return ((min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs)))

    def buffers_cm(self):
        return ([(p[0] * 100, p[1] * 100, p[2] * 100) for p in self.V], self.N, self.UV, self.C, self.T)


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def U(p):          # ENU -> Unreal local (metres)
    return (p[0], -p[1], p[2])


def wall_quad(G, A, u, n, s0, s1, z0, z1, uv, t=0.0, color=None):
    def P(s, z):
        return U((A[0] + u[0] * s + n[0] * t, A[1] + u[1] * s + n[1] * t, z))
    G.quad(P(s0, z0), P(s1, z0), P(s1, z1), P(s0, z1), U((n[0], n[1], 0.0)), uv, color)


def cap(G, tris, z, uv, offset=(0.0, 0.0), up=True):
    v, t = tris["v"], tris["t"]
    cu, cv = (uv[0] + uv[2]) / 2, (uv[1] + uv[3]) / 2
    for a, b, c in t:
        pa, pb, pc = [U((v[k][0] + offset[0], v[k][1] + offset[1], z)) for k in (a, b, c)]
        G.tri(pa, pb, pc, (0.0, 0.0, 1.0 if up else -1.0), (cu, cv))


def box(G, P8, uv):
    faces = ((0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7))
    ctr = [sum(p[i] for p in P8) / 8 for i in range(3)]
    for a, b, c, d in faces:
        pa, pb, pc, pd = [U(P8[k]) for k in (a, b, c, d)]
        fc = [(pa[i] + pb[i] + pc[i] + pd[i]) / 4 for i in range(3)]
        n = _cross(_sub(pb, pa), _sub(pd, pa))
        L = math.sqrt(_dot(n, n)) or 1.0
        n = (n[0] / L, n[1] / L, n[2] / L)
        if _dot(n, _sub(fc, U(ctr))) < 0:
            n = (-n[0], -n[1], -n[2])
        G.quad(pa, pb, pc, pd, n, uv)


def far_building(b, lod):
    """b = arch_kit.Building. Returns AtlasGeo for LOD2 (per-bay) or LOD3 (per-floor strips)."""
    from arch_kit import edge_frames, PARAPET, h32  # noqa
    G = AtlasGeo(color=b.plaster_rgb)
    H = b.H if b.floors else 3.0
    for k, (A, B, L, u, n) in enumerate(b.frames):
        if L < 0.05:
            continue
        e = b.edges[k]
        wall_quad(G, A, u, n, 0.0, L, 0.0, b.plinth, tile_uv("plinth"))
        for f in range(b.floors):
            z0, z1 = b.zf(f), b.zf(f) + b.fh(f)
            if b.neutral or e.get("party") or L < 1.6:
                wall_quad(G, A, u, n, 0.0, L, z0, z1, tile_uv("blank"))
                continue
            ops = b.openings(k, f, 2)
            nb = max(1, int(L / 3.2 + 0.5))
            bw = L / nb
            kinds = []
            for i in range(nb):
                mid = (i + 0.5) * bw
                kind = "blank"
                for (o0, o1, oz0, oz1, kk) in ops:
                    if o0 <= mid <= o1 or (o0 >= i * bw and o1 <= (i + 1) * bw):
                        kind = kk
                kinds.append(kind)
            bal = e.get("front") and f >= 1 and b.r.get("balcony_front") and b.edge_inset(k) >= 0.6
            if lod >= 3:
                # one quad per floor (and per 4 bays) mapped to the matching strip
                if b.commercial and f == 0 and e.get("front"):
                    sname = "shutter"
                elif bal:
                    sname = "balcony"
                elif all(kd in ("blank",) for kd in kinds):
                    sname = None
                else:
                    sname = "window" if (bw >= 2.6) else "window_narrow"
                i = 0
                while i < nb:
                    m = min(4, nb - i)
                    uv = strip_uv(sname, m) if sname else tile_uv("blank")
                    wall_quad(G, A, u, n, i * bw, (i + m) * bw, z0, z1, uv)
                    i += m
                continue
            for i, kd in enumerate(kinds):
                name = {"window": "window" if bw >= 2.6 else "window_narrow", "vent": "vent", "door": "door", "shutter": "shutter",
                        "balcony_door": "balcony_door"}.get(kd, "blank")
                if bal and name == "window":
                    name = "balcony_window"
                if bal and name == "blank":
                    name = "balcony_window"
                wall_quad(G, A, u, n, i * bw, (i + 1) * bw, z0, z1, tile_uv(name))
        # parapet outer face (+ inner face at LOD2 so the roof reads as recessed from the air)
        if b.floors:
            wall_quad(G, A, u, n, 0.0, L, H, H + PARAPET, tile_uv("parapet"))
            if lod == 2:
                def P(s, z, t):
                    return U((A[0] + u[0] * s + n[0] * t, A[1] + u[1] * s + n[1] * t, z))
                G.quad(P(L, H, -0.15), P(0.0, H, -0.15), P(0.0, H + PARAPET, -0.15), P(L, H + PARAPET, -0.15), U((-n[0], -n[1], 0.0)), tile_uv("parapet"))
                G.quad(P(0.0, H + PARAPET, -0.15), P(L, H + PARAPET, -0.15), P(L, H + PARAPET, 0.0), P(0.0, H + PARAPET, 0.0), (0.0, 0.0, 1.0), tile_uv("concrete"))
        # balcony slabs keep the silhouette band at LOD2
        if lod == 2 and e.get("front") and b.r.get("balcony_front") and b.edge_inset(k) >= 0.6:
            d = b.edge_inset(k)
            for f in range(1, b.floors):
                z = b.zf(f)
                def Q(s, t, zz):
                    return (A[0] + u[0] * s + n[0] * t, A[1] + u[1] * s + n[1] * t, zz)
                box(G, [Q(0.2, 0.0, z - 0.15), Q(L - 0.2, 0.0, z - 0.15), Q(L - 0.2, d, z - 0.15), Q(0.2, d, z - 0.15),
                        Q(0.2, 0.0, z + 0.9), Q(L - 0.2, 0.0, z + 0.9), Q(L - 0.2, d, z + 0.9), Q(0.2, d, z + 0.9)], tile_uv("parapet"))
    roof_z = H if b.floors else 3.0
    cap(G, b.r["roof_tris"], roof_z if b.floors else roof_z, tile_uv("terrace"))
    core = b.r.get("stair_core")
    c = b.r["centroid_enu"]
    if core and b.floors >= 2 and not b.neutral:
        pts = [(p[0] - c[0], p[1] - c[1]) for p in core["corners_enu"]]
        box(G, [(x, y, H) for x, y in pts] + [(x, y, H + 2.7) for x, y in pts], tile_uv("mumty"))
        if b.r.get("water_tanks"):
            cx, cy = sum(p[0] for p in pts) / 4, sum(p[1] for p in pts) / 4
            r, z0, z1 = 0.55, H + 2.82, H + 3.95
            sides = 6 if lod == 2 else 4
            ring = [(cx + r * math.cos(2 * math.pi * i / sides), cy + r * math.sin(2 * math.pi * i / sides)) for i in range(sides)]
            for i in range(sides):
                p0, p1 = ring[i], ring[(i + 1) % sides]
                nn = ((p0[0] + p1[0]) / 2 - cx, (p0[1] + p1[1]) / 2 - cy)
                G.quad(U((p0[0], p0[1], z0)), U((p1[0], p1[1], z0)), U((p1[0], p1[1], z1)), U((p0[0], p0[1], z1)), U((nn[0], nn[1], 0.0)), tile_uv("tank"))
    return G


# ------------------------------------------------------------------ atlas (offline, Pillow)
def make_atlas(path):
    from PIL import Image, ImageDraw
    import random
    rnd = random.Random(7)
    img = Image.new("RGBA", (ATLAS, ATLAS), (200, 200, 200, 255))
    d = ImageDraw.Draw(img)
    PLASTER, BAND, GLASS, FRAME, GRILL, SHADOW = (232, 232, 230, 255), (175, 175, 172, 255), (24, 33, 38, 0), (205, 205, 200, 0), (22, 22, 22, 0), (120, 120, 118, 255)

    def px(c, r):
        return c * TILE, r * TILE

    def m(v):        # metres -> px inside a tile (40 px per metre horizontally, 41.3 vertically)
        return v * TILE / 3.2

    def mv(v):
        return v * TILE / 3.1

    def base(x, y, w=TILE, h=TILE):
        d.rectangle([x, y, x + w - 1, y + h - 1], fill=PLASTER)
        for _ in range(w * h // 60):
            xx, yy = x + rnd.randrange(w), y + rnd.randrange(h)
            g = 232 + rnd.randrange(-14, 6)
            d.point((xx, yy), fill=(g, g, g - 2, 255))
        d.rectangle([x, y + h - mv(0.16), x + w - 1, y + h - 1], fill=BAND)           # floor band

    def window(x, y, w_m, sill=0.9, h_m=1.35, grill=True, cx=1.6):
        x0, x1 = x + m(cx - w_m / 2), x + m(cx + w_m / 2)
        y1 = y + TILE - mv(sill)
        y0 = y1 - mv(h_m)
        d.rectangle([x0 - 2, y0 - mv(0.12) - 3, x1 + 2, y0 - 2], fill=SHADOW)        # chajja shadow
        d.rectangle([x0, y0, x1, y1], fill=FRAME)
        for yy in range(int(y0 + 2), int(y1 - 1)):          # glass with a sky-reflection gradient (lighter at the top)
            t = (yy - y0) / max(1.0, (y1 - y0))
            g = int(70 - 45 * t)
            d.line([x0 + 2, yy, x1 - 2, yy], fill=(g - 8, g + 2, g + 10, 0))
        d.line([(x0 + x1) / 2, y0, (x0 + x1) / 2, y1], fill=FRAME, width=1)
        if grill:
            gx = x0 + 4
            while gx < x1 - 2:
                d.line([gx, y0 + 2, gx, y1 - 2], fill=GRILL, width=1)
                gx += 5

    def door(x, y, cx=1.6, w_m=1.0, col=(70, 40, 20, 0)):
        x0, x1 = x + m(cx - w_m / 2), x + m(cx + w_m / 2)
        d.rectangle([x0, y + TILE - mv(2.15), x1, y + TILE - 1], fill=col)
        d.rectangle([x0 - 3, y + TILE - mv(2.3), x1 + 3, y + TILE - mv(2.15)], fill=SHADOW)

    def balcony_band(x, y, w=TILE):
        d.rectangle([x, y + TILE - mv(1.05), x + w - 1, y + TILE - mv(0.95)], fill=(40, 40, 40, 0))     # top rail
        for gx in range(x + 2, x + w, 4):
            d.line([gx, y + TILE - mv(0.95), gx, y + TILE - mv(0.15)], fill=(35, 35, 35, 0), width=1)
        d.rectangle([x, y + TILE - mv(0.15), x + w - 1, y + TILE - 1], fill=(150, 150, 146, 255))       # slab edge

    def shutter(x, y, sign):
        # a shop floor (3.6 m) is mapped onto one tile: shutter fills the lower 75 %, signage band in the top 18 %
        base(x, y)
        top = y + int(TILE * 0.25)
        d.rectangle([x + 6, top, x + TILE - 7, y + TILE - 1], fill=(150, 158, 165, 0))
        for yy in range(top, y + TILE, 4):
            d.line([x + 6, yy, x + TILE - 7, yy], fill=(118, 126, 133, 0))
        d.rectangle([x + 2, y + int(TILE * 0.04), x + TILE - 3, y + int(TILE * 0.20)], fill=sign)

    tiles = {}
    x, y = px(*T["window"]); base(x, y); window(x, y, 1.5)
    x, y = px(*T["window_narrow"]); base(x, y); window(x, y, 1.0, grill=False)
    x, y = px(*T["vent"]); base(x, y); window(x, y, 0.6, sill=1.7, h_m=0.45, grill=False)
    x, y = px(*T["blank"]); base(x, y)
    x, y = px(*T["door"]); base(x, y); door(x, y)
    x, y = px(*T["shutter"]); shutter(x, y, (150, 20, 18, 0))
    x, y = px(*T["balcony_door"]); base(x, y); door(x, y, w_m=0.9, col=(60, 40, 25, 0)); balcony_band(x, y)
    x, y = px(*T["balcony_window"]); base(x, y); window(x, y, 1.5, grill=False); balcony_band(x, y)
    x, y = px(*T["parapet"]); base(x, y); d.rectangle([x, y, x + TILE - 1, y + 10], fill=(160, 160, 157, 255))
    x, y = px(*T["plinth"]); d.rectangle([x, y, x + TILE - 1, y + TILE - 1], fill=(158, 155, 150, 0))
    x, y = px(*T["terrace"]); d.rectangle([x, y, x + TILE - 1, y + TILE - 1], fill=(118, 72, 52, 0))
    x, y = px(*T["tank"]); d.rectangle([x, y, x + TILE - 1, y + TILE - 1], fill=(12, 12, 13, 0))
    x, y = px(*T["mumty"]); base(x, y); door(x, y, w_m=0.9, col=(55, 55, 58, 0))
    x, y = px(*T["solar"]); d.rectangle([x, y, x + TILE - 1, y + TILE - 1], fill=(18, 28, 60, 0))
    x, y = px(*T["concrete"]); d.rectangle([x, y, x + TILE - 1, y + TILE - 1], fill=(140, 139, 135, 0))
    x, y = px(*T["brick"]); d.rectangle([x, y, x + TILE - 1, y + TILE - 1], fill=(150, 72, 50, 0))
    for yy in range(y, y + TILE, 6):
        d.line([x, yy, x + TILE, yy], fill=(170, 160, 150, 0))
    # 4-bay strips
    for name, (c, r) in STRIP.items():
        for i in range(4):
            x, y = px(c + i, r)
            base(x, y)
            if name == "window":
                window(x, y, 1.5)
            elif name == "window_narrow":
                window(x, y, 1.0, grill=False)
            elif name == "balcony":
                (door(x, y, w_m=0.9, col=(60, 40, 25, 0)) if i == 1 else window(x, y, 1.5, grill=False))
                balcony_band(x, y)
            elif name == "shutter":
                shutter(x, y, ((150, 20, 18, 0), (20, 60, 140, 0), (170, 120, 10, 0), (20, 110, 40, 0))[i])
    img.save(path)
    return path
