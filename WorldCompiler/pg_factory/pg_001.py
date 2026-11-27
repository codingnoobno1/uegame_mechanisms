"""PG_001: master G+2 Indian paying-guest building (Mohali residential sector style). Pure Python.

Everything here is data + geometry in metres; build_pg_001_ue.py turns it into Unreal assets and maps.
Coordinates:
  plot space:      x 0..10 across the frontage, y 0..20 from the road edge of the plot (road at y < 0), z up
  building space:  footprint 8 x 14 m, origin at plot (1.0, 5.0): bx 0..8, by 0..14, front face at by = 0
Proposed GAME dimensions (not surveyed, not construction drawings): see design/PGFactory/03_PG_001_DIMENSIONS.md.
"""
import math

from pg_geom import Geo

# ---------------------------------------------------------------------------------------------- constants
PLOT_W, PLOT_D = 10.0, 20.0
BO = (1.0, 5.0)                    # building origin in plot space (front setback 5 m, sides 1 m, rear 1 m)
BW, BD = 8.0, 14.0
E, I = 0.23, 0.115                 # external / internal wall thickness
FTF = 3.1                          # floor to floor
SLAB = 0.15
LEVELS = {"G": 0.45, "F1": 3.55, "F2": 6.65, "T": 9.75}
WALL_H = FTF - SLAB                # 2.95 clear
PARAPET_H = 1.0
MUMTY_TOP = LEVELS["T"] + 2.75     # 12.50 (roof slab bottom)
RISERS = 18
RISE = FTF / RISERS                # 0.1722
TREAD = 0.28
CORE = (E, 4.345, 3.135, 8.985)    # stair core clear rect (bx0, by0, bx1, by1)
FLOOR_LANDING_Y1 = 5.545
MID_LANDING_Y0 = 7.785
FLIGHT_A = (E, E + 1.2)            # x range, goes +y (up)
FLIGHT_B = (1.935, 3.135)          # x range, goes -y (up)

# material slot names (temporary colours in build_pg_001_ue.py; PBR mapping in 06_MATERIAL_ASSIGNMENT.md)
EXT, ACC, INT, CONC, GRAN = "ExtPaint_White", "ExtPaint_Accent", "IntPaint", "Concrete", "Granite"
FLOOR, BATH, TERR = "FloorTile", "BathTile", "TerraceFinish"
MSB, STEEL, ALU, GLASS, WOOD = "Metal_MSBlack", "Steel", "Aluminium", "Glass", "Wood"
PLB, PLW, CER, PAVER, SIGN = "Plastic_Black", "Plastic_White", "Ceramic", "Paver", "Signboard"
TIN, RUB, FAB, RED, MARK = "TinSheet", "Rubber", "Fabric", "Paint_Red", "Marking"
MATERIALS = [EXT, ACC, INT, CONC, GRAN, FLOOR, BATH, TERR, MSB, STEEL, ALU, GLASS, WOOD, PLB, PLW, CER,
             PAVER, SIGN, TIN, RUB, FAB, RED, MARK]

# ---------------------------------------------------------------------------------------------- openings
# wall: (id, level, rect (x0,y0,x1,y1) in building space, kind, openings)
# opening: (start along the wall axis in building coords, width, sill above floor, height, unit, extra)
# units: W = aluminium window + grill, V = ventilator, D = wooden door, DM = main door (+ grill door),
#        DB = glazed balcony door (opens in), DP = PVC bath door, DS = steel door, O = open passage
def _upper(level):
    return [
        ("front", level, (0, 0, BW, E), "ext", [(0.5, 0.9, 0, 2.1, "DB", {}), (1.75, 1.2, 0.9, 1.35, "W", {}),
                                                (3.5, 1.0, 0, 2.1, "DB", {}), (5.05, 1.2, 0.9, 1.35, "W", {}),
                                                (6.6, 0.9, 0, 2.1, "DB", {})]),
        ("rear", level, (0, BD - E, BW, BD), "ext", [(0.8, 1.5, 0.9, 1.35, "W", {"chajja": 1}),
                                                     (3.55, 0.9, 0.9, 1.2, "W", {"chajja": 1}),
                                                     (5.7, 1.5, 0.9, 1.35, "W", {"chajja": 1})]),
        ("left", level, (0, E, E, BD - E), "ext", [(1.8, 0.9, 0.9, 1.35, "W", {"chajja": 1}),
                                                   (7.9, 0.9, 1.0, 1.2, "W", {"chajja": 1}),
                                                   (10.6, 1.2, 0.9, 1.35, "W", {"chajja": 1})]),
        ("right", level, (BW - E, E, BW, BD - E), "ext", [(1.8, 0.9, 0.9, 1.35, "W", {"chajja": 1}),
                                                          (5.3, 0.6, 2.0, 0.45, "V", {}), (7.6, 0.6, 2.0, 0.45, "V", {}),
                                                          (10.6, 1.2, 0.9, 1.35, "W", {"chajja": 1})]),
        ("corr_l", level, (3.135, E, 3.25, BD - E), "int", [(3.1, 0.9, 0, 2.1, "D", {"into": -1}),
                                                            (4.445, 1.0, 0, 2.1, "O", {}),
                                                            (9.3, 0.9, 0, 2.1, "D", {"into": -1})]),
        ("corr_r", level, (4.75, E, 4.865, BD - E), "int", [(3.1, 0.9, 0, 2.1, "D", {"into": +1}),
                                                            (5.0, 0.75, 0, 2.1, "DP", {"into": +1}),
                                                            (7.0, 0.75, 0, 2.1, "DP", {"into": +1}),
                                                            (9.3, 0.9, 0, 2.1, "D", {"into": +1})]),
        ("r01_back", level, (E, 4.23, 3.135, 4.345), "int", []),
        ("r02_back", level, (4.865, 4.23, BW - E, 4.345), "int", []),
        ("r03_front", level, (E, 8.985, 3.135, 9.1), "int", []),
        ("r04_front", level, (4.865, 8.985, BW - E, 9.1), "int", []),
        ("bath_div", level, (4.865, 6.6, BW - E, 6.715), "int", []),
    ]


def _ground():
    g = "G"
    return [
        ("front", g, (0, 0, BW, E), "ext", [(0.8, 1.5, 0.9, 1.35, "W", {}), (3.5, 1.0, 0, 2.1, "DM", {}),
                                            (5.4, 1.5, 0.9, 1.35, "W", {})]),
        ("rear", g, (0, BD - E, BW, BD), "ext", [(0.9, 1.2, 1.05, 1.2, "W", {"chajja": 1}),
                                                 (3.55, 0.9, 0, 2.1, "D", {"into": -1, "chajja": 1}),
                                                 (5.6, 1.5, 0.9, 1.35, "W", {"chajja": 1})]),
        ("left", g, (0, E, E, BD - E), "ext", [(1.8, 0.9, 0.9, 1.35, "W", {"chajja": 1}),
                                               (7.9, 0.9, 1.0, 1.2, "W", {"chajja": 1}),
                                               (10.6, 1.2, 1.05, 1.2, "W", {"chajja": 1})]),
        ("right", g, (BW - E, E, BW, BD - E), "ext", [(1.5, 1.2, 0.9, 1.35, "W", {"chajja": 1}),
                                                      (5.8, 1.5, 0.9, 1.35, "W", {"chajja": 1}),
                                                      (9.4, 1.2, 0.9, 1.35, "W", {"chajja": 1}),
                                                      (12.0, 0.6, 2.0, 0.45, "V", {})]),
        ("corr_l", g, (3.135, E, 3.25, BD - E), "int", [(3.1, 0.9, 0, 2.1, "D", {"into": -1}),
                                                        (4.445, 1.0, 0, 2.1, "O", {}),
                                                        (9.3, 0.9, 0, 2.1, "D", {"into": -1})]),
        ("office_back", g, (E, 4.23, 3.135, 4.345), "int", []),
        ("recep_back", g, (3.25, 4.23, BW - E, 4.345), "int", [(3.6, 3.0, 0, 2.4, "O", {})]),
        ("kitchen_front", g, (E, 8.985, 3.135, 9.1), "int", []),
        ("dining_back", g, (3.25, 8.985, BW - E, 9.1), "int", [(3.4, 1.2, 0, 2.1, "O", {})]),
        ("util_r", g, (4.75, 9.1, 4.865, BD - E), "int", [(9.3, 0.9, 0, 2.1, "D", {"into": +1})]),
        ("bath_g_w", g, (6.155, 11.455, 6.27, BD - E), "int", [(11.75, 0.75, 0, 2.1, "DP", {"into": +1})]),
        ("bath_g_n", g, (6.155, 11.455, BW - E, 11.57), "int", []),
    ]


def walls():
    return _ground() + _upper("F1") + _upper("F2")


ROOMS = {
    "G": [("Owner office", (E, E, 3.135, 4.23)), ("Reception", (3.25, E, BW - E, 4.23)),
          ("Staircase", CORE), ("Mess / dining", (3.25, 4.345, BW - E, 8.985)),
          ("Kitchen", (E, 9.1, 3.135, BD - E)), ("Utility / wash", (3.25, 9.1, 4.75, BD - E)),
          ("Room G01", (4.865, 9.1, BW - E, BD - E)), ("Attached bath", (6.27, 11.57, BW - E, BD - E))],
    "F": [("Room 01", (E, E, 3.135, 4.23)), ("Room 02", (4.865, E, BW - E, 4.23)),
          ("Corridor", (3.25, E, 4.75, BD - E)), ("Staircase", CORE),
          ("Bath A", (4.865, 4.345, BW - E, 6.6)), ("Bath B", (4.865, 6.715, BW - E, 8.985)),
          ("Room 03", (E, 9.1, 3.135, BD - E)), ("Room 04", (4.865, 9.1, BW - E, BD - E))],
}


# ---------------------------------------------------------------------------------------------- kit pieces
KIT = {}          # name -> dict(category, geo per lod, pivot, desc)


def kit(name, category, pivot, desc):
    def deco(fn):
        KIT[name] = {"category": category, "pivot": pivot, "desc": desc, "fn": fn}
        return fn
    return deco


def kit_geo(name, lod=0, **kw):
    key = (name, lod, tuple(sorted(kw.items())))
    if key not in _CACHE:
        _CACHE[key] = KIT[name]["fn"](lod=lod, **kw)
    return _CACHE[key]


_CACHE = {}


@kit("Window_Alu", "Windows", "opening centre, sill level, wall centre line; exterior = -Y",
     "2-track aluminium sliding window, two glazed sashes, exterior MS grill, granite drip sill")
def window_alu(lod=0, w=1.2, h=1.35):
    g = Geo()
    p, fd = 0.05, 0.035
    if lod <= 1:
        g.box(ALU, -w / 2, -fd, 0, -w / 2 + p, fd, h); g.box(ALU, w / 2 - p, -fd, 0, w / 2, fd, h)
        g.box(ALU, -w / 2 + p, -fd, 0, w / 2 - p, fd, p); g.box(ALU, -w / 2 + p, -fd, h - p, w / 2 - p, fd, h)
    if lod == 0:
        sw, q = (w - 2 * p) / 2 + 0.02, 0.035
        for x0, y0 in ((-w / 2 + p, -0.025), (w / 2 - p - sw, 0.0)):
            x1, y1 = x0 + sw, y0 + 0.025
            g.box(ALU, x0, y0, p, x0 + q, y1, h - p); g.box(ALU, x1 - q, y0, p, x1, y1, h - p)
            g.box(ALU, x0 + q, y0, p, x1 - q, y1, p + q); g.box(ALU, x0 + q, y0, h - p - q, x1 - q, y1, h - p)
            g.box(GLASS, x0 + q, y0 + 0.009, p + q, x1 - q, y1 - 0.009, h - p - q)
        gy0, gy1 = -0.104, -0.088
        g.box(MSB, -w / 2, gy0, 0, -w / 2 + 0.025, gy1, h); g.box(MSB, w / 2 - 0.025, gy0, 0, w / 2, gy1, h)
        g.box(MSB, -w / 2, gy0, 0, w / 2, gy1, 0.025); g.box(MSB, -w / 2, gy0, h - 0.025, w / 2, gy1, h)
        n = max(2, int(round(w / 0.12)))
        for i in range(1, n):
            x = -w / 2 + w * i / n
            g.box(MSB, x - 0.006, gy0 + 0.002, 0.025, x + 0.006, gy1 - 0.002, h - 0.025)
        for z in (h / 3, 2 * h / 3):
            g.box(MSB, -w / 2, gy0 - 0.002, z - 0.0125, w / 2, gy1 + 0.002, z + 0.0125)
        g.box(GRAN, -w / 2 - 0.05, -0.155, -0.03, w / 2 + 0.05, -0.08, 0.0)
    elif lod == 1:
        g.box(GLASS, -w / 2 + p, -0.01, p, w / 2 - p, 0.01, h - p)
        g.box(MSB, -w / 2, -0.104, 0, w / 2, -0.088, 0.025); g.box(MSB, -w / 2, -0.104, h - 0.025, w / 2, -0.088, h)
        for x in (-w / 2, w / 2 - 0.025):
            g.box(MSB, x, -0.104, 0, x + 0.025, -0.088, h)
        for z in (h / 3, 2 * h / 3):
            g.box(MSB, -w / 2, -0.104, z - 0.0125, w / 2, -0.088, z + 0.0125)
        g.box(GRAN, -w / 2 - 0.05, -0.155, -0.03, w / 2 + 0.05, -0.08, 0.0)
    else:
        g.box(GLASS, -w / 2, -0.02, 0, w / 2, 0.0, h)
    return g


@kit("Ventilator", "Windows", "opening centre, sill level, wall centre line; exterior = -Y",
     "bathroom ventilator: frame, three frosted louvres, two MS bars")
def ventilator(lod=0, w=0.6, h=0.45):
    g = Geo()
    p = 0.04
    g.box(ALU, -w / 2, -0.03, 0, -w / 2 + p, 0.03, h); g.box(ALU, w / 2 - p, -0.03, 0, w / 2, 0.03, h)
    g.box(ALU, -w / 2, -0.03, 0, w / 2, 0.03, p); g.box(ALU, -w / 2, -0.03, h - p, w / 2, 0.03, h)
    if lod == 0:
        for k in range(3):
            z = p + (h - 2 * p) * (k + 0.5) / 3
            g.beam(GLASS, (-w / 2 + p, -0.03, z - 0.04), (w / 2 - p, -0.03, z - 0.04), 0.004, 0.11, up=(0, 0.45, 1))
        for x in (-w / 6, w / 6):
            g.box(MSB, x - 0.006, -0.1, 0, x + 0.006, -0.088, h)
    else:
        g.box(GLASS, -w / 2 + p, -0.01, p, w / 2 - p, 0.01, h - p)
    return g


@kit("DoorFrame", "Doors", "opening centre, floor level, wall centre line", "timber door frame (chaukhat) 70 x 100 mm")
def door_frame(lod=0, w=0.9, h=2.1, t=0.115):
    g = Geo()
    d = max(0.1, t * 0.6) / 2
    g.box(WOOD, -w / 2, -d, 0, -w / 2 + 0.07, d, h); g.box(WOOD, w / 2 - 0.07, -d, 0, w / 2, d, h)
    g.box(WOOD, -w / 2, -d, h - 0.07, w / 2, d, h)
    return g


@kit("DoorLeaf", "Doors", "hinge edge, bottom; leaf extends along +X", "door leaves: wood flush/panelled, glazed, PVC, steel, MS grill")
def door_leaf(lod=0, w=0.9, h=2.1, style="wood"):
    g = Geo()
    lw, lh, t = w - 0.14, h - 0.08, 0.035
    mat = {"wood": WOOD, "main": WOOD, "pvc": PLW, "steel": STEEL, "glazed": WOOD, "grill": MSB}[style]
    if style == "glazed":
        s = 0.09
        g.box(mat, 0, -t / 2, 0.01, s, t / 2, lh); g.box(mat, lw - s, -t / 2, 0.01, lw, t / 2, lh)
        g.box(mat, s, -t / 2, 0.01, lw - s, t / 2, 0.2); g.box(mat, s, -t / 2, lh - s, lw - s, t / 2, lh)
        g.box(mat, s, -t / 2, 0.95, lw - s, t / 2, 1.03)
        g.box(GLASS, s, -0.004, 0.2, lw - s, 0.004, 0.95); g.box(GLASS, s, -0.004, 1.03, lw - s, 0.004, lh - s)
    elif style == "grill":
        f = 0.04
        g.box(mat, 0, -0.015, 0.01, f, 0.015, lh); g.box(mat, lw - f, -0.015, 0.01, lw, 0.015, lh)
        g.box(mat, 0, -0.015, 0.01, lw, 0.015, 0.01 + f); g.box(mat, 0, -0.015, lh - f, lw, 0.015, lh)
        g.box(mat, 0, -0.015, 1.0, lw, 0.015, 1.04)
        for i in range(1, 8):
            x = lw * i / 8
            g.box(mat, x - 0.007, -0.007, 0.05, x + 0.007, 0.007, lh - f)
    else:
        g.box(mat, 0, -t / 2, 0.01, lw, t / 2, lh)
        if style in ("main", "wood") and lod == 0:
            for z0, z1 in ((0.15, 0.95), (1.15, lh - 0.15)):
                for y in (-t / 2 - 0.006, t / 2):
                    g.box(mat, 0.12, y, z0, lw - 0.12, y + 0.006, z1)
        if style == "steel" and lod == 0:
            for z in (0.5, 1.0, 1.5):
                g.box(mat, 0.05, -t / 2 - 0.01, z, lw - 0.05, t / 2 + 0.01, z + 0.04)
        if style == "pvc" and lod == 0:
            g.box(PLB, lw * 0.25, -t / 2 - 0.003, 0.15, lw * 0.75, t / 2 + 0.003, 0.35)
    if lod == 0 and style != "grill":
        for y in (-t / 2 - 0.03, t / 2):
            g.box(STEEL, lw - 0.1, y, 0.98, lw - 0.06, y + 0.03, 1.02)
    return g


@kit("Railing_MS", "Railings", "start point, centre line, finished floor; runs along +X",
     "black MS balcony railing: posts, top/bottom rails, balusters, diamond lattice band")
def railing_ms(lod=0, L=1.0, h=1.0):
    g = Geo()
    nposts = max(2, int(math.ceil(L / 1.0)) + 1)
    for i in range(nposts):
        x = min(L - 0.02, max(0.02, L * i / (nposts - 1)))
        g.box(MSB, x - 0.02, -0.02, 0, x + 0.02, 0.02, h)
    g.box(MSB, 0, -0.03, h - 0.04, L, 0.03, h)
    if lod == 2:
        g.box(MSB, 0, -0.004, 0.1, L, 0.004, h - 0.04)
        return g
    g.box(MSB, 0, -0.015, 0.08, L, 0.015, 0.11)
    g.box(MSB, 0, -0.012, 0.45, L, 0.012, 0.47); g.box(MSB, 0, -0.012, 0.62, L, 0.012, 0.64)
    step = 0.11 if lod == 0 else 0.33
    n = max(1, int(L / step))
    for i in range(1, n):
        x = L * i / n
        g.box(MSB, x - 0.006, -0.006, 0.11, x + 0.006, 0.006, 0.45)
        g.box(MSB, x - 0.006, -0.006, 0.64, x + 0.006, 0.006, h - 0.04)
    if lod == 0:
        m = max(1, int(L / 0.15))
        dx = L / m
        for i in range(m):
            x0 = i * dx
            g.beam(MSB, (x0, 0, 0.47), (x0 + dx, 0, 0.62), 0.01, 0.01, up=(0, 1, 0))
            g.beam(MSB, (x0 + dx, 0, 0.47), (x0, 0, 0.62), 0.01, 0.01, up=(0, 1, 0))
    else:
        g.box(MSB, 0, -0.003, 0.47, L, 0.003, 0.62)
    return g


@kit("Chajja", "Sunshades", "centre of the wall face at the chajja's wall line, bottom; projects to -Y",
     "RCC chajja sunshade, 450 mm projection, sloped top")
def chajja(lod=0, w=1.5, proj=0.45, t=0.08):
    g = Geo()
    P = [(-w / 2, -proj, 0), (w / 2, -proj, 0), (w / 2, 0, 0), (-w / 2, 0, 0),
         (-w / 2, -proj, t - 0.035), (w / 2, -proj, t - 0.035), (w / 2, 0, t), (-w / 2, 0, t)]
    g.hexa(EXT, P)
    return g


@kit("WaterTank_1000L", "Roof", "base centre", "1000 L black polyethylene overhead tank with ribs, dome, lid, outlet")
def water_tank(lod=0):
    g = Geo()
    n = {0: 20, 1: 10, 2: 6}.get(lod, 6)
    g.cyl(PLB, (0, 0, 0), 0.55, 1.2, n=n)
    g.cyl(PLB, (0, 0, 1.2), 0.55, 0.15, n=n, r_top=0.26, start_cap=False)
    if lod <= 1:
        g.cyl(PLB, (0, 0, 1.35), 0.24, 0.06, n=n)
    if lod == 0:
        for z in (0.3, 0.6, 0.9):
            g.cyl(PLB, (0, 0, z), 0.565, 0.04, n=n)
        g.cyl(PLW, (0.5, 0, 0.12), 0.025, 0.35, n=8, axis=(1, 0, 0))
    return g


@kit("SolarHeater", "Roof", "front-left foot, roof level", "evacuated-tube solar water heater: 15 tubes, tank, frame")
def solar_heater(lod=0):
    g = Geo()
    W, ang, Lt = 2.0, math.radians(35), 1.7
    d = (0, math.cos(ang), math.sin(ang))
    nt = 15 if lod == 0 else 5
    for i in range(nt):
        x = 0.1 + (W - 0.2) * (i + 0.5) / nt
        if lod == 0:
            g.cyl(GLASS, (x, 0.05, 0.3), 0.029, Lt, n=6, axis=d)
        else:
            g.box(GLASS, x - 0.12, 0.0, 0.3, x + 0.12, 1.4, 1.3)
    top = (0, 0.05 + Lt * d[1], 0.3 + Lt * d[2])
    g.cyl(STEEL, (0, top[1] + 0.1, top[2] + 0.05), 0.22, W, n=12 if lod == 0 else 6, axis=(1, 0, 0))
    for x in (0.05, W - 0.05):
        g.beam(STEEL, (x, 0, 0), (x, top[1] + 0.1, top[2]), 0.04, 0.04)
        g.beam(STEEL, (x, top[1] + 0.1, 0), (x, top[1] + 0.1, top[2]), 0.04, 0.04)
        g.beam(STEEL, (x, 0, 0.3), (x, 0.05, 0.3), 0.04, 0.04)
    return g


@kit("DishAntenna", "Roof", "pole base", "DTH dish on a short mast")
def dish(lod=0):
    g = Geo()
    g.cyl(STEEL, (0, 0, 0), 0.025, 0.6, n=8)
    g.cyl(PLW, (0, -0.05, 0.75), 0.32, 0.1, n=16 if lod == 0 else 8, axis=(0, -0.6, 0.3), r_top=0.03)
    if lod == 0:
        g.beam(STEEL, (0, -0.05, 0.6), (0, -0.45, 0.85), 0.02, 0.02)
        g.box(PLB, -0.03, -0.5, 0.82, 0.03, -0.42, 0.9)
    return g


@kit("AC_Outdoor", "Utilities", "back centre bottom (against the wall), unit faces -Y",
     "split AC outdoor condenser with fan grille and wall brackets")
def ac_outdoor(lod=0, brackets=True):
    g = Geo()
    g.box(PLW, -0.4, -0.29, 0, 0.4, 0, 0.55)
    if lod <= 1:
        g.disc_ring(MSB, (-0.1, -0.292, 0.275), 0.02, 0.2, axis=(0, -1, 0), n=16 if lod == 0 else 8)
    if lod == 0:
        for z in range(6):
            g.box(MSB, 0.18, -0.293, 0.1 + z * 0.06, 0.36, -0.29, 0.12 + z * 0.06)
        if brackets:
            for x in (-0.3, 0.3):
                g.box(STEEL, x - 0.02, -0.4, -0.04, x + 0.02, 0, 0)
                g.beam(STEEL, (x, 0, -0.35), (x, -0.38, -0.04), 0.03, 0.03, up=(1, 0, 0))
        g.cyl(PLW, (0.42, -0.1, 0.1), 0.012, 0.3, n=6, axis=(1, 0, 0.6))
    return g


@kit("WindowAC", "Utilities", "back centre bottom", "window air conditioner (alternative to split)")
def window_ac(lod=0):
    g = Geo()
    g.box(PLW, -0.33, -0.45, 0, 0.33, 0.25, 0.43)
    g.box(MSB, -0.3, -0.452, 0.05, 0.3, -0.45, 0.38)
    return g


@kit("AC_Indoor", "Fixtures", "back centre bottom, faces -Y", "split AC indoor unit")
def ac_indoor(lod=0):
    g = Geo()
    g.box(PLW, -0.45, -0.22, 0, 0.45, 0, 0.3)
    g.box(PLB, -0.4, -0.225, 0.03, 0.4, -0.215, 0.07)
    return g


@kit("CeilingFan", "Fixtures", "ceiling point (z = 0 at ceiling, hangs down)", "3-blade ceiling fan with downrod")
def ceiling_fan(lod=0):
    g = Geo()
    g.cyl(PLW, (0, 0, -0.02), 0.06, 0.02, n=10)
    g.cyl(PLW, (0, 0, -0.32), 0.012, 0.3, n=6)
    g.cyl(PLW, (0, 0, -0.42), 0.1, 0.1, n=14)
    for k in range(3):
        a = 2 * math.pi * k / 3
        d = (math.cos(a), math.sin(a), 0)
        g.beam(PLW, (d[0] * 0.09, d[1] * 0.09, -0.39), (d[0] * 0.64, d[1] * 0.64, -0.39), 0.11, 0.008)
    return g


@kit("TubeLight", "Fixtures", "wall mount centre, faces -Y", "LED batten tube light")
def tube_light(lod=0):
    g = Geo()
    g.box(PLW, -0.61, -0.05, -0.02, 0.61, 0, 0.02)
    g.cyl(GLASS, (-0.58, -0.035, 0), 0.014, 1.16, n=6, axis=(1, 0, 0))
    return g


@kit("SwitchBoard", "Fixtures", "back centre bottom, faces -Y", "modular switch board with 6 switches")
def switchboard(lod=0):
    g = Geo()
    g.box(PLW, -0.12, -0.035, 0, 0.12, 0, 0.13)
    for i in range(6):
        x = -0.09 + i * 0.036
        g.box(PLB, x - 0.012, -0.04, 0.05, x + 0.012, -0.035, 0.09)
    return g


@kit("Geyser", "Fixtures", "back centre bottom, faces -Y", "15 L storage water heater with pipes")
def geyser(lod=0):
    g = Geo()
    g.cyl(PLW, (0, -0.2, 0.1), 0.18, 0.5, n=14)
    g.cyl(STEEL, (-0.06, -0.2, -0.2), 0.012, 0.3, n=6); g.cyl(STEEL, (0.06, -0.2, -0.2), 0.012, 0.3, n=6)
    return g


@kit("WashBasin", "Fixtures", "back centre at basin top height 0.85 m, faces -Y", "wall-hung wash basin, pillar tap, mirror")
def wash_basin(lod=0):
    g = Geo()
    g.box(CER, -0.25, -0.42, 0.7, 0.25, 0, 0.85, skip=("top",))
    g.box(CER, -0.2, -0.38, 0.75, 0.2, -0.04, 0.76)
    g.cyl(STEEL, (0, -0.05, 0.85), 0.015, 0.12, n=6)
    g.beam(STEEL, (0, -0.05, 0.96), (0, -0.15, 0.96), 0.02, 0.02)
    g.box(GLASS, -0.22, -0.012, 1.1, 0.22, 0, 1.7)
    g.box(CER, -0.06, -0.15, 0.25, 0.06, -0.02, 0.7)
    return g


@kit("ShowerSet", "Fixtures", "wall point at 0 height, faces -Y", "shower head, mixer, bucket tap")
def shower_set(lod=0):
    g = Geo()
    g.cyl(STEEL, (0, -0.03, 0.9), 0.015, 1.15, n=6)
    g.beam(STEEL, (0, -0.03, 2.05), (0, -0.3, 2.05), 0.02, 0.02)
    g.cyl(STEEL, (0, -0.3, 2.0), 0.08, 0.04, n=10)
    g.box(STEEL, -0.08, -0.07, 0.95, 0.08, 0, 1.05)
    g.beam(STEEL, (0, -0.03, 0.55), (0, -0.15, 0.55), 0.025, 0.025)
    return g


@kit("ExhaustFan", "Fixtures", "opening centre", "exhaust fan for the bathroom ventilator")
def exhaust_fan(lod=0):
    g = Geo()
    g.disc_ring(PLW, (0, 0.02, 0.225), 0.03, 0.15, axis=(0, 1, 0), n=12)
    g.cyl(PLW, (0, 0.0, 0.225), 0.16, 0.06, n=12, axis=(0, 1, 0))
    return g


@kit("KitchenStove", "Kitchen", "centre bottom", "2-burner steel gas stove")
def gas_stove(lod=0):
    g = Geo()
    g.box(STEEL, -0.35, -0.22, 0, 0.35, 0.22, 0.1)
    for x in (-0.17, 0.17):
        g.cyl(PLB, (x, 0, 0.1), 0.08, 0.02, n=10)
    return g


@kit("LPGCylinder", "Kitchen", "base centre", "14.2 kg domestic LPG cylinder")
def lpg(lod=0):
    g = Geo()
    g.cyl(RED, (0, 0, 0), 0.155, 0.6, n=14)
    g.cyl(RED, (0, 0, 0.6), 0.155, 0.07, n=14, r_top=0.08)
    g.cyl(STEEL, (0, 0, 0.67), 0.08, 0.1, n=10)
    return g


@kit("Fridge", "Kitchen", "back centre bottom, faces -Y", "single-door refrigerator")
def fridge(lod=0):
    g = Geo()
    g.box(PLW, -0.3, -0.65, 0, 0.3, 0, 1.55)
    g.box(STEEL, 0.22, -0.68, 0.9, 0.25, -0.65, 1.35)
    g.box(PLB, -0.3, -0.651, 1.15, 0.3, -0.648, 1.16)
    return g


@kit("ROPurifier", "Kitchen", "back centre bottom, faces -Y", "wall-mounted RO water purifier")
def ro(lod=0):
    g = Geo()
    g.box(PLW, -0.18, -0.25, 0, 0.18, 0, 0.45)
    g.box(PLB, -0.12, -0.255, 0.25, 0.12, -0.25, 0.38)
    g.cyl(STEEL, (0, -0.27, -0.05), 0.01, 0.06, n=6)
    return g


@kit("Microwave", "Kitchen", "centre bottom, faces -Y", "microwave oven")
def microwave(lod=0):
    g = Geo()
    g.box(PLB, -0.25, -0.18, 0, 0.25, 0.18, 0.28)
    g.box(GLASS, -0.22, -0.182, 0.04, 0.08, -0.18, 0.24)
    return g


@kit("WashingMachine", "Utilities", "back centre bottom, faces -Y", "front-load washing machine")
def washing_machine(lod=0):
    g = Geo()
    g.box(PLW, -0.3, -0.6, 0, 0.3, 0, 0.85)
    g.disc_ring(STEEL, (0, -0.601, 0.4), 0.14, 0.2, axis=(0, -1, 0), n=16)
    g.disc_ring(GLASS, (0, -0.601, 0.4), 0.0, 0.14, axis=(0, -1, 0), n=16)
    return g


@kit("ShoeRack", "Furniture", "back centre bottom, faces -Y", "steel 4-tier shoe rack")
def shoe_rack(lod=0):
    g = Geo()
    for x in (-0.4, 0.38):
        for y in (-0.3, -0.02):
            g.box(STEEL, x, y, 0, x + 0.02, y + 0.02, 0.8)
    for z in (0.05, 0.3, 0.55, 0.78):
        g.box(STEEL, -0.4, -0.3, z, 0.4, 0, z + 0.015)
    return g


@kit("NoticeBoard", "Furniture", "back centre bottom, faces -Y", "pin-up notice board")
def notice_board(lod=0):
    g = Geo()
    g.box(WOOD, -0.45, -0.025, 0, 0.45, 0, 0.6)
    g.box(FAB, -0.42, -0.03, 0.03, 0.42, -0.025, 0.57)
    return g


@kit("FireExtinguisher", "Fixtures", "base centre", "ABC fire extinguisher on wall bracket")
def extinguisher(lod=0):
    g = Geo()
    g.cyl(RED, (0, -0.1, 0), 0.08, 0.45, n=10)
    g.cyl(PLB, (0, -0.1, 0.45), 0.03, 0.08, n=6)
    g.box(STEEL, -0.05, -0.02, 0.2, 0.05, 0, 0.3)
    return g


@kit("Curtain", "Furniture", "rod centre, faces -Y", "window curtain with rod")
def curtain(lod=0, w=1.4, h=1.7):
    g = Geo()
    g.cyl(STEEL, (-w / 2 - 0.1, -0.08, 0), 0.012, w + 0.2, n=6, axis=(1, 0, 0))
    for k, x0 in enumerate((-w / 2 - 0.05, w / 2 - 0.4)):
        for i in range(4):
            x = x0 + i * 0.11
            g.box(FAB, x, -0.1 - (0.02 if i % 2 else 0), -h, x + 0.11, -0.08 - (0.02 if i % 2 else 0), -0.02)
    return g


@kit("ReceptionCounter", "Furniture", "front-left corner bottom", "reception counter with granite top")
def reception_counter(lod=0):
    g = Geo()
    g.box(WOOD, 0, 0, 0, 1.8, 0.55, 1.0)
    g.box(WOOD, 1.25, 0.55, 0, 1.8, 1.4, 1.0)
    g.box(GRAN, -0.03, -0.05, 1.0, 1.83, 0.6, 1.04); g.box(GRAN, 1.22, 0.6, 1.0, 1.83, 1.43, 1.04)
    return g


@kit("WallShelf", "Furniture", "back centre bottom, faces -Y", "wall shelf (kitchen / study)")
def wall_shelf(lod=0, w=1.0):
    g = Geo()
    g.box(WOOD, -w / 2, -0.3, 0, w / 2, 0, 0.025)
    return g


@kit("Ladder", "Roof", "base centre, against the wall, rungs face -Y", "MS cat ladder")
def ladder(lod=0, h=3.5):
    g = Geo()
    for x in (-0.22, 0.2):
        g.box(STEEL, x, -0.12, 0, x + 0.02, -0.08, h)
    n = int(h / 0.3)
    for i in range(1, n + 1):
        g.cyl(STEEL, (-0.22, -0.1, i * 0.3), 0.012, 0.44, n=6, axis=(1, 0, 0))
    for z in (0.5, h - 0.4):
        for x in (-0.22, 0.2):
            g.box(STEEL, x, -0.12, z, x + 0.02, 0, z + 0.03)
    return g


@kit("MeterBox", "Utilities", "back centre bottom, faces -Y", "electricity meter box (PSPCL style, generic)")
def meter_box(lod=0):
    g = Geo()
    g.box(STEEL, -0.25, -0.18, 0, 0.25, 0, 0.6)
    g.box(GLASS, -0.08, -0.182, 0.35, 0.08, -0.18, 0.48)
    g.cyl(PLB, (0.2, -0.09, 0.6), 0.02, 0.6, n=6)
    return g


@kit("ElectricPole", "Utilities", "base centre", "9 m RCC street pole with cross arm and insulators")
def electric_pole(lod=0):
    g = Geo()
    b, t, H = 0.14, 0.08, 9.0
    P = [(-b, -b, 0), (b, -b, 0), (b, b, 0), (-b, b, 0), (-t, -t, H), (t, -t, H), (t, t, H), (-t, t, H)]
    g.hexa(CONC, P)
    g.box(STEEL, -0.8, -0.04, H - 0.5, 0.8, 0.04, H - 0.42)
    if lod == 0:
        for x in (-0.7, 0.0, 0.7):
            g.cyl(CER, (x, 0, H - 0.42), 0.04, 0.12, n=8)
    return g


@kit("Signboard", "Signage", "back centre bottom, faces -Y", "PG name board on MS frame (texture slot 'Signboard')")
def signboard(lod=0, w=2.4, h=0.75):
    g = Geo()
    g.box(MSB, -w / 2 - 0.03, -0.16, -0.03, w / 2 + 0.03, -0.12, h + 0.03)
    g.box(SIGN, -w / 2, -0.165, 0, w / 2, -0.16, h)
    if lod == 0:
        for x in (-w / 2 + 0.2, w / 2 - 0.2):
            g.box(MSB, x - 0.02, -0.12, h * 0.3, x + 0.02, 0, h * 0.3 + 0.04)
            g.box(MSB, x - 0.02, -0.12, h * 0.7, x + 0.02, 0, h * 0.7 + 0.04)
    return g


@kit("Gate_Sliding", "Gates", "closed-position left bottom; slides along +X", "MS sliding gate with spear bars")
def gate_sliding(lod=0, w=3.6, h=1.5):
    g = Geo()
    f = 0.05
    g.box(MSB, 0, -0.025, 0.06, w, 0.025, 0.06 + f); g.box(MSB, 0, -0.025, h - f, w, 0.025, h)
    g.box(MSB, 0, -0.025, 0.06, f, 0.025, h); g.box(MSB, w - f, -0.025, 0.06, w, 0.025, h)
    g.box(MSB, 0, -0.02, h * 0.55, w, 0.02, h * 0.55 + 0.04)
    step = 0.1 if lod == 0 else 0.3
    n = int(w / step)
    for i in range(1, n):
        x = w * i / n
        g.box(MSB, x - 0.008, -0.008, 0.06, x + 0.008, 0.008, h + (0.08 if lod == 0 else 0))
        if lod == 0:
            g.cyl(MSB, (x, 0, h + 0.08), 0.02, 0.07, n=4, r_top=0.0)
    for x in (0.4, w - 0.4):
        g.cyl(STEEL, (x - 0.06, 0, 0.06), 0.06, 0.04, n=10, axis=(1, 0, 0))
    return g


@kit("Gate_Pedestrian", "Gates", "hinge edge bottom; leaf along +X", "MS pedestrian wicket gate")
def gate_ped(lod=0, w=1.0, h=1.5):
    return gate_sliding(lod=lod, w=w, h=h)


@kit("GatePillar", "Gates", "base centre", "plastered gate pillar with granite cap and lamp")
def gate_pillar(lod=0, h=1.8):
    g = Geo()
    g.box(ACC, -0.225, -0.225, 0, 0.225, 0.225, h)
    g.box(GRAN, -0.275, -0.275, h, 0.275, 0.275, h + 0.08)
    if lod == 0:
        g.box(MSB, -0.08, -0.08, h + 0.08, 0.08, 0.08, h + 0.12)
        g.box(GLASS, -0.07, -0.07, h + 0.12, 0.07, 0.07, h + 0.34)
        g.box(MSB, -0.09, -0.09, h + 0.34, 0.09, 0.09, h + 0.37)
    return g


@kit("Scooter", "Vehicles", "centre bottom, faces +Y", "scooter placeholder (proportions of a 110 cc Indian scooter)")
def scooter(lod=0):
    g = Geo()
    for y in (-0.62, 0.62):
        g.cyl(RUB, (-0.05, y, 0.22), 0.22, 0.1, n=12, axis=(1, 0, 0))
    g.box(PLW, -0.18, -0.55, 0.3, 0.18, 0.55, 0.62)
    g.box(PLW, -0.2, 0.42, 0.3, 0.2, 0.62, 1.05)
    g.box(FAB, -0.16, -0.5, 0.62, 0.16, 0.25, 0.72)
    g.box(STEEL, -0.35, 0.55, 1.02, 0.35, 0.6, 1.05)
    return g


@kit("Motorcycle", "Vehicles", "centre bottom, faces +Y", "commuter motorcycle placeholder")
def motorcycle(lod=0):
    g = Geo()
    for y in (-0.68, 0.68):
        g.cyl(RUB, (-0.05, y, 0.3), 0.3, 0.09, n=12, axis=(1, 0, 0))
    g.beam(STEEL, (0, -0.68, 0.3), (0, 0.05, 0.55), 0.05, 0.05)
    g.box(PLB, -0.13, -0.15, 0.45, 0.13, 0.35, 0.75)
    g.box(FAB, -0.12, -0.55, 0.72, 0.12, 0.1, 0.8)
    g.beam(STEEL, (0, 0.68, 0.3), (0, 0.5, 0.95), 0.05, 0.05)
    g.box(STEEL, -0.38, 0.47, 0.95, 0.38, 0.52, 0.98)
    return g


@kit("DownPipe", "Utilities", "base centre", "110 mm PVC rainwater down pipe with shoe and clamps")
def down_pipe(lod=0, h=10.0):
    g = Geo()
    n = 8 if lod == 0 else 4
    g.cyl(PLW, (0, 0, 0.15), 0.055, h - 0.15, n=n)
    g.beam(PLW, (0, 0, 0.3), (0, -0.22, 0.05), 0.11, 0.11)
    if lod == 0:
        for k in range(int(h / 1.5)):
            g.cyl(PLW, (0, 0, 0.8 + k * 1.5), 0.065, 0.04, n=n)
    return g


@kit("Canopy", "Site", "front-left post base", "MS frame parking canopy with corrugated sheet")
def canopy(lod=0, L=9.4, W=4.3, h0=2.45, h1=2.7):
    g = Geo()
    for x in (0.0, 3.7, L):      # middle post beside the gate pillar, clear of the car bay and the main-door axis
        g.box(MSB, x - 0.04, -0.04, 0, x + 0.04, 0.04, h0)
    g.box(MSB, -0.04, -0.06, h0 - 0.08, L + 0.04, 0.06, h0)
    rafters = 6 if lod == 0 else 2
    for i in range(rafters + 1):
        x = L * i / rafters
        g.beam(MSB, (x, 0, h0), (x, W, h1), 0.04, 0.08)
    P = [(-0.1, -0.15, h0 + 0.04), (L + 0.1, -0.15, h0 + 0.04), (L + 0.1, W, h1 + 0.04), (-0.1, W, h1 + 0.04),
         (-0.1, -0.15, h0 + 0.06), (L + 0.1, -0.15, h0 + 0.06), (L + 0.1, W, h1 + 0.06), (-0.1, W, h1 + 0.06)]
    g.hexa(TIN, P)
    if lod == 0:
        for i in range(int(L / 0.6)):
            x = 0.3 + i * 0.6
            g.beam(TIN, (x, -0.15, h0 + 0.075), (x, W, h1 + 0.075), 0.04, 0.02)
    return g


# ---------------------------------------------------------------------------------------------- walls
def _wall_axis(rect):
    x0, y0, x1, y1 = rect
    return "x" if (x1 - x0) >= (y1 - y0) else "y"


OUTWARD = {"front": (0, -1), "rear": (0, 1), "left": (-1, 0), "right": (1, 0)}
YAW_OUT = {"front": 0.0, "rear": 180.0, "left": -90.0, "right": 90.0}


def build_wall(g, wall, lod, wall_mat_out=EXT, wall_mat_in=INT, units=True, out_list=None):
    """Wall with real openings (piers, sill and lintel blocks) and its window/door units."""
    wid, level, rect, kind, openings = wall
    L = LEVELS[level]
    x0, y0, x1, y1 = rect
    ax = _wall_axis(rect)
    a0, a1 = (x0, x1) if ax == "x" else (y0, y1)
    z0, z1 = L, L + WALL_H
    mat = wall_mat_out if kind == "ext" else wall_mat_in
    t = (y1 - y0) if ax == "x" else (x1 - x0)

    def seg(s0, s1, zb, zt):
        if s1 - s0 < 1e-4 or zt - zb < 1e-4:
            return
        if ax == "x":
            g.box(mat, s0, y0, zb, s1, y1, zt)
        else:
            g.box(mat, x0, s0, zb, x1, s1, zt)

    if lod >= 2:
        seg(a0, a1, z0, z1)
        if kind == "ext" and units:
            for (s, w, sill, h, unit, extra) in openings:
                if unit == "O":
                    continue
                c = s + w / 2
                pos = (c, y0 - 0.005, 0) if ax == "x" and wid == "front" else None
                ox, oy = OUTWARD[wid]
                if ax == "x":
                    yy = y0 - 0.004 if oy < 0 else y1 + 0.004
                    g.box(GLASS if unit in ("W", "V") else WOOD, s, yy - 0.002, L + sill, s + w, yy + 0.002, L + sill + h)
                else:
                    xx = x0 - 0.004 if ox < 0 else x1 + 0.004
                    g.box(GLASS if unit in ("W", "V") else WOOD, xx - 0.002, s, L + sill, xx + 0.002, s + w, L + sill + h)
        return

    cur = a0
    for (s, w, sill, h, unit, extra) in sorted(openings):
        seg(cur, s, z0, z1)
        seg(s, s + w, z0, L + sill)               # sill block
        seg(s, s + w, L + sill + h, z1)           # lintel block
        cur = s + w
        if not units:
            continue
        c = s + w / 2
        cx, cy = ((c, (y0 + y1) / 2) if ax == "x" else ((x0 + x1) / 2, c))
        if kind == "ext":
            yaw = YAW_OUT[wid]
        else:
            yaw = 0.0 if ax == "x" else 90.0
        if unit == "W":
            g.add_geo(kit_geo("Window_Alu", lod, w=round(w, 3), h=round(h, 3)), cx, cy, L + sill, yaw)
        elif unit == "V":
            g.add_geo(kit_geo("Ventilator", lod, w=round(w, 3), h=round(h, 3)), cx, cy, L + sill, yaw)
        elif unit in ("D", "DM", "DB", "DP", "DS"):
            g.add_geo(kit_geo("DoorFrame", lod, w=round(w, 3), h=round(h, 3), t=round(t, 3)), cx, cy, L, yaw)
            if out_list is not None:
                out_list.append(_door_leaf_placement(wid, level, rect, ax, kind, s, w, h, t, unit, extra))
        if extra.get("chajja") and kind == "ext":
            ox, oy = OUTWARD[wid]
            fx = cx + ox * t / 2
            fy = cy + oy * t / 2
            g.add_geo(kit_geo("Chajja", lod, w=round(w + 0.3, 3)), fx, fy, L + sill + h + 0.12, YAW_OUT[wid])
    seg(cur, a1, z0, z1)


def _door_leaf_placement(wid, level, rect, ax, kind, s, w, h, t, unit, extra):
    style = {"D": "wood", "DM": "main", "DB": "glazed", "DP": "pvc", "DS": "steel"}[unit]
    x0, y0, x1, y1 = rect
    if kind == "ext":
        ox, oy = OUTWARD[wid]
        # every exterior leaf opens inwards; balcony doors too (an outward leaf at 85 deg stands across
        # the 1.2 m balcony and blocks walking along it, found in the balcony clay render)
        into = (-ox, -oy)
    else:
        sgn = extra.get("into", 1)
        into = (0, sgn) if ax == "x" else (sgn, 0)
    # balcony doors in the left half hinge on the far jamb so both front rooms are mirror images and the
    # inward leaf folds against the room's inner side, clear of the study table in the corner
    far = unit == "DB" and ax == "x" and (s + w / 2) < BW / 2
    hinge_along = s + w - 0.07 if far else s + 0.07
    sign = -1.0 if far else 1.0
    if ax == "x":
        hx, hy = hinge_along, (y0 + y1) / 2 + into[1] * (t / 2 - 0.02)
        closed = (sign, 0.0)
    else:
        hx, hy = (x0 + x1) / 2 + into[0] * (t / 2 - 0.02), hinge_along
        closed = (0.0, sign)
    ang = math.radians(85)
    dx, dy = closed[0] * math.cos(ang) + into[0] * math.sin(ang), closed[1] * math.cos(ang) + into[1] * math.sin(ang)
    yaw = math.degrees(math.atan2(dy, dx))
    leaves = [{"kit": "DoorLeaf", "params": {"w": round(w, 3), "h": round(h, 3), "style": style},
               "pos": (hx, hy, LEVELS[level]), "yaw": yaw, "wall": wid, "level": level, "interactive": True}]
    if unit == "DM":     # MS safety grill door outside the main door, hinged on the other jamb, opening out
        gx = s + w - 0.07
        out = (-into[0], -into[1])
        if ax == "x":
            ghx, ghy = gx, (y0 + y1) / 2 + out[1] * (t / 2 + 0.03)
        else:
            ghx, ghy = (x0 + x1) / 2 + out[0] * (t / 2 + 0.03), gx
        cl = (-closed[0], -closed[1])
        gdx, gdy = cl[0] * math.cos(ang) + out[0] * math.sin(ang), cl[1] * math.cos(ang) + out[1] * math.sin(ang)
        leaves.append({"kit": "DoorLeaf", "params": {"w": round(w, 3), "h": round(h, 3), "style": "grill"},
                       "pos": (ghx, ghy, LEVELS[level]), "yaw": math.degrees(math.atan2(gdy, gdx)),
                       "wall": wid, "level": level, "interactive": True})
    return leaves


# ---------------------------------------------------------------------------------------------- structure
def slab(g, level, lod, hole=True, finish=FLOOR):
    L = LEVELS[level]
    zb, zt = L - SLAB, L - 0.01
    parts = [(0, 0, BW, FLOOR_LANDING_Y1), (0, CORE[3], BW, BD), (0, FLOOR_LANDING_Y1, CORE[0], CORE[3]),
             (CORE[2], FLOOR_LANDING_Y1, BW, CORE[3])] if hole else [(0, 0, BW, BD)]
    for (x0, y0, x1, y1) in parts:
        g.box(INT, x0, y0, zb, x1, y1, zt)
        if lod <= 1:
            g.box(finish, max(x0, E if x0 <= 0 else x0), max(y0, E if y0 <= 0 else y0), zt,
                  min(x1, BW - E if x1 >= BW else x1), min(y1, BD - E if y1 >= BD else y1), L)


def floor_bands(g, level, lod):
    L = LEVELS[level]
    zb, zt = L - 0.22, L + 0.05
    p = 0.075
    g.box(ACC, -p, BD - 0.01, zb, BW + p, BD + p, zt)                       # rear
    g.box(ACC, -p, -0.01, zb, 0.01, BD, zt)                                 # left
    g.box(ACC, BW - 0.01, -0.01, zb, BW + p, BD, zt)                        # right


def balcony(g, level, lod, railing=True, fascia=0.3):
    L = LEVELS[level]
    g.box(EXT, -0.1, -1.1, L - SLAB, BW + 0.1, 0.0, L - 0.01)
    g.box(ACC, -0.1, -1.1, L - fascia, BW + 0.1, -0.95, L - SLAB)        # edge drop beam
    if lod <= 1:
        g.box(FLOOR, 0.0, -1.05, L - 0.01, BW, 0.0, L)
    if railing:
        g.add_geo(kit_geo("Railing_MS", min(lod, 2), L=8.0), 0.0, -1.03, L)


def fins(g, lod):
    z0, z1 = LEVELS["F1"] - 0.3, LEVELS["T"] + PARAPET_H + 0.05
    for x0 in (-0.2, BW - 0.1):
        g.box(ACC, x0, -1.15, z0, x0 + 0.3, 0.0, z1)
    g.box(ACC, -0.2, -1.15, z1 - 0.3, BW + 0.2, -0.95, z1)                # top frame beam


def parapet(g, lod):
    L = LEVELS["T"]
    zt = L + PARAPET_H - 0.05
    t = 0.115
    g.box(EXT, 0, BD - t, L, BW, BD, zt); g.box(EXT, 0, t, L, t, BD - t, zt); g.box(EXT, BW - t, t, L, BW, BD - t, zt)
    # front: terrace extends over the balcony line; low upstand + MS railing (like the reference elevations)
    g.box(EXT, -0.1, -1.1, L - SLAB, BW + 0.1, 0.0, L - 0.01)
    g.box(ACC, -0.1, -1.1, L - 0.3, BW + 0.1, -0.95, L - SLAB)
    g.box(EXT, -0.1, -1.1, L, BW + 0.1, -0.985, L + 0.3)
    if lod <= 2:
        g.add_geo(kit_geo("Railing_MS", min(lod, 2), L=8.0, h=0.65), 0.0, -1.04, L + 0.3)
    for (x0, y0, x1, y1) in ((-0.03, BD - 0.17, BW + 0.03, BD + 0.03), (-0.03, -0.0, 0.17, BD), (BW - 0.17, 0, BW + 0.03, BD)):
        g.box(CONC, x0, y0, zt, x1, y1, zt + 0.05)
    if lod <= 1:
        g.box(TERR, E, 0.0, L - 0.01, BW - E, BD - E, L + 0.005)
        g.box(TERR, 0.0, -0.985, L - 0.01, BW, 0.0, L + 0.005)
        if lod == 0:
            for (x, y, ax) in ((2.0, BD + 0.08, (0, 1, 0)), (6.0, BD + 0.08, (0, 1, 0)), (-0.08, 12.0, (-1, 0, 0)), (BW + 0.08, 12.0, (1, 0, 0))):
                g.cyl(PLW, (x - ax[0] * 0.3, y - ax[1] * 0.3, L + 0.05), 0.04, 0.3, n=6, axis=ax)


def mumty(g, lod, door_list=None):
    L, top = LEVELS["T"], MUMTY_TOP
    x0, y0, x1, y1 = 0.0, CORE[1] - 0.23, CORE[2] + 0.23, CORE[3] + 0.23
    g.box(EXT, x0, y0, L, x1, y0 + 0.23, top)
    g.box(EXT, x0, y1 - 0.23, L, x1, y1, top)
    g.box(EXT, x0, y0 + 0.23, L, x0 + 0.23, y1 - 0.23, top)
    # east wall with the terrace door (aligned with the floor landing)
    ds, dw, dh = 4.445, 1.0, 2.1
    g.box(EXT, x1 - 0.23, y0 + 0.23, L, x1, ds, top)
    g.box(EXT, x1 - 0.23, ds + dw, L, x1, y1 - 0.23, top)
    g.box(EXT, x1 - 0.23, ds, L + dh, x1, ds + dw, top)
    if lod <= 1:
        g.add_geo(kit_geo("DoorFrame", lod, w=dw, h=dh, t=0.23), x1 - 0.115, ds + dw / 2, L, 90.0)
        g.add_geo(kit_geo("Chajja", lod, w=1.4, proj=0.6), x1, ds + dw / 2, L + dh + 0.1, 90.0)
        if door_list is not None:
            door_list.append([{"kit": "DoorLeaf", "params": {"w": dw, "h": dh, "style": "steel"},
                               "pos": (x1 - 0.115 + 0.095, ds + 0.07, L), "yaw": 5.0, "wall": "mumty", "level": "T",
                               "interactive": True}])
    g.box(INT, x0 - 0.05, y0 - 0.05, top, x1 + 0.05, y1 + 0.05, top + SLAB)
    g.box(EXT, x0 - 0.05, y0 - 0.05, top + SLAB, x1 + 0.05, y0 + 0.065, top + SLAB + 0.3)
    g.box(EXT, x0 - 0.05, y1 - 0.065, top + SLAB, x1 + 0.05, y1 + 0.05, top + SLAB + 0.3)
    g.box(EXT, x0 - 0.05, y0 + 0.065, top + SLAB, x0 + 0.065, y1 - 0.065, top + SLAB + 0.3)
    g.box(EXT, x1 - 0.065, y0 + 0.065, top + SLAB, x1 + 0.05, y1 - 0.065, top + SLAB + 0.3)
    roof = top + SLAB
    for (tx, ty) in ((0.95, 7.6), (2.35, 7.6)):
        g.box(EXT, tx - 0.6, ty - 0.35, roof, tx + 0.6, ty - 0.12, roof + 0.15)
        g.box(EXT, tx - 0.6, ty + 0.12, roof, tx + 0.6, ty + 0.35, roof + 0.15)
        g.add_geo(kit_geo("WaterTank_1000L", min(lod, 2)), tx, ty, roof + 0.15)
    if lod <= 1:
        g.add_geo(kit_geo("Ladder", lod, h=roof + 0.9 - L), x1, 8.2, L, 90.0)
        g.box(PLW, 0.9, 8.3, roof + 0.08, 2.4, 8.34, roof + 0.12)                        # tank manifold
        g.cyl(PLW, (x1 + 0.05, 8.32, L + 0.2), 0.025, roof - L - 0.08, n=6)               # supply down the wall


def stairs(g, level, lod):
    """Dog-legged RCC stair from `level` to the next level: 2 flights x 9 risers, mid landing, MS handrail."""
    L = LEVELS[level]
    a0, a1 = FLIGHT_A
    b0, b1 = FLIGHT_B
    for k in range(1, 9):
        y = FLOOR_LANDING_Y1 + (k - 1) * TREAD
        top = L + k * RISE
        g.box(CONC, a0, y, top - RISE - 0.22, a1, y + TREAD, top - 0.02)
        g.box(GRAN, a0, y - 0.02, top - 0.02, a1, y + TREAD, top)
    g.box(CONC, CORE[0], MID_LANDING_Y0, L + 9 * RISE - SLAB, CORE[2], CORE[3], L + 9 * RISE - 0.02)
    g.box(GRAN, CORE[0], MID_LANDING_Y0, L + 9 * RISE - 0.02, CORE[2], CORE[3], L + 9 * RISE)
    for k in range(1, 9):
        y1 = MID_LANDING_Y0 - (k - 1) * TREAD
        top = L + 9 * RISE + k * RISE
        g.box(CONC, b0, y1 - TREAD, top - RISE - 0.22, b1, y1, top - 0.02)
        g.box(GRAN, b0, y1 - TREAD, top - 0.02, b1, y1 + 0.02, top)
    if lod == 0:
        # handrails on the well side: sloped rails + balusters
        hr = 0.9
        for x, ys, ye, zs, ze in ((a1 - 0.03, FLOOR_LANDING_Y1, MID_LANDING_Y0, L + RISE, L + 9 * RISE),
                                  (b0 + 0.03, MID_LANDING_Y0, FLOOR_LANDING_Y1, L + 10 * RISE, L + 18 * RISE)):
            g.beam(MSB, (x, ys, zs + hr), (x, ye, ze + hr), 0.05, 0.04)
            n = 8
            for i in range(n + 1):
                f = i / n
                yy, zz = ys + (ye - ys) * f, zs + (ze - zs) * f
                g.box(MSB, x - 0.008, yy - 0.008, zz - RISE * 0.5, x + 0.008, yy + 0.008, zz + hr)
        zl = L + 9 * RISE
        g.beam(MSB, (a1 - 0.03, MID_LANDING_Y0, zl + hr), (b0 + 0.03, MID_LANDING_Y0, zl + hr), 0.05, 0.04)


def well_rail(g, level):
    L = LEVELS[level]
    x0, x1 = FLIGHT_A[1], FLIGHT_B[0]
    g.box(MSB, x0, FLOOR_LANDING_Y1 - 0.02, L + 0.88, x1, FLOOR_LANDING_Y1 + 0.02, L + 0.92)
    for x in (x0 + 0.02, (x0 + x1) / 2, x1 - 0.02):
        g.box(MSB, x - 0.008, FLOOR_LANDING_Y1 - 0.008, L, x + 0.008, FLOOR_LANDING_Y1 + 0.008, L + 0.9)


# ---------------------------------------------------------------------------------------------- groups
def build_exterior(lod=0, doors=None):
    """Exterior shell in BUILDING space. LOD0 full detail, LOD1 simplified units, LOD2 shell, LOD3 far proxy."""
    g = Geo()
    if lod >= 3:
        return far_proxy()
    # plinth + ground floor finish
    g.box(GRAN, -0.05, -0.05, 0.05, BW + 0.05, BD + 0.05, LEVELS["G"] - 0.01)
    g.box(FLOOR, E, E, LEVELS["G"] - 0.01, BW - E, BD - E, LEVELS["G"])
    for w in walls():
        if w[3] == "ext":
            build_wall(g, w, lod, out_list=doors)
    for lv in ("F1", "F2"):
        slab(g, lv, lod)
        floor_bands(g, lv, lod)
        balcony(g, lv, lod)
    slab(g, "T", lod, finish=TERR)
    floor_bands(g, "T", lod)
    parapet(g, lod)
    fins(g, lod)
    mumty(g, lod, door_list=doors)
    if lod <= 1:
        # front entrance steps (granite), signboard, AC outdoor units, downpipes, terrace equipment
        for i, (y0, y1, zt) in enumerate(((-0.6, -0.3, 0.25), (-0.3, 0.0, LEVELS["G"]))):
            g.box(GRAN, 3.2, y0, 0.05, 4.8, y1, zt)
        for (x, lv) in ((2.35, "F1"), (5.65, "F1"), (2.35, "F2"), (5.65, "F2")):
            g.add_geo(kit_geo("AC_Outdoor", lod, brackets=False), x, -0.95 + 0.29, LEVELS[lv] + 0.02, 0.0)
        for (x, y, lv, yaw) in ((1.55, BD, "F1", 180.0), (6.45, BD, "F1", 180.0), (1.55, BD, "F2", 180.0),
                                (6.45, BD, "F2", 180.0), (5.6 + 0.75, BD, "G", 180.0), (2.75, 0.0, "G", 0.0)):
            yy = y + (0.0 if yaw == 180.0 else 0.0)
            g.add_geo(kit_geo("AC_Outdoor", lod), x, yy, LEVELS[lv] + 0.5, yaw)
        for (x, y) in ((0.12, BD + 0.12), (BW - 0.12, BD + 0.12), (-0.12, 9.0), (BW + 0.12, 9.0)):
            g.add_geo(kit_geo("DownPipe", lod, h=LEVELS["T"] + 0.1), x, y, 0.0, 0.0)
        g.add_geo(kit_geo("SolarHeater", lod), 4.6, 10.6, LEVELS["T"])
        g.add_geo(kit_geo("DishAntenna", lod), BW - 0.4, 0.4, LEVELS["T"], 20.0)
        if lod == 0:
            for (y) in (10.2, 12.6):
                for x in (0.6, 3.6):
                    g.box(STEEL, x - 0.02, y - 0.02, LEVELS["T"], x + 0.02, y + 0.02, LEVELS["T"] + 1.8)
                for k in range(3):
                    g.box(STEEL, 0.6, y - 0.004 - 0.1 * k + 0.1, LEVELS["T"] + 1.7, 3.6, y + 0.004 - 0.1 * k + 0.1, LEVELS["T"] + 1.708)
            # service cable bundle up the front-left fin
            g.box(PLB, -0.05, -1.16, 0.5, -0.02, -1.13, LEVELS["F2"] + 1.2)
    return g


def far_proxy():
    """LOD3 / HLOD-equivalent: massing with the silhouette of LOD0 (block, balcony bands, fins, parapet, mumty, tanks)."""
    g = Geo()
    T = LEVELS["T"]
    g.box(EXT, 0, 0, 0.05, BW, BD, T)
    g.box(EXT, 0, 0, T, BW, 0.12, T + PARAPET_H); g.box(EXT, 0, BD - 0.12, T, BW, BD, T + PARAPET_H)
    g.box(EXT, 0, 0.12, T, 0.12, BD - 0.12, T + PARAPET_H); g.box(EXT, BW - 0.12, 0.12, T, BW, BD - 0.12, T + PARAPET_H)
    g.box(CONC, 0.12, 0.12, T + 0.01, BW - 0.12, BD - 0.12, T + 0.02)
    for lv in ("F1", "F2", "T"):
        L = LEVELS[lv]
        g.box(ACC, -0.1, -1.1, L - 0.3, BW + 0.1, 0.0, L)
        g.box(MSB, 0.0, -1.06, L, BW, -1.0, L + (0.95 if lv != "T" else 0.95))
    for x0 in (-0.2, BW - 0.1):
        g.box(ACC, x0, -1.15, LEVELS["F1"] - 0.3, x0 + 0.3, 0.0, T + PARAPET_H + 0.05)
    x0, y0, x1, y1 = 0.0, CORE[1] - 0.23, CORE[2] + 0.23, CORE[3] + 0.23
    g.box(EXT, x0, y0, T, x1, y1, MUMTY_TOP + SLAB + 0.3)
    g.box(PLB, 0.4, 7.05, MUMTY_TOP + SLAB + 0.15, 2.9, 8.15, MUMTY_TOP + SLAB + 1.5)
    # facade rhythm: window / door glass on all four faces
    for w in walls():
        if w[3] != "ext":
            continue
        wid, level, rect, kind, ops = w
        L = LEVELS[level]
        ox, oy = OUTWARD[wid]
        for (s, wd, sill, h, unit, extra) in ops:
            if unit == "O":
                continue
            m = GLASS if unit in ("W", "V", "DB") else WOOD
            if wid in ("front", "rear"):
                yy = -0.01 if oy < 0 else BD + 0.01
                g.box(m, s, yy - 0.002, L + sill, s + wd, yy + 0.002, L + sill + h)
            else:
                xx = -0.01 if ox < 0 else BW + 0.01
                g.box(m, xx - 0.002, s, L + sill, xx + 0.002, s + wd, L + sill + h)
    return g


def build_interior(doors=None):
    """Interior-only geometry in BUILDING space: partitions with door frames, stairs, bath finishes, fixtures."""
    g = Geo()
    for w in walls():
        if w[3] == "int":
            build_wall(g, w, 0, out_list=doors)
    for lv in ("G", "F1", "F2"):
        stairs(g, lv, 0)
    for lv in ("F1", "F2", "T"):
        well_rail(g, lv)
    # stair from second floor ends at the terrace landing inside the mumty: nothing else needed
    for lv in ("F1", "F2"):
        L = LEVELS[lv]
        for (y0, y1) in ((4.345, 6.6), (6.715, 8.985)):
            _bath(g, L, 4.865, y0, BW - E, y1, door_side="w")
    _bath(g, LEVELS["G"], 6.27, 11.57, BW - E, BD - E, door_side="w")
    _kitchen(g, LEVELS["G"])
    _fixtures(g)
    return g


def _bath(g, L, x0, y0, x1, y1, door_side="w"):
    g.box(BATH, x0, y0, L + 0.0, x1, y1, L + 0.012)
    d = 0.008
    g.box(BATH, x1 - d, y0, L, x1, y1, L + 2.1)                         # outer wall dado
    g.box(BATH, x0, y1 - d, L, x1, y1, L + 2.1)
    g.box(BATH, x0, y0, L, x1, y0 + d, L + 2.1)
    cx = (x0 + x1) / 2
    g.add_geo(kit_geo("WashBasin"), x0 + 0.75, y1, L, 180.0)
    g.add_geo(kit_geo("ShowerSet"), x1, y0 + 0.6, L, 90.0)
    g.add_geo(kit_geo("Geyser"), x1, y0 + 1.1, L + 1.75, 90.0)
    g.add_geo(kit_geo("SwitchBoard"), x0 + 0.06, y0 + 0.3, L + 1.2, -90.0)


def _kitchen(g, L):
    x0, y0, x1, y1 = E, 9.1, 3.135, BD - E
    h, d = 0.85, 0.6
    g.box(WOOD, x0, 10.3, L, x0 + d - 0.03, y1, L + h - 0.04)                # base cabinets (west)
    g.box(WOOD, x0 + d - 0.03, y1 - d + 0.03, L, x1 - 0.7, y1, L + h - 0.04)   # base cabinets (rear)
    g.box(GRAN, x0, 10.3, L + h - 0.04, x0 + d, y1, L + h)
    g.box(GRAN, x0 + d, y1 - d, L + h - 0.04, x1 - 0.7, y1, L + h)
    g.box(GRAN, x0, 10.3, L + h, x0 + 0.02, y1, L + h + 0.6)                  # splash back
    g.box(STEEL, 1.15, y1 - 0.52, L + h - 0.18, 1.85, y1 - 0.08, L + h + 0.002)  # sink
    g.add_geo(kit_geo("KitchenStove"), x0 + 0.3, 11.6, L + h, 90.0)
    g.add_geo(kit_geo("LPGCylinder"), x0 + 0.3, 10.05, L)
    g.add_geo(kit_geo("Fridge"), x1, 11.7, L, -90.0)
    g.add_geo(kit_geo("ROPurifier"), x1, 12.6, L + 1.2, -90.0)
    g.add_geo(kit_geo("Microwave"), x0 + 0.3, 12.8, L + h, 90.0)
    for z in (1.55, 1.95):
        g.add_geo(kit_geo("WallShelf", w=1.6), x0, 12.3, L + z, -90.0)


def _fixtures(g):
    """Fans, tube lights, switch boards, split AC indoor units, curtains, corridor equipment, reception, utility."""
    rooms_up = [("Room 01", (E, E, 3.135, 4.23)), ("Room 02", (4.865, E, BW - E, 4.23)),
                ("Room 03", (E, 9.1, 3.135, BD - E)), ("Room 04", (4.865, 9.1, BW - E, BD - E))]
    for lv in ("F1", "F2"):
        L = LEVELS[lv]
        ceil = L + WALL_H
        for name, (x0, y0, x1, y1) in rooms_up:
            cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
            g.add_geo(kit_geo("CeilingFan"), cx, cy, ceil)
            front = y0 < 1.0
            if front:
                g.add_geo(kit_geo("TubeLight"), cx, y1, L + 2.3, 180.0)
                g.add_geo(kit_geo("AC_Indoor"), x0 + 0.6 if x0 < 4 else x1 - 0.6, y1, L + 2.45, 180.0)
            else:
                g.add_geo(kit_geo("TubeLight"), cx, y0, L + 2.3, 0.0)
                g.add_geo(kit_geo("AC_Indoor"), cx, y1, L + 2.45, 180.0)
            sx = x1 if x0 < 4 else x0
            g.add_geo(kit_geo("SwitchBoard"), sx, (y0 + 0.4 if not front else y1 - 0.4), L + 1.2, 90.0 if x0 < 4 else -90.0)
        # corridor
        for y in (2.0, 7.0, 11.5):
            g.add_geo(kit_geo("TubeLight"), 3.25, y, L + 2.4, -90.0)
        g.add_geo(kit_geo("ShoeRack"), 3.25, 1.2, L, -90.0)
        g.add_geo(kit_geo("ShoeRack"), 4.75, 12.6, L, 90.0)
        g.add_geo(kit_geo("FireExtinguisher"), 3.25, 6.0, L + 1.0, -90.0)
        g.add_geo(kit_geo("NoticeBoard"), 3.25, 8.0, L + 1.3, -90.0)
    for lv in ("F1", "F2", "G"):
        L = LEVELS[lv]
        for (vy) in ((5.3 + 0.3, 7.6 + 0.3) if lv != "G" else (12.3,)):
            g.add_geo(kit_geo("ExhaustFan"), BW - E, vy, L + 2.0, 90.0)
    # ground floor
    L = LEVELS["G"]
    ceil = L + WALL_H
    for (cx, cy) in ((1.7, 2.2), (5.5, 2.2), (4.4, 6.6), (6.6, 6.6), (1.7, 11.4), (6.3, 10.3)):
        g.add_geo(kit_geo("CeilingFan"), cx, cy, ceil)
    g.add_geo(kit_geo("ReceptionCounter"), 5.6, 2.6, L)
    g.add_geo(kit_geo("NoticeBoard"), 3.25, 2.0, L + 1.3, -90.0)
    g.add_geo(kit_geo("TubeLight"), 5.5, 4.23, L + 2.4, 180.0)
    g.add_geo(kit_geo("TubeLight"), 5.5, 8.985, L + 2.4, 180.0)
    g.add_geo(kit_geo("TubeLight"), 1.7, 4.23, L + 2.4, 180.0)
    g.add_geo(kit_geo("WashingMachine"), 3.25, 11.9, L, -90.0)
    g.add_geo(kit_geo("WashingMachine"), 3.25, 12.6, L, -90.0)
    g.add_geo(kit_geo("WashBasin"), 4.75, 12.9, L, 90.0)
    g.add_geo(kit_geo("AC_Indoor"), BW - E, 2.0, L + 2.45, 90.0)
    g.add_geo(kit_geo("AC_Indoor"), 1.7, E, L + 2.45, 0.0)
    g.add_geo(kit_geo("AC_Indoor"), 6.3, BD - E, L + 2.45, 180.0)
    # curtains on the main room windows (all floors)
    for w in walls():
        wid, level, rect, kind, ops = w
        if kind != "ext":
            continue
        L = LEVELS[level]
        for (s, wd, sill, h, unit, extra) in ops:
            if unit != "W" or wd < 1.2:
                continue
            c = s + wd / 2
            if wid == "front":
                g.add_geo(kit_geo("Curtain", w=wd), c, E, L + sill + h + 0.15, 180.0)
            elif wid == "rear":
                g.add_geo(kit_geo("Curtain", w=wd), c, BD - E, L + sill + h + 0.15, 0.0)


def build_site(lod=0, leaves=None):
    """Plot paving, boundary walls, gate pillars and track, parking canopy, bays, meter box, street pole, cables. PLOT space."""
    g = Geo()
    g.box(PAVER, 0, 0, 0, PLOT_W, PLOT_D, 0.05)
    t, hs = 0.23, 1.8
    # side and rear boundary walls with coping
    for (x0, y0, x1, y1) in ((0, 0, t, PLOT_D), (PLOT_W - t, 0, PLOT_W, PLOT_D), (t, PLOT_D - t, PLOT_W - t, PLOT_D)):
        g.box(EXT, x0, y0, 0.05, x1, y1, hs)
        g.box(CONC, x0 - 0.02, y0, hs, x1 + 0.02, y1, hs + 0.05)
    # front: low wall + MS railing, gate openings (sliding 3.6 m at x 0.45..4.05, wicket 1.0 m at x 4.5..5.5)
    for (x0, x1) in ((5.95, PLOT_W - t),):
        g.box(EXT, x0, 0, 0.05, x1, t, 0.65)
        g.box(GRAN, x0, -0.02, 0.65, x1, t + 0.02, 0.7)
        g.add_geo(kit_geo("Railing_MS", min(lod, 2), L=x1 - x0, h=0.8), x0, t / 2, 0.7)
    for x in (0.225, 4.275, 5.725):
        g.add_geo(kit_geo("GatePillar", lod), x, t / 2, 0.05)
    g.box(STEEL, -3.6, -0.05, 0.05, 4.05, 0.0, 0.07)                       # sliding track (extends behind the wall)
    if lod <= 1:
        g.add_geo(kit_geo("Canopy", lod), 0.3, 0.55, 0.05)
        g.add_geo(kit_geo("MeterBox", lod), 6.8, 0.0, 0.75, 180.0)
        g.add_geo(kit_geo("Signboard", lod, w=2.6, h=0.6), 5.0, 0.55 + 0.16, 2.47, 0.0)   # PG board on the canopy fascia
        # parking bay markings
        for (x0, x1) in ((0.4, 0.5), (2.9, 3.0)):
            g.box(MARK, x0, 0.4, 0.05, x1, 4.9, 0.052)
        g.add_geo(kit_geo("ElectricPole", lod), 9.3, -1.2, 0.0)
        if lod == 0:
            # service drop: pole -> front fin at first-floor level (sagging cable)
            p0, p1 = (9.3, -1.2, 8.55), (BO[0] - 0.05, BO[1] - 1.14, 4.2)
            n = 8
            pts = []
            for i in range(n + 1):
                f = i / n
                sag = 0.6 * 4 * f * (1 - f)
                pts.append((p0[0] + (p1[0] - p0[0]) * f, p0[1] + (p1[1] - p0[1]) * f, p0[2] + (p1[2] - p0[2]) * f - sag))
            for a, b in zip(pts, pts[1:]):
                g.beam(PLB, a, b, 0.015, 0.015)
    if leaves is not None:
        leaves.append({"kit": "Gate_Sliding", "params": {"w": 3.6, "h": 1.5}, "pos": (-3.2, 0.0, 0.05), "yaw": 0.0,
                       "wall": "front_boundary", "level": "site", "interactive": True})
        leaves.append({"kit": "Gate_Pedestrian", "params": {"w": 1.0, "h": 1.5}, "pos": (4.5, 0.06, 0.05), "yaw": 85.0,
                       "wall": "front_boundary", "level": "site", "interactive": True})
    return g


# ---------------------------------------------------------------------------------------------- existing assets
EXISTING = {
    "bed":          ("/Game/FreeFurniturePack/Meshes/SM_Military_Bed_2", ("len", 1.95), "long_y"),
    "cupboard":     ("/Game/FreeFurniturePack/Meshes/SM_Classic_Cupboard", ("h", 1.9), None),
    "study_table":  ("/Game/FreeFurniturePack/Meshes/SM_Old_Table", ("len", 1.0), None),
    "study_chair":  ("/Game/FreeFurniturePack/Meshes/SM_Old_Chair", ("h", 0.9), None),
    "office_desk":  ("/Game/FreeFurniturePack/Meshes/SM_Modern_Table", ("len", 1.4), None),
    "office_chair": ("/Game/FreeFurniturePack/Meshes/SM_Modern_Office_chair", ("h", 1.05), None),
    "sofa":         ("/Game/FreeFurniturePack/Meshes/SM_Modern_Sofa_1", ("len", 2.0), None),
    "coffee_table": ("/Game/FreeFurniturePack/Meshes/SM_Coffee_Table", ("len", 0.9), None),
    "dining_table": ("/Game/FreeFurniturePack/Meshes/SM_Classic_table", ("len", 1.8), "long_y"),
    "dining_chair": ("/Game/FreeFurniturePack/Meshes/SM_Classic_chair", ("h", 0.95), None),
    "toilet":       ("/Game/FreeFurniturePack/Meshes/SM_Toilet", ("h", 0.8), None),
    "bucket":       ("/Game/Watermills/Meshes/SM_Bucket", ("h", 0.32), None),
    "planter":      ("/Game/TMBackyardPack2/Backyard/meshes/Planter01/SM_Planter01", ("h", 0.55), None),
    "window_ac":    ("/Game/ModularBuildingSet/Meshes/Building_Deco/deco_windows_airconditioning", ("len", 0.66), None),
}


def furniture():
    """(existing key, plot-space centre x, y, floor z, yaw) for interior props; mirrored for right-hand rooms."""
    out = []

    def P(key, bx, by, lv, yaw=0.0):
        out.append((key, bx + BO[0], by + BO[1], LEVELS[lv], yaw))

    def mirror(items):
        return [(k, BW - x, y, lv, 180.0 - yaw) for (k, x, y, lv, yaw) in items]

    front_room = [("bed", 0.75, 3.15, None, 0.0), ("bed", 2.62, 1.9, None, 0.0), ("study_table", 0.58, 1.5, None, 90.0),
                  ("study_chair", 1.05, 1.5, None, -90.0), ("cupboard", 1.75, 3.95, None, 0.0)]
    rear_room = [("bed", 0.75, 10.2, None, 0.0), ("bed", 0.75, 12.6, None, 0.0), ("study_table", 2.8, 11.5, None, -90.0),
                 ("study_chair", 2.35, 11.5, None, 90.0), ("study_table", 2.8, 12.7, None, -90.0),
                 ("study_chair", 2.35, 12.7, None, 90.0), ("cupboard", 1.8, 13.45, None, 0.0)]
    for lv in ("F1", "F2"):
        for items in (front_room, rear_room):
            for (k, x, y, _, yaw) in items:
                P(k, x, y, lv, yaw)
            for (k, x, y, _, yaw) in mirror([(k, x, y, None, yaw) for (k, x, y, _, yaw) in items]):
                P(k, x, y, lv, yaw)
        for (y0, y1) in ((4.345, 6.6), (6.715, 8.985)):
            P("toilet", BW - E - 0.35, y1 - 0.45, lv, 90.0)
            P("bucket", BW - E - 0.35, y0 + 0.45, lv)
    # ground floor
    P("office_desk", 1.7, 1.7, "G", 0.0); P("office_chair", 1.7, 1.1, "G", 0.0)
    P("study_chair", 1.3, 2.5, "G", 180.0); P("study_chair", 2.1, 2.5, "G", 180.0)
    P("cupboard", 0.6, 3.5, "G", 90.0)
    P("sofa", 7.25, 1.4, "G", -90.0); P("coffee_table", 6.4, 1.4, "G", 0.0)
    P("planter", 3.6, 0.6, "G")
    for tx in (4.6, 6.6):
        P("dining_table", tx, 6.6, "G", 0.0)
        for dy in (-0.6, 0.0, 0.6):
            P("dining_chair", tx - 0.65, 6.6 + dy, "G", 90.0)
            P("dining_chair", tx + 0.65, 6.6 + dy, "G", -90.0)
    P("bed", 7.3, 10.2, "G", 0.0); P("bed", 5.35, 12.4, "G", 0.0)
    P("study_table", 5.4, 10.0, "G", 90.0); P("study_chair", 5.85, 10.0, "G", -90.0)
    P("toilet", 7.45, 13.2, "G", 90.0); P("bucket", 6.7, 13.4, "G")
    return out


def lights():
    """Interior rect lights (tube-light positions), plot space, cm later."""
    out = []
    for lv in ("F1", "F2"):
        L = LEVELS[lv] + WALL_H - 0.05
        for (cx, cy) in ((1.68, 2.2), (6.32, 2.2), (1.68, 11.4), (6.32, 11.4), (4.0, 2.5), (4.0, 7.0), (4.0, 11.5),
                         (6.3, 5.5), (6.3, 7.85), (1.68, 7.0)):
            out.append((cx + BO[0], cy + BO[1], L))
    L = LEVELS["G"] + WALL_H - 0.05
    for (cx, cy) in ((1.7, 2.2), (5.5, 2.2), (5.5, 6.6), (1.7, 11.4), (4.0, 11.4), (6.3, 10.3), (7.0, 12.6), (1.68, 7.0)):
        out.append((cx + BO[0], cy + BO[1], L))
    return out


def mannequins():
    """Scale figures (plot space): name, x, y, z, yaw, group ('exterior' | 'interior')."""
    return [("gate", 5.0, 1.6, 0.05, 200.0, "exterior"),
            ("court", 7.6, 3.4, 0.05, 250.0, "exterior"),
            ("balcony_f1", 2.4 + BO[0], -0.55 + BO[1], LEVELS["F1"], 180.0, "exterior"),
            ("terrace", 5.6 + BO[0], 6.0 + BO[1], LEVELS["T"], 160.0, "exterior"),
            ("bedroom_f1", 1.7 + BO[0], 2.6 + BO[1], LEVELS["F1"], 200.0, "interior"),
            ("corridor_f1", 4.0 + BO[0], 6.5 + BO[1], LEVELS["F1"], 180.0, "interior"),
            ("stair_landing_f1", 1.6 + BO[0], 8.4 + BO[1], LEVELS["G"] + 9 * RISE, 90.0, "interior"),
            ("dining", 5.6 + BO[0], 5.2 + BO[1], LEVELS["G"], 150.0, "interior")]


def door_leaves():
    """Interactive leaves (separate actors), plot space."""
    raw = []
    build_exterior(0, doors=raw)
    build_interior(doors=raw)
    flat = [d for grp in raw for d in grp]
    for d in flat:
        d["pos"] = (d["pos"][0] + BO[0], d["pos"][1] + BO[1], d["pos"][2])
    site = []
    build_site(0, leaves=site)
    return flat + site


def exterior_in_plot(lod):
    g = Geo()
    g.add_geo(build_exterior(lod), BO[0], BO[1], 0.0)
    return g


def interior_in_plot():
    g = Geo()
    g.add_geo(build_interior(), BO[0], BO[1], 0.0)
    return g


# ---------------------------------------------------------------------------------------------- floor plans (SVG)
def floor_plan_svg(level_key, path):
    """Plan view of one level from the same wall data (walls, openings, room labels, stair)."""
    sc, pad = 40.0, 40.0
    W, H = PLOT_W * sc + 2 * pad, PLOT_D * sc + 2 * pad + 40
    def X(x): return pad + x * sc
    def Y(y): return pad + 30 + y * sc       # road at the top of the drawing
    lv = {"G": "G", "F": "F1"}[level_key]
    out = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" font-family="Arial" font-size="11">' % (W, H),
           '<rect width="100%" height="100%" fill="white"/>',
           '<text x="%d" y="22" font-size="15" font-weight="bold">PG_001 %s (game layout, metres; road at top)</text>' %
           (pad, "ground floor" if lv == "G" else "typical upper floor (F1 = F2)")]
    out.append('<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" fill="none" stroke="#999" stroke-dasharray="6,4"/>' %
               (X(0), Y(0), PLOT_W * sc, PLOT_D * sc))
    def rect(x0, y0, x1, y1, fill, stroke="none"):
        out.append('<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" fill="%s" stroke="%s"/>' %
                   (X(x0), Y(y0), (x1 - x0) * sc, (y1 - y0) * sc, fill, stroke))
    ox, oy = BO
    for name, (x0, y0, x1, y1) in ROOMS["G" if lv == "G" else "F"]:
        rect(x0 + ox, y0 + oy, x1 + ox, y1 + oy, "#f3efe6" if "Room" not in name else "#e3edf6")
        out.append('<text x="%.1f" y="%.1f" text-anchor="middle">%s</text>' % (X((x0 + x1) / 2 + ox), Y((y0 + y1) / 2 + oy), name))
        out.append('<text x="%.1f" y="%.1f" text-anchor="middle" fill="#666" font-size="9">%.2f x %.2f</text>' %
                   (X((x0 + x1) / 2 + ox), Y((y0 + y1) / 2 + oy) + 12, x1 - x0, y1 - y0))
    for w in walls():
        wid, level, (x0, y0, x1, y1), kind, ops = w
        if level != lv:
            continue
        ax = _wall_axis((x0, y0, x1, y1))
        a0, a1 = (x0, x1) if ax == "x" else (y0, y1)
        cur = a0
        for (s, wd, sill, h, unit, extra) in sorted(ops):
            if ax == "x":
                rect(cur + ox, y0 + oy, s + ox, y1 + oy, "#222")
                rect(s + ox, y0 + oy, s + wd + ox, y1 + oy, {"W": "#6ab0de", "V": "#9ccbe8", "O": "none"}.get(unit, "#c58b4c"))
            else:
                rect(x0 + ox, cur + oy, x1 + ox, s + oy, "#222")
                rect(x0 + ox, s + oy, x1 + ox, s + wd + oy, {"W": "#6ab0de", "V": "#9ccbe8", "O": "none"}.get(unit, "#c58b4c"))
            cur = s + wd
        if ax == "x":
            rect(cur + ox, y0 + oy, a1 + ox, y1 + oy, "#222")
        else:
            rect(x0 + ox, cur + oy, x1 + ox, a1 + oy, "#222")
    for k in range(9):
        y = FLOOR_LANDING_Y1 + k * TREAD
        out.append('<line x1="%.1f" y1="%.1f" x2="%.1f" y2="%.1f" stroke="#888"/>' % (X(FLIGHT_A[0] + ox), Y(y + oy), X(FLIGHT_A[1] + ox), Y(y + oy)))
        out.append('<line x1="%.1f" y1="%.1f" x2="%.1f" y2="%.1f" stroke="#888"/>' % (X(FLIGHT_B[0] + ox), Y(y + oy), X(FLIGHT_B[1] + ox), Y(y + oy)))
    if lv != "G":
        rect(-0.1 + ox, -1.1 + oy, BW + 0.1 + ox, 0 + oy, "#ece7dc", "#555")
        out.append('<text x="%.1f" y="%.1f" text-anchor="middle">Front balcony (1.1 m)</text>' % (X(4 + ox), Y(-0.45 + oy)))
    else:
        out.append('<text x="%.1f" y="%.1f" text-anchor="middle">Front court: car + 2-wheeler parking under canopy</text>' % (X(5), Y(2.5)))
        rect(0.45, 0, 4.05, 0.23, "#c58b4c"); rect(4.5, 0, 5.5, 0.23, "#c58b4c")
        out.append('<text x="%.1f" y="%.1f" text-anchor="middle">sliding gate 3.6 m / wicket 1.0 m</text>' % (X(2.8), Y(-0.15)))
    out.append('<text x="%.1f" y="%.1f" fill="#666">walls 230 mm ext / 115 mm int; blue = window, brown = door, gap = open passage</text>' % (pad, H - 8))
    out.append("</svg>")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out))


def registry():
    """Machine-readable kit registry with triangle counts per LOD."""
    reg = []
    lod_kits = {"Window_Alu": (0, 1, 2), "Railing_MS": (0, 1, 2), "WaterTank_1000L": (0, 1, 2), "AC_Outdoor": (0, 1, 2),
                "SolarHeater": (0, 1), "Gate_Sliding": (0, 1), "DownPipe": (0, 1), "Canopy": (0, 1), "GatePillar": (0, 1),
                "Ventilator": (0, 1), "DishAntenna": (0, 1), "ElectricPole": (0, 1)}
    for name, k in KIT.items():
        lods = lod_kits.get(name, (0,))
        geos = [kit_geo(name, l) for l in lods]
        b = geos[0].bounds()
        reg.append({"name": "SM_PG_" + name, "category": k["category"], "pivot": k["pivot"], "description": k["desc"],
                    "lod_triangles": [gg.tris() for gg in geos], "materials": geos[0].materials(),
                    "size_m": [round(b[1][i] - b[0][i], 3) for i in range(3)]})
    return reg
