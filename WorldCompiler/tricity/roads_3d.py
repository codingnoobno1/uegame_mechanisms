"""Roads V2 3D Elevation Migration (Phase 4 / M2).

Adapts Roads V2 spline carriageways, junctions, kerbs, pavements, markings,
footpaths, bridges, retaining walls, and 3D lane splines to non-flat terrain
while preserving 100% of stable OSM-derived edge/lane IDs and horizontal
alignment.

Two-stage design:
  1. `solve_road_profiles(...)` computes grade-capped junction planes,
     smoothed longitudinal profiles, bridge spans/ramps, and terrain corridor
     grading descriptors (skipping terrain grading under bridges).
  2. `emit_road_meshes_3d(...)` runs AFTER Pass 2 terrain grading so kerb outer
     skirts and retaining walls extend cleanly below the final quantized
     Landscape surface (zero floating edges, zero terrain poke-through).
"""
import math
from collections import defaultdict

from .geo import tile_id, tile_index
from .road_geometry import (
    ARTERIAL,
    CENTRE_MARKED,
    DASH,
    EDGE_LINES,
    GAP,
    KERB_JUNCTION_SETBACK_M,
    KERB_MIN_EDGE_M,
    KERB_W,
    KERBED,
    LINE_W,
    PAVE_W,
    SPEED_KPH,
    STOP_LINES,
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
    offset_polyline,
    slice_polyline,
)

# Relative vertical offsets above road crown z_c (metres)
DZ_MARKING = 0.025        # raised cleanly above sloped asphalt to prevent Z-fighting
DZ_KERB_TOP = 0.15        # kerb top above asphalt
DZ_PAVE_TOP = 0.12        # pavement top above asphalt
DZ_FOOTPATH = 0.03        # footpath height above local terrain
UNDER_ASPHALT_OFFSET_M = -0.06   # terrain graded 6 cm below asphalt (~4x 1.5625cm u16 step)

BRIDGE_DECK_THICKNESS_M = 0.65
BRIDGE_PARAPET_HEIGHT_M = 0.90
BRIDGE_PARAPET_WIDTH_M = 0.35
BRIDGE_APPROACH_RAMP_M = 24.0
MAX_STRAIGHT_STEP_3D_M = 4.0


def _max_grade_for_highway(hwy):
    if hwy in ARTERIAL or hwy in ("motorway", "trunk", "primary_link", "secondary_link", "tertiary_link"):
        return 0.08
    return 0.12


def _smooth_profile_gaussian(arc_s, z_in, sigma_m=8.0, pinned_mask=None):
    """Arc-length Gaussian longitudinal smoothing preserving pinned bridge samples."""
    n = len(z_in)
    if n < 3:
        return list(z_in)
    out = list(z_in)
    two_s2 = 2.0 * sigma_m * sigma_m
    for i in range(n):
        if pinned_mask and pinned_mask[i]:
            out[i] = z_in[i]
            continue
        si = arc_s[i]
        num = 0.0
        den = 0.0
        for j in range(n):
            ds = arc_s[j] - si
            if abs(ds) > 3.0 * sigma_m:
                continue
            w = math.exp(-(ds * ds) / two_s2)
            num += w * z_in[j]
            den += w
        out[i] = num / den if den > 1e-9 else z_in[i]
    return out


def _clamp_longitudinal_grade(arc_s, z_vals, max_grade, fixed_ends=True):
    """Forward-backward pass limiting |dz/ds| <= max_grade while keeping ends fixed."""
    n = len(z_vals)
    if n < 2:
        return list(z_vals)
    z = list(z_vals)
    for _ in range(12):
        changed = False
        for i in range(1, n - (1 if fixed_ends else 0)):
            ds = max(arc_s[i] - arc_s[i - 1], 1e-4)
            lim = max_grade * ds
            dz = z[i] - z[i - 1]
            if dz > lim:
                z[i] = z[i - 1] + lim
                changed = True
            elif dz < -lim:
                z[i] = z[i - 1] - lim
                changed = True
        for i in range(n - 2, (0 if fixed_ends else -1), -1):
            ds = max(arc_s[i + 1] - arc_s[i], 1e-4)
            lim = max_grade * ds
            dz = z[i] - z[i + 1]
            if dz > lim:
                z[i] = z[i + 1] + lim
                changed = True
            elif dz < -lim:
                z[i] = z[i + 1] - lim
                changed = True
        if not changed:
            break
    return z


def _hermite_pin_ends(arc_s, z_vals, z0, dz0, z1, dz1, blend_len=14.0):
    """Smoothly pin endpoints to exact junction plane elevation & slope over `blend_len`."""
    n = len(z_vals)
    if n < 2:
        return [z0] if n == 1 else []
    L = arc_s[-1]
    if L < 1e-6:
        return [z0] * n
    z = list(z_vals)
    z[0] = z0
    z[-1] = z1
    if L <= 2.0 * blend_len:
        # Pure cubic Hermite across the entire short edge
        out = []
        for i in range(n):
            t = arc_s[i] / L
            t2 = t * t
            t3 = t2 * t
            h00 = 2 * t3 - 3 * t2 + 1
            h10 = t3 - 2 * t2 + t
            h01 = -2 * t3 + 3 * t2
            h11 = t3 - t2
            out.append(h00 * z0 + h10 * (dz0 * L) + h01 * z1 + h11 * (dz1 * L))
        return out
    # Blend start over [0, blend_len] and end over [L - blend_len, L]
    dz_start_err = z0 - z_vals[0]
    dz_end_err = z1 - z_vals[-1]
    for i in range(1, n - 1):
        s = arc_s[i]
        corr = 0.0
        if s < blend_len:
            u = s / blend_len
            w = (2 * u * u * u - 3 * u * u + 1)  # 1 at u=0 -> 0 at u=1, zero slope at ends
            corr += w * dz_start_err
        if (L - s) < blend_len:
            u = (L - s) / blend_len
            w = (2 * u * u * u - 3 * u * u + 1)
            corr += w * dz_end_err
        z[i] = z_vals[i] + corr
    return z


def _eval_z_at_s(arc_s, z_vals, s):
    if s <= arc_s[0]:
        return z_vals[0]
    if s >= arc_s[-1]:
        return z_vals[-1]
    for i in range(len(arc_s) - 1):
        if arc_s[i + 1] >= s:
            denom = max(arc_s[i + 1] - arc_s[i], 1e-9)
            w = (s - arc_s[i]) / denom
            return z_vals[i] * (1.0 - w) + z_vals[i + 1] * w
    return z_vals[-1]


def _slice_polyline_3d(pts_xyz, s0, s1, cum=None):
    pts2d = [(p[0], p[1]) for p in pts_xyz]
    cum = cum or cumulative(pts2d)
    s0, s1 = max(0.0, s0), min(cum[-1], s1)
    if s1 - s0 < 1e-6:
        return []

    def at(s):
        for i in range(len(cum) - 1):
            if cum[i + 1] >= s:
                w = (s - cum[i]) / max(cum[i + 1] - cum[i], 1e-9)
                a, b = pts_xyz[i], pts_xyz[i + 1]
                return i, (a[0] + (b[0] - a[0]) * w, a[1] + (b[1] - a[1]) * w, a[2] + (b[2] - a[2]) * w)
        return len(pts_xyz) - 2, pts_xyz[-1]

    i0, a = at(s0)
    i1, b = at(s1)
    return [a] + [pts_xyz[j] for j in range(i0 + 1, i1 + 1)] + [b]


def _offset_polyline_3d(pts_xyz, off, dz=0.0):
    pts2d = [(p[0], p[1]) for p in pts_xyz]
    off2d = offset_polyline(pts2d, off)
    return [(off2d[i][0], off2d[i][1], pts_xyz[i][2] + dz) for i in range(len(pts_xyz))]


class TileMeshes3D:
    """3D triangle binner into 128 m tiles with strict region clipping."""

    def __init__(self, tile_size, keep):
        self.tile_size = tile_size
        self.keep = keep
        self.bins = defaultdict(lambda: {"v": [], "t": []})
        self.area = defaultdict(float)

    def tri(self, layer, a, b, c, enforce_up=True):
        area = 0.0
        if enforce_up:
            area = ((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) / 2.0
            if abs(area) < 1e-6:
                return
            if area < 0:
                b, c = c, b
        cx = (a[0] + b[0] + c[0]) / 3.0
        cy = (a[1] + b[1] + c[1]) / 3.0
        if not self.keep((cx, cy)):
            return
        if enforce_up:
            self.area[layer] += abs(area)
        key = (tile_index(cx, cy, self.tile_size), layer)
        binr = self.bins[key]
        base = len(binr["v"])
        binr["v"].extend([a, b, c])
        binr["t"].append((base, base + 1, base + 2))

    def quad_wall(self, layer, a0, b0, b1, a1):
        """Arbitrary 3D vertical/sloped quad (two triangles, no horizontal area check)."""
        cx = (a0[0] + b0[0] + b1[0] + a1[0]) / 4.0
        cy = (a0[1] + b0[1] + b1[1] + a1[1]) / 4.0
        if not self.keep((cx, cy)):
            return
        for tri in ((a0, b0, b1), (a0, b1, a1)):
            tcx = (tri[0][0] + tri[1][0] + tri[2][0]) / 3.0
            tcy = (tri[0][1] + tri[1][1] + tri[2][1]) / 3.0
            if not self.keep((tcx, tcy)):
                continue
            key = (tile_index(tcx, tcy, self.tile_size), layer)
            binr = self.bins[key]
            base = len(binr["v"])
            binr["v"].extend(list(tri))
            binr["t"].append((base, base + 1, base + 2))

    def strip_3d(self, layer, left_xyz, right_xyz):
        for i in range(len(left_xyz) - 1):
            self.tri(layer, right_xyz[i], right_xyz[i + 1], left_xyz[i + 1], enforce_up=True)
            self.tri(layer, right_xyz[i], left_xyz[i + 1], left_xyz[i], enforce_up=True)

    def ribbon_3d(self, layer, pts_xyz, off_lo, off_hi, dz=0.0):
        if len(pts_xyz) >= 2:
            self.strip_3d(
                layer,
                _offset_polyline_3d(pts_xyz, off_hi, dz=dz),
                _offset_polyline_3d(pts_xyz, off_lo, dz=dz),
            )

    def box_beam(self, layer, p0, p1, half_w, z_bot0, z_top0, z_bot1, z_top1):
        """Emit a closed 3D solid prism segment (e.g., bridge parapet, deck slab, retaining wall)."""
        d = _norm(_sub((p1[0], p1[1]), (p0[0], p0[1])))
        if d == (0.0, 0.0):
            return
        nl = _left(d)
        l0 = (p0[0] + nl[0] * half_w, p0[1] + nl[1] * half_w)
        r0 = (p0[0] - nl[0] * half_w, p0[1] - nl[1] * half_w)
        l1 = (p1[0] + nl[0] * half_w, p1[1] + nl[1] * half_w)
        r1 = (p1[0] - nl[0] * half_w, p1[1] - nl[1] * half_w)
        # Top
        self.tri(layer, (r0[0], r0[1], z_top0), (r1[0], r1[1], z_top1), (l1[0], l1[1], z_top1), enforce_up=True)
        self.tri(layer, (r0[0], r0[1], z_top0), (l1[0], l1[1], z_top1), (l0[0], l0[1], z_top0), enforce_up=True)
        # Bottom (downward facing)
        self.quad_wall(layer, (l0[0], l0[1], z_bot0), (l1[0], l1[1], z_bot1),
                       (r1[0], r1[1], z_bot1), (r0[0], r0[1], z_bot0))
        # Left outer side
        self.quad_wall(layer, (l1[0], l1[1], z_bot1), (l0[0], l0[1], z_bot0),
                       (l0[0], l0[1], z_top0), (l1[0], l1[1], z_top1))
        # Right outer side
        self.quad_wall(layer, (r0[0], r0[1], z_bot0), (r1[0], r1[1], z_bot1),
                       (r1[0], r1[1], z_top1), (r0[0], r0[1], z_top0))
        # End caps
        self.quad_wall(layer, (l0[0], l0[1], z_bot0), (r0[0], r0[1], z_bot0),
                       (r0[0], r0[1], z_top0), (l0[0], l0[1], z_top0))
        self.quad_wall(layer, (r1[0], r1[1], z_bot1), (l1[0], l1[1], z_bot1),
                       (l1[0], l1[1], z_top1), (r1[0], r1[1], z_top1))

    def export(self, origin_of_tile):
        out = defaultdict(dict)
        for ((ix, iy), layer) in sorted(self.bins):
            b = self.bins[((ix, iy), layer)]
            ox, oy = origin_of_tile(ix, iy)
            out[tile_id(ix, iy)][layer] = {
                "origin": [ox, oy],
                "v": [[round(x - ox, 3), round(y - oy, 3), round(z, 3)] for x, y, z in b["v"]],
                "t": [list(t) for t in b["t"]],
            }
        return dict(out)


def solve_road_profiles(roads, provider_base, provider_hydro, keep, crossings_internal=None):
    """Pass 1C: compute junction planes, smooth 3D road profiles, bridge spans,
    and terrain corridor grading specifications.

    Uses `provider_base` (pre-river-carve) inside/near bridge crossings so bridge
    approaches stay smoothly elevated over the river rather than plunging into
    the riverbed, and `provider_hydro` elsewhere.
    """
    crossings_internal = crossings_internal or []
    xings_by_road = defaultdict(list)
    for x in crossings_internal:
        xings_by_road[x["road_osm_id"]].append(x)

    edges, deg = build_edges(roads)
    inc = defaultdict(list)
    for e in edges:
        if deg[e["start"]] >= 3:
            inc[e["start"]].append((e, "start"))
        if deg[e["end"]] >= 3:
            inc[e["end"]].append((e, "end"))
    radius = {n: max(e["road"]["width_m"] for e, _ in lst) / 2.0 + 1.0 for n, lst in inc.items()}
    on_roundabout = {n for n, lst in inc.items() if any(e["road"]["roundabout"] for e, _ in lst)}

    # Step 1: Subdivide all edges (<= 4.0 m straight & curved) and collect nodes
    node_pos = {}
    active_edges = []
    for e in edges:
        pts_full = catmull_rom(e["raw"], step=3.0, closed=e["closed"], max_straight_step=MAX_STRAIGHT_STEP_3D_M)
        node_pos[e["start"]] = e["raw"][0]
        node_pos[e["end"]] = e["raw"][-1]
        cum_full = cumulative(pts_full)
        length = cum_full[-1]
        t0 = radius.get(e["start"], 0.0)
        t1 = radius.get(e["end"], 0.0)
        if t0 + t1 > 0.9 * length:
            scale = 0.9 * length / max(t0 + t1, 1e-9)
            t0, t1 = t0 * scale, t1 * scale
        pts = slice_polyline(pts_full, t0, length - t1, cum_full)
        if len(pts) < 2 or not any(keep(p) for p in pts):
            continue
        e["pts2d"] = pts
        e["t0"], e["t1"] = t0, t1
        e["length_full"] = length
        active_edges.append(e)

    # Step 2: Detect bridge crossing intervals on each active edge
    edge_bridges = defaultdict(list)  # edge_id -> list of (s_center, half_span, z_deck, xing)
    bridge_node_min_z = {}
    for e in active_edges:
        rid = e["road"]["id"]
        cands = xings_by_road.get(rid, [])
        if not cands:
            continue
        pts = e["pts2d"]
        cum = cumulative(pts)
        for xing in cands:
            if xing["crossing_type"] != "bridge":
                continue
            xp, yp = xing["at_local_m"]
            best_d = 1e9
            best_s = None
            for i in range(len(pts) - 1):
                ax, ay = pts[i]
                bx, by = pts[i + 1]
                vx, vy = bx - ax, by - ay
                L2 = vx * vx + vy * vy
                t = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((xp - ax) * vx + (yp - ay) * vy) / L2))
                qx, qy = ax + t * vx, ay + t * vy
                d = math.hypot(xp - qx, yp - qy)
                if d < best_d:
                    best_d = d
                    best_s = cum[i] + t * math.sqrt(L2)
            if best_s is not None and best_d <= max(e["road"]["width_m"], 8.0):
                half_span = xing["span_length_m"] / 2.0
                # Sample bank elevations at both ends of the bridge span from base_dem
                s_l = max(0.0, best_s - half_span - 2.0)
                s_r = min(cum[-1], best_s + half_span + 2.0)
                pl = slice_polyline(pts, s_l, min(cum[-1], s_l + 0.1), cum)
                pr = slice_polyline(pts, max(0.0, s_r - 0.1), s_r, cum)
                z_bl = provider_base.height_m(*pl[0]) if pl else provider_base.height_m(xp, yp)
                z_br = provider_base.height_m(*pr[-1]) if pr else provider_base.height_m(xp, yp)
                # Deck top = max(z_water + soffit_clearance + deck_thickness, bank_max + 0.30)
                z_deck = max(
                    xing["z_water_m"] + xing["min_soffit_clearance_m"] + BRIDGE_DECK_THICKNESS_M,
                    max(z_bl, z_br) + 0.30,
                )
                edge_bridges[e["id"]].append({
                    "s_center": best_s,
                    "s0": max(0.0, best_s - half_span),
                    "s1": min(cum[-1], best_s + half_span),
                    "half_span": half_span,
                    "z_deck": z_deck,
                    "z_water": xing["z_water_m"],
                    "z_bed": xing["z_bed_m"],
                    "xing": xing,
                })
                # If a bridge ends close to a junction node, lift that node floor so ramp stays <= 10%
                dist_start = best_s - half_span
                if dist_start < BRIDGE_APPROACH_RAMP_M:
                    need = z_deck - 0.08 * max(0.0, dist_start)
                    bridge_node_min_z[e["start"]] = max(bridge_node_min_z.get(e["start"], -1e9), need)
                dist_end = (cum[-1] - best_s) - half_span
                if dist_end < BRIDGE_APPROACH_RAMP_M:
                    need = z_deck - 0.08 * max(0.0, dist_end)
                    bridge_node_min_z[e["end"]] = max(bridge_node_min_z.get(e["end"], -1e9), need)

    # Step 3: Junction-first node elevation relaxation (grade-capped, DEM-anchored)
    z_init = {}
    for n, pos in node_pos.items():
        # Always sample pre-carve DEM if river carve touched this node, else hydro DEM
        zb = provider_base.height_m(pos[0], pos[1])
        zh = provider_hydro.height_m(pos[0], pos[1])
        z0 = zb if abs(zb - zh) > 0.05 else zh
        if n in bridge_node_min_z:
            z0 = max(z0, bridge_node_min_z[n])
        z_init[n] = z0
    z_node = dict(z_init)

    # Iterative relaxation anchored to `z_init[n]` so all connected edges satisfy |dz|/L <= 0.85 * max_grade
    adj = defaultdict(list)
    for e in active_edges:
        mg = _max_grade_for_highway(e["road"]["highway"]) * 0.85
        L = max(cumulative(e["pts2d"])[-1], 1.0)
        adj[e["start"]].append((e["end"], L, mg))
        adj[e["end"]].append((e["start"], L, mg))

    for _ in range(80):
        max_delta = 0.0
        for n in sorted(adj):
            zn = z_node[n]
            target_sum = z_init[n] * 1.0  # anchor to natural DEM (not drifting zn!)
            w_sum = 1.0
            for nb, L, mg in adj[n]:
                znb = z_node[nb]
                lim = mg * L
                if abs(zn - znb) > lim:
                    clamped = znb + math.copysign(lim, zn - znb)
                    target_sum += clamped * 12.0
                    w_sum += 12.0
                else:
                    target_sum += znb * 0.05
                    w_sum += 0.05
            new_z = target_sum / w_sum
            if n in bridge_node_min_z:
                new_z = max(new_z, bridge_node_min_z[n])
            max_delta = max(max_delta, abs(new_z - zn))
            z_node[n] = new_z
        if max_delta < 1e-4:
            break

    # Compute planar junction tangent planes (slope magnitude capped <= 3%)
    junction_planes = {}  # node -> (x0, y0, z0, gx, gy)
    for n, lst in inc.items():
        if n not in node_pos:
            continue
        x0, y0 = node_pos[n]
        z0 = z_node[n]
        # Estimate local DEM gradient around junction, clamped to <= 3%
        eps = 4.0
        gx = (provider_base.height_m(x0 + eps, y0) - provider_base.height_m(x0 - eps, y0)) / (2.0 * eps)
        gy = (provider_base.height_m(x0, y0 + eps) - provider_base.height_m(x0, y0 - eps)) / (2.0 * eps)
        gmag = math.hypot(gx, gy)
        if gmag > 0.03:
            gx *= 0.03 / gmag
            gy *= 0.03 / gmag
        junction_planes[n] = (x0, y0, z0, gx, gy)

    def eval_plane(n, x, y):
        x0, y0, z0, gx, gy = junction_planes[n]
        return z0 + gx * (x - x0) + gy * (y - y0)

    # Step 4: Longitudinal 3D elevation profile per active edge
    corridors = []
    bridge_spans = []
    junction_disks = []
    max_grade_observed = 0.0

    for e in active_edges:
        pts = e["pts2d"]
        cum = cumulative(pts)
        n_pts = len(pts)
        r = e["road"]
        mg = _max_grade_for_highway(r["highway"])
        bridges = edge_bridges.get(e["id"], [])

        # Raw profile sampling
        z_raw = []
        is_bridge_pt = [False] * n_pts
        for i, p in enumerate(pts):
            s = cum[i]
            zb = provider_base.height_m(p[0], p[1])
            zh = provider_hydro.height_m(p[0], p[1])
            in_br = False
            z_val = zb if abs(zb - zh) > 0.05 else zh
            for br in bridges:
                if br["s0"] <= s <= br["s1"]:
                    z_val = br["z_deck"]
                    in_br = True
                    break
                # Cosine ramp on approach
                d_out = (br["s0"] - s) if s < br["s0"] else (s - br["s1"])
                if 0.0 < d_out < BRIDGE_APPROACH_RAMP_M:
                    u = d_out / BRIDGE_APPROACH_RAMP_M
                    w = 0.5 * (1.0 + math.cos(math.pi * u))
                    z_val = max(z_val, zb * (1.0 - w) + br["z_deck"] * w)
            z_raw.append(z_val)
            is_bridge_pt[i] = in_br

        z_prof = _smooth_profile_gaussian(cum, z_raw, sigma_m=8.0, pinned_mask=is_bridge_pt)

        # Endpoint elevations pinned to junction tangent planes (deg>=3) OR shared solved node (deg==2 seam)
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

        # Pin bridge deck floor BEFORE clamping so approach ramps transition smoothly at <= max_grade
        z_prof = _hermite_pin_ends(cum, z_prof, z_start, dz_start, z_end, dz_end, blend_len=12.0)
        for i in range(n_pts):
            if is_bridge_pt[i]:
                for br in bridges:
                    if br["s0"] <= cum[i] <= br["s1"]:
                        z_prof[i] = max(z_prof[i], br["z_deck"])
        # Clamp longitudinal grade while protecting bridge deck floor (only lift neighbors if needed)
        for _ in range(16):
            changed = False
            for i in range(1, n_pts - 1):
                ds = max(cum[i] - cum[i - 1], 1e-4)
                lim = mg * ds
                dz = z_prof[i] - z_prof[i - 1]
                if dz > lim and not is_bridge_pt[i]:
                    z_prof[i] = z_prof[i - 1] + lim
                    changed = True
                elif dz < -lim:
                    z_prof[i] = z_prof[i - 1] - lim
                    changed = True
            for i in range(n_pts - 2, 0, -1):
                ds = max(cum[i + 1] - cum[i], 1e-4)
                lim = mg * ds
                dz = z_prof[i] - z_prof[i + 1]
                if dz > lim and not is_bridge_pt[i]:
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

        for i in range(n_pts - 1):
            ds = cum[i + 1] - cum[i]
            if ds > 0.5 and (keep(pts[i]) or keep(pts[i + 1])):
                max_grade_observed = max(max_grade_observed, abs(z_prof[i + 1] - z_prof[i]) / ds)

        pts_xyz = [(pts[i][0], pts[i][1], z_prof[i]) for i in range(n_pts)]
        e["pts_xyz"] = pts_xyz
        e["cum"] = cum
        e["is_bridge_pt"] = is_bridge_pt
        e["bridges"] = bridges

        # Build terrain corridor grading segments (SKIP bridge segments!)
        hw = r["width_m"] / 2.0
        extra = (KERB_W + PAVE_W) if (r["highway"] in KERBED and cum[-1] >= KERB_MIN_EDGE_M) else 0.6
        for i in range(n_pts - 1):
            if is_bridge_pt[i] or is_bridge_pt[i + 1]:
                bridge_spans.append({
                    "a": pts_xyz[i], "b": pts_xyz[i + 1], "half_width_m": hw + 1.0,
                    "road_id": r["id"],
                })
                continue
            corridors.append({
                "a": pts_xyz[i],
                "b": pts_xyz[i + 1],
                "half_width_m": hw + 0.5,
                "kerb_extra_m": extra,
                "batter_width_m": 6.0,
                "under_asphalt_offset_m": UNDER_ASPHALT_OFFSET_M,
                "road_id": r["id"],
            })

    # Junction grading disks
    for n, (x0, y0, z0, gx, gy) in junction_planes.items():
        if keep((x0, y0)):
            junction_disks.append({
                "node": n,
                "x0": x0, "y0": y0, "z0": z0, "gx": gx, "gy": gy,
                "radius_m": radius[n] + 1.0,
                "batter_width_m": 5.5,
                "under_asphalt_offset_m": UNDER_ASPHALT_OFFSET_M,
            })

    return {
        "active_edges": active_edges,
        "deg": deg,
        "inc": inc,
        "radius": radius,
        "on_roundabout": on_roundabout,
        "node_pos": node_pos,
        "junction_planes": junction_planes,
        "corridors": corridors,
        "bridge_spans": bridge_spans,
        "junction_disks": junction_disks,
        "max_grade_observed": round(max_grade_observed, 4),
    }


def emit_road_meshes_3d(roads, solved, provider_final, tile_size, keep):
    """Pass 2B: Emit final 3D Roads V2 meshes + bridges + retaining walls + 3D lanes
    against the final quantized graded Landscape surface (`provider_final`)."""
    meshes = TileMeshes3D(tile_size, keep)
    active_edges = solved["active_edges"]
    deg = solved["deg"]
    on_roundabout = solved["on_roundabout"]
    node_pos = solved["node_pos"]
    junction_planes = solved["junction_planes"]

    def eval_plane(n, x, y):
        x0, y0, z0, gx, gy = junction_planes[n]
        return z0 + gx * (x - x0) + gy * (y - y0)

    corners = defaultdict(list)
    lanes = []
    stats = defaultdict(int)
    max_junction_step_m = 0.0

    for e in active_edges:
        r = e["road"]
        pts_xyz = e["pts_xyz"]
        cum = e["cum"]
        is_br = e["is_bridge_pt"]
        bridges = e["bridges"]
        t0, t1 = e["t0"], e["t1"]
        hw = r["width_m"] / 2.0
        hwy = r["highway"]
        stats["edges"] += 1
        stats["spline_samples"] += len(pts_xyz)

        # Edge carriageway (split into bridge deck vs normal asphalt so bridge deck has structural underside)
        left_c = _offset_polyline_3d(pts_xyz, hw)
        right_c = _offset_polyline_3d(pts_xyz, -hw)
        # Smoothly blend lateral crossfall into the planar junction tangent plane over 8 m
        # so edge corner vertices match the junction patch with exact 0.0 mm seam and no kink.
        if t0 > 0 and e["start"] in junction_planes:
            dl0 = eval_plane(e["start"], left_c[0][0], left_c[0][1]) - left_c[0][2]
            dr0 = eval_plane(e["start"], right_c[0][0], right_c[0][1]) - right_c[0][2]
            for i in range(len(pts_xyz)):
                if cum[i] <= 8.0:
                    w = 0.5 * (1.0 + math.cos(math.pi * cum[i] / 8.0))
                    left_c[i] = (left_c[i][0], left_c[i][1], left_c[i][2] + w * dl0)
                    right_c[i] = (right_c[i][0], right_c[i][1], right_c[i][2] + w * dr0)
            l0_plane = eval_plane(e["start"], left_c[0][0], left_c[0][1])
            r0_plane = eval_plane(e["start"], right_c[0][0], right_c[0][1])
            max_junction_step_m = max(max_junction_step_m, abs(left_c[0][2] - l0_plane), abs(right_c[0][2] - r0_plane))
            corners[e["start"]].extend([left_c[0], right_c[0]])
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
            l1_plane = eval_plane(e["end"], left_c[-1][0], left_c[-1][1])
            r1_plane = eval_plane(e["end"], right_c[-1][0], right_c[-1][1])
            max_junction_step_m = max(max_junction_step_m, abs(left_c[-1][2] - l1_plane), abs(right_c[-1][2] - r1_plane))
            corners[e["end"]].extend([left_c[-1], right_c[-1]])

        for i in range(len(pts_xyz) - 1):
            seg_is_br = is_br[i] or is_br[i + 1]
            layer = "bridge_deck" if seg_is_br else "asphalt"
            meshes.tri(layer, right_c[i], right_c[i + 1], left_c[i + 1], enforce_up=True)
            meshes.tri(layer, right_c[i], left_c[i + 1], left_c[i], enforce_up=True)
            if seg_is_br:
                # Structural deck soffit slab (0.65 m thick concrete box under asphalt)
                z0_top, z1_top = pts_xyz[i][2], pts_xyz[i + 1][2]
                z0_bot, z1_bot = z0_top - BRIDGE_DECK_THICKNESS_M, z1_top - BRIDGE_DECK_THICKNESS_M
                meshes.box_beam(
                    "bridge_pier", pts_xyz[i], pts_xyz[i + 1], hw + 0.35,
                    z0_bot, z0_top - 0.04, z1_bot, z1_top - 0.04,
                )
                # Solid safety parapets on both sides (0.90 m high, 0.35 m wide)
                for side in (1.0, -1.0):
                    p_off = side * (hw + BRIDGE_PARAPET_WIDTH_M * 0.5)
                    d_seg = _norm(_sub((pts_xyz[i + 1][0], pts_xyz[i + 1][1]), (pts_xyz[i][0], pts_xyz[i][1])))
                    nl = _left(d_seg)
                    q0 = (pts_xyz[i][0] + nl[0] * p_off, pts_xyz[i][1] + nl[1] * p_off)
                    q1 = (pts_xyz[i + 1][0] + nl[0] * p_off, pts_xyz[i + 1][1] + nl[1] * p_off)
                    meshes.box_beam(
                        "bridge_parapet", q0, q1, BRIDGE_PARAPET_WIDTH_M * 0.5,
                        z0_bot, z0_top + BRIDGE_PARAPET_HEIGHT_M,
                        z1_bot, z1_top + BRIDGE_PARAPET_HEIGHT_M,
                    )
            else:
                # Road-edge asphalt apron / retaining wall check strictly inside region bounds
                for side_pts, side_sign in ((left_c, 1.0), (right_c, -1.0)):
                    p_a, p_b = side_pts[i], side_pts[i + 1]
                    if not (keep((p_a[0], p_a[1])) and keep((p_b[0], p_b[1]))):
                        continue
                    zt_a = provider_final.quantized_height_m(p_a[0], p_a[1])
                    zt_b = provider_final.quantized_height_m(p_b[0], p_b[1])
                    drop = max(p_a[2] - zt_a, p_b[2] - zt_b)
                    if drop > 1.8:
                        # Emit concrete retaining wall along high fill embankment
                        meshes.box_beam(
                            "retaining_wall", (p_a[0], p_a[1]), (p_b[0], p_b[1]), 0.30,
                            min(zt_a, zt_b) - 0.6, p_a[2] + 0.15,
                            min(zt_a, zt_b) - 0.6, p_b[2] + 0.15,
                        )
                        stats["retaining_wall_segments"] += 1
                    else:
                        # Subtle vertical apron down below terrain so asphalt edge never floats
                        z_sk_a = min(p_a[2] - 0.25, zt_a - 0.15)
                        z_sk_b = min(p_b[2] - 0.25, zt_b - 0.15)
                        if side_sign > 0:
                            meshes.quad_wall("kerb", (p_b[0], p_b[1], z_sk_b), (p_a[0], p_a[1], z_sk_a), p_a, p_b)
                        else:
                            meshes.quad_wall("kerb", (p_a[0], p_a[1], z_sk_a), (p_b[0], p_b[1], z_sk_b), p_b, p_a)

        # Bridge abutments at start/end of each bridge span
        for br in bridges:
            stats["bridges"] += 1
            for s_ab in (br["s0"], br["s1"]):
                sub = _slice_polyline_3d(pts_xyz, max(0.0, s_ab - 1.2), min(cum[-1], s_ab + 1.2), cum)
                if len(sub) >= 2:
                    z_foot = min(br["z_bed"] - 1.5, provider_final.quantized_height_m(sub[0][0], sub[0][1]) - 1.5)
                    z_top = sub[0][2] - 0.05
                    meshes.box_beam("bridge_pier", sub[0], sub[-1], hw + 0.6, z_foot, z_top, z_foot, z_top)

        # Kerbs & pavements on kerbed arterials (non-bridge segments only)
        k0 = KERB_JUNCTION_SETBACK_M if t0 > 0 else 0.0
        k1 = KERB_JUNCTION_SETBACK_M if t1 > 0 else 0.0
        kpts = _slice_polyline_3d(pts_xyz, k0, cum[-1] - k1, cum) if (cum[-1] - k0 - k1 > 1.0 and not bridges) else []
        if hwy in KERBED and cum[-1] >= KERB_MIN_EDGE_M and len(kpts) >= 2:
            for side in (1, -1):
                inner, outer = hw, hw + KERB_W
                k_in = _offset_polyline_3d(kpts, side * inner, dz=DZ_KERB_TOP)
                k_out = _offset_polyline_3d(kpts, side * outer, dz=DZ_KERB_TOP)
                k_in_base = _offset_polyline_3d(kpts, side * inner, dz=0.0)
                if side > 0:
                    meshes.strip_3d("kerb", k_out, k_in)
                else:
                    meshes.strip_3d("kerb", k_in, k_out)
                # Inner kerb face (roadside)
                for i in range(len(k_in) - 1):
                    meshes.quad_wall("kerb", k_in_base[i], k_in_base[i + 1], k_in[i + 1], k_in[i])
                # Pavement ribbon + outer skirt down below terrain
                lo, hi = sorted((side * outer, side * (outer + PAVE_W)))
                meshes.ribbon_3d("pavement", kpts, lo, hi, dz=DZ_PAVE_TOP)
                p_outer = _offset_polyline_3d(kpts, side * (outer + PAVE_W), dz=DZ_PAVE_TOP)
                for i in range(len(p_outer) - 1):
                    a, b = p_outer[i], p_outer[i + 1]
                    za = min(a[2] - 0.30, provider_final.quantized_height_m(a[0], a[1]) - 0.15)
                    zb = min(b[2] - 0.30, provider_final.quantized_height_m(b[0], b[1]) - 0.15)
                    meshes.quad_wall("kerb", (a[0], a[1], za), (b[0], b[1], zb), b, a)
            stats["kerbed_edges"] += 1

        # 3D lane markings (+2.5 cm above asphalt)
        nf, nb, lw, centre = _lane_layout(r)
        if hwy in EDGE_LINES:
            for off in (hw - 0.3, -(hw - 0.3)):
                meshes.ribbon_3d("marking", pts_xyz, off - LINE_W / 2.0, off + LINE_W / 2.0, dz=DZ_MARKING)
            stats["edge_lines"] += 2
        if not r["roundabout"] and hwy in CENTRE_MARKED:
            divider_offsets = []
            if nb:
                divider_offsets.append((centre, (nf + nb) >= 4))
            divider_offsets += [(centre + k * lw, False) for k in range(1, nf)]
            divider_offsets += [(centre - k * lw, False) for k in range(1, nb)]
            for off, solid in divider_offsets:
                if solid:
                    meshes.ribbon_3d("marking", pts_xyz, off - LINE_W / 2.0, off + LINE_W / 2.0, dz=DZ_MARKING)
                else:
                    s = 1.0
                    while s < cum[-1] - 1.0:
                        piece = _slice_polyline_3d(pts_xyz, s, min(s + DASH, cum[-1] - 1.0), cum)
                        if len(piece) >= 2:
                            meshes.ribbon_3d("marking", piece, off - LINE_W / 2.0, off + LINE_W / 2.0, dz=DZ_MARKING)
                        s += DASH + GAP
                stats["lane_lines"] += 1
        if hwy in STOP_LINES and not r["roundabout"]:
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
                    x = lo
                    while x < hi - 0.1:
                        meshes.ribbon_3d("marking", piece, x, min(x + 0.6, hi), dz=DZ_MARKING + 0.002)
                        x += 1.2
                    stats["give_way_lines"] += 1
                else:
                    meshes.ribbon_3d("marking", piece, lo, hi, dz=DZ_MARKING + 0.002)
                    stats["stop_lines"] += 1

        # 3D lanes preserving exact stable IDs from Roads V2
        speed = SPEED_KPH.get(hwy.replace("_link", ""), 30)
        for i in range(nf):
            off = hw - (i + 0.5) * lw
            lp = _offset_polyline_3d(pts_xyz, off, dz=0.0)
            lanes.append(_lane_3d(e, "f", i, lp, lw, speed, e["start"], e["end"]))
        for i in range(nb):
            off = -(hw - (i + 0.5) * lw)
            lp = list(reversed(_offset_polyline_3d(pts_xyz, off, dz=0.0)))
            lanes.append(_lane_3d(e, "b", i, lp, lw, speed, e["end"], e["start"]))

    # Planar 3D junction patches
    for n, pts in corners.items():
        if n not in node_pos or n not in junction_planes or len(pts) < 3 or not keep(node_pos[n]):
            continue
        cx, cy = node_pos[n]
        c = (cx, cy, eval_plane(n, cx, cy))
        ring = sorted(pts, key=lambda p: math.atan2(p[1] - cy, p[0] - cx))
        for a, b in zip(ring, ring[1:] + ring[:1]):
            meshes.tri("asphalt", c, a, b, enforce_up=True)
        stats["junctions"] += 1

    # 3D Footpaths draped over final graded terrain
    for r in roads:
        if r["kind"] != "footpath" or len(r["points"]) < 2:
            continue
        if not any(keep(p) for p in r["points"]):
            continue
        fpts2d = catmull_rom(r["points"], step=2.5, closed=False, max_straight_step=3.0)
        fpts3d = [(p[0], p[1], provider_final.quantized_height_m(p[0], p[1]) + DZ_FOOTPATH) for p in fpts2d]
        meshes.ribbon_3d("footpath", fpts3d, -r["width_m"] / 2.0, r["width_m"] / 2.0, dz=0.0)
        stats["footpaths"] += 1

    # Build lane connections using 2D XY projection (reuses road_geometry.connect_lanes identically!)
    lanes_2d_shim = [{**l, "points": [[p[0], p[1]] for p in l["points"]]} for l in lanes]
    connections = connect_lanes(lanes_2d_shim, deg)

    half = tile_size / 2.0
    export = meshes.export(lambda ix, iy: (ix * tile_size + half, iy * tile_size + half))
    stats_out = dict(stats)
    stats_out.update({
        "lanes": len(lanes),
        "connections": len(connections),
        "area_m2": {k: round(v, 1) for k, v in sorted(meshes.area.items())},
        "tiles_with_road_mesh": len(export),
        "max_grade": solved["max_grade_observed"],
        "max_junction_seam_m": round(max_junction_step_m, 6),
    })
    return export, lanes, connections, stats_out


def _lane_3d(edge, d, i, pts_xyz, width, speed, frm, to):
    pts2d = [(p[0], p[1]) for p in pts_xyz]
    return {
        "id": f"{edge['id']}:{d}{i}",
        "edge": edge["id"],
        "road": edge["road"]["id"],
        "dir": d,
        "index": i,
        "width_m": round(width, 2),
        "speed_kph": speed,
        "from_node": frm,
        "to_node": to,
        "length_m": round(cumulative(pts2d)[-1], 2),
        "points": [[round(x, 2), round(y, 2), round(z, 3)] for x, y, z in pts_xyz],
    }
