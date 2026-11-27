"""Spatial mathematics core for the WorldCompiler Phase-1 audit.

Pure Python (math only) so every number can be cross-checked against an independent
implementation (shapely / pyproj) in the validation tests.

Canonical units: SI (metres, square metres). Unreal units (uu) = centimetres.
Local frame: x = East, y = North (ENU). Unreal: X = East, Y = South, Z = Up.
"""
import math

# ------------------------------------------------------------------ exact unit constants
CM_PER_M = 100.0
UU_PER_M = 100.0                 # 1 m = 100 Unreal units (1 uu = 1 cm)
CM2_PER_M2 = 10_000.0
M2_PER_FT2 = 0.09290304          # exact (0.3048 m)^2
M2_PER_YD2 = 0.83612736          # exact (0.9144 m)^2
FT2_PER_YD2 = 9.0
M2_PER_HA = 10_000.0
M2_PER_KM2 = 1_000_000.0


def m2_to_ft2(a):
    return a / M2_PER_FT2


def m2_to_yd2(a):
    return a / M2_PER_YD2


def m2_to_ha(a):
    return a / M2_PER_HA


def m2_to_km2(a):
    return a / M2_PER_KM2


def m_to_uu(d):
    return d * UU_PER_M


def uu_to_m(d):
    return d / UU_PER_M


def area_units(a_m2):
    """All reporting units for one canonical m^2 value."""
    return {"m2": a_m2, "km2": m2_to_km2(a_m2), "ha": m2_to_ha(a_m2), "ft2": m2_to_ft2(a_m2),
            "yd2": m2_to_yd2(a_m2), "cm2": a_m2 * CM2_PER_M2}


# ------------------------------------------------------------------ frames
def local_to_unreal(x, y, z=0.0):
    return x * UU_PER_M, -y * UU_PER_M, z * UU_PER_M


def unreal_to_local(X, Y, Z=0.0):
    return X / UU_PER_M, -Y / UU_PER_M, Z / UU_PER_M


def unreal_yaw_to_enu(yaw_deg):
    """Unreal yaw (clockwise from +X seen from above, because Y points South) -> ENU yaw (CCW from East)."""
    return -yaw_deg


def enu_yaw_to_bearing(yaw_deg):
    """ENU yaw (CCW from East) -> compass bearing (clockwise from North), [0, 360)."""
    return (90.0 - yaw_deg) % 360.0


# ------------------------------------------------------------------ polygons
def _open(ring):
    ring = [tuple(p[:2]) for p in ring]
    if len(ring) > 1 and ring[0] == ring[-1]:
        ring = ring[:-1]
    return ring


def shoelace(ring):
    """Signed area of a simple ring (CCW positive)."""
    r = _open(ring)
    s = 0.0
    n = len(r)
    for i in range(n):
        x1, y1 = r[i]
        x2, y2 = r[(i + 1) % n]
        s += x1 * y2 - x2 * y1
    return s / 2.0


def polygon_area(shell, holes=()):
    """|shell| - sum |holes| (orientation independent)."""
    return abs(shoelace(shell)) - sum(abs(shoelace(h)) for h in holes)


def multipolygon_area(polys):
    """polys: [(shell, [holes...]), ...]; parts assumed disjoint (as in valid MultiPolygons)."""
    return sum(polygon_area(s, h) for s, h in polys)


def perimeter(ring):
    r = _open(ring)
    return sum(math.dist(r[i], r[(i + 1) % len(r)]) for i in range(len(r)))


def polygon_perimeter(shell, holes=()):
    return perimeter(shell) + sum(perimeter(h) for h in holes)


def centroid(ring):
    r = _open(ring)
    a = shoelace(r)
    if abs(a) < 1e-12:
        return (sum(p[0] for p in r) / len(r), sum(p[1] for p in r) / len(r))
    cx = cy = 0.0
    for i in range(len(r)):
        x1, y1 = r[i]
        x2, y2 = r[(i + 1) % len(r)]
        c = x1 * y2 - x2 * y1
        cx += (x1 + x2) * c
        cy += (y1 + y2) * c
    return cx / (6 * a), cy / (6 * a)


def polygon_centroid(shell, holes=()):
    """Area-weighted centroid including holes."""
    a0 = abs(shoelace(shell))
    c0 = centroid(shell)
    sx, sy, sa = c0[0] * a0, c0[1] * a0, a0
    for h in holes:
        ah = abs(shoelace(h))
        ch = centroid(h)
        sx -= ch[0] * ah
        sy -= ch[1] * ah
        sa -= ah
    return sx / sa, sy / sa


def convex_hull(points):
    pts = sorted(set(tuple(p[:2]) for p in points))
    if len(pts) < 3:
        return pts

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo, up = [], []
    for p in pts:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], p) <= 0:
            lo.pop()
        lo.append(p)
    for p in reversed(pts):
        while len(up) >= 2 and cross(up[-2], up[-1], p) <= 0:
            up.pop()
        up.append(p)
    return lo[:-1] + up[:-1]


def min_rotated_rect(points):
    """Minimum-area rotated rectangle by rotating calipers over hull edges.
    Returns dict(cx, cy, length, width, area, yaw_deg [long axis, ENU, -90..90), corners)."""
    hull = convex_hull(points)
    if len(hull) < 3:
        xs = [p[0] for p in points]
        ys = [p[1] for p in points]
        L, W = max(xs) - min(xs), max(ys) - min(ys)
        return {"cx": (max(xs) + min(xs)) / 2, "cy": (max(ys) + min(ys)) / 2, "length": max(L, W),
                "width": min(L, W), "area": L * W, "yaw_deg": 0.0 if L >= W else 90.0, "corners": []}
    best = None
    n = len(hull)
    for i in range(n):
        x1, y1 = hull[i]
        x2, y2 = hull[(i + 1) % n]
        ang = math.atan2(y2 - y1, x2 - x1)
        c, s = math.cos(ang), math.sin(ang)
        us = [p[0] * c + p[1] * s for p in hull]     # along edge
        vs = [-p[0] * s + p[1] * c for p in hull]    # normal
        u0, u1, v0, v1 = min(us), max(us), min(vs), max(vs)
        area = (u1 - u0) * (v1 - v0)
        if best is None or area < best[0] - 1e-12:
            best = (area, ang, u0, u1, v0, v1)
    area, ang, u0, u1, v0, v1 = best
    c, s = math.cos(ang), math.sin(ang)
    corners = []
    for u, v in ((u0, v0), (u1, v0), (u1, v1), (u0, v1)):
        corners.append((u * c - v * s, u * s + v * c))
    um, vm = (u0 + u1) / 2, (v0 + v1) / 2
    cx, cy = um * c - vm * s, um * s + vm * c
    a_len, b_len = u1 - u0, v1 - v0
    yaw = math.degrees(ang)
    if b_len > a_len:
        a_len, b_len, yaw = b_len, a_len, yaw + 90.0
    yaw = (yaw + 90.0) % 180.0 - 90.0
    return {"cx": cx, "cy": cy, "length": a_len, "width": b_len, "area": area, "yaw_deg": yaw, "corners": corners}


def rect_corners(cx, cy, length, width, yaw_deg):
    """Corners (CCW) of a length x width rectangle; length along yaw (ENU degrees)."""
    a = math.radians(yaw_deg)
    ux, uy = math.cos(a), math.sin(a)
    vx, vy = -uy, ux
    hl, hw = length / 2, width / 2
    return [(cx - ux * hl - vx * hw, cy - uy * hl - vy * hw), (cx + ux * hl - vx * hw, cy + uy * hl - vy * hw),
            (cx + ux * hl + vx * hw, cy + uy * hl + vy * hw), (cx - ux * hl + vx * hw, cy - uy * hl + vy * hw)]


def unreal_box_ground_footprint(loc_uu, yaw_unreal_deg, scale, mesh_extent_uu=(50.0, 50.0, 50.0),
                                mesh_origin_uu=(0.0, 0.0, 0.0)):
    """Projected ground footprint (local metres, ENU) of a scaled/rotated box static mesh actor.
    Uses the actual transform: world = loc + R(yaw) * (scale * local). Pitch/roll assumed 0 (checked separately)."""
    ex, ey = mesh_extent_uu[0] * scale[0], mesh_extent_uu[1] * scale[1]
    ox, oy = mesh_origin_uu[0] * scale[0], mesh_origin_uu[1] * scale[1]
    a = math.radians(yaw_unreal_deg)
    c, s = math.cos(a), math.sin(a)
    pts = []
    for lx, ly in ((-ex, -ey), (ex, -ey), (ex, ey), (-ex, ey)):
        X = loc_uu[0] + (lx + ox) * c - (ly + oy) * s
        Y = loc_uu[1] + (lx + ox) * s + (ly + oy) * c
        pts.append((X / UU_PER_M, -Y / UU_PER_M))
    if shoelace(pts) < 0:
        pts.reverse()
    return pts


def axis_angle_diff(a_deg, b_deg, period=180.0):
    """Smallest difference between two undirected axes (mod period)."""
    d = (a_deg - b_deg) % period
    return min(d, period - d)


def aspect_ratio(length, width):
    return float("inf") if width <= 0 else max(length, width) / min(length, width)


def rectangularity(area, mrr_area):
    return area / mrr_area if mrr_area > 0 else float("nan")


def compactness(area, perim):
    """Polsby-Popper: 4 pi A / P^2 (1 = circle, pi/4 = square)."""
    return 4.0 * math.pi * area / (perim * perim) if perim > 0 else float("nan")


def iou(inter, union):
    return inter / union if union > 0 else float("nan")


# ------------------------------------------------------------------ human-scale ratios
def capsule_projected_area(radius_m):
    return math.pi * radius_m * radius_m


def human_ratios(width_m, depth_m, area_m2, height_m, player_height_m, capsule_radius_m):
    cap_d = 2 * capsule_radius_m
    return {"width_over_player_h": width_m / player_height_m, "depth_over_player_h": depth_m / player_height_m,
            "height_over_player_h": (height_m / player_height_m) if height_m is not None else None,
            "area_over_player_h2": area_m2 / player_height_m ** 2,
            "area_over_capsule_area": area_m2 / capsule_projected_area(capsule_radius_m),
            "frontage_over_capsule_d": width_m / cap_d}


def gross_floor_area(footprint_m2, floors):
    """GFA = sum of per-floor footprints (identical extruded floors assumed for scenarios)."""
    return footprint_m2 * floors


def floor_range_from_height(height_m, floor_heights=(3.0, 3.2, 3.5)):
    if height_m is None:
        return None
    return {str(h): height_m / h for h in floor_heights}


def ground_coverage(footprint_m2, plot_m2):
    """Verified ground coverage (%), or None when the plot is unknown (never estimated)."""
    if plot_m2 is None or plot_m2 <= 0:
        return None
    return footprint_m2 / plot_m2 * 100.0
