"""Profile -> lateral cross-section of ONE carriageway (median side to outer edge).

Lateral coordinate t: metres from the median-side kerb face (t=0), positive towards the outer edge.
Vertical: dz relative to the pavement at the median kerb base (road reference Z at the centreline is mapped to
the crown/high side of the unidirectional cross-fall by `crown_t`).
Returns ordered "strips": each strip is a run of (t, dz) points sharing one material/band, with a UV mode.
"""
import json
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple

from . import REGISTRY


def load_profiles():
    return json.loads((REGISTRY / "road_profiles_v4.json").read_text(encoding="utf-8"))


def load_markings():
    return json.loads((REGISTRY / "marking_registry_v1.json").read_text(encoding="utf-8"))


@dataclass
class Strip:
    band: str
    material: str
    pts: List[Tuple[float, float]]           # (t, dz) in order of increasing lateral position
    uv: str = "flat"                         # flat: v = t ; face: v = dz (vertical faces)
    collision: bool = True
    tile_m: float = 2.0


@dataclass
class Section:
    profile_id: str
    lanes: int
    lane_width: float
    marginal: float
    asphalt_t0: float                        # median-side asphalt start (= kerb face)
    asphalt_t1: float                        # outer asphalt end
    lane_edges_t: List[float]                # lane boundaries incl. both ends of the lane band
    centre_offset: float                     # t of the OSM/geographic centreline (middle of marked lanes)
    strips: List[Strip] = field(default_factory=list)
    median_top_dz: float = 0.15
    median_back_t: float = -0.20
    gutter_t: Tuple[float, float] = (0.0, 0.0)
    footpath_t: Tuple[float, float] = (0.0, 0.0)
    verge_t: Tuple[float, float] = (0.0, 0.0)
    surface: Dict[str, float] = field(default_factory=dict)

    def dz_at(self, t: float) -> float:
        """pavement surface height at lateral t (asphalt/gutter/footpath), used by markings and lanes."""
        for st in self.strips:
            if st.uv != "flat":
                continue
            p = st.pts
            if p[0][0] - 1e-9 <= t <= p[-1][0] + 1e-9:
                for (ta, za), (tb, zb) in zip(p, p[1:]):
                    if ta - 1e-9 <= t <= tb + 1e-9:
                        f = 0.0 if tb == ta else (t - ta) / (tb - ta)
                        return za + (zb - za) * f
        raise ValueError("t=%.3f outside paved section" % t)


def build_section(profile_id: str, lanes: Optional[int] = None, lane_width: Optional[float] = None, cross_slope_pct: Optional[float] = None) -> Section:
    reg = load_profiles()
    P = reg["profiles"][profile_id]
    kerbs = reg["kerb_catalogue"]
    cw = P["carriageway"]
    n = lanes or P["traffic"]["default_lanes_per_direction"]
    lw = lane_width or cw["lane_width_m"]
    marg = cw.get("median_marginal_strip_m", 0.0)
    slope = (cross_slope_pct if cross_slope_pct is not None else cw["cross_slope"]["pct"]) / 100.0
    bands = {b["band"]: b for b in P["bands_from_median_outward"]}
    sec = Section(profile_id, n, lw, marg, 0.0, 0.0, [], 0.0)
    strips = []
    # --- median kerb (t <= 0): back-top, front-top, base at t=0
    if "median_kerb" in bands:
        kb = kerbs[bands["median_kerb"]["kerb"]]
        h, top, batter = kb["height_m"], kb["top_width_m"], kb.get("face_batter_m", 0.02)
        paint = bands["median_kerb"].get("paint", "NONE")
        mat = "kerb_painted" if paint != "NONE" else "kerb_concrete"
        strips.append(Strip("median_kerb_top", mat, [(-(top + batter), h), (-batter, h)], "flat", True, 1.0))
        strips.append(Strip("median_kerb_face", mat, [(-batter, h), (0.0, 0.0)], "face", True, 1.0))
        sec.median_top_dz = h
        sec.median_back_t = -(top + batter)
    # --- asphalt: marginal strip + lanes, unidirectional cross-fall towards the outer edge
    t = 0.0
    asphalt = [(0.0, 0.0)]
    if marg > 0:
        t += marg
        asphalt.append((t, -slope * t))
    lane_edges = [t]
    for k in range(n):
        t += lw
        asphalt.append((t, -slope * t))
        lane_edges.append(t)
    shoulder = bands.get("paved_shoulder")
    if shoulder:
        t += shoulder["width_m"]
        asphalt.append((t, -slope * t))
    strips.append(Strip("asphalt", "asphalt", asphalt, "flat", True, P.get("uv", {}).get("asphalt_tile_m", 8.0)))
    sec.asphalt_t0, sec.asphalt_t1 = 0.0, t
    sec.lane_edges_t = lane_edges
    sec.centre_offset = (lane_edges[0] + lane_edges[-1]) / 2.0
    z = -slope * t
    # --- gutter channel
    if "gutter" in bands:
        g = bands["gutter"]
        g0, g1 = t, t + g["width_m"]
        strips.append(Strip("gutter", "gutter_concrete", [(g0, z), (g1, z - g["depth_m"])], "flat", True, 1.0))
        sec.gutter_t = (g0, g1)
        t, z = g1, z - g["depth_m"]
    # --- outer kerb
    if "outer_kerb" in bands:
        kb = kerbs[bands["outer_kerb"]["kerb"]]
        h, top, batter = kb["height_m"], kb["top_width_m"], kb.get("face_batter_m", 0.02)
        mat = "kerb_painted" if bands["outer_kerb"].get("paint", "NONE") != "NONE" else "kerb_concrete"
        strips.append(Strip("outer_kerb_face", mat, [(t, z), (t + batter, z + h)], "face", True, 1.0))
        strips.append(Strip("outer_kerb_top", mat, [(t + batter, z + h), (t + batter + top, z + h)], "flat", True, 1.0))
        t, z = t + batter + top, z + h
    # --- cycle track / footpath at kerb-top level, gentle fall towards the road
    for bn in ("cycle_track", "footpath"):
        if bn in bands:
            b = bands[bn]
            w = b["width_m"]
            fall = b.get("cross_slope_pct", 2.0) / 100.0
            strips.append(Strip(bn, bn if bn == "footpath" else "cycle_track", [(t, z), (t + w, z + fall * w)], "flat", True,
                                P.get("uv", {}).get("footpath_tile_m", 2.0)))
            if bn == "footpath":
                sec.footpath_t = (t, t + w)
            t, z = t + w, z + fall * w
    # outer face of the footpath slab down to verge level (hidden by terrain blend, closes the mesh)
    strips.append(Strip("footpath_edge", "kerb_concrete", [(t, z), (t, z - 0.20)], "face", False, 1.0))
    if "verge" in bands:
        sec.verge_t = (t, t + bands["verge"]["width_m"])
    sec.strips = strips
    sec.surface = {"slope": slope}
    return sec
