"""EXP-01 reusable SectorKit modules (pure Python geometry, metres, Unreal local axes).

Contract for every module: pivot = bottom-centre of the FRONT face, +Z up, front faces -Y, depth grows +Y.
Market bay = 6 m wide x 14 m deep (3 m verandah under the upper floors). Ground floor 4.0 m, upper floors 3.4 m.
Material slots are names; the builder maps them to shared material instances (overridable per variant).
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "pg_factory"))
from pg_geom import Geo  # noqa: E402

BAY, DEPTH, VER, G_H, U_H = 6.0, 14.0, 3.0, 4.0, 3.4
SLOTS = ["Wall", "Frame", "Glass", "Shutter", "Sign", "Roof", "Floor", "Wood", "Tank", "Gate"]


def _ground(kind):
    g = Geo(); h = BAY / 2
    g.box("Floor", -h, 0, -0.6, h, DEPTH, 0.0)                       # plinth / verandah floor (top = 0)
    g.box("Frame", -h, 0, 0, -h + 0.3, 0.4, G_H - 0.25)               # verandah column (left; neighbour supplies the right)
    g.box("Frame", -h, 0, G_H - 0.25, h, VER, G_H)                     # verandah soffit slab
    g.box("Frame", -h, -0.05, G_H - 0.55, h, 0.15, G_H)                # fascia beam
    g.box("Wall", -h, VER, 0, -h + 0.2, VER + 0.3, G_H - 0.25)         # shopfront pilasters
    g.box("Wall", h - 0.2, VER, 0, h, VER + 0.3, G_H - 0.25)
    g.box("Wall", -h, VER, 3.0, h, VER + 0.3, G_H - 0.25)              # header above opening
    g.box("Wall", -h, VER + 0.3, 0, h, DEPTH, G_H)                     # shop body
    if kind == "shutter":
        g.box("Shutter", -h + 0.2, VER + 0.12, 0, h - 0.2, VER + 0.22, 3.0)
        g.box("Frame", -h + 0.2, VER + 0.05, 2.75, h - 0.2, VER + 0.25, 3.0)   # shutter box
    else:
        g.box("Glass", -h + 0.2, VER + 0.14, 0.35, h - 0.2, VER + 0.2, 3.0)
        g.box("Frame", -h + 0.2, VER + 0.08, 0, h - 0.2, VER + 0.26, 0.35)     # stall riser
        for x in (-1.2, 1.2):
            g.box("Frame", x - 0.04, VER + 0.08, 0.35, x + 0.04, VER + 0.26, 3.0)
    return g


def _upper(kind):
    g = Geo(); h = BAY / 2; H = U_H
    g.box("Wall", -h, 0.3, 0, h, DEPTH, H)                             # body
    if kind == "window":
        x0, x1, z0, z1 = -1.8, 1.8, 0.9, 2.4
    elif kind == "strip":
        x0, x1, z0, z1 = -2.8, 2.8, 1.0, 2.3
    else:
        x0, x1, z0, z1 = -0.6, 0.6, 1.1, 2.1
    g.box("Wall", -h, 0, 0, h, 0.3, z0)                               # spandrel
    g.box("Wall", -h, 0, z1, h, 0.3, H)                               # lintel band
    g.box("Wall", -h, 0, z0, x0, 0.3, z1); g.box("Wall", x1, 0, z0, h, 0.3, z1)   # piers
    g.box("Glass", x0, 0.18, z0, x1, 0.24, z1)
    g.box("Frame", x0 - 0.1, -0.12, z0 - 0.08, x1 + 0.1, 0.3, z0)      # sill
    g.box("Frame", x0 - 0.25, -0.65, z1, x1 + 0.25, 0.3, z1 + 0.1)      # chajja (sun shade)
    if kind == "strip":
        for x in (-1.4, 0.0, 1.4):
            g.box("Frame", x - 0.04, 0.12, z0, x + 0.04, 0.26, z1)
    return g


def _roof():
    g = Geo(); h = BAY / 2
    g.box("Roof", -h, 0, 0, h, DEPTH, 0.2)
    g.box("Wall", -h, 0, 0.2, h, 0.22, 1.1); g.box("Wall", -h, DEPTH - 0.22, 0.2, h, DEPTH, 1.1)
    g.box("Frame", -h, -0.04, 1.1, h, 0.26, 1.18); g.box("Frame", -h, DEPTH - 0.26, 1.1, h, DEPTH + 0.04, 1.18)
    return g


def _endwall(H, verandah):
    g = Geo()
    g.box("Wall", -0.15, VER if verandah else 0.0, 0, 0.15, DEPTH, H)
    if verandah:
        g.box("Frame", -0.2, 0, 0, 0.2, 0.4, H)                        # end column of the verandah
    return g


def _sign(w, hgt):
    g = Geo()
    g.box("Sign", -w / 2, -0.12, 0, w / 2, 0.0, hgt)
    g.box("Frame", -w / 2 - 0.05, -0.16, -0.05, w / 2 + 0.05, -0.0, 0.0)
    return g


def _stair():
    g = Geo()
    g.box("Wall", -1.5, 8.0, 0, 1.5, 13.0, 3.0)
    g.box("Roof", -1.7, 7.8, 3.0, 1.7, 13.2, 3.2)
    g.box("Wood", -0.5, 7.96, 0, 0.5, 8.0, 2.1)
    return g


def _tank():
    g = Geo()
    for (x, y) in ((-0.5, -0.5), (0.5, -0.5), (0.5, 0.5), (-0.5, 0.5)):
        g.box("Frame", x - 0.05, y - 0.05, 0, x + 0.05, y + 0.05, 0.6)
    g.box("Frame", -0.6, -0.6, 0.6, 0.6, 0.6, 0.66)
    g.cyl("Tank", (0, 0, 0.66), 0.6, 1.1, n=14)
    return g


def _house(floors):
    g = Geo(); W, D, FH = 11.0, 14.0, 3.3; h = W / 2
    g.box("Floor", -h, 0, -0.6, h, D, 0.0)
    for f in range(floors):
        z = f * FH
        g.box("Wall", -h, 0.25, z, h, D, z + FH)
        # front: two window bays + door on ground
        g.box("Wall", -h, 0.0, z, h, 0.25, z + 0.9)
        g.box("Wall", -h, 0.0, z + 2.3, h, 0.25, z + FH)
        g.box("Wall", -h, 0.0, z + 0.9, -4.3, 0.25, z + 2.3)
        g.box("Wall", -1.7, 0.0, z + 0.9, 0.9 if f == 0 else 1.7, 0.25, z + 2.3)
        g.box("Wall", 4.3, 0.0, z + 0.9, h, 0.25, z + 2.3)
        g.box("Glass", -4.3, 0.12, z + 0.9, -1.7, 0.18, z + 2.3)
        g.box("Glass", (1.7 if f else 2.6), 0.12, z + 0.9, 4.3, 0.18, z + 2.3)
        if f == 0:
            g.box("Wood", 0.9, 0.1, z, 2.6, 0.2, z + 2.3)                 # door
        else:
            g.box("Frame", -h, -1.4, z - 0.15, 0.0, 0.25, z)              # balcony slab
            g.box("Frame", -h, -1.4, z, 0.0, -1.3, z + 1.0)               # balcony parapet
        g.box("Frame", -4.5, -0.6, z + 2.3, -1.5, 0.25, z + 2.4)          # chajja
        g.box("Frame", 1.5, -0.6, z + 2.3, 4.5, 0.25, z + 2.4)
    top = floors * FH
    g.box("Roof", -h, 0, top, h, D, top + 0.2)
    for (x0, y0, x1, y1) in ((-h, 0, h, 0.2), (-h, D - 0.2, h, D), (-h, 0, -h + 0.2, D), (h - 0.2, 0, h, D)):
        g.box("Wall", x0, y0, top + 0.2, x1, y1, top + 1.1)
    g.box("Wall", 1.5, 9.0, top + 0.2, 4.5, 13.5, top + 3.0)              # stair mumty
    g.box("Roof", 1.3, 8.8, top + 3.0, 4.7, 13.7, top + 3.2)
    g.cyl("Tank", (3.0, 11.2, top + 3.2), 0.55, 1.0, n=12)
    return g


def _boundary():
    g = Geo()
    g.box("Wall", -7.5, 0, 0, -2.5, 0.23, 1.2); g.box("Wall", 1.5, 0, 0, 7.5, 0.23, 1.2)
    g.box("Frame", -7.5, -0.03, 1.2, -2.5, 0.26, 1.28); g.box("Frame", 1.5, -0.03, 1.2, 7.5, 0.26, 1.28)
    for x in (-2.9, 1.5):
        g.box("Frame", x, -0.1, 0, x + 0.4, 0.33, 1.6)
    g.box("Gate", -2.5, 0.08, 0.05, 1.5, 0.14, 1.45)
    return g


MODULES = {
    "Ground_Shutter": lambda: _ground("shutter"),
    "Ground_Glass": lambda: _ground("glass"),
    "Upper_Window": lambda: _upper("window"),
    "Upper_Strip": lambda: _upper("strip"),
    "Upper_Blank": lambda: _upper("blank"),
    "Roof_Parapet": _roof,
    "EndWall_G": lambda: _endwall(G_H, True),
    "EndWall_U": lambda: _endwall(U_H, False),
    "Sign_Band": lambda: _sign(5.4, 0.85),
    "Sign_Big": lambda: _sign(5.6, 2.2),
    "StairCore": _stair,
    "WaterTank": _tank,
    "House_G1": lambda: _house(2),
    "House_G2": lambda: _house(3),
    "BoundaryFront": _boundary,
}

if __name__ == "__main__":
    for k, f in MODULES.items():
        g = f()
        print("%-15s slots=%s tris=%d" % (k, g.materials(), sum(len(T) for (_, _, T) in g.parts.values())))
