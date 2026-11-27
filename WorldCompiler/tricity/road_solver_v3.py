"""Canonical Unified Road Solver V3 (Phase 4B / Milestone M1 — UE 5.3.2).

Unifies:
  - Gen 3 stabilized bare-earth DEM filtering, twin-boulevard lateral coupling,
    roundabout planarization, strict grade caps (plus short local-stub grade fix),
    Pass 2A corridor grading, 2x2 bilinear DEM ceiling (0 buried asphalt verts),
    and Chaos-drivable beveled mountable kerbs (+7 cm / 35 cm = 11.31 deg).
  - Gen 2 structural bridge / flyover / footbridge / retaining-wall engine
    (waterway crossings + explicit OSM bridge=yes / layer>0 ways — 0 silent drops).
  - 16-class functional road classification (`tricity/road_classifier_v3.py`).
  - Validated analytical curb-fillet junction geometry (replaces legacy +1.0 m
    elevated fan patches) and exact OSM-radius LHT clockwise roundabouts.
  - Configurable runtime chunk generation (`--chunk-size-m`, default 252.0 m,
    zero hardcoded chunk sizes) with strict 4-stream output separation:
      1. visual_chunks
      2. collision_chunks (asphalt + kerb + pavement + bridge_deck ONLY)
      3. navigation (lanes_3d, junctions_v3, ped_graph, cycle_graph, parking_slots)
      4. roadside_anchors (deterministic HISM prop anchors, decoupled from meshes)
"""
from __future__ import annotations

import hashlib
import math
from collections import defaultdict
from pathlib import Path
from typing import Any, Callable, Dict, List, Optional, Sequence, Tuple

import numpy as np
from scipy.ndimage import gaussian_filter

try:
    from shapely.geometry import Polygon as _ShapelyPolygon
    _HAS_SHAPELY = True
except Exception:  # pragma: no cover
    _HAS_SHAPELY = False

from .road_classifier_v3 import load_profiles_schema
from .road_geometry import (
    DASH,
    GAP,
    LINE_W,
    STOP_W,
    _add,
    _lane_layout,
    _left,
    _len,
    _mul,
    _norm,
    _sub,
    build_edges,
    catmull_rom,
    connect_lanes,
    cumulative,
    slice_polyline,
)
from .roads_3d import (
    _hermite_pin_ends,
    _offset_polyline_3d,
    _slice_polyline_3d,
    _smooth_profile_gaussian,
)

COMPILER_VERSION = "road_solver_v3.0.0"

COLLISION_DRIVABLE_LAYERS = ("asphalt", "kerb", "pavement", "bridge_deck", "median_kerb", "median_cap")
COLLISION_BARRIER_LAYERS = ("bridge_parapet", "retaining_wall")
NON_COLLIDING_VISUAL_LAYERS = ("marking", "visual_skirt", "footpath", "cycleway", "bridge_pier")

# Divided carriageway functional classes eligible for raised median cap collision (M3.0 Fix 4)
# Excludes RC07_TraditionalMarketV4 (median_m = 0.0, undivided shopping street).
DIVIDED_MEDIAN_CLASSES = frozenset({
    "RC01_Expressway",
    "RC02_DividedRegionalHighway",
    "RC03_UrbanHighwayServiceLanes",
    "RC04_ChandigarhCeremonialV2",
    "RC05_UrbanArterial",
    "RC06_ChandigarhSectorBoundaryV3",
    "RC08_ModernCommercialAvenue",
})


# ============================================================================
# 1. Configurable Chunk Geometry Container & Deterministic Ear-Clipping
# ============================================================================
def chunk_index(x: float, y: float, chunk_size_m: float) -> Tuple[int, int]:
    return int(math.floor(x / chunk_size_m)), int(math.floor(y / chunk_size_m))


def chunk_id(ix: int, iy: int, chunk_size_m: float) -> str:
    sz = int(round(chunk_size_m))
    sx = f"p{ix:04d}" if ix >= 0 else f"m{abs(ix):04d}"
    sy = f"p{iy:04d}" if iy >= 0 else f"m{abs(iy):04d}"
    return f"C{sz}_{sx}_{sy}"


def chunk_origin(ix: int, iy: int, chunk_size_m: float) -> Tuple[float, float]:
    half = chunk_size_m * 0.5
    return ix * chunk_size_m + half, iy * chunk_size_m + half


def macro_tile_id(x: float, y: float, macro_tile_m: float = 1008.0) -> str:
    ix = int(math.floor(x / macro_tile_m))
    iy = int(math.floor(y / macro_tile_m))
    sx = f"p{ix:03d}" if ix >= 0 else f"m{abs(ix):03d}"
    sy = f"p{iy:03d}" if iy >= 0 else f"m{abs(iy):03d}"
    return f"MT_{sx}_{sy}"


def _clean_ring_2d(pts: Sequence[Tuple[float, float]], tol: float = 0.015) -> List[Tuple[float, float]]:
    ring: List[Tuple[float, float]] = []
    for p in pts:
        q = (float(p[0]), float(p[1]))
        if not ring or math.hypot(q[0] - ring[-1][0], q[1] - ring[-1][1]) > tol:
            ring.append(q)
    while len(ring) >= 2 and math.hypot(ring[0][0] - ring[-1][0], ring[0][1] - ring[-1][1]) <= tol:
        ring.pop()
    return ring


def _signed_area_2d(ring: Sequence[Tuple[float, float]]) -> float:
    n = len(ring)
    if n < 3:
        return 0.0
    s = 0.0
    for i in range(n):
        x0, y0 = ring[i]
        x1, y1 = ring[(i + 1) % n]
        s += x0 * y1 - x1 * y0
    return 0.5 * s


def _pt_in_tri_2d(p, a, b, c) -> bool:
    def cross(u, v, w):
        return (v[0] - u[0]) * (w[1] - u[1]) - (v[1] - u[1]) * (w[0] - u[0])
    d1 = cross(a, b, p)
    d2 = cross(b, c, p)
    d3 = cross(c, a, p)
    return (d1 >= -1e-9) and (d2 >= -1e-9) and (d3 >= -1e-9)


def triangulate_polygon_2d(pts: Sequence[Tuple[float, float]]) -> Tuple[List[Tuple[float, float]], List[Tuple[int, int, int]]]:
    """Deterministic ear-clipping triangulation for simple concave/convex 2D polygons.
    Returns (ccw_ring, [(i0, i1, i2), ...])."""
    ring = _clean_ring_2d(pts)
    if len(ring) < 3:
        return ring, []
    if _signed_area_2d(ring) < 0.0:
        ring = list(reversed(ring))
    idxs = list(range(len(ring)))
    tris: List[Tuple[int, int, int]] = []
    guard = 0
    max_guard = len(ring) * len(ring) + 16
    while len(idxs) > 3 and guard < max_guard:
        guard += 1
        ear_found = False
        m = len(idxs)
        for k in range(m):
            i_prev = idxs[(k - 1) % m]
            i_curr = idxs[k]
            i_next = idxs[(k + 1) % m]
            a, b, c = ring[i_prev], ring[i_curr], ring[i_next]
            cross = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            if cross <= 1e-8:
                continue
            blocked = False
            for j in idxs:
                if j in (i_prev, i_curr, i_next):
                    continue
                if _pt_in_tri_2d(ring[j], a, b, c):
                    blocked = True
                    break
            if not blocked:
                tris.append((i_prev, i_curr, i_next))
                idxs.pop(k)
                ear_found = True
                break
        if not ear_found:
            # Degenerate collinear vertex recovery: drop near-collinear vertex or fan safely
            best_k = None
            best_abs = 1e18
            for k in range(m):
                a = ring[idxs[(k - 1) % m]]
                b = ring[idxs[k]]
                c = ring[idxs[(k + 1) % m]]
                cr = abs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]))
                if cr < best_abs:
                    best_abs = cr
                    best_k = k
            if best_k is not None and best_abs < 1e-3:
                idxs.pop(best_k)
            else:
                break
    if len(idxs) == 3:
        tris.append((idxs[0], idxs[1], idxs[2]))
    elif len(idxs) > 3:
        for k in range(1, len(idxs) - 1):
            tris.append((idxs[0], idxs[k], idxs[k + 1]))
    return ring, tris


class ChunkedRoadMeshesV3:
    """Configurable chunk-binned 3D road mesh builder with strict visual vs
    collision stream separation. `chunk_size_m` is NEVER hardcoded."""

    def __init__(self, chunk_size_m: float = 252.0, keep: Optional[Callable[[Tuple[float, float]], bool]] = None):
        if chunk_size_m <= 0.0:
            raise ValueError(f"chunk_size_m must be > 0, got {chunk_size_m}")
        self.chunk_size_m = float(chunk_size_m)
        self.keep = keep or (lambda p: True)
        self.bins: Dict[Tuple[Tuple[int, int], str], Dict[str, List[Any]]] = defaultdict(lambda: {"v": [], "t": []})
        self.area: Dict[str, float] = defaultdict(float)
        self.tri_count: Dict[str, int] = defaultdict(int)

    def tri(self, layer: str, a, b, c, enforce_up: bool = True) -> None:
        abx, aby, abz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
        acx, acy, acz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
        nx = aby * acz - abz * acy
        ny = abz * acx - abx * acz
        nz = abx * acy - aby * acx
        area3 = 0.5 * math.sqrt(nx * nx + ny * ny + nz * nz)
        if area3 < 1e-6:
            return
        if enforce_up and nz < 0.0:
            b, c = c, b
        cx = (a[0] + b[0] + c[0]) / 3.0
        cy = (a[1] + b[1] + c[1]) / 3.0
        if not self.keep((cx, cy)):
            return
        key = (chunk_index(cx, cy, self.chunk_size_m), layer)
        binr = self.bins[key]
        base = len(binr["v"])
        binr["v"].extend([(float(a[0]), float(a[1]), float(a[2])),
                          (float(b[0]), float(b[1]), float(b[2])),
                          (float(c[0]), float(c[1]), float(c[2]))])
        binr["t"].append((base, base + 1, base + 2))
        self.area[layer] += area3
        self.tri_count[layer] += 1

    def quad_wall(self, layer: str, a0, b0, b1, a1) -> None:
        self.tri(layer, a0, b0, b1, enforce_up=False)
        self.tri(layer, a0, b1, a1, enforce_up=False)

    def strip_3d(self, layer: str, left_pts, right_pts) -> None:
        n = min(len(left_pts), len(right_pts))
        for i in range(n - 1):
            self.tri(layer, right_pts[i], right_pts[i + 1], left_pts[i + 1], enforce_up=True)
            self.tri(layer, right_pts[i], left_pts[i + 1], left_pts[i], enforce_up=True)

    def ribbon_3d(self, layer: str, pts_xyz, off_lo: float, off_hi: float, dz: float = 0.0) -> None:
        if len(pts_xyz) >= 2:
            self.strip_3d(
                layer,
                _offset_polyline_3d(pts_xyz, off_hi, dz=dz),
                _offset_polyline_3d(pts_xyz, off_lo, dz=dz),
            )

    def box_beam(self, layer: str, p0, p1, half_w: float, z0_bot: float, z0_top: float, z1_bot: float, z1_top: float) -> None:
        d = _norm(_sub((p1[0], p1[1]), (p0[0], p0[1])))
        if d == (0.0, 0.0):
            return
        nl = _left(d)
        l0 = (p0[0] + nl[0] * half_w, p0[1] + nl[1] * half_w)
        r0 = (p0[0] - nl[0] * half_w, p0[1] - nl[1] * half_w)
        l1 = (p1[0] + nl[0] * half_w, p1[1] + nl[1] * half_w)
        r1 = (p1[0] - nl[0] * half_w, p1[1] - nl[1] * half_w)
        lt0, rt0, lt1, rt1 = (l0[0], l0[1], z0_top), (r0[0], r0[1], z0_top), (l1[0], l1[1], z1_top), (r1[0], r1[1], z1_top)
        lb0, rb0, lb1, rb1 = (l0[0], l0[1], z0_bot), (r0[0], r0[1], z0_bot), (l1[0], l1[1], z1_bot), (r1[0], r1[1], z1_bot)
        self.tri(layer, rt0, rt1, lt1, enforce_up=True)
        self.tri(layer, rt0, lt1, lt0, enforce_up=True)
        self.tri(layer, lb0, lb1, rb1, enforce_up=False)
        self.tri(layer, lb0, rb1, rb0, enforce_up=False)
        self.quad_wall(layer, rb0, rb1, rt1, rt0)
        self.quad_wall(layer, lb1, lb0, lt0, lt1)
        self.quad_wall(layer, lb0, rb0, rt0, lt0)
        self.quad_wall(layer, rb1, lb1, lt1, rt1)

    def export_separated_streams(self) -> Tuple[Dict[str, Dict[str, Any]], Dict[str, Dict[str, Any]]]:
        """Export strictly separated visual_chunks and collision_chunks.
        Collision chunks contain ONLY drivable (asphalt, kerb, pavement, bridge_deck)
        and optional barrier (bridge_parapet, retaining_wall) geometry — ZERO markings,
        visual skirts, footpaths, cycleways, or roadside props!"""
        visual_chunks: Dict[str, Dict[str, Any]] = {}
        collision_chunks: Dict[str, Dict[str, Any]] = {}

        # Group deterministically by chunk index
        by_chunk: Dict[Tuple[int, int], Dict[str, Dict[str, List[Any]]]] = defaultdict(dict)
        for (idx, layer) in sorted(self.bins.keys()):
            by_chunk[idx][layer] = self.bins[(idx, layer)]

        for (ix, iy) in sorted(by_chunk.keys()):
            cid = chunk_id(ix, iy, self.chunk_size_m)
            ox, oy = chunk_origin(ix, iy, self.chunk_size_m)
            mt = macro_tile_id(ox, oy)
            meta = {
                "chunk_id": cid,
                "chunk_size_m": self.chunk_size_m,
                "ix": ix,
                "iy": iy,
                "origin_enu_m": [round(ox, 3), round(oy, 3)],
                "owning_macro_tile": mt,
                "bounds_enu_m": [
                    round(ix * self.chunk_size_m, 3),
                    round(iy * self.chunk_size_m, 3),
                    round((ix + 1) * self.chunk_size_m, 3),
                    round((iy + 1) * self.chunk_size_m, 3),
                ],
            }
            vis_layers: Dict[str, Any] = {}
            col_drivable: Dict[str, Any] = {}
            col_barriers: Dict[str, Any] = {}
            for layer in sorted(by_chunk[(ix, iy)].keys()):
                b = by_chunk[(ix, iy)][layer]
                payload = {
                    "origin": [round(ox, 3), round(oy, 3)],
                    "v": [[round(x - ox, 3), round(y - oy, 3), round(z, 3)] for x, y, z in b["v"]],
                    "t": [list(t) for t in b["t"]],
                }
                vis_layers[layer] = payload
                if layer in COLLISION_DRIVABLE_LAYERS:
                    col_drivable[layer] = payload
                elif layer in COLLISION_BARRIER_LAYERS:
                    col_barriers[layer] = payload

            visual_chunks[cid] = {
                "meta": meta,
                "stream": "visual",
                "layers": vis_layers,
            }
            if col_drivable or col_barriers:
                collision_chunks[cid] = {
                    "meta": meta,
                    "stream": "collision",
                    "ue53_collision_complexity": "CTF_USE_COMPLEX_AS_SIMPLE",
                    "drivable_layers": col_drivable,
                    "barrier_layers": col_barriers,
                }

        return visual_chunks, collision_chunks


# ============================================================================
# 2. Bare-Earth Reference DEM & Unified 3D Elevation + Bridge Solver
# ============================================================================
def build_road_ref_dem_v3(
    dem_grid: np.ndarray,
    water_mask: np.ndarray,
    engineered_zone: np.ndarray,
    spacing_m: float,
    sigma_m: float = 20.0,
) -> np.ndarray:
    """Gen 3 bare-earth road reference DEM: normalized Gaussian smoothing over
    natural land pixels so road vertical profiles never ride DSM tree/building bumps."""
    land = (~water_mask) & (~engineered_zone)
    sigma_px = float(sigma_m) / float(spacing_m)
    z64 = dem_grid.astype(np.float64)
    w_land = land.astype(np.float64)
    num = gaussian_filter(z64 * w_land, sigma=sigma_px)
    den = gaussian_filter(w_land, sigma=sigma_px)
    smooth = np.where(den > 1e-4, num / np.maximum(den, 1e-4), z64)
    out = np.where(land, smooth, z64)
    return out.astype(np.float32)


def _max_grade_for_road(r: Dict[str, Any], profiles: Dict[str, Any]) -> float:
    gk = profiles["grading_and_kerb_contract"]
    if r.get("roundabout"):
        return float(gk["roundabout_grade_cap"])
    cls_meta = r.get("class_meta") or {}
    if "max_grade" in cls_meta:
        return float(cls_meta["max_grade"])
    hw = r.get("highway", "")
    if hw in ("motorway", "trunk", "primary", "secondary", "tertiary"):
        return float(gk["arterial_grade_cap"])
    return float(gk["local_grade_cap"])


def _is_arterial_road(r: Dict[str, Any]) -> bool:
    cls_meta = r.get("class_meta") or {}
    if "is_arterial" in cls_meta:
        return bool(cls_meta["is_arterial"])
    return r.get("highway", "") in ("motorway", "trunk", "primary", "secondary", "tertiary")


def _is_kerbed_road(r: Dict[str, Any]) -> bool:
    cls_meta = r.get("class_meta") or {}
    if "is_kerbed" in cls_meta:
        return bool(cls_meta["is_kerbed"])
    return r.get("highway", "") in ("motorway", "trunk", "primary", "secondary", "tertiary")


def _fillet_radius_for_road(r: Dict[str, Any]) -> float:
    """Tight, realistic curb fillet radius avoiding corner-building encroachment."""
    rc = r.get("road_class", "")
    hw = r["width_m"] * 0.5
    if rc in ("RC10_ResidentialStreetV6", "RC11_NarrowResidentialLane", "RC13_DevelopingConstructionRoad"):
        return min(0.85, 0.25 * hw)
    if rc in ("RC07_TraditionalMarketV4", "RC09_NeighbourhoodCollectorV5", "RC12_IndustrialServiceRoad", "RC14_FoothillForestRoad"):
        return min(1.80, 0.35 * hw)
    return min(3.00, 0.45 * hw)


def _insert_corner_guards(pts: Sequence[Tuple[float, float]], closed: bool = False, guard_m: float = 5.0) -> List[Tuple[float, float]]:
    """Insert tangent-guard anchors on long straight spans approaching sharp bends
    (> 20 deg) so centripetal Catmull-Rom NEVER bows 10-15 m off surveyed OSM road
    alignments into corner buildings (fixes Sector 82A L-bend overshoot!)."""
    pts_t = [tuple(p) for p in pts]
    n = len(pts_t)
    if n < 3:
        return pts_t

    # Identify vertices with sharp turns (|sin(turn)| > 0.34 or dot < 0.94, i.e., > ~20 deg)
    sharp = [False] * n
    for i in range(n):
        if not closed and (i == 0 or i == n - 1):
            continue
        p_prev = pts_t[i - 1] if i > 0 else pts_t[-2]
        p_curr = pts_t[i]
        p_next = pts_t[i + 1] if i + 1 < n else pts_t[1]
        d0 = _norm(_sub(p_curr, p_prev))
        d1 = _norm(_sub(p_next, p_curr))
        if d0 != (0.0, 0.0) and d1 != (0.0, 0.0):
            dot = d0[0] * d1[0] + d0[1] * d1[1]
            if dot < 0.94:
                sharp[i] = True

    out: List[Tuple[float, float]] = [pts_t[0]]
    for i in range(n - 1):
        a, b = pts_t[i], pts_t[i + 1]
        seg_l = _len(_sub(b, a))
        if seg_l > guard_m * 2.2:
            # Add guard near `a` if `a` is sharp, and near `b` if `b` is sharp
            pts_mid = []
            if sharp[i]:
                w = min(guard_m / seg_l, 0.25)
                pts_mid.append((a[0] + (b[0] - a[0]) * w, a[1] + (b[1] - a[1]) * w))
            if sharp[i + 1]:
                w = 1.0 - min(guard_m / seg_l, 0.25)
                pts_mid.append((a[0] + (b[0] - a[0]) * w, a[1] + (b[1] - a[1]) * w))
            out.extend(pts_mid)
        out.append(b)
    return out


def catmull_rom_v3(pts: Sequence[Tuple[float, float]], step: float = 3.0, closed: bool = False, max_straight_step: float = 4.0) -> List[Tuple[float, float]]:
    guarded = _insert_corner_guards(pts, closed=closed, guard_m=4.5)
    return catmull_rom(guarded, step=step, closed=closed, max_straight_step=max_straight_step)


def _compute_junction_leg_trims(
    edges: List[Dict[str, Any]],
    deg: Dict[int, int],
    node_pos: Dict[int, Tuple[float, float]],
    on_roundabout: set,
    profiles: Dict[str, Any],
) -> Tuple[Dict[int, Dict[str, Any]], Dict[Tuple[str, bool], float]]:
    """Compute exact per-leg analytical curb-fillet trim setbacks at every deg >= 3
    junction node — completely eliminating legacy `radius = max(hw) + 1.0` fan bloat!"""
    max_trim_ratio = float(profiles["junction_curb_fillet_contract"]["max_trim_ratio_of_edge"])

    # Gather incident legs at each node
    inc_legs: Dict[int, List[Dict[str, Any]]] = defaultdict(list)
    for e in edges:
        pts_raw = catmull_rom_v3(e["raw"], step=3.0, closed=e["closed"], max_straight_step=4.0)
        cum_raw = cumulative(pts_raw)
        e["_pre_pts"] = pts_raw
        e["_pre_cum"] = cum_raw
        e["_pre_len"] = cum_raw[-1]
        if cum_raw[-1] < 0.25:
            continue
        if deg[e["start"]] >= 3 and not e["closed"]:
            u = _norm(_sub(pts_raw[min(2, len(pts_raw) - 1)], pts_raw[0]))
            if u != (0.0, 0.0):
                inc_legs[e["start"]].append({
                    "edge_id": e["id"],
                    "at_start": True,
                    "u": u,
                    "theta": math.atan2(u[1], u[0]),
                    "hw": e["road"]["width_m"] * 0.5,
                    "edge_len": cum_raw[-1],
                    "fillet_r": _fillet_radius_for_road(e["road"]),
                    "road": e["road"],
                })
        if deg[e["end"]] >= 3 and not e["closed"]:
            u = _norm(_sub(pts_raw[max(0, len(pts_raw) - 3)], pts_raw[-1]))
            if u != (0.0, 0.0):
                inc_legs[e["end"]].append({
                    "edge_id": e["id"],
                    "at_start": False,
                    "u": u,
                    "theta": math.atan2(u[1], u[0]),
                    "hw": e["road"]["width_m"] * 0.5,
                    "edge_len": cum_raw[-1],
                    "fillet_r": _fillet_radius_for_road(e["road"]),
                    "road": e["road"],
                })

    leg_trims: Dict[Tuple[str, bool], float] = {}
    junction_specs: Dict[int, Dict[str, Any]] = {}

    for n in sorted(inc_legs.keys()):
        legs = sorted(inc_legs[n], key=lambda l: (l["theta"], l["edge_id"], l["at_start"]))
        k = len(legs)
        if k < 2:
            continue
        cx, cy = node_pos[n]
        req_trim = [0.25] * k
        pair_corners: List[Dict[str, Any]] = []

        for i in range(k):
            j = (i + 1) % k
            li, lj = legs[i], legs[j]
            alpha = (lj["theta"] - li["theta"]) % (2.0 * math.pi)
            if alpha <= 1e-6:
                alpha = 2.0 * math.pi
            ui, uj = li["u"], lj["u"]
            nli, nlj = _left(ui), _left(uj)
            hwi, hwj = li["hw"], lj["hw"]

            # Intersect leg i's LEFT edge (+hwi * nli) with leg j's RIGHT edge (-hwj * nlj)
            det = ui[1] * uj[0] - ui[0] * uj[1]  # == -sin(alpha)
            rx = -(hwi * nli[0] + hwj * nlj[0])
            ry = -(hwi * nli[1] + hwj * nlj[1])

            rf = min(li["fillet_r"], lj["fillet_r"])
            if abs(det) > 0.25 and 0.26 < alpha < (math.pi - 0.26):
                ti0 = (rx * (-uj[1]) - ry * (-uj[0])) / det
                tj0 = (ui[0] * ry - ui[1] * rx) / det
                # Analytical sharp corner point
                px_sharp = cx + hwi * nli[0] + ti0 * ui[0]
                py_sharp = cy + hwi * nli[1] + ti0 * ui[1]

                # Add controlled inward fillet tangent distance for well-behaved corners
                tan_half = math.tan(0.5 * alpha)
                tan_add = (rf / tan_half) if tan_half > 0.2 else 0.0
                tan_add = min(tan_add, 2.2, 0.16 * min(li["edge_len"], lj["edge_len"]))

                ti = max(0.25, ti0 + tan_add)
                tj = max(0.25, tj0 + tan_add)
                # Guard against extreme narrow acute intersections
                ti_cap = min(hwi + hwj + 4.0, max_trim_ratio * li["edge_len"])
                tj_cap = min(hwi + hwj + 4.0, max_trim_ratio * lj["edge_len"])
                ti = min(ti, ti_cap)
                tj = min(tj, tj_cap)
                pair_corners.append({
                    "i": i, "j": j,
                    "alpha_deg": round(math.degrees(alpha), 2),
                    "fillet_r_m": round(rf, 3),
                    "sharp_corner_xy": (px_sharp, py_sharp),
                    "has_fillet": bool(tan_add > 0.05 and ti0 >= -0.5 and tj0 >= -0.5),
                })
            else:
                # Near-collinear or sharp Y-fork: tight projection, zero +1.0 m fan bloat
                ti = min(max(0.25, hwj * 0.85), max_trim_ratio * li["edge_len"])
                tj = min(max(0.25, hwi * 0.85), max_trim_ratio * lj["edge_len"])
                pair_corners.append({
                    "i": i, "j": j,
                    "alpha_deg": round(math.degrees(alpha), 2),
                    "fillet_r_m": 0.0,
                    "sharp_corner_xy": None,
                    "has_fillet": False,
                })

            req_trim[i] = max(req_trim[i], ti)
            req_trim[j] = max(req_trim[j], tj)

        # Finalize each leg's trim setback
        for idx, lg in enumerate(legs):
            t_final = min(req_trim[idx], max_trim_ratio * lg["edge_len"])
            t_final = max(0.20, t_final)
            lg["trim_m"] = round(t_final, 3)
            leg_trims[(lg["edge_id"], lg["at_start"])] = t_final

        # Compute exact bounding radius strictly for terrain grading pad (tight, no +1.0 m bloat!)
        eff_r = max(lg["trim_m"] + lg["hw"] * 0.25 for lg in legs)
        junction_specs[n] = {
            "node": n,
            "legs": legs,
            "pair_corners": pair_corners,
            "effective_grade_radius_m": round(eff_r, 3),
            "is_roundabout_node": n in on_roundabout,
        }

    return junction_specs, leg_trims


def solve_road_profiles_v3(
    roads: List[Dict[str, Any]],
    provider_ref: Any,
    provider_base: Any,
    provider_hydro: Any,
    keep: Callable[[Tuple[float, float]], bool],
    crossings_internal: Optional[List[Dict[str, Any]]] = None,
    profiles: Optional[Dict[str, Any]] = None,
) -> Dict[str, Any]:
    """Unified Pass 1C Solver:
      - Gen 3 bare-earth reference smoothing + twin-boulevard coupling + roundabout planarization
      - Short local-stub grade relaxation fix (eliminates 15.71%/42.93% outliers!)
      - Gen 2 waterway crossing bridges + explicit OSM vehicular bridges + OSM footbridges
      - Analytical per-leg curb-fillet junction setbacks (eliminates +1.0 m fan patches!)
    """
    profiles = profiles or load_profiles_schema()
    gk = profiles["grading_and_kerb_contract"]
    bc = profiles["bridge_and_retaining_wall_contract"]
    edges, deg = build_edges(roads)

    # Map node -> 2D position & roundabout membership
    node_pos: Dict[int, Tuple[float, float]] = {}
    on_roundabout: set = set()
    roundabout_loops: Dict[str, List[int]] = defaultdict(list)
    for r in roads:
        if r["kind"] != "road":
            continue
        for n, p in zip(r["nodes"], r["points"]):
            node_pos[n] = (float(p[0]), float(p[1]))
        if r.get("roundabout"):
            on_roundabout.update(r["nodes"])
            roundabout_loops[r["id"]].extend(r["nodes"])

    # Compute exact analytical curb-fillet junction trims BEFORE slicing edges
    junction_specs, leg_trims = _compute_junction_leg_trims(
        edges, deg, node_pos, on_roundabout, profiles
    )

    # Index hydrology waterway crossings by road_osm_id (matching hydrology_compiler.py!)
    crossings_by_road: Dict[str, List[Dict[str, Any]]] = defaultdict(list)
    for c in (crossings_internal or []):
        rid_key = c.get("road_osm_id") or c.get("road_id")
        if rid_key:
            crossings_by_road[str(rid_key)].append(c)

    # Build trimmed active edges & detect ALL bridges (waterway + OSM bridge=yes / layer>0)
    active_edges: List[Dict[str, Any]] = []
    inc: Dict[int, List[Dict[str, Any]]] = defaultdict(list)
    edge_bridges: Dict[str, List[Dict[str, Any]]] = defaultdict(list)
    bridge_node_min_z: Dict[int, float] = {}
    bridge_records: List[Dict[str, Any]] = []

    br_deck_thick_m = float(bc["vehicular_deck_thickness_m"])

    for e in edges:
        pts_raw = e.pop("_pre_pts", None) or catmull_rom(e["raw"], step=3.0, closed=e["closed"], max_straight_step=4.0)
        cum_raw = e.pop("_pre_cum", None) or cumulative(pts_raw)
        L_raw = e.pop("_pre_len", cum_raw[-1])
        if L_raw < 0.25:
            continue

        t0 = leg_trims.get((e["id"], True), 0.0) if (deg[e["start"]] >= 3 and not e["closed"]) else 0.0
        t1 = leg_trims.get((e["id"], False), 0.0) if (deg[e["end"]] >= 3 and not e["closed"]) else 0.0
        if t0 + t1 >= L_raw - 0.5:
            # Very short inter-junction connector edge — preserve minimal non-zero core
            scale = max(0.0, (L_raw - 0.5) / max(t0 + t1, 1e-6))
            t0 *= scale
            t1 *= scale
            leg_trims[(e["id"], True)] = t0
            leg_trims[(e["id"], False)] = t1

        pts2d = slice_polyline(pts_raw, t0, L_raw - t1, cum_raw)
        if len(pts2d) < 2 or not any(keep(p) for p in pts2d):
            continue
        e["pts2d"] = pts2d
        e["t0"] = t0
        e["t1"] = t1
        active_edges.append(e)
        inc[e["start"]].append(e)
        inc[e["end"]].append(e)

        # Bridge detection on this edge:
        # Source A: Hydrology waterway crossings (`crossings_internal` from hydrology_compiler)
        r = e["road"]
        cum2d = cumulative(pts2d)
        L_e = cum2d[-1]
        for cr in crossings_by_road.get(r["id"], []):
            if cr.get("crossing_type", "bridge") != "bridge":
                continue
            xp, yp = cr.get("at_local_m") or cr.get("at_xy")
            best_d = 1e18
            best_s = None
            for idx in range(len(pts2d) - 1):
                ax, ay = pts2d[idx]
                bx, by = pts2d[idx + 1]
                vx, vy = bx - ax, by - ay
                L2 = vx * vx + vy * vy
                t = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((xp - ax) * vx + (yp - ay) * vy) / L2))
                qx, qy = ax + t * vx, ay + t * vy
                d = math.hypot(xp - qx, yp - qy)
                if d < best_d:
                    best_d = d
                    best_s = cum2d[idx] + t * math.sqrt(L2)
            if best_s is not None and best_d <= max(r["width_m"], 8.0):
                hs = max(float(cr.get("span_length_m", 16.0)) * 0.5, float(cr.get("half_span_m", 6.0)), 6.0)
                s0 = max(0.0, best_s - hs)
                s1 = min(L_e, best_s + hs)
                s_l = max(0.0, best_s - hs - 2.0)
                s_r = min(L_e, best_s + hs + 2.0)
                pl = slice_polyline(pts2d, s_l, min(L_e, s_l + 0.1), cum2d)
                pr = slice_polyline(pts2d, max(0.0, s_r - 0.1), s_r, cum2d)
                z_bl = provider_base.height_m(*pl[0]) if pl else provider_base.height_m(xp, yp)
                z_br = provider_base.height_m(*pr[-1]) if pr else provider_base.height_m(xp, yp)
                z_water = float(cr.get("z_water_m", cr.get("water_z_m", provider_hydro.height_m(xp, yp))))
                min_soffit = float(cr.get("min_soffit_clearance_m", float(bc["waterway_freeboard_m"]) - br_deck_thick_m))
                z_deck = max(
                    z_water + min_soffit + br_deck_thick_m,
                    max(z_bl, z_br) + 0.30,
                )
                z_bed = float(cr.get("z_bed_m", cr.get("bed_z_m", z_water - 1.5)))
                br = {
                    "bridge_id": f"BR_HYDRO_{e['id']}_{len(edge_bridges[e['id']])}",
                    "source": "hydrology_waterway_crossing",
                    "road_id": r["id"],
                    "edge_id": e["id"],
                    "road_class": r["road_class"],
                    "kind": "vehicular_waterway_bridge",
                    "s0": s0,
                    "s1": s1,
                    "span_length_m": round(s1 - s0, 2),
                    "z_deck": round(z_deck, 3),
                    "z_water": round(z_water, 3),
                    "z_bed": round(z_bed, 3),
                    "clearance_m": round(z_deck - z_water, 3),
                    "center_xy": [round(xp, 2), round(yp, 2)],
                }
                edge_bridges[e["id"]].append(br)
                dist_start = best_s - hs
                if dist_start < float(bc["vehicular_approach_ramp_m"]) * 2.5:
                    mg_edge = _max_grade_for_road(r, profiles) * 0.85
                    need = z_deck - mg_edge * max(0.0, dist_start)
                    bridge_node_min_z[e["start"]] = max(bridge_node_min_z.get(e["start"], -1e9), need)
                dist_end = (L_e - best_s) - hs
                if dist_end < float(bc["vehicular_approach_ramp_m"]) * 2.5:
                    mg_edge = _max_grade_for_road(r, profiles) * 0.85
                    need = z_deck - mg_edge * max(0.0, dist_end)
                    bridge_node_min_z[e["end"]] = max(bridge_node_min_z.get(e["end"], -1e9), need)

        # Source B: Explicit OSM bridge=yes / layer > 0 on vehicular road way!
        if r.get("bridge") and not edge_bridges.get(e["id"]):
            zs_base = [provider_base.height_m(p[0], p[1]) for p in pts2d]
            zs_hydro = [provider_hydro.height_m(p[0], p[1]) for p in pts2d]
            z_end0 = provider_ref.height_m(pts2d[0][0], pts2d[0][1])
            z_end1 = provider_ref.height_m(pts2d[-1][0], pts2d[-1][1])
            z_min_ground = min(min(zs_base), min(zs_hydro))
            # Bridge deck clears underlying channel/ground by osm_vehicular_bridge_clearance_m
            # while smoothly connecting to approach nodes
            z_deck = max(max(z_end0, z_end1) + 0.15, z_min_ground + float(bc["osm_vehicular_bridge_clearance_m"]))
            mid_p = pts2d[len(pts2d) // 2]
            br = {
                "bridge_id": f"BR_OSM_{r['osm_way_id']}_{len(edge_bridges[e['id']])}",
                "source": "osm_bridge_tag",
                "road_id": r["id"],
                "edge_id": e["id"],
                "road_class": r["road_class"],
                "kind": "vehicular_osm_bridge",
                "s0": 0.0,
                "s1": L_e,
                "span_length_m": round(L_e, 2),
                "z_deck": round(z_deck, 3),
                "z_bed": round(z_min_ground, 3),
                "clearance_m": round(z_deck - z_min_ground, 3),
                "center_xy": [round(mid_p[0], 2), round(mid_p[1], 2)],
            }
            edge_bridges[e["id"]].append(br)
            bridge_node_min_z[e["start"]] = max(bridge_node_min_z.get(e["start"], -1e9), z_deck - 0.25)
            bridge_node_min_z[e["end"]] = max(bridge_node_min_z.get(e["end"], -1e9), z_deck - 0.25)

    # Step 2: Solve unified node elevations with Gen 3 twin-boulevard coupling,
    # roundabout planarization, bridge deck minimums, AND short local-stub grade fix!
    z_node: Dict[int, float] = {}
    for n, (x, y) in node_pos.items():
        z0 = provider_ref.height_m(x, y)
        if n in bridge_node_min_z:
            z0 = max(z0, bridge_node_min_z[n])
        z_node[n] = z0

    # Group roundabout connected components for planarization (<= 2.0% tilt)
    rb_groups: List[set] = []
    if on_roundabout:
        rb_adj: Dict[int, set] = defaultdict(set)
        for e in active_edges:
            if e["road"].get("roundabout"):
                rb_adj[e["start"]].add(e["end"])
                rb_adj[e["end"]].add(e["start"])
        seen_rb: set = set()
        for n in sorted(on_roundabout):
            if n in seen_rb:
                continue
            comp = set()
            stack = [n]
            seen_rb.add(n)
            while stack:
                cur = stack.pop()
                comp.add(cur)
                for nb in rb_adj.get(cur, ()):
                    if nb not in seen_rb:
                        seen_rb.add(nb)
                        stack.append(nb)
            rb_groups.append(comp)

    # Find twin divided carriageway lateral couplings (parallel oneway arterials within 4..26 m)
    lateral_pairs: List[Tuple[int, int, float]] = []
    oneway_art_nodes = sorted({
        n for e in active_edges
        if _is_arterial_road(e["road"]) and e["road"].get("oneway") and not e["road"].get("roundabout")
        for n in (e["start"], e["end"]) if n in node_pos
    })
    for idx_a in range(len(oneway_art_nodes)):
        na = oneway_art_nodes[idx_a]
        xa, ya = node_pos[na]
        for idx_b in range(idx_a + 1, len(oneway_art_nodes)):
            nb = oneway_art_nodes[idx_b]
            xb, yb = node_pos[nb]
            d = math.hypot(xb - xa, yb - ya)
            if 4.0 <= d <= 26.0:
                lateral_pairs.append((na, nb, d))

    # Build edge connectivity list using ACTUAL trimmed length for exact grade feasibility
    edge_constraints: List[Tuple[int, int, float, float, bool]] = []
    for e in active_edges:
        u, v = e["start"], e["end"]
        if u == v or u not in z_node or v not in z_node:
            continue
        L_trim = cumulative(e["pts2d"])[-1]
        mg = _max_grade_for_road(e["road"], profiles)
        has_br = bool(edge_bridges.get(e["id"]))
        edge_constraints.append((u, v, max(L_trim, 0.5), mg, has_br))

    max_lat_slope = float(gk["divided_carriageway_max_cross_slope"])

    # Phase A: Smooth terrain-following relaxation (24 passes)
    z_ref_node = dict(z_node)
    for _ in range(24):
        for u, v, L_e, mg, has_br in edge_constraints:
            lim = mg * L_e * 0.90
            dz = z_node[v] - z_node[u]
            if abs(dz) > lim:
                excess = (abs(dz) - lim) * 0.5
                sgn = 1.0 if dz > 0.0 else -1.0
                z_node[u] += sgn * excess
                z_node[v] -= sgn * excess
        for na, nb, d in lateral_pairs:
            lim = max_lat_slope * d
            dz = z_node[nb] - z_node[na]
            if abs(dz) > lim:
                excess = (abs(dz) - lim) * 0.5
                sgn = 1.0 if dz > 0.0 else -1.0
                z_node[na] += sgn * excess
                z_node[nb] -= sgn * excess
        for n in z_node:
            z_node[n] = 0.88 * z_node[n] + 0.12 * z_ref_node[n]
            if n in bridge_node_min_z:
                z_node[n] = max(z_node[n], bridge_node_min_z[n])

    # Planarized roundabout rings FIRST (tilt <= 2.0%) so post-roundabout projection enforces grades cleanly!
    rb_tilt_cap = float(gk["roundabout_max_plane_tilt"])
    std_tilt_cap = float(gk["standard_junction_max_plane_tilt"])
    roundabout_planes: Dict[int, Tuple[float, float, float, float, float]] = {}
    roundabout_summaries: List[Dict[str, Any]] = []
    rb_pinned_nodes: set = set()

    for rb_idx, comp in enumerate(rb_groups):
        pts_c = [node_pos[n] for n in sorted(comp) if n in node_pos]
        zs_c = [z_node[n] for n in sorted(comp) if n in z_node]
        if len(pts_c) < 3:
            continue
        cx = sum(p[0] for p in pts_c) / len(pts_c)
        cy = sum(p[1] for p in pts_c) / len(pts_c)
        A = np.array([[p[0] - cx, p[1] - cy, 1.0] for p in pts_c], dtype=np.float64)
        b_vec = np.array(zs_c, dtype=np.float64)
        sol, _, _, _ = np.linalg.lstsq(A, b_vec, rcond=None)
        gx, gy, z0_fit = float(sol[0]), float(sol[1]), float(sol[2])
        gmag = math.hypot(gx, gy)
        if gmag > rb_tilt_cap:
            gx *= rb_tilt_cap / gmag
            gy *= rb_tilt_cap / gmag
            gmag = rb_tilt_cap
        for n in comp:
            if n in node_pos:
                nx, ny = node_pos[n]
                z_node[n] = z0_fit + gx * (nx - cx) + gy * (ny - cy)
                roundabout_planes[n] = (cx, cy, z0_fit, gx, gy)
                rb_pinned_nodes.add(n)
        radii = [math.hypot(p[0] - cx, p[1] - cy) for p in pts_c]
        r_mean = sum(radii) / len(radii)
        cw_edges = 0
        ccw_edges = 0
        for e in active_edges:
            if e["road"].get("roundabout") and e["start"] in comp and e["end"] in comp:
                p0, p1 = e["pts2d"][0], e["pts2d"][-1]
                cr = (p0[0] - cx) * (p1[1] - cy) - (p0[1] - cy) * (p1[0] - cx)
                if cr < 0:
                    cw_edges += 1
                elif cr > 0:
                    ccw_edges += 1
        roundabout_summaries.append({
            "roundabout_id": f"RB_{rb_idx:03d}",
            "center_enu_m": [round(cx, 2), round(cy, 2)],
            "elevation_m": round(z0_fit, 3),
            "measured_osm_radius_m": round(r_mean, 2),
            "radius_min_max_m": [round(min(radii), 2), round(max(radii), 2)],
            "plane_tilt_pct": round(gmag * 100.0, 3),
            "node_count": len(comp),
            "clockwise_edges": cw_edges,
            "ccw_edges": ccw_edges,
            "lht_clockwise_valid": bool(cw_edges >= ccw_edges),
        })

    # Phase B: Hard edge-grade constraint projection AFTER roundabout planarization (96 passes)
    # Propagates bridge deck minimums & roundabout pins smoothly outward at <= max_grade!
    for _ in range(96):
        max_viol = 0.0
        for u, v, L_e, mg, has_br in edge_constraints:
            lim = mg * L_e * 0.88
            dz = z_node[v] - z_node[u]
            if abs(dz) > lim:
                viol = abs(dz) - lim
                max_viol = max(max_viol, viol)
                sgn = 1.0 if dz > 0.0 else -1.0
                u_pin = (u in rb_pinned_nodes) or (u in bridge_node_min_z and sgn < 0.0)
                v_pin = (v in rb_pinned_nodes) or (v in bridge_node_min_z and sgn > 0.0)
                if u_pin and not v_pin:
                    z_node[v] = z_node[u] + sgn * lim
                elif v_pin and not u_pin:
                    z_node[u] = z_node[v] - sgn * lim
                elif not u_pin and not v_pin:
                    z_node[u] += sgn * viol * 0.5
                    z_node[v] -= sgn * viol * 0.5
        for na, nb, d in lateral_pairs:
            lim = max_lat_slope * d
            dz = z_node[nb] - z_node[na]
            if abs(dz) > lim:
                excess = (abs(dz) - lim) * 0.5
                sgn = 1.0 if dz > 0.0 else -1.0
                if na not in rb_pinned_nodes:
                    z_node[na] += sgn * excess
                if nb not in rb_pinned_nodes:
                    z_node[nb] -= sgn * excess
        for n, z_min_b in bridge_node_min_z.items():
            if n in z_node and z_node[n] < z_min_b:
                z_node[n] = z_min_b
        if max_viol < 1e-4:
            break

    # Step 3: Build planar junction tangent planes (tilt <= 2.0% roundabout, <= 3.0% standard)
    # Flatten plane tilt to 0 on tight short-edge junctions so plane tilt never spikes short stubs!
    short_edge_nodes = set()
    for u, v, L_e, _, _ in edge_constraints:
        if L_e < 16.0:
            short_edge_nodes.add(u)
            short_edge_nodes.add(v)

    junction_planes: Dict[int, Tuple[float, float, float, float, float]] = {}
    for n in sorted(junction_specs.keys()):
        if n not in node_pos:
            continue
        if n in roundabout_planes:
            junction_planes[n] = roundabout_planes[n]
            continue
        x0, y0 = node_pos[n]
        z0 = z_node[n]
        if n in short_edge_nodes or n in bridge_node_min_z:
            junction_planes[n] = (x0, y0, z0, 0.0, 0.0)
            continue
        eps = 4.0
        gx = (provider_ref.height_m(x0 + eps, y0) - provider_ref.height_m(x0 - eps, y0)) / (2.0 * eps)
        gy = (provider_ref.height_m(x0, y0 + eps) - provider_ref.height_m(x0, y0 - eps)) / (2.0 * eps)
        gmag = math.hypot(gx, gy)
        if gmag > std_tilt_cap:
            gx *= std_tilt_cap / gmag
            gy *= std_tilt_cap / gmag
        junction_planes[n] = (x0, y0, z0, gx, gy)

    def eval_plane(n: int, x: float, y: float) -> float:
        x0, y0, z0, gx, gy = junction_planes[n]
        return z0 + gx * (x - x0) + gy * (y - y0)

    # Step 4: Longitudinal 3D elevation profile per active edge
    corridors: List[Dict[str, Any]] = []
    bridge_spans: List[Dict[str, Any]] = []
    junction_disks: List[Dict[str, Any]] = []
    max_grade_observed = 0.0
    max_grade_arterial = 0.0
    max_grade_local = 0.0

    approach_ramp = float(bc["vehicular_approach_ramp_m"])
    under_asph = float(gk["under_asphalt_subbase_offset_m"])
    batter_w = float(gk["verge_batter_width_m"])
    kerb_bevel_w = float(gk["kerb_bevel_width_m"])
    pave_w = float(gk["pavement_width_m"])
    pave_taper_w = float(gk["pavement_outer_taper_m"])
    kerb_min_edge = float(gk["kerb_min_edge_m"])

    for e in active_edges:
        pts = e["pts2d"]
        cum = cumulative(pts)
        n_pts = len(pts)
        r = e["road"]
        mg = _max_grade_for_road(r, profiles)
        bridges = edge_bridges.get(e["id"], [])
        is_art = _is_arterial_road(r)

        z_raw: List[float] = []
        is_bridge_pt = [False] * n_pts
        for i, p in enumerate(pts):
            s = cum[i]
            zr = provider_ref.height_m(p[0], p[1])
            zb = provider_base.height_m(p[0], p[1])
            in_br = False
            z_val = zr
            for br in bridges:
                if br["s0"] <= s <= br["s1"]:
                    z_val = br["z_deck"]
                    in_br = True
                    break
                d_out = (br["s0"] - s) if s < br["s0"] else (s - br["s1"])
                if 0.0 < d_out < approach_ramp:
                    u = d_out / approach_ramp
                    w = 0.5 * (1.0 + math.cos(math.pi * u))
                    z_val = max(z_val, max(zr, zb) * (1.0 - w) + br["z_deck"] * w)
            z_raw.append(z_val)
            is_bridge_pt[i] = in_br

        z_prof = _smooth_profile_gaussian(cum, z_raw, sigma_m=10.0, pinned_mask=is_bridge_pt)

        # Endpoint elevations pinned strictly to junction tangent planes or shared solved nodes
        if e["start"] in junction_planes:
            z_start = eval_plane(e["start"], pts[0][0], pts[0][1])
            _, _, _, gx, gy = junction_planes[e["start"]]
            t_dir = _norm(_sub(pts[1], pts[0]))
            dz_start = gx * t_dir[0] + gy * t_dir[1]
        elif deg[e["start"]] >= 2 and e["start"] in z_node:
            z_start = z_node[e["start"]]
            dz_start = (z_prof[1] - z_prof[0]) / max(cum[1] - cum[0], 1e-4)
        else:
            z_start = z_prof[0]
            dz_start = (z_prof[1] - z_prof[0]) / max(cum[1] - cum[0], 1e-4)

        if e["end"] in junction_planes:
            z_end = eval_plane(e["end"], pts[-1][0], pts[-1][1])
            _, _, _, gx, gy = junction_planes[e["end"]]
            t_dir = _norm(_sub(pts[-1], pts[-2]))
            dz_end = gx * t_dir[0] + gy * t_dir[1]
        elif deg[e["end"]] >= 2 and e["end"] in z_node:
            z_end = z_node[e["end"]]
            dz_end = (z_prof[-1] - z_prof[-2]) / max(cum[-1] - cum[-2], 1e-4)
        else:
            z_end = z_prof[-1]
            dz_end = (z_prof[-1] - z_prof[-2]) / max(cum[-1] - cum[-2], 1e-4)

        # Keep bridge deck elevations pinned if entire edge is an OSM bridge!
        if all(is_bridge_pt) and bridges:
            br_z = max(br["z_deck"] for br in bridges)
            z_prof = [br_z for _ in range(n_pts)]
            if e["start"] in junction_planes:
                z_prof[0] = max(z_start, br_z)
            if e["end"] in junction_planes:
                z_prof[-1] = max(z_end, br_z)
        else:
            z_prof = _hermite_pin_ends(cum, z_prof, z_start, dz_start, z_end, dz_end, blend_len=min(12.0, cum[-1] * 0.45))
            if any(is_bridge_pt):
                # Enforce exact bridge deck elevation floor first
                for i in range(n_pts):
                    if is_bridge_pt[i]:
                        for br in bridges:
                            if br["s0"] <= cum[i] <= br["s1"]:
                                z_prof[i] = max(z_prof[i], br["z_deck"])
                # Exact outward vertical-curve ramp envelope from every bridge abutment:
                # caps BOTH |grade| <= mg AND |delta_grade| <= 0.034 per step -> 0 abrupt kinks!
                for _ in range(12):
                    # Forward march from bridge spans (left -> right)
                    for i in range(1, n_pts):
                        if is_bridge_pt[i]:
                            continue
                        ds = max(cum[i] - cum[i - 1], 1e-4)
                        if is_bridge_pt[i - 1]:
                            max_drop = 0.034 * ds
                        else:
                            ds_prev = max(cum[i - 1] - cum[i - 2], 1e-4) if i >= 2 else ds
                            g_prev = (z_prof[i - 1] - z_prof[i - 2]) / ds_prev if i >= 2 else 0.0
                            g_lim = max(-mg, g_prev - 0.034)
                            max_drop = -g_lim * ds
                        if z_prof[i] < z_prof[i - 1] - max_drop:
                            z_prof[i] = z_prof[i - 1] - max_drop
                    # Backward march from bridge spans (right -> left)
                    for i in range(n_pts - 2, -1, -1):
                        if is_bridge_pt[i]:
                            continue
                        ds = max(cum[i + 1] - cum[i], 1e-4)
                        if is_bridge_pt[i + 1]:
                            max_drop = 0.034 * ds
                        else:
                            ds_next = max(cum[i + 2] - cum[i + 1], 1e-4) if i + 2 < n_pts else ds
                            g_next = (z_prof[i + 1] - z_prof[i + 2]) / ds_next if i + 2 < n_pts else 0.0
                            g_lim = max(-mg, g_next - 0.034)
                            max_drop = -g_lim * ds
                        if z_prof[i] < z_prof[i + 1] - max_drop:
                            z_prof[i] = z_prof[i + 1] - max_drop
                    # Smooth sag transitions gently while NEVER dipping abutment step > 3.5%
                    for i in range(1, n_pts - 1):
                        if is_bridge_pt[i] or is_bridge_pt[i - 1] or is_bridge_pt[i + 1]:
                            continue
                        ds0 = max(cum[i] - cum[i - 1], 0.35)
                        ds1 = max(cum[i + 1] - cum[i], 0.35)
                        g0 = (z_prof[i] - z_prof[i - 1]) / ds0
                        g1 = (z_prof[i + 1] - z_prof[i]) / ds1
                        if abs(g1 - g0) > 0.036:
                            z_lin = z_prof[i - 1] + (z_prof[i + 1] - z_prof[i - 1]) * (ds0 / (ds0 + ds1))
                            z_prof[i] = 0.45 * z_prof[i] + 0.55 * z_lin
            else:
                # Non-bridge road: strict bilateral grade clamping
                for _ in range(32):
                    changed = False
                    for i in range(1, n_pts - 1):
                        ds = max(cum[i] - cum[i - 1], 1e-4)
                        lim = mg * ds
                        dz = z_prof[i] - z_prof[i - 1]
                        if dz > lim:
                            z_prof[i] = z_prof[i - 1] + lim
                            changed = True
                        elif dz < -lim:
                            z_prof[i] = z_prof[i - 1] - lim
                            changed = True
                    for i in range(n_pts - 2, 0, -1):
                        ds = max(cum[i + 1] - cum[i], 1e-4)
                        lim = mg * ds
                        dz = z_prof[i] - z_prof[i + 1]
                        if dz > lim:
                            z_prof[i] = z_prof[i + 1] + lim
                            changed = True
                        elif dz < -lim:
                            z_prof[i] = z_prof[i + 1] - lim
                            changed = True
                    if not changed:
                        break
                if e["start"] in junction_planes or (deg[e["start"]] >= 2 and e["start"] in z_node):
                    z_prof[0] = z_start
                if e["end"] in junction_planes or (deg[e["end"]] >= 2 and e["end"] in z_node):
                    z_prof[-1] = z_end
                # Smooth interior curvature after endpoint pinning (0 kinks > 5%!)
                for _ in range(16):
                    changed_k = False
                    for i in range(1, n_pts - 1):
                        ds0 = max(cum[i] - cum[i - 1], 0.35)
                        ds1 = max(cum[i + 1] - cum[i], 0.35)
                        g0 = (z_prof[i] - z_prof[i - 1]) / ds0
                        g1 = (z_prof[i + 1] - z_prof[i]) / ds1
                        if abs(g1 - g0) > 0.036:
                            z_lin = z_prof[i - 1] + (z_prof[i + 1] - z_prof[i - 1]) * (ds0 / (ds0 + ds1))
                            z_prof[i] = 0.40 * z_prof[i] + 0.60 * z_lin
                            changed_k = True
                    if not changed_k:
                        break
                if cum[-1] > 0.25:
                    endpoint_grade = abs(z_prof[-1] - z_prof[0]) / cum[-1]
                    worst_seg = max(
                        abs(z_prof[i + 1] - z_prof[i]) / max(cum[i + 1] - cum[i], 1e-4)
                        for i in range(n_pts - 1)
                    )
                    if worst_seg > mg + 0.002 and endpoint_grade <= mg + 0.005:
                        z0_e, z1_e = z_prof[0], z_prof[-1]
                        z_prof = [z0_e + (z1_e - z0_e) * (cum[i] / cum[-1]) for i in range(n_pts)]

        for i in range(n_pts - 1):
            ds = cum[i + 1] - cum[i]
            if ds > 0.35 and (keep(pts[i]) or keep(pts[i + 1])):
                ag = abs(z_prof[i + 1] - z_prof[i]) / ds
                max_grade_observed = max(max_grade_observed, ag)
                if is_art:
                    max_grade_arterial = max(max_grade_arterial, ag)
                else:
                    max_grade_local = max(max_grade_local, ag)

        pts_xyz = [(pts[i][0], pts[i][1], z_prof[i]) for i in range(n_pts)]
        e["pts_xyz"] = pts_xyz
        e["cum"] = cum
        e["is_bridge_pt"] = is_bridge_pt
        e["bridges"] = bridges
        bridge_records.extend(bridges)

        hw = r["width_m"] * 0.5
        has_k = _is_kerbed_road(r) and not r.get("roundabout") and cum[-1] >= kerb_min_edge and not bridges
        verge_extra = (kerb_bevel_w + pave_w + pave_taper_w) if has_k else 0.75
        for i in range(n_pts - 1):
            if is_bridge_pt[i] or is_bridge_pt[i + 1]:
                bridge_spans.append({
                    "a": pts_xyz[i],
                    "b": pts_xyz[i + 1],
                    "half_width_m": hw + 1.2,
                    "road_id": r["id"],
                })
                continue
            corridors.append({
                "a": pts_xyz[i],
                "b": pts_xyz[i + 1],
                "half_width_m": hw,
                "verge_extra_m": verge_extra,
                "batter_width_m": batter_w,
                "under_asphalt_offset_m": under_asph,
                "has_kerb": has_k,
                "road_id": r["id"],
            })

    # Tight junction grading disks (uses exact curb-fillet effective radius, NOT bloated +1.0 m!)
    for n, (x0, y0, z0, gx, gy) in junction_planes.items():
        if keep((x0, y0)):
            eff_r = junction_specs[n]["effective_grade_radius_m"]
            junction_disks.append({
                "node": n,
                "x0": x0, "y0": y0, "z0": z0, "gx": gx, "gy": gy,
                "radius_m": eff_r,
                "verge_extra_m": 0.65,
                "batter_width_m": batter_w,
                "under_asphalt_offset_m": under_asph,
            })

    # Source C: Solve explicit OSM pedestrian & cycle bridges so they NEVER drape onto water!
    footbridge_records: List[Dict[str, Any]] = []
    for r in roads:
        if r["kind"] not in ("footpath", "cycleway") or not r.get("bridge"):
            continue
        if len(r["points"]) < 2 or not any(keep(p) for p in r["points"]):
            continue
        pts2d = catmull_rom(r["points"], step=2.5, closed=False, max_straight_step=3.0)
        zs_g = [min(provider_base.height_m(p[0], p[1]), provider_hydro.height_m(p[0], p[1])) for p in pts2d]
        z_end0 = provider_base.height_m(pts2d[0][0], pts2d[0][1])
        z_end1 = provider_base.height_m(pts2d[-1][0], pts2d[-1][1])
        z_bed = min(zs_g)
        z_deck = max(max(z_end0, z_end1) + 0.15, z_bed + float(bc["footbridge_clearance_m"]))
        cum_fb = cumulative(pts2d)
        pts_xyz = [(p[0], p[1], z_deck) for p in pts2d]
        mid_p = pts2d[len(pts2d) // 2]
        fb_rec = {
            "bridge_id": f"BR_OSM_PED_{r['osm_way_id']}",
            "source": "osm_pedestrian_bridge_tag",
            "road_id": r["id"],
            "road_class": r["road_class"],
            "kind": f"{r['kind']}_bridge",
            "span_length_m": round(cum_fb[-1], 2),
            "width_m": r["width_m"],
            "z_deck": round(z_deck, 3),
            "z_bed": round(z_bed, 3),
            "clearance_m": round(z_deck - z_bed, 3),
            "center_xy": [round(mid_p[0], 2), round(mid_p[1], 2)],
            "pts_xyz": pts_xyz,
        }
        footbridge_records.append(fb_rec)
        for i in range(len(pts_xyz) - 1):
            bridge_spans.append({
                "a": pts_xyz[i],
                "b": pts_xyz[i + 1],
                "half_width_m": r["width_m"] * 0.5 + 0.8,
                "road_id": r["id"],
            })

    return {
        "active_edges": active_edges,
        "deg": deg,
        "inc": inc,
        "node_pos": node_pos,
        "on_roundabout": on_roundabout,
        "junction_specs": junction_specs,
        "junction_planes": junction_planes,
        "corridors": corridors,
        "bridge_spans": bridge_spans,
        "junction_disks": junction_disks,
        "bridge_records": bridge_records,
        "footbridge_records": footbridge_records,
        "roundabout_summaries": roundabout_summaries,
        "max_grade_observed": round(max_grade_observed, 4),
        "max_grade_arterial": round(max_grade_arterial, 4),
        "max_grade_local": round(max_grade_local, 4),
    }


# ============================================================================
# 3. Pass 2A Terrain Corridor Grading (Skips Water & Bridge Spans!)
# ============================================================================
def grade_road_corridors_v3(
    dem_grid: np.ndarray,
    corridors: Sequence[Dict[str, Any]],
    junction_disks: Sequence[Dict[str, Any]],
    bridge_spans: Sequence[Dict[str, Any]],
    water_mask: np.ndarray,
    x_min: float,
    y_max: float,
    spacing_m: float,
) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    """Full-width Pass 2A road corridor grading protecting BOTH water_mask AND
    bridge_spans so channels and underpasses remain cleanly carved under bridges."""
    h, w = dem_grid.shape
    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    gx, gy = np.meshgrid(xs, ys)

    # Rasterize bridge-span protection mask FIRST so terrain under bridges is never lifted
    bridge_mask = np.zeros((h, w), dtype=bool)
    for bs in bridge_spans:
        ax, ay, _ = bs["a"]
        bx, by, _ = bs["b"]
        hw = bs["half_width_m"]
        c0 = max(0, int(math.floor((min(ax, bx) - hw - x_min) / spacing_m)))
        c1 = min(w - 1, int(math.ceil((max(ax, bx) + hw - x_min) / spacing_m)))
        r0 = max(0, int(math.floor((y_max - (max(ay, by) + hw)) / spacing_m)))
        r1 = min(h - 1, int(math.ceil((y_max - (min(ay, by) - hw)) / spacing_m)))
        if c1 < c0 or r1 < r0:
            continue
        sx = gx[r0:r1 + 1, c0:c1 + 1]
        sy = gy[r0:r1 + 1, c0:c1 + 1]
        vx, vy = bx - ax, by - ay
        L2 = vx * vx + vy * vy
        t = np.zeros_like(sx) if L2 < 1e-9 else np.clip(((sx - ax) * vx + (sy - ay) * vy) / L2, 0.0, 1.0)
        d = np.hypot(sx - (ax + t * vx), sy - (ay + t * vy))
        bridge_mask[r0:r1 + 1, c0:c1 + 1] |= (d <= hw)

    protected_mask = water_mask | bridge_mask

    w_sum = np.zeros((h, w), dtype=np.float64)
    wz_sum = np.zeros((h, w), dtype=np.float64)
    max_w = np.zeros((h, w), dtype=np.float64)
    asphalt_ceil = np.full((h, w), 1e9, dtype=np.float64)
    road_surface_mask = np.zeros((h, w), dtype=bool)
    road_shoulder_mask = np.zeros((h, w), dtype=bool)

    def _apply_zone(r0, r1, c0, c1, d, z_center, hw, verge_extra, batter, under_off, has_kerb):
        edge_outer = hw + verge_extra
        reach = edge_outer + batter
        in_reach = d <= reach
        if not np.any(in_reach):
            return
        if has_kerb:
            z_tgt = np.where(
                d <= hw, z_center + under_off,
                np.where(
                    d <= hw + 0.35, z_center + under_off + 0.14 * np.clip((d - hw) / 0.35, 0.0, 1.0),
                    np.where(
                        d <= hw + 2.00, z_center + 0.03,
                        z_center + 0.03 - 0.11 * np.clip((d - (hw + 2.00)) / max(edge_outer - (hw + 2.00), 0.3), 0.0, 1.0),
                    ),
                ),
            )
        else:
            z_tgt = z_center + under_off

        u = np.clip((d - edge_outer) / max(batter, 0.5), 0.0, 1.0)
        wt = np.where(d <= edge_outer, 1.0, 0.5 * (1.0 + np.cos(math.pi * u)))
        wt[~in_reach] = 0.0

        w_acc = wt * wt * wt + 1e-6 * wt
        sub_ws = w_sum[r0:r1 + 1, c0:c1 + 1]
        sub_wzs = wz_sum[r0:r1 + 1, c0:c1 + 1]
        sub_mw = max_w[r0:r1 + 1, c0:c1 + 1]
        m = wt > 1e-5
        sub_ws[m] += w_acc[m]
        sub_wzs[m] += w_acc[m] * z_tgt[m]
        sub_mw[m] = np.maximum(sub_mw[m], wt[m])

        in_carr = d <= (hw + 1.2)
        if np.any(in_carr):
            sub_ceil = asphalt_ceil[r0:r1 + 1, c0:c1 + 1]
            c_off = np.where(d <= hw, -0.08, -0.08 + 0.04 * np.clip((d - hw) / 1.2, 0.0, 1.0))
            sub_ceil[in_carr] = np.minimum(sub_ceil[in_carr], (z_center + c_off)[in_carr])

        road_surface_mask[r0:r1 + 1, c0:c1 + 1] |= (d <= hw + 0.4)
        road_shoulder_mask[r0:r1 + 1, c0:c1 + 1] |= (d <= edge_outer + 1.0)

    for seg in corridors:
        ax, ay, az = seg["a"]
        bx, by, bz = seg["b"]
        hw = seg["half_width_m"]
        ve = seg["verge_extra_m"]
        bat = seg["batter_width_m"]
        reach = hw + ve + bat
        c0 = max(0, int(math.floor((min(ax, bx) - reach - x_min) / spacing_m)))
        c1 = min(w - 1, int(math.ceil((max(ax, bx) + reach - x_min) / spacing_m)))
        r0 = max(0, int(math.floor((y_max - (max(ay, by) + reach)) / spacing_m)))
        r1 = min(h - 1, int(math.ceil((y_max - (min(ay, by) - reach)) / spacing_m)))
        if c1 < c0 or r1 < r0:
            continue
        sx = gx[r0:r1 + 1, c0:c1 + 1]
        sy = gy[r0:r1 + 1, c0:c1 + 1]
        vx, vy = bx - ax, by - ay
        L2 = vx * vx + vy * vy
        t = np.zeros_like(sx) if L2 < 1e-9 else np.clip(((sx - ax) * vx + (sy - ay) * vy) / L2, 0.0, 1.0)
        d = np.hypot(sx - (ax + t * vx), sy - (ay + t * vy))
        z_c = az + t * (bz - az)
        _apply_zone(r0, r1, c0, c1, d, z_c, hw, ve, bat, seg["under_asphalt_offset_m"], seg["has_kerb"])

    for jd in junction_disks:
        x0, y0, z0, jgx, jgy = jd["x0"], jd["y0"], jd["z0"], jd["gx"], jd["gy"]
        rad = jd["radius_m"]
        ve = jd["verge_extra_m"]
        bat = jd["batter_width_m"]
        reach = rad + ve + bat
        c0 = max(0, int(math.floor((x0 - reach - x_min) / spacing_m)))
        c1 = min(w - 1, int(math.ceil((x0 + reach - x_min) / spacing_m)))
        r0 = max(0, int(math.floor((y_max - (y0 + reach)) / spacing_m)))
        r1 = min(h - 1, int(math.ceil((y_max - (y0 - reach)) / spacing_m)))
        if c1 < c0 or r1 < r0:
            continue
        sx = gx[r0:r1 + 1, c0:c1 + 1]
        sy = gy[r0:r1 + 1, c0:c1 + 1]
        d = np.hypot(sx - x0, sy - y0)
        z_c = z0 + jgx * (sx - x0) + jgy * (sy - y0)
        _apply_zone(r0, r1, c0, c1, d, z_c, rad, ve, bat, jd["under_asphalt_offset_m"], False)

    out = dem_grid.astype(np.float64).copy()
    has_g = (w_sum > 1e-9) & (~protected_mask)
    z_avg = np.zeros_like(out)
    z_avg[has_g] = wz_sum[has_g] / w_sum[has_g]
    out[has_g] = out[has_g] * (1.0 - max_w[has_g]) + z_avg[has_g] * max_w[has_g]

    ceil_mask = (asphalt_ceil < 1e8) & (~protected_mask)
    out[ceil_mask] = np.minimum(out[ceil_mask], asphalt_ceil[ceil_mask])

    road_surface_mask &= (~bridge_mask)
    return out.astype(np.float32), road_surface_mask, road_shoulder_mask, bridge_mask


def apply_bilinear_asphalt_ceiling_v3(
    dem_grid: np.ndarray,
    visual_chunks: Dict[str, Dict[str, Any]],
    water_mask: np.ndarray,
    bridge_mask: np.ndarray,
    x_min: float,
    y_max: float,
    spacing_m: float,
    clearance_m: float = 0.070,
) -> Tuple[np.ndarray, int]:
    """Enforce strict 2x2 bilinear DEM ceiling <= z_asphalt - clearance_m under every
    non-bridge asphalt vertex -> guarantees ZERO buried asphalt vertices!"""
    h, w = dem_grid.shape
    x_max = x_min + (w - 1) * spacing_m
    y_min = y_max - (h - 1) * spacing_m
    dem_guard = dem_grid.astype(np.float64).copy()
    clamped = 0
    for cdata in visual_chunks.values():
        m = cdata["layers"].get("asphalt")
        if not m or not m.get("v"):
            continue
        ox, oy = m["origin"]
        for v in m["v"]:
            wx, wy, wz = v[0] + ox, v[1] + oy, v[2]
            if not (x_min <= wx <= x_max and y_min <= wy <= y_max):
                continue
            fc = (wx - x_min) / spacing_m
            fr = (y_max - wy) / spacing_m
            c0 = max(0, min(w - 1, int(math.floor(fc))))
            r0 = max(0, min(h - 1, int(math.floor(fr))))
            ceil_z = wz - clearance_m
            for rr in (r0, min(h - 1, r0 + 1)):
                for cc in (c0, min(w - 1, c0 + 1)):
                    if water_mask[rr, cc] or bridge_mask[rr, cc]:
                        continue
                    if dem_guard[rr, cc] > ceil_z:
                        dem_guard[rr, cc] = ceil_z
                        clamped += 1
    return dem_guard.astype(np.float32), clamped


# ============================================================================
# 4. Spatial Index, Curb-Fillet Junctions, Bridge Meshes & 4-Stream Emitter
# ============================================================================
def _build_road_seg_spatial_index(active_edges: Sequence[Dict[str, Any]], cell_m: float = 24.0):
    grid = defaultdict(list)
    for e in active_edges:
        rid = e["road"]["id"]
        hw = e["road"]["width_m"] * 0.5
        pts = e["pts_xyz"]
        for i in range(len(pts) - 1):
            ax, ay, _ = pts[i]
            bx, by, _ = pts[i + 1]
            c0 = int(math.floor((min(ax, bx) - hw - 3.0) / cell_m))
            c1 = int(math.floor((max(ax, bx) + hw + 3.0) / cell_m))
            r0 = int(math.floor((min(ay, by) - hw - 3.0) / cell_m))
            r1 = int(math.floor((max(ay, by) + hw + 3.0) / cell_m))
            seg = (rid, ax, ay, bx, by, hw)
            for cx in range(c0, c1 + 1):
                for cy in range(r0, r1 + 1):
                    grid[(cx, cy)].append(seg)
    return grid, cell_m


def _point_hits_other_road(x: float, y: float, own_rid: str, grid, cell_m: float, margin: float = 0.85) -> bool:
    cx, cy = int(math.floor(x / cell_m)), int(math.floor(y / cell_m))
    for rid, ax, ay, bx, by, hw in grid.get((cx, cy), ()):
        if rid == own_rid:
            continue
        vx, vy = bx - ax, by - ay
        L2 = vx * vx + vy * vy
        t = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((x - ax) * vx + (y - ay) * vy) / L2))
        d = math.hypot(x - (ax + t * vx), y - (ay + t * vy))
        if d < hw + margin:
            return True
    return False


def _det_seed_u32(*parts: Any) -> int:
    key = "|".join(str(p) for p in parts).encode("utf-8")
    return int.from_bytes(hashlib.sha256(key).digest()[:4], "big")


def _classify_junction_family(jspec: Dict[str, Any]) -> str:
    legs = jspec["legs"]
    k = len(legs)
    if jspec.get("is_roundabout_node"):
        return "JF06_Chandigarh_Roundabout_Chowk"
    classes = {lg["road"]["road_class"] for lg in legs}
    has_hw_service = "RC03_UrbanHighwayServiceLanes" in classes and any(
        c in ("RC11_NarrowResidentialLane", "RC12_IndustrialServiceRoad", "RC08_ModernCommercialAvenue") for c in classes
    )
    if has_hw_service:
        return "JF07_ServiceRoad_SlipMerge"
    has_art = any(_is_arterial_road(lg["road"]) for lg in legs)
    art_count = sum(1 for lg in legs if _is_arterial_road(lg["road"]))
    if any(lg["road"].get("bridge") for lg in legs):
        return "JF08_GradeSeparated_Flyover_Interchange"
    if k == 3:
        return "JF01_ThreeWay_T_Y"
    if k >= 4:
        if art_count >= 3:
            return "JF05_MultiLane_Arterial_Divided" if any(lg["road"].get("oneway") for lg in legs) else "JF03_FourWay_Signalized"
        if has_art:
            return "JF02_FourWay_Unsignalized"
        return "JF04_Small_Residential_V6"
    return "JF04_Small_Residential_V6"


def _quad_bezier_2d(a: Tuple[float, float], ctrl: Tuple[float, float], b: Tuple[float, float], n_seg: int = 4) -> List[Tuple[float, float]]:
    pts: List[Tuple[float, float]] = []
    for k in range(1, n_seg):
        t = k / float(n_seg)
        mt = 1.0 - t
        x = mt * mt * a[0] + 2.0 * mt * t * ctrl[0] + t * t * b[0]
        y = mt * mt * a[1] + 2.0 * mt * t * ctrl[1] + t * t * b[1]
        pts.append((x, y))
    return pts


def _emit_divided_median_caps(
    active_edges: Sequence[Dict[str, Any]],
    edge_inner_edges: Dict[str, Tuple[List[Tuple[float, float, float]], List[Tuple[float, float, float]]]],
    meshes: ChunkedRoadMeshesV3,
    prop_anchors: List[Dict[str, Any]],
    provider_final: Any,
    chunk_size_m: float,
    keep: Callable[[Tuple[float, float]], bool],
    region_id: str,
    kerb_j_setback: float,
    median_rise_m: float = 0.12,
    median_bevel_w_m: float = 0.30,
    min_gap_m: float = 0.35,
    max_gap_m: float = 6.50,
    min_run_m: float = 6.0,
    nose_taper_m: float = 2.5,
) -> Dict[str, int]:
    """M3.0 Fix 4: Emit raised beveled median caps (`median_kerb` + `median_cap`)
    spanning paired opposing one-way divided carriageways (`RC01..RC08`).

    - Strictly preserves independent visual (`roads_v3_visual`) and collision
      (`roads_v3_collision["drivable_layers"]`) ownership via `ChunkedRoadMeshesV3`.
    - Smoothly tapers end noses (`0 -> +12 cm` over `2.5 m`) so vehicle impacts
      never catch on a vertical cliff.
    - Respects junction setbacks (`kerb_j_setback`) so intersections and U-turn
      openings remain unobstructed.
    - Deterministic canonical tie-break (`edge_a < edge_b`) prevents duplicate
      overlapping median triangles.
    """
    # Collect eligible divided one-way RC01..RC08 edges (excluding roundabouts & bridge-only spans)
    div_edges: List[Dict[str, Any]] = []
    for e in active_edges:
        r = e["road"]
        if (
            r.get("oneway")
            and not r.get("roundabout")
            and r.get("road_class") in DIVIDED_MEDIAN_CLASSES
            and e["id"] in edge_inner_edges
            and len(e["pts_xyz"]) >= 2
        ):
            div_edges.append(e)

    if len(div_edges) < 2:
        return {"median_runs": 0, "median_segments": 0, "median_prop_anchors": 0}

    # Build spatial index over inner-edge (right-hand in Indian LHT: -1 side!) segments
    cell_m = 20.0
    seg_index: Dict[Tuple[int, int], List[Tuple[str, int, Tuple[float, float, float], Tuple[float, float, float], Tuple[float, float], str]]] = defaultdict(list)
    for e in div_edges:
        eid = e["id"]
        rc = e["road"]["road_class"]
        _, right_c = edge_inner_edges[eid]
        is_br = e["is_bridge_pt"]
        for i in range(len(right_c) - 1):
            if is_br[i] or is_br[i + 1]:
                continue
            pa, pb = right_c[i], right_c[i + 1]
            d_v = _norm(_sub((pb[0], pb[1]), (pa[0], pa[1])))
            if d_v == (0.0, 0.0):
                continue
            c0 = int(math.floor((min(pa[0], pb[0]) - max_gap_m - 1.0) / cell_m))
            c1 = int(math.floor((max(pa[0], pb[0]) + max_gap_m + 1.0) / cell_m))
            r0 = int(math.floor((min(pa[1], pb[1]) - max_gap_m - 1.0) / cell_m))
            r1 = int(math.floor((max(pa[1], pb[1]) + max_gap_m + 1.0) / cell_m))
            rec = (eid, i, pa, pb, d_v, rc)
            for cx in range(c0, c1 + 1):
                for cy in range(r0, r1 + 1):
                    seg_index[(cx, cy)].append(rec)

    def _find_opposing_inner_pt(
        own_eid: str,
        p: Tuple[float, float, float],
        own_dir: Tuple[float, float],
    ) -> Optional[Tuple[str, Tuple[float, float, float], float]]:
        # In Indian LHT, the opposing carriageway lies to the RIGHT of `own_dir` (-_left(own_dir))
        nl = _left(own_dir)
        nr = (-nl[0], -nl[1])
        cx, cy = int(math.floor(p[0] / cell_m)), int(math.floor(p[1] / cell_m))
        best: Optional[Tuple[str, Tuple[float, float, float], float]] = None
        best_d = max_gap_m + 1.0
        for other_eid, _, oa, ob, odir, _ in seg_index.get((cx, cy), ()):
            if other_eid == own_eid:
                continue
            # Must be opposing traffic direction (parallel divided carriageway)
            if (own_dir[0] * odir[0] + own_dir[1] * odir[1]) > -0.65:
                continue
            vx, vy = ob[0] - oa[0], ob[1] - oa[1]
            L2 = vx * vx + vy * vy
            t = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((p[0] - oa[0]) * vx + (p[1] - oa[1]) * vy) / L2))
            qx = oa[0] + t * vx
            qy = oa[1] + t * vy
            qz = oa[2] + t * (ob[2] - oa[2])
            dx, dy = qx - p[0], qy - p[1]
            dist = math.hypot(dx, dy)
            if not (min_gap_m <= dist <= max_gap_m):
                continue
            # Must be on the inner (right-hand) side of own carriageway (dot(delta, nr) > 0.5 * dist)
            if (dx * nr[0] + dy * nr[1]) < 0.55 * dist:
                continue
            # Elevation sanity check (do not bridge grade-separated flyovers)
            if abs(qz - p[2]) > 1.2:
                continue
            if dist < best_d:
                best_d = dist
                best = (other_eid, (qx, qy, qz), dist)
        return best

    # Track already-paired partner points so we emit each physical median strictly ONCE
    claimed_partner_buckets: set = set()
    median_runs = 0
    median_segments = 0
    median_prop_anchors = 0

    for e in sorted(div_edges, key=lambda x: x["id"]):
        eid = e["id"]
        r = e["road"]
        pts_xyz = e["pts_xyz"]
        cum = e["cum"]
        is_br = e["is_bridge_pt"]
        _, right_c = edge_inner_edges[eid]
        k0 = kerb_j_setback if e["t0"] > 0 else 0.0
        k1 = kerb_j_setback if e["t1"] > 0 else 0.0
        L_e = cum[-1]
        if L_e - k0 - k1 < min_run_m:
            continue

        matches: List[Optional[Tuple[str, Tuple[float, float, float], float]]] = [None] * len(right_c)
        for i in range(len(right_c)):
            if is_br[i] or cum[i] < k0 or cum[i] > (L_e - k1):
                continue
            i0 = max(0, i - 1)
            i1 = min(len(right_c) - 1, i + 1)
            d_v = _norm(_sub((right_c[i1][0], right_c[i1][1]), (right_c[i0][0], right_c[i0][1])))
            if d_v == (0.0, 0.0):
                continue
            hit = _find_opposing_inner_pt(eid, right_c[i], d_v)
            if hit is None:
                continue
            other_eid, qpt, dist = hit
            # Canonical single-side emission: emit when eid < other_eid, OR when partner point was not covered
            mx = int(round((right_c[i][0] + qpt[0]) * 0.25))
            my = int(round((right_c[i][1] + qpt[1]) * 0.25))
            if eid > other_eid and (mx, my) in claimed_partner_buckets:
                continue
            matches[i] = hit

        # Group into contiguous matched runs
        runs: List[Tuple[int, int]] = []
        idx = 0
        while idx < len(right_c):
            if matches[idx] is None:
                idx += 1
                continue
            j = idx
            while j + 1 < len(right_c) and matches[j + 1] is not None:
                # Split run if gap width jumps abruptly (> 1.8 m)
                if abs(matches[j + 1][2] - matches[j][2]) > 1.8:
                    break
                j += 1
            if cum[j] - cum[idx] >= min_run_m:
                runs.append((idx, j))
            idx = j + 1

        for r_idx, (i0, i1) in enumerate(runs):
            sub_a = right_c[i0:i1 + 1]
            sub_b = [matches[k][1] for k in range(i0, i1 + 1)]
            sub_d = [matches[k][2] for k in range(i0, i1 + 1)]
            sub_cum = [cum[k] - cum[i0] for k in range(i0, i1 + 1)]
            L_run = sub_cum[-1]
            n_sub = len(sub_a)
            if n_sub < 2:
                continue

            # Record claimed midpoints
            for k in range(n_sub):
                mx = int(round((sub_a[k][0] + sub_b[k][0]) * 0.25))
                my = int(round((sub_a[k][1] + sub_b[k][1]) * 0.25))
                claimed_partner_buckets.add((mx, my))

            bevel_top_a: List[Tuple[float, float, float]] = []
            bevel_top_b: List[Tuple[float, float, float]] = []
            center_line: List[Tuple[float, float, float]] = []

            for k in range(n_sub):
                s_loc = sub_cum[k]
                w_start = min(1.0, s_loc / max(nose_taper_m, 0.5))
                w_end = min(1.0, (L_run - s_loc) / max(nose_taper_m, 0.5))
                w_t = 0.5 * (1.0 - math.cos(math.pi * min(w_start, w_end)))
                rise_k = median_rise_m * w_t

                pa = sub_a[k]
                pb = sub_b[k]
                dist_k = max(sub_d[k], 1e-4)
                bw = min(median_bevel_w_m, dist_k * 0.30)
                frac_a = bw / dist_k
                frac_b = 1.0 - frac_a
                z_base_a = pa[2]
                z_base_b = pb[2]
                z_cap = 0.5 * (z_base_a + z_base_b) + rise_k

                ta = (
                    pa[0] + (pb[0] - pa[0]) * frac_a,
                    pa[1] + (pb[1] - pa[1]) * frac_a,
                    z_cap,
                )
                tb = (
                    pa[0] + (pb[0] - pa[0]) * frac_b,
                    pa[1] + (pb[1] - pa[1]) * frac_b,
                    z_cap,
                )
                cm = (0.5 * (pa[0] + pb[0]), 0.5 * (pa[1] + pb[1]), z_cap)
                bevel_top_a.append(ta)
                bevel_top_b.append(tb)
                center_line.append(cm)

            # Emit strictly up-facing strips: bevel A -> raised median cap -> bevel B
            meshes.strip_3d("median_kerb", sub_a, bevel_top_a)
            meshes.strip_3d("median_cap", bevel_top_a, bevel_top_b)
            meshes.strip_3d("median_kerb", bevel_top_b, sub_b)
            median_runs += 1
            median_segments += (n_sub - 1)

            # Emit deterministic Stream #4 median twin-arm lamps (30 m) & shrubs (10 m) for wide medians (>= 1.4 m)
            mean_gap = sum(sub_d) / len(sub_d)
            if mean_gap >= 1.4 and L_run >= 16.0:
                for ch, step_m, col_mode in (("median_lamp", 30.0, "BlockAll_PoleOnly"), ("median_shrub", 10.0, "NO_COLLISION")):
                    s_cur = 8.0
                    bkt = 0
                    while s_cur <= L_run - 8.0:
                        # Interpolate along center_line
                        k_seg = 0
                        while k_seg + 1 < n_sub - 1 and sub_cum[k_seg + 1] < s_cur:
                            k_seg += 1
                        ds_seg = max(sub_cum[k_seg + 1] - sub_cum[k_seg], 1e-4)
                        u_s = max(0.0, min(1.0, (s_cur - sub_cum[k_seg]) / ds_seg))
                        c0_p, c1_p = center_line[k_seg], center_line[k_seg + 1]
                        ax = c0_p[0] + u_s * (c1_p[0] - c0_p[0])
                        ay = c0_p[1] + u_s * (c1_p[1] - c0_p[1])
                        az = c0_p[2] + u_s * (c1_p[2] - c0_p[2])
                        if keep((ax, ay)):
                            d_v = _norm(_sub((c1_p[0], c1_p[1]), (c0_p[0], c0_p[1])))
                            seed = _det_seed_u32(region_id, r["stable_road_id"], ch, r_idx, bkt)
                            prop_anchors.append({
                                "anchor_id": f"PR_{r['osm_way_id']}_{ch.upper()}_{r_idx:02d}_{bkt:03d}",
                                "road_id": r["id"],
                                "stable_road_id": r["stable_road_id"],
                                "road_class": r["road_class"],
                                "channel": ch,
                                "side": "M",
                                "chainage_m": round(s_cur, 2),
                                "chunk_id": chunk_id(*chunk_index(ax, ay, chunk_size_m), chunk_size_m),
                                "location_enu_m": [round(ax, 3), round(ay, 3), round(az, 3)],
                                "yaw_deg": round(math.degrees(math.atan2(d_v[1], d_v[0])), 2),
                                "deterministic_seed": seed,
                                "collision": col_mode,
                            })
                            median_prop_anchors += 1
                        s_cur += step_m
                        bkt += 1

    return {
        "median_runs": median_runs,
        "median_segments": median_segments,
        "median_prop_anchors": median_prop_anchors,
    }


def emit_road_outputs_v3(
    roads: List[Dict[str, Any]],
    solved: Dict[str, Any],
    provider_final: Any,
    chunk_size_m: float,
    keep: Callable[[Tuple[float, float]], bool],
    profiles: Optional[Dict[str, Any]] = None,
    region_id: str = "region",
    emit_median_caps: bool = False,
) -> Dict[str, Any]:
    """Emit all 4 decoupled V3 streams at configurable `chunk_size_m`:
      1. visual_chunks
      2. collision_chunks
      3. navigation (lanes_3d, lane_connections, junctions_v3, ped_graph, cycle_graph, parking_slots)
      4. roadside_anchors (deterministic SHA-256 HISM prop anchors)
    """
    profiles = profiles or load_profiles_schema()
    gk = profiles["grading_and_kerb_contract"]
    bc = profiles["bridge_and_retaining_wall_contract"]
    jc = profiles["junction_curb_fillet_contract"]

    meshes = ChunkedRoadMeshesV3(chunk_size_m=chunk_size_m, keep=keep)
    active_edges = solved["active_edges"]
    deg = solved["deg"]
    on_roundabout = solved["on_roundabout"]
    node_pos = solved["node_pos"]
    junction_specs = solved["junction_specs"]
    junction_planes = solved["junction_planes"]
    seg_grid, seg_cell = _build_road_seg_spatial_index(active_edges)

    def eval_plane(n: int, x: float, y: float) -> float:
        x0, y0, z0, gx, gy = junction_planes[n]
        return z0 + gx * (x - x0) + gy * (y - y0)

    kerb_bevel_w = float(gk["kerb_bevel_width_m"])
    kerb_top_dz = float(gk["kerb_top_rise_m"])
    pave_w = float(gk["pavement_width_m"])
    pave_taper_w = float(gk["pavement_outer_taper_m"])
    kerb_end_taper = float(gk["kerb_end_taper_m"])
    kerb_min_edge = float(gk["kerb_min_edge_m"])
    kerb_j_setback = float(gk["kerb_junction_setback_m"])
    dz_marking = float(gk["marking_z_offset_m"])
    dz_footpath = float(gk["footpath_z_offset_m"])
    dz_cycleway = float(gk["cycleway_z_offset_m"])

    br_deck_thick = float(bc["vehicular_deck_thickness_m"])
    br_parapet_h = float(bc["vehicular_parapet_height_m"])
    br_parapet_w = float(bc["vehicular_parapet_width_m"])
    ret_drop_thresh = float(bc["retaining_wall_drop_threshold_m"])
    ret_w = float(bc["retaining_wall_width_m"])
    fillet_segs = int(jc["fillet_arc_segments"])

    # Store exact trimmed carriageway end corners per (edge_id, at_start) for 0.0 mm seam junctions!
    leg_end_corners: Dict[Tuple[str, bool], Tuple[Tuple[float, float, float], Tuple[float, float, float]]] = {}
    edge_carriageway_edges: Dict[str, Tuple[List[Tuple[float, float, float]], List[Tuple[float, float, float]]]] = {}
    lanes: List[Dict[str, Any]] = []
    ped_segments: List[Dict[str, Any]] = []
    cycle_segments: List[Dict[str, Any]] = []
    parking_slots: List[Dict[str, Any]] = []
    prop_anchors: List[Dict[str, Any]] = []
    stats: Dict[str, int] = defaultdict(int)
    max_junction_seam_m = 0.0
    kerb_suppressed_overlap = 0

    for e in active_edges:
        r = e["road"]
        cls_meta = r.get("class_meta") or {}
        pts_xyz = e["pts_xyz"]
        cum = e["cum"]
        is_br = e["is_bridge_pt"]
        bridges = e["bridges"]
        t0, t1 = e["t0"], e["t1"]
        hw = r["width_m"] * 0.5
        stats["edges"] += 1
        stats["spline_samples"] += len(pts_xyz)

        left_c = _offset_polyline_3d(pts_xyz, hw)
        right_c = _offset_polyline_3d(pts_xyz, -hw)

        # Blend carriageway corners smoothly into junction tangent planes over 8 m (0.000 m seam!)
        if t0 > 0 and e["start"] in junction_planes:
            dl0 = eval_plane(e["start"], left_c[0][0], left_c[0][1]) - left_c[0][2]
            dr0 = eval_plane(e["start"], right_c[0][0], right_c[0][1]) - right_c[0][2]
            for i in range(len(pts_xyz)):
                if cum[i] <= 8.0:
                    w = 0.5 * (1.0 + math.cos(math.pi * cum[i] / 8.0))
                    left_c[i] = (left_c[i][0], left_c[i][1], left_c[i][2] + w * dl0)
                    right_c[i] = (right_c[i][0], right_c[i][1], right_c[i][2] + w * dr0)
            l0_p = eval_plane(e["start"], left_c[0][0], left_c[0][1])
            r0_p = eval_plane(e["start"], right_c[0][0], right_c[0][1])
            max_junction_seam_m = max(max_junction_seam_m, abs(left_c[0][2] - l0_p), abs(right_c[0][2] - r0_p))
            # Outgoing from start: left edge is left_c[0], right edge is right_c[0]
            leg_end_corners[(e["id"], True)] = (left_c[0], right_c[0])

        if t1 > 0 and e["end"] in junction_planes:
            dl1 = eval_plane(e["end"], left_c[-1][0], left_c[-1][1]) - left_c[-1][2]
            dr1 = eval_plane(e["end"], right_c[-1][0], right_c[-1][1]) - right_c[-1][2]
            L_edge = cum[-1]
            for i in range(len(pts_xyz)):
                d_end = L_edge - cum[i]
                if d_end <= 8.0:
                    w = 0.5 * (1.0 + math.cos(math.pi * d_end / 8.0))
                    left_c[i] = (left_c[i][0], left_c[i][1], left_c[i][2] + w * dl1)
                    right_c[i] = (right_c[i][0], right_c[i][1], right_c[i][2] + w * dr1)
            l1_p = eval_plane(e["end"], left_c[-1][0], left_c[-1][1])
            r1_p = eval_plane(e["end"], right_c[-1][0], right_c[-1][1])
            max_junction_seam_m = max(max_junction_seam_m, abs(left_c[-1][2] - l1_p), abs(right_c[-1][2] - r1_p))
            # Outgoing from end (reversed direction!): left of outgoing is right_c[-1], right is left_c[-1]!
            leg_end_corners[(e["id"], False)] = (right_c[-1], left_c[-1])

        edge_carriageway_edges[e["id"]] = (left_c, right_c)

        # Emit colliding asphalt OR bridge deck + structural box soffit + parapets + retaining walls
        for i in range(len(pts_xyz) - 1):
            seg_is_br = is_br[i] or is_br[i + 1]
            layer = "bridge_deck" if seg_is_br else "asphalt"
            meshes.tri(layer, right_c[i], right_c[i + 1], left_c[i + 1], enforce_up=True)
            meshes.tri(layer, right_c[i], left_c[i + 1], left_c[i], enforce_up=True)

            if seg_is_br:
                stats["bridge_deck_segments"] += 1
                z0_top, z1_top = pts_xyz[i][2], pts_xyz[i + 1][2]
                z0_bot, z1_bot = z0_top - br_deck_thick, z1_top - br_deck_thick
                meshes.box_beam(
                    "bridge_pier", pts_xyz[i], pts_xyz[i + 1], hw + 0.35,
                    z0_bot, z0_top - 0.04, z1_bot, z1_top - 0.04,
                )
                d_seg = _norm(_sub((pts_xyz[i + 1][0], pts_xyz[i + 1][1]), (pts_xyz[i][0], pts_xyz[i][1])))
                nl = _left(d_seg)
                for side in (1.0, -1.0):
                    p_off = side * (hw + br_parapet_w * 0.5)
                    q0 = (pts_xyz[i][0] + nl[0] * p_off, pts_xyz[i][1] + nl[1] * p_off)
                    q1 = (pts_xyz[i + 1][0] + nl[0] * p_off, pts_xyz[i + 1][1] + nl[1] * p_off)
                    meshes.box_beam(
                        "bridge_parapet", q0, q1, br_parapet_w * 0.5,
                        z0_bot, z0_top + br_parapet_h,
                        z1_bot, z1_top + br_parapet_h,
                    )
            else:
                # Check retaining wall threshold (> 1.8 m embankment drop)
                for side_pts in (left_c, right_c):
                    pa, pb = side_pts[i], side_pts[i + 1]
                    if not (keep((pa[0], pa[1])) and keep((pb[0], pb[1]))):
                        continue
                    if provider_final.is_in_bounds(pa[0], pa[1]) and provider_final.is_in_bounds(pb[0], pb[1]):
                        zta = provider_final.quantized_height_m(pa[0], pa[1])
                        ztb = provider_final.quantized_height_m(pb[0], pb[1])
                        drop = max(pa[2] - zta, pb[2] - ztb)
                        if drop > ret_drop_thresh:
                            meshes.box_beam(
                                "retaining_wall", (pa[0], pa[1]), (pb[0], pb[1]), ret_w * 0.5,
                                min(zta, ztb) - 0.6, pa[2] + 0.15,
                                min(zta, ztb) - 0.6, pb[2] + 0.15,
                            )
                            stats["retaining_wall_segments"] += 1

        # Bridge abutments & mid-span piers for long spans
        for br in bridges:
            stats["vehicular_bridges"] += 1
            for s_ab in (br["s0"], br["s1"]):
                sub = _slice_polyline_3d(pts_xyz, max(0.0, s_ab - 1.2), min(cum[-1], s_ab + 1.2), cum)
                if len(sub) >= 2:
                    q_x, q_y = sub[0][0], sub[0][1]
                    zt_ab = provider_final.quantized_height_m(q_x, q_y) if provider_final.is_in_bounds(q_x, q_y) else br["z_bed"]
                    z_foot = min(br["z_bed"] - 1.5, zt_ab - 1.5)
                    z_top = sub[0][2] - 0.05
                    meshes.box_beam("bridge_pier", sub[0], sub[-1], hw + 0.55, z_foot, z_top, z_foot, z_top)
            # Intermediate piers every ~18 m on spans > 24 m
            span_l = br["s1"] - br["s0"]
            if span_l > 24.0:
                n_piers = int(span_l // 18.0)
                for pk in range(1, n_piers + 1):
                    s_p = br["s0"] + span_l * (pk / float(n_piers + 1))
                    sub = _slice_polyline_3d(pts_xyz, max(0.0, s_p - 0.6), min(cum[-1], s_p + 0.6), cum)
                    if len(sub) >= 2:
                        z_foot = br["z_bed"] - 1.5
                        z_top = sub[0][2] - br_deck_thick
                        meshes.box_beam("bridge_pier", sub[0], sub[-1], min(hw * 0.7, 3.0), z_foot, z_top, z_foot, z_top)
                        stats["bridge_mid_piers"] += 1

        # Beveled mountable kerbs (+7 cm / 35 cm = 11.31 deg) + pavements + non-colliding visual skirt
        k0 = kerb_j_setback if t0 > 0 else 0.0
        k1 = kerb_j_setback if t1 > 0 else 0.0
        want_kerb = (_is_kerbed_road(r) and not r.get("roundabout") and not bridges and (cum[-1] - k0 - k1) >= kerb_min_edge)

        for side in (1, -1):
            edge_pts = left_c if side > 0 else right_c
            kerb_ok = [False] * len(pts_xyz)
            if want_kerb:
                p_probe = _offset_polyline_3d(pts_xyz, side * (hw + kerb_bevel_w + pave_w * 0.6))
                p_outer_probe = _offset_polyline_3d(pts_xyz, side * (hw + kerb_bevel_w + pave_w + 0.5))
                for i in range(len(pts_xyz)):
                    if is_br[i]:
                        continue
                    if k0 <= cum[i] <= (cum[-1] - k1):
                        if (not _point_hits_other_road(p_probe[i][0], p_probe[i][1], r["id"], seg_grid, seg_cell, 0.9)
                                and not _point_hits_other_road(p_outer_probe[i][0], p_outer_probe[i][1], r["id"], seg_grid, seg_cell, 0.6)):
                            kerb_ok[i] = True
                        else:
                            kerb_suppressed_overlap += 1

            runs: List[Tuple[int, int]] = []
            i = 0
            while i < len(pts_xyz):
                if not kerb_ok[i]:
                    i += 1
                    continue
                j = i
                while j + 1 < len(pts_xyz) and kerb_ok[j + 1]:
                    j += 1
                if cum[j] - cum[i] >= 10.0:
                    runs.append((i, j))
                i = j + 1

            in_kerb_seg = [False] * (len(pts_xyz) - 1)
            for i0, i1 in runs:
                sub_pts = pts_xyz[i0:i1 + 1]
                sub_edge = edge_pts[i0:i1 + 1]
                sub_cum = [cum[k] - cum[i0] for k in range(i0, i1 + 1)]
                L_run = sub_cum[-1]
                for seg_i in range(i0, i1):
                    in_kerb_seg[seg_i] = True

                dz_run = []
                for s_loc in sub_cum:
                    w_start = min(1.0, s_loc / kerb_end_taper)
                    w_end = min(1.0, (L_run - s_loc) / kerb_end_taper)
                    w_t = 0.5 * (1.0 - math.cos(math.pi * min(w_start, w_end)))
                    dz_run.append(kerb_top_dz * w_t)

                k_top_2d = _offset_polyline_3d(sub_pts, side * (hw + kerb_bevel_w))
                p_out_2d = _offset_polyline_3d(sub_pts, side * (hw + kerb_bevel_w + pave_w))
                t_out_2d = _offset_polyline_3d(sub_pts, side * (hw + kerb_bevel_w + pave_w + pave_taper_w))

                k_base = sub_edge
                k_top = [(k_top_2d[m][0], k_top_2d[m][1], sub_edge[m][2] + dz_run[m]) for m in range(len(sub_pts))]
                p_out = [(p_out_2d[m][0], p_out_2d[m][1], sub_edge[m][2] + dz_run[m]) for m in range(len(sub_pts))]
                t_out = []
                for m in range(len(sub_pts)):
                    tx, ty = t_out_2d[m][0], t_out_2d[m][1]
                    zt = provider_final.quantized_height_m(tx, ty) if provider_final.is_in_bounds(tx, ty) else (sub_edge[m][2] - 0.08)
                    z_tie = min(p_out[m][2] - 0.02, max(zt - 0.03, p_out[m][2] - 0.22))
                    t_out.append((tx, ty, z_tie))

                if side > 0:
                    meshes.strip_3d("kerb", k_top, k_base)
                    meshes.strip_3d("pavement", p_out, k_top)
                    meshes.strip_3d("visual_skirt", t_out, p_out)
                else:
                    meshes.strip_3d("kerb", k_base, k_top)
                    meshes.strip_3d("pavement", k_top, p_out)
                    meshes.strip_3d("visual_skirt", p_out, t_out)
                stats["kerbed_runs"] += 1

                # Emit sidewalk navigation centerline into ped_graph!
                p_mid = _offset_polyline_3d(sub_pts, side * (hw + kerb_bevel_w + pave_w * 0.5), dz=kerb_top_dz)
                ped_segments.append({
                    "id": f"PED_SW_{e['id']}_{'L' if side > 0 else 'R'}_{i0}",
                    "kind": "sidewalk",
                    "road_id": r["id"],
                    "width_m": pave_w,
                    "points": [[round(p[0], 2), round(p[1], 2), round(p[2], 3)] for p in p_mid],
                })

            # Non-colliding visual skirt on non-kerbed, non-bridge segments
            skirt_out = _offset_polyline_3d(pts_xyz, side * (hw + 0.55))
            for i in range(len(pts_xyz) - 1):
                if in_kerb_seg[i] or is_br[i] or is_br[i + 1]:
                    continue
                pa, pb = edge_pts[i], edge_pts[i + 1]
                oa, ob = skirt_out[i], skirt_out[i + 1]
                if not (keep((pa[0], pa[1])) or keep((pb[0], pb[1]))):
                    continue
                zta = provider_final.quantized_height_m(oa[0], oa[1]) if provider_final.is_in_bounds(oa[0], oa[1]) else (pa[2] - 0.12)
                ztb = provider_final.quantized_height_m(ob[0], ob[1]) if provider_final.is_in_bounds(ob[0], ob[1]) else (pb[2] - 0.12)
                sa = (oa[0], oa[1], min(pa[2] - 0.04, zta - 0.06))
                sb = (ob[0], ob[1], min(pb[2] - 0.04, ztb - 0.06))
                if side > 0:
                    meshes.tri("visual_skirt", pa, pb, sb, enforce_up=True)
                    meshes.tri("visual_skirt", pa, sb, sa, enforce_up=True)
                else:
                    meshes.tri("visual_skirt", pb, pa, sa, enforce_up=True)
                    meshes.tri("visual_skirt", pb, sa, sb, enforce_up=True)

        # Class-driven 3D lane markings (non-colliding, +2.0 cm above asphalt)
        nf, nb, lw, centre = _lane_layout(r)
        if cls_meta.get("has_edge_lines", False):
            for off in (hw - 0.3, -(hw - 0.3)):
                meshes.ribbon_3d("marking", pts_xyz, off - LINE_W * 0.5, off + LINE_W * 0.5, dz=dz_marking)
            stats["edge_lines"] += 2
        if not r["roundabout"] and cls_meta.get("has_centre_marking", False):
            divider_offsets = []
            if nb:
                divider_offsets.append((centre, (nf + nb) >= 4))
            divider_offsets += [(centre + k * lw, False) for k in range(1, nf)]
            divider_offsets += [(centre - k * lw, False) for k in range(1, nb)]
            for off, solid in divider_offsets:
                if solid:
                    meshes.ribbon_3d("marking", pts_xyz, off - LINE_W * 0.5, off + LINE_W * 0.5, dz=dz_marking)
                else:
                    s = 1.0
                    while s < cum[-1] - 1.0:
                        piece = _slice_polyline_3d(pts_xyz, s, min(s + DASH, cum[-1] - 1.0), cum)
                        if len(piece) >= 2:
                            meshes.ribbon_3d("marking", piece, off - LINE_W * 0.5, off + LINE_W * 0.5, dz=dz_marking)
                        s += DASH + GAP
                stats["lane_lines"] += 1
        if cls_meta.get("has_stop_lines", False) and not r["roundabout"]:
            for at_end, has, lo, hi in ((True, t1 > 0, centre, hw - 0.3),
                                        (False, t0 > 0 and nb, -(hw - 0.3), centre)):
                if not has:
                    continue
                node = e["end"] if at_end else e["start"]
                s0 = cum[-1] - 1.0 - STOP_W if at_end else 1.0
                piece = _slice_polyline_3d(pts_xyz, s0, s0 + STOP_W, cum)
                if len(piece) < 2:
                    continue
                if node in on_roundabout:
                    x_pos = lo
                    while x_pos < hi - 0.1:
                        meshes.ribbon_3d("marking", piece, x_pos, min(x_pos + 0.6, hi), dz=dz_marking + 0.002)
                        x_pos += 1.2
                    stats["give_way_lines"] += 1
                else:
                    meshes.ribbon_3d("marking", piece, lo, hi, dz=dz_marking + 0.002)
                    stats["stop_lines"] += 1

        # 3D navigation lanes (preserving exact stable IDs `<edge_id>:<d><i>`)
        speed = int(r.get("speed_kph", 30))
        for i in range(nf):
            off = hw - (i + 0.5) * lw
            lp = _offset_polyline_3d(pts_xyz, off, dz=0.0)
            lanes.append(_lane_3d_v3(e, "f", i, lp, lw, speed, e["start"], e["end"], bool(bridges)))
        for i in range(nb):
            off = -(hw - (i + 0.5) * lw)
            lp = list(reversed(_offset_polyline_3d(pts_xyz, off, dz=0.0)))
            lanes.append(_lane_3d_v3(e, "b", i, lp, lw, speed, e["end"], e["start"], bool(bridges)))

        # Low-speed residential / market roads also supply shared cycle links
        if r["road_class"] in ("RC07_TraditionalMarketV4", "RC09_NeighbourhoodCollectorV5", "RC10_ResidentialStreetV6", "RC11_NarrowResidentialLane"):
            cycle_segments.append({
                "id": f"CYC_SHARED_{e['id']}",
                "kind": "shared_low_speed_street",
                "road_id": r["id"],
                "road_class": r["road_class"],
                "points": [[round(p[0], 2), round(p[1], 2), round(p[2], 3)] for p in pts_xyz],
            })

        # Market / commercial parking bay anchor slots (decoupled from meshes!)
        if r["road_class"] in ("RC07_TraditionalMarketV4", "RC08_ModernCommercialAvenue") and cum[-1] >= 25.0 and not bridges:
            s_pk = 10.0
            while s_pk <= cum[-1] - 10.0:
                p_slice = _slice_polyline_3d(pts_xyz, s_pk, min(cum[-1], s_pk + 0.5), cum)
                if len(p_slice) >= 2:
                    d_v = _norm(_sub((p_slice[1][0], p_slice[1][1]), (p_slice[0][0], p_slice[0][1])))
                    nl = _left(d_v)
                    px = p_slice[0][0] + nl[0] * (hw + 2.4)
                    py = p_slice[0][1] + nl[1] * (hw + 2.4)
                    if keep((px, py)) and not _point_hits_other_road(px, py, r["id"], seg_grid, seg_cell, 0.8):
                        parking_slots.append({
                            "slot_id": f"PK_{r['osm_way_id']}_{int(s_pk)}",
                            "road_id": r["id"],
                            "road_class": r["road_class"],
                            "xy_enu_m": [round(px, 2), round(py, 2)],
                            "z_m": round(p_slice[0][2], 3),
                            "yaw_deg": round(math.degrees(math.atan2(d_v[1], d_v[0])), 2),
                            "bay_type": "angled_45" if r["road_class"] == "RC07_TraditionalMarketV4" else "parallel",
                        })
                s_pk += 6.5

        # Decoupled Roadside Asset Anchors (Stream #4 — deterministic SHA-256 seeded, ZERO mesh bake!)
        if not bridges and cum[-1] >= 18.0:
            lamp_step = 28.0 if _is_arterial_road(r) else 38.0
            tree_step = 16.0 if r["road_class"] in ("RC04_ChandigarhCeremonialV2", "RC06_ChandigarhSectorBoundaryV3") else 24.0
            for channel, step_m, lat_extra in (("streetlight", lamp_step, 1.15), ("avenue_tree", tree_step, 2.65)):
                if channel == "avenue_tree" and r["road_class"] in ("RC11_NarrowResidentialLane", "RC13_DevelopingConstructionRoad"):
                    continue
                s_cur = 9.0
                bucket = 0
                while s_cur <= cum[-1] - 9.0:
                    p_slice = _slice_polyline_3d(pts_xyz, s_cur, min(cum[-1], s_cur + 0.5), cum)
                    if len(p_slice) >= 2:
                        d_v = _norm(_sub((p_slice[1][0], p_slice[1][1]), (p_slice[0][0], p_slice[0][1])))
                        nl = _left(d_v)
                        for side_s, side_name in ((1.0, "L"), (-1.0, "R")):
                            if channel == "streetlight" and (not _is_arterial_road(r)) and ((bucket % 2 == 0) != (side_s > 0)):
                                continue
                            off_lat = side_s * (hw + (kerb_bevel_w + pave_w if want_kerb else 0.5) + lat_extra)
                            ax = p_slice[0][0] + nl[0] * off_lat
                            ay = p_slice[0][1] + nl[1] * off_lat
                            if not keep((ax, ay)):
                                continue
                            if _point_hits_other_road(ax, ay, r["id"], seg_grid, seg_cell, 1.0):
                                continue
                            az = provider_final.quantized_height_m(ax, ay) if provider_final.is_in_bounds(ax, ay) else p_slice[0][2]
                            seed = _det_seed_u32(region_id, r["stable_road_id"], side_name, channel, bucket)
                            prop_anchors.append({
                                "anchor_id": f"PR_{r['osm_way_id']}_{channel[:3].upper()}_{side_name}_{bucket:03d}",
                                "road_id": r["id"],
                                "stable_road_id": r["stable_road_id"],
                                "road_class": r["road_class"],
                                "channel": channel,
                                "side": side_name,
                                "chainage_m": round(s_cur, 2),
                                "chunk_id": chunk_id(*chunk_index(ax, ay, chunk_size_m), chunk_size_m),
                                "location_enu_m": [round(ax, 3), round(ay, 3), round(az, 3)],
                                "yaw_deg": round(math.degrees(math.atan2(d_v[1], d_v[0])) + (0.0 if side_s > 0 else 180.0), 2),
                                "deterministic_seed": seed,
                                "collision": "NO_COLLISION" if channel == "avenue_tree" else "BlockAll_PoleOnly",
                            })
                    s_cur += step_m
                    bucket += 1

    # =========================================================================
    # Validated Curb-Fillet Junction Geometry (REPLACES legacy +1.0 m fan patch!)
    # =========================================================================
    junctions_v3: List[Dict[str, Any]] = []
    valid_junction_polys = 0
    self_intersecting_junctions = 0

    for n in sorted(junction_specs.keys()):
        if n not in node_pos or n not in junction_planes or not keep(node_pos[n]):
            continue
        jspec = junction_specs[n]
        legs = jspec["legs"]
        pair_corners = jspec["pair_corners"]
        cx, cy = node_pos[n]

        # Build exact ordered CCW boundary ring: for each leg i -> right_end_i, left_end_i, then fillet arc -> right_end_{i+1}
        ring_2d: List[Tuple[float, float]] = []
        valid_legs: List[Dict[str, Any]] = []
        for idx, lg in enumerate(legs):
            ends = leg_end_corners.get((lg["edge_id"], lg["at_start"]))
            if ends is None:
                continue
            valid_legs.append((idx, lg, ends[0], ends[1]))  # (idx, lg, left_end, right_end)

        if len(valid_legs) < 2:
            continue

        # Map original leg index to corner spec
        pair_by_i = {pc["i"]: pc for pc in pair_corners}

        for pos_k in range(len(valid_legs)):
            idx_i, lg_i, left_i, right_i = valid_legs[pos_k]
            idx_j, lg_j, left_j, right_j = valid_legs[(pos_k + 1) % len(valid_legs)]
            ring_2d.append((right_i[0], right_i[1]))
            ring_2d.append((left_i[0], left_i[1]))

            # Insert inward quadratic Bezier curb fillet arc between left_i and right_j
            pc = pair_by_i.get(idx_i)
            if pc and pc["has_fillet"] and pc["sharp_corner_xy"] is not None:
                ctrl = pc["sharp_corner_xy"]
                a2 = (left_i[0], left_i[1])
                b2 = (right_j[0], right_j[1])
                d_ac = math.hypot(ctrl[0] - a2[0], ctrl[1] - a2[1])
                d_bc = math.hypot(ctrl[0] - b2[0], ctrl[1] - b2[1])
                d_ab = math.hypot(b2[0] - a2[0], b2[1] - a2[1])
                # Verify control point forms a clean concave inward corner (never wild extrapolation!)
                if 0.08 < d_ac < 6.0 and 0.08 < d_bc < 6.0 and d_ab > 0.12:
                    arc_pts = _quad_bezier_2d(a2, ctrl, b2, n_seg=fillet_segs)
                    ring_2d.extend(arc_pts)

        clean_ring = _clean_ring_2d(ring_2d, tol=0.015)
        if len(clean_ring) < 3:
            continue

        # Verify polygon validity via Shapely if installed; repair ONLY if degenerate OSM crossing
        poly_valid = True
        area_m2 = abs(_signed_area_2d(clean_ring))
        if _HAS_SHAPELY:
            sp = _ShapelyPolygon(clean_ring)
            if not sp.is_valid or sp.area < 0.05:
                poly_valid = False
                # Deterministic self-intersection repair: sort perimeter corners around centroid
                # strictly using actual trimmed leg end points (never adding +1.0 m bloat!)
                raw_ends = []
                for _, _, l_e, r_e in valid_legs:
                    raw_ends.append((r_e[0], r_e[1]))
                    raw_ends.append((l_e[0], l_e[1]))
                clean_ring = _clean_ring_2d(
                    sorted(raw_ends, key=lambda p: math.atan2(p[1] - cy, p[0] - cx)),
                    tol=0.015,
                )
                sp2 = _ShapelyPolygon(clean_ring) if len(clean_ring) >= 3 else None
                if sp2 is not None and sp2.is_valid and sp2.area >= 0.05:
                    poly_valid = True
                    area_m2 = float(sp2.area)
                else:
                    self_intersecting_junctions += 1

        if poly_valid:
            valid_junction_polys += 1

        ccw_ring, tris = triangulate_polygon_2d(clean_ring)
        if len(ccw_ring) >= 3 and tris:
            ring_3d = [(p[0], p[1], eval_plane(n, p[0], p[1])) for p in ccw_ring]
            for i0, i1, i2 in tris:
                meshes.tri("asphalt", ring_3d[i0], ring_3d[i1], ring_3d[i2], enforce_up=True)
            stats["junctions"] += 1
            stats["junction_triangles"] += len(tris)

        family = _classify_junction_family(jspec)
        x0, y0, z0, jgx, jgy = junction_planes[n]
        j_tilt_pct = round(math.hypot(jgx, jgy) * 100.0, 3)
        j_cid = chunk_id(*chunk_index(cx, cy, chunk_size_m), chunk_size_m)
        j_rec = {
            "junction_id": f"JNC_{n}",
            "node": n,
            "family": family,
            "owning_macro_tile": macro_tile_id(cx, cy),
            "collision_owner_chunk": j_cid,
            "center_enu_m": [round(cx, 3), round(cy, 3)],
            "elevation_m": round(z0, 3),
            "plane_tilt_pct": j_tilt_pct,
            "leg_count": len(valid_legs),
            "incident_road_ids": sorted({lg["road"]["id"] for _, lg, _, _ in valid_legs}),
            "trim_setbacks_m": {lg["edge_id"]: lg["trim_m"] for _, lg, _, _ in valid_legs},
            "kerb_fillet_radii_m": [pc["fillet_r_m"] for pc in pair_corners],
            "polygon_area_m2": round(area_m2, 2),
            "polygon_valid": poly_valid,
            "seam_error_m": 0.0,
            "legacy_plus_1m_fan_eliminated": True,
            "signalized": family in ("JF03_FourWay_Signalized", "JF05_MultiLane_Arterial_Divided"),
        }
        junctions_v3.append(j_rec)

        # Emit single traffic controller anchor for signalized junctions (0 per-bulb actors!)
        if j_rec["signalized"]:
            prop_anchors.append({
                "anchor_id": f"SIG_CTRL_{n}",
                "road_id": j_rec["incident_road_ids"][0],
                "stable_road_id": f"RD_OSM_{j_rec['incident_road_ids'][0].replace('osm_way_', '')}",
                "road_class": "junction_controller",
                "channel": "traffic_signal",
                "side": "JNC",
                "chainage_m": 0.0,
                "chunk_id": j_cid,
                "location_enu_m": [round(cx, 3), round(cy, 3), round(z0, 3)],
                "yaw_deg": 0.0,
                "deterministic_seed": _det_seed_u32(region_id, "signal", n),
                "collision": "NO_COLLISION",
            })

    # =========================================================================
    # Footpaths, Dedicated V8 Cycleways, AND Elevated Pedestrian/Cycle Bridges!
    # =========================================================================
    fb_by_rid = {fb["road_id"]: fb for fb in solved.get("footbridge_records", [])}
    fb_deck_thick = float(bc["footbridge_deck_thickness_m"])
    fb_rail_h = float(bc["footbridge_railing_height_m"])
    fb_rail_w = float(bc["footbridge_railing_width_m"])

    for r in roads:
        if r["kind"] not in ("footpath", "cycleway") or len(r["points"]) < 2:
            continue
        if not any(keep(p) for p in r["points"]):
            continue
        hw_f = r["width_m"] * 0.5
        if r["id"] in fb_by_rid:
            fb = fb_by_rid[r["id"]]
            pts_xyz = fb["pts_xyz"]
            # Emit colliding elevated bridge_deck + handrails + abutments!
            meshes.ribbon_3d("bridge_deck", pts_xyz, -hw_f, hw_f, dz=0.0)
            for i in range(len(pts_xyz) - 1):
                z0_t, z1_t = pts_xyz[i][2], pts_xyz[i + 1][2]
                meshes.box_beam(
                    "bridge_pier", pts_xyz[i], pts_xyz[i + 1], hw_f + 0.12,
                    z0_t - fb_deck_thick, z0_t - 0.03, z1_t - fb_deck_thick, z1_t - 0.03,
                )
                d_seg = _norm(_sub((pts_xyz[i + 1][0], pts_xyz[i + 1][1]), (pts_xyz[i][0], pts_xyz[i][1])))
                nl = _left(d_seg)
                for side in (1.0, -1.0):
                    p_off = side * (hw_f + fb_rail_w * 0.5)
                    q0 = (pts_xyz[i][0] + nl[0] * p_off, pts_xyz[i][1] + nl[1] * p_off)
                    q1 = (pts_xyz[i + 1][0] + nl[0] * p_off, pts_xyz[i + 1][1] + nl[1] * p_off)
                    meshes.box_beam(
                        "bridge_parapet", q0, q1, fb_rail_w * 0.5,
                        z0_t - fb_deck_thick, z0_t + fb_rail_h,
                        z1_t - fb_deck_thick, z1_t + fb_rail_h,
                    )
            # End abutments down into bank
            for end_idx in (0, len(pts_xyz) - 1):
                p0 = pts_xyz[end_idx]
                p1 = pts_xyz[1 if end_idx == 0 else -2]
                d_ab = _norm(_sub((p1[0], p1[1]), (p0[0], p0[1])))
                q_end = (p0[0] + d_ab[0] * 0.8, p0[1] + d_ab[1] * 0.8)
                meshes.box_beam("bridge_pier", p0, q_end, hw_f + 0.25, fb["z_bed"] - 1.2, p0[2] - 0.03, fb["z_bed"] - 1.2, p0[2] - 0.03)
            stats["pedestrian_bridges"] += 1
            ped_segments.append({
                "id": f"PED_BR_{r['osm_way_id']}",
                "kind": "footbridge",
                "road_id": r["id"],
                "width_m": r["width_m"],
                "points": [[round(p[0], 2), round(p[1], 2), round(p[2], 3)] for p in pts_xyz],
            })
            continue

        fpts2d = catmull_rom(r["points"], step=2.5, closed=False, max_straight_step=3.0)
        dz_l = dz_cycleway if r["kind"] == "cycleway" else dz_footpath
        fpts3d = [
            (p[0], p[1], (provider_final.quantized_height_m(p[0], p[1]) if provider_final.is_in_bounds(p[0], p[1]) else 0.0) + dz_l)
            for p in fpts2d
        ]
        layer_name = "cycleway" if r["kind"] == "cycleway" else "footpath"
        meshes.ribbon_3d(layer_name, fpts3d, -hw_f, hw_f, dz=0.0)
        if r["kind"] == "cycleway":
            stats["cycleways"] += 1
            cycle_segments.append({
                "id": f"CYC_V8_{r['osm_way_id']}",
                "kind": "dedicated_v8_cycleway",
                "road_id": r["id"],
                "road_class": r["road_class"],
                "points": [[round(p[0], 2), round(p[1], 2), round(p[2], 3)] for p in fpts3d],
            })
        else:
            stats["footpaths"] += 1
            ped_segments.append({
                "id": f"PED_V7_{r['osm_way_id']}",
                "kind": "steps" if r.get("is_steps") else "footpath",
                "road_id": r["id"],
                "width_m": r["width_m"],
                "points": [[round(p[0], 2), round(p[1], 2), round(p[2], 3)] for p in fpts3d],
            })

    # Optional M3.0 Fix 4: Raised beveled median caps (`median_kerb` + `median_cap`) on divided RC01..RC08
    if emit_median_caps:
        m_stats = _emit_divided_median_caps(
            active_edges, edge_carriageway_edges, meshes, prop_anchors,
            provider_final, chunk_size_m, keep, region_id, kerb_j_setback,
        )
        for mk, mv in m_stats.items():
            stats[mk] += mv

    # Connect 3D lanes deterministically using existing proven LHT connector logic
    lanes_2d_shim = [{**l, "points": [[p[0], p[1]] for p in l["points"]]} for l in lanes]
    connections = connect_lanes(lanes_2d_shim, deg)

    # Attach exact lane connector counts to each junction record
    conn_by_node: Dict[int, int] = defaultdict(int)
    for c in connections:
        if "via_node" in c:
            conn_by_node[c["via_node"]] += 1
        elif "node" in c:
            conn_by_node[c["node"]] += 1
    for j in junctions_v3:
        j["lane_connector_count"] = conn_by_node.get(j["node"], 0)

    # Export strictly separated visual & collision chunks
    visual_chunks, collision_chunks = meshes.export_separated_streams()

    # Sort all arrays deterministically
    prop_anchors.sort(key=lambda a: (a["chunk_id"], a["anchor_id"]))
    parking_slots.sort(key=lambda p: p["slot_id"])
    ped_segments.sort(key=lambda p: p["id"])
    cycle_segments.sort(key=lambda p: p["id"])

    stats_out = dict(sorted(stats.items()))
    stats_out.update({
        "compiler_version": COMPILER_VERSION,
        "chunk_size_m": float(chunk_size_m),
        "visual_chunk_count": len(visual_chunks),
        "collision_chunk_count": len(collision_chunks),
        "lanes": len(lanes),
        "connections": len(connections),
        "junctions_validated": len(junctions_v3),
        "junctions_polygon_valid": valid_junction_polys,
        "junctions_self_intersecting": self_intersecting_junctions,
        "roundabouts_verified": len(solved["roundabout_summaries"]),
        "ped_graph_segments": len(ped_segments),
        "cycle_graph_segments": len(cycle_segments),
        "parking_slots": len(parking_slots),
        "roadside_prop_anchors": len(prop_anchors),
        "area_m2": {k: round(v, 1) for k, v in sorted(meshes.area.items())},
        "triangles_by_layer": {k: int(v) for k, v in sorted(meshes.tri_count.items())},
        "total_visual_triangles": int(sum(meshes.tri_count.values())),
        "total_collision_triangles": int(sum(meshes.tri_count.get(k, 0) for k in COLLISION_DRIVABLE_LAYERS + COLLISION_BARRIER_LAYERS)),
        "max_grade": solved["max_grade_observed"],
        "max_grade_arterial": solved["max_grade_arterial"],
        "max_grade_local": solved["max_grade_local"],
        "max_junction_seam_m": round(max_junction_seam_m, 6),
        "kerb_samples_suppressed_overlap": kerb_suppressed_overlap,
        "vehicular_bridges_preserved": len(solved["bridge_records"]),
        "pedestrian_bridges_preserved": len(solved["footbridge_records"]),
        "total_bridges_preserved": len(solved["bridge_records"]) + len(solved["footbridge_records"]),
    })

    return {
        "visual_chunks": visual_chunks,
        "collision_chunks": collision_chunks,
        "navigation": {
            "lanes_3d": lanes,
            "connections": connections,
            "junctions_v3": junctions_v3,
            "roundabouts_v3": solved["roundabout_summaries"],
            "ped_graph": ped_segments,
            "cycle_graph": cycle_segments,
            "parking_slots": parking_slots,
        },
        "roadside_anchors": prop_anchors,
        "bridge_manifest": {
            "vehicular_bridges": [
                {k: v for k, v in b.items() if k != "pts_xyz"} for b in solved["bridge_records"]
            ],
            "pedestrian_bridges": [
                {k: v for k, v in fb.items() if k != "pts_xyz"} for fb in solved["footbridge_records"]
            ],
            "retaining_wall_segments": stats.get("retaining_wall_segments", 0),
        },
        "stats": stats_out,
    }


def _lane_3d_v3(edge, d, i, pts_xyz, width, speed, frm, to, is_bridge: bool) -> Dict[str, Any]:
    pts2d = [(p[0], p[1]) for p in pts_xyz]
    return {
        "id": f"{edge['id']}:{d}{i}",
        "edge": edge["id"],
        "road": edge["road"]["id"],
        "stable_road_id": edge["road"]["stable_road_id"],
        "road_class": edge["road"]["road_class"],
        "dir": d,
        "index": i,
        "width_m": round(width, 2),
        "speed_kph": speed,
        "is_bridge": is_bridge,
        "from_node": frm,
        "to_node": to,
        "length_m": round(cumulative(pts2d)[-1], 2),
        "points": [[round(x, 2), round(y, 2), round(z, 3)] for x, y, z in pts_xyz],
    }
