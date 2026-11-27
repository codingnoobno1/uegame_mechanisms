"""EXP-01 Phase 2 SectorKit modules (v2): textured facade cards between structural piers, atlas signboards,
cut-out props and six parameterised residential archetypes. Pure Python geometry (metres, Unreal local axes).

Same contract as v1: pivot = bottom-centre of the FRONT face, +Z up, front faces -Y, depth grows +Y; market bay 6 x 14 m,
verandah 3 m, ground 4.0 m, upper floors 3.4 m. Footprints/heights are identical to v1 (Phase 1 layout unchanged).
Card slots ("Card", "SignCard", "CutCard") carry explicit 0..1 UVs (texture top = card top); every other slot keeps
world-scale box UVs (1 UV per metre) for the tiled M_SK_Surface instances.
"""
import math
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "pg_factory"))
from pg_geom import Geo, mul  # noqa: E402

BAY, DEPTH, VER, G_H, U_H = 6.0, 14.0, 3.0, 4.0, 3.4
CARD_W, CARD_GH, CARD_UH = 4.0, 3.6, 3.3        # Antigravity facade bays: 4.0 x 3.6 (ground), 4.0 x 3.3 (upper)


class KGeo(Geo):
    """Geo + front-facing cards with explicit UVs."""

    def __init__(self):
        super().__init__()
        self.explicit = {}            # mat -> list of uv per vertex (parallel to parts[mat][0])

    def card(self, mat, x0, x1, z0, z1, y, u0=None, u1=None, v0=0.0, v1=1.0, facing=-1):
        """vertical quad in the XZ plane at depth y, normal facing -Y (front) by default. v=0 at the top.
        u0/u1 are the texture u at x0/x1. Unreal is left-handed: a viewer in front (looking +Y) has +X on the LEFT,
        so an unmirrored image needs u=1 at x0 (-X) and u=0 at x1 (+X) on a front card (fix: signs were mirrored)."""
        if u0 is None or u1 is None:
            u0, u1 = (1.0, 0.0) if facing < 0 else (0.0, 1.0)
        V, N, T = self._p(mat)
        uv = self.explicit.setdefault(mat, [])
        i = len(V)
        n = (0.0, float(facing), 0.0)
        V.extend(((x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)))
        N.extend((n, n, n, n))
        uv.extend(((u0, v1), (u1, v1), (u1, v0), (u0, v0)))
        if facing < 0:
            T.append((i, i + 2, i + 1)); T.append((i, i + 3, i + 2))
        else:
            T.append((i, i + 1, i + 2)); T.append((i, i + 2, i + 3))

    def buffers(self, mat, scale=100.0):
        if mat in self.explicit:
            V, N, T = self.parts[mat]
            return [mul(p, scale) for p in V], list(N), list(self.explicit[mat]), list(T)
        return super().buffers(mat, scale)


# ------------------------------------------------------------------ market
def ground_bay():
    g = KGeo(); h = BAY / 2; cw = CARD_W / 2
    g.box("Floor", -h, 0, -0.6, h, DEPTH, 0.0)
    g.box("Frame", -h, 0, 0, -h + 0.45, 0.45, G_H - 0.25)                 # verandah column (structural, reference: square RCC)
    g.box("Frame", -h, 0, G_H - 0.25, h, VER, G_H)                         # verandah soffit
    g.box("Frame", -h, -0.08, G_H - 0.6, h, 0.2, G_H)                      # fascia beam
    g.box("Wall", -h, VER, 0, -cw, VER + 0.45, G_H - 0.25)                 # 1 m brick piers either side of the storefront
    g.box("Wall", cw, VER, 0, h, VER + 0.45, G_H - 0.25)
    g.box("Frame", -cw, VER, CARD_GH, cw, VER + 0.45, G_H - 0.25)          # lintel above the card
    g.box("Wall", -h, VER + 0.45, 0, h, DEPTH, G_H)                        # shop body
    g.card("Card", -cw, cw, 0.0, CARD_GH, VER + 0.2)                       # storefront (recessed 0.2 behind the pier face)
    g.box("Frame", -cw, VER + 0.2, -0.0, cw, VER + 0.45, 0.02)             # threshold
    return g


def upper_bay():
    g = KGeo(); h = BAY / 2; cw = CARD_W / 2
    g.box("Wall", -h, 0.3, 0, h, DEPTH, U_H)
    g.box("Wall", -h, 0, 0, -cw, 0.3, U_H); g.box("Wall", cw, 0, 0, h, 0.3, U_H)      # brick piers
    g.box("Frame", -h, -0.18, U_H - 0.12, h, 0.3, U_H)                       # floor band (exposed slab edge)
    g.box("Frame", -h + 0.05, -0.12, 0, -h + 0.35, 0.3, U_H)                 # RCC column face on the bay line
    g.card("Card", -cw, cw, 0.0, CARD_UH - 0.02, 0.12)
    return g


def roof_parapet():
    g = KGeo(); h = BAY / 2
    g.box("Roof", -h, 0, 0, h, DEPTH, 0.2)
    g.box("Parapet", -h, 0, 0.2, h, 0.22, 1.1); g.box("Parapet", -h, DEPTH - 0.22, 0.2, h, DEPTH, 1.1)
    g.box("Frame", -h, -0.06, 1.1, h, 0.28, 1.18); g.box("Frame", -h, DEPTH - 0.28, 1.1, h, DEPTH + 0.06, 1.18)
    return g


def endwall(H, verandah):
    g = KGeo()
    g.box("Wall", -0.15, VER if verandah else 0.0, 0, 0.15, DEPTH, H)
    if verandah:
        g.box("Frame", -0.25, 0, 0, 0.25, 0.45, H)
    return g


def sign_board():
    """4.0 x 1.0 board (atlas slot chosen per instance); scale x/z for bigger boards (texture keeps its 4:1 aspect when uniform)."""
    g = KGeo()
    g.card("SignCard", -2.0, 2.0, 0.0, 1.0, -0.12)
    g.box("Frame", -2.03, -0.12, -0.03, 2.03, 0.0, 0.0)
    g.box("Frame", -2.03, -0.12, 1.0, 2.03, 0.0, 1.03)
    g.box("Frame", -2.03, -0.12, 0.0, -2.0, 0.0, 1.0); g.box("Frame", 2.0, -0.12, 0.0, 2.03, 0.0, 1.0)
    return g


def sign_square(w, hgt):
    """projecting / column sign for the standalone square and vertical boards (own MI)."""
    g = KGeo()
    g.card("Card", -w / 2, w / 2, 0.0, hgt, -0.08)
    g.box("Frame", -w / 2 - 0.03, -0.08, -0.03, w / 2 + 0.03, 0.0, hgt + 0.03)
    return g


def ac_unit():
    """outdoor AC: steel box + Antigravity cut-out face + bracket (0.9 x 0.65)."""
    g = KGeo()
    g.box("Metal", -0.45, -0.32, 0.0, 0.45, -0.02, 0.65)
    g.card("CutCard", -0.45, 0.45, 0.0, 0.65, -0.325)
    for x in (-0.35, 0.35):
        g.box("Metal", x - 0.02, -0.38, -0.08, x + 0.02, 0.0, -0.04)
    return g


def grill_panel(w=1.5, hgt=1.5):
    g = KGeo()
    g.card("CutCard", -w / 2, w / 2, 0.0, hgt, -0.04)
    g.card("CutCard", -w / 2, w / 2, 0.0, hgt, -0.04, facing=1)
    return g


def stair_core():
    g = KGeo()
    g.box("Parapet", -1.5, 8.0, 0, 1.5, 13.0, 3.0)
    g.box("Roof", -1.7, 7.8, 3.0, 1.7, 13.2, 3.2)
    g.box("Metal", -0.5, 7.96, 0, 0.5, 8.0, 2.1)
    return g


def water_tank():
    g = KGeo()
    for (x, y) in ((-0.5, -0.5), (0.5, -0.5), (0.5, 0.5), (-0.5, 0.5)):
        g.box("Metal", x - 0.05, y - 0.05, 0, x + 0.05, y + 0.05, 0.6)
    g.box("Metal", -0.6, -0.6, 0.6, 0.6, 0.6, 0.66)
    g.cyl("Tank", (0, 0, 0.66), 0.6, 1.1, n=14)
    return g


# ------------------------------------------------------------------ residential archetypes (same 11 x 14 m footprint as v1)
ARCHETYPES = {
    # name: floors, balcony ('none'|'left'|'full'|'stack'|'recess'), windows ('pair'|'strip'|'grill'), parapet ('plain'|'jaali'),
    #       porch (bool), top_setback (bool), sunshade ('rcc'|'metal')
    "House_A": dict(floors=2, balcony="left", windows="grill", parapet="plain", porch=False, top_setback=False, sunshade="rcc"),
    "House_B": dict(floors=2, balcony="full", windows="pair", parapet="plain", porch=True, top_setback=False, sunshade="rcc"),
    "House_C": dict(floors=3, balcony="stack", windows="strip", parapet="plain", porch=False, top_setback=False, sunshade="metal"),
    "House_D": dict(floors=3, balcony="recess", windows="pair", parapet="jaali", porch=False, top_setback=False, sunshade="rcc"),
    "House_E": dict(floors=2, balcony="none", windows="strip", parapet="jaali", porch=True, top_setback=False, sunshade="metal"),
    "House_F": dict(floors=3, balcony="left", windows="grill", parapet="plain", porch=False, top_setback=True, sunshade="rcc"),
}
HOUSE_W, HOUSE_D, FH = 11.0, 14.0, 3.3


def house(name):
    a = ARCHETYPES[name]; g = KGeo(); W, D = HOUSE_W, HOUSE_D; h = W / 2
    g.box("Floor", -h, 0, -0.6, h, D, 0.0)
    for f in range(a["floors"]):
        z = f * FH
        top_set = a["top_setback"] and f == a["floors"] - 1
        y0 = 3.5 if top_set else 0.0                                       # top floor set back -> front terrace
        g.box("Wall", -h, y0 + 0.25, z, h, D, z + FH)
        g.box("Wall", -h, y0, z, h, y0 + 0.25, z + 0.9)                   # sill band
        g.box("Wall", -h, y0, z + 2.3, h, y0 + 0.25, z + FH)               # lintel band
        if a["windows"] == "strip":
            openings = [(-4.6, -0.6), (0.6, 4.6)]
        else:
            openings = [(-4.3, -1.7), (1.7, 4.3)]
        door = f == 0
        if door:
            openings = [(-4.3, -1.7), (1.7, 4.3)]
        xs = [-h] + [x for o in openings for x in o] + [h]
        for xa, xb in zip(xs[0::2], xs[1::2]):
            g.box("Wall", xa, y0, z + 0.9, xb, y0 + 0.25, z + 2.3)            # piers between openings
        for (xa, xb) in openings:
            if door and xa > 0:
                g.box("Wood", xa + 0.2, y0 + 0.1, z, xb - 0.4, y0 + 0.2, z + 2.3)
                g.box("Wall", xb - 0.4, y0, z, xb, y0 + 0.25, z + 2.3)
                continue
            g.box("Glass", xa, y0 + 0.12, z + 0.9, xb, y0 + 0.18, z + 2.3)
            if a["windows"] == "grill":
                g.card("CutCard", xa, xb, z + 0.9, z + 2.3, y0 + 0.02)
            if a["sunshade"] == "rcc":
                g.box("Frame", xa - 0.2, y0 - 0.6, z + 2.3, xb + 0.2, y0 + 0.25, z + 2.4)
            else:
                g.box("Metal", xa - 0.2, y0 - 0.7, z + 2.35, xb + 0.2, y0 + 0.05, z + 2.4)
        if f >= 1:
            b = a["balcony"]
            if b in ("left", "stack") or (b == "full"):
                x1 = 0.0 if b in ("left", "stack") else h
                g.box("Frame", -h, y0 - 1.4, z - 0.15, x1, y0 + 0.25, z)
                if b == "full":
                    for k in range(int((x1 + h) / 0.15)):
                        xx = -h + k * 0.15
                        g.box("Metal", xx, y0 - 1.38, z, xx + 0.025, y0 - 1.355, z + 1.0)
                    g.box("Metal", -h, y0 - 1.4, z + 0.98, x1, y0 - 1.33, z + 1.04)
                else:
                    g.box("Frame", -h, y0 - 1.4, z, x1, y0 - 1.28, z + 1.0)
            elif b == "recess":
                g.box("Frame", -2.0, y0 - 0.2, z - 0.15, 2.0, y0 + 0.25, z)
                g.box("Frame", -2.0, y0 - 0.2, z, 2.0, y0 - 0.08, z + 1.0)
        if top_set:
            g.box("Frame", -h, 0.0, z - 0.15, h, 3.5, z)                      # terrace slab
            g.box("Parapet", -h, 0.0, z, h, 0.2, z + 1.0)
            for k in range(4):                                                # pergola beams
                xx = -h + 1.0 + k * 3.0
                g.box("Frame", xx, 0.2, z + 2.6, xx + 0.15, 3.5, z + 2.75)
        if f == 0 and a["porch"]:
            g.box("Frame", 0.6, -2.6, 2.95, 5.2, 0.25, 3.1)
            for x in (0.8, 4.9):
                g.box("Frame", x, -2.5, 0.0, x + 0.25, -2.25, 2.95)
    top = a["floors"] * FH
    g.box("Roof", -h, 0, top, h, D, top + 0.2)
    for (x0, y0_, x1, y1) in ((-h, 0, h, 0.2), (-h, D - 0.2, h, D), (-h, 0, -h + 0.2, D), (h - 0.2, 0, h, D)):
        if a["parapet"] == "jaali" and y0_ == 0:
            g.box("Parapet", x0, y0_, top + 0.2, x1, y1, top + 0.45)
            for k in range(int(W / 0.4)):
                xx = -h + 0.1 + k * 0.4
                g.box("Parapet", xx, 0.0, top + 0.45, xx + 0.18, 0.2, top + 1.1)
            g.box("Parapet", -h, 0.0, top + 1.1, h, 0.2, top + 1.2)
        else:
            g.box("Parapet", x0, y0_, top + 0.2, x1, y1, top + 1.1)
    g.box("Parapet", 1.5, 9.0, top + 0.2, 4.5, 13.5, top + 3.0)
    g.box("Roof", 1.3, 8.8, top + 3.0, 4.7, 13.7, top + 3.2)
    return g


def boundary(style):
    g = KGeo()
    pil = "Frame"
    if style == "railing":
        g.box("Wall", -7.5, 0, 0, -2.5, 0.23, 0.6); g.box("Wall", 1.5, 0, 0, 7.5, 0.23, 0.6)
        for xa, xb in ((-7.5, -2.5), (1.5, 7.5)):
            for k in range(int((xb - xa) / 0.12)):
                xx = xa + k * 0.12
                g.box("Metal", xx, 0.09, 0.6, xx + 0.02, 0.14, 1.3)
            g.box("Metal", xa, 0.07, 1.28, xb, 0.16, 1.32)
    else:
        mat = "Brick" if style == "brick" else "Wall"
        g.box(mat, -7.5, 0, 0, -2.5, 0.23, 1.3); g.box(mat, 1.5, 0, 0, 7.5, 0.23, 1.3)
        g.box("Frame", -7.5, -0.03, 1.3, -2.5, 0.26, 1.38); g.box("Frame", 1.5, -0.03, 1.3, 7.5, 0.26, 1.38)
    for x in (-2.9, 1.5):
        g.box(pil, x, -0.1, 0, x + 0.4, 0.33, 1.7)
        g.box(pil, x - 0.05, -0.15, 1.7, x + 0.45, 0.38, 1.8)
    g.box("Metal", -2.5, 0.08, 1.42, 1.5, 0.14, 1.48)                       # gate top rail
    g.card("GateCard", -2.5, 1.5, 0.05, 1.42, 0.11)                       # Antigravity gate cut-out (both faces)
    g.card("GateCard", -2.5, 1.5, 0.05, 1.42, 0.11, facing=1)
    return g


def solar_heater():
    g = KGeo()
    g.box("Metal", -1.0, 0.0, 0.0, 1.0, 1.2, 0.08)
    g.box("Glass", -1.0, 0.1, 0.5, 1.0, 1.3, 1.3)
    g.cyl("Metal", (-1.0, 1.3, 1.45), 0.2, 2.0, n=10, axis=(1.0, 0.0, 0.0))
    return g


MODULES = {
    "Ground_Bay": ground_bay, "Upper_Bay": upper_bay, "Roof_Parapet": roof_parapet,
    "EndWall_G": lambda: endwall(G_H, True), "EndWall_U": lambda: endwall(U_H, False),
    "Sign_Board": sign_board, "Sign_Square": lambda: sign_square(1.4, 1.4), "Sign_Vertical": lambda: sign_square(1.0, 2.0),
    "AC_Unit": ac_unit, "Grill_Panel": grill_panel, "StairCore": stair_core, "WaterTank": water_tank, "SolarHeater": solar_heater,
    "Boundary_Plaster": lambda: boundary("plaster"), "Boundary_Brick": lambda: boundary("brick"), "Boundary_Railing": lambda: boundary("railing"),
}
for _n in ARCHETYPES:
    MODULES[_n] = (lambda n=_n: house(n))

if __name__ == "__main__":
    for k, f in MODULES.items():
        g = f()
        print("%-17s slots=%s tris=%d" % (k, g.materials(), sum(len(T) for (_, _, T) in g.parts.values())))
