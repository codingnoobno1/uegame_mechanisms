"""HydrologyCompiler: deterministic waterway/lake conditioning, landscape carving,
bridge/culvert crossing detection, and tiled water surface mesh export.

Separates VERIFIED_OSM geometry from SYNTHETIC_ESTIMATE hydraulic/bathymetric
defaults, validates monotonic downhill flow via PAVA isotonic regression, and
emits `waterbody_registry.json` conforming to `waterbody_registry.schema.json`.
"""
import math
from collections import defaultdict

import numpy as np

from .geo import tile_id, tile_index
from .road_geometry import catmull_rom, cumulative, offset_polyline

HYDRO_GENERATOR_VERSION = "0.2.0"

# Synthetic hydraulic defaults when OSM does not supply width/depth tags.
# Explicitly marked SYNTHETIC_ESTIMATE in provenance.
WATERWAY_DEFAULTS = {
    "river":  {"top_width_m": 14.0, "mean_depth_m": 1.1, "max_depth_m": 1.8,
               "bank_freeboard_m": 1.3, "flow_speed_mps": 0.45,
               "bank_slope_ratio": 3.5, "riparian_band_m": 10.0, "bank_profile": "natural_earth"},
    "canal":  {"top_width_m": 10.0, "mean_depth_m": 1.4, "max_depth_m": 2.0,
               "bank_freeboard_m": 1.0, "flow_speed_mps": 0.70,
               "bank_slope_ratio": 2.0, "riparian_band_m": 6.0, "bank_profile": "concrete_trapezoidal"},
    "stream": {"top_width_m": 6.0, "mean_depth_m": 0.55, "max_depth_m": 0.9,
               "bank_freeboard_m": 0.7, "flow_speed_mps": 0.35,
               "bank_slope_ratio": 3.0, "riparian_band_m": 6.0, "bank_profile": "natural_earth"},
    "nala":   {"top_width_m": 8.0, "mean_depth_m": 0.75, "max_depth_m": 1.2,
               "bank_freeboard_m": 1.0, "flow_speed_mps": 0.40,
               "bank_slope_ratio": 2.5, "riparian_band_m": 7.0, "bank_profile": "natural_earth"},
    "drain":  {"top_width_m": 3.5, "mean_depth_m": 0.45, "max_depth_m": 0.7,
               "bank_freeboard_m": 0.6, "flow_speed_mps": 0.30,
               "bank_slope_ratio": 1.5, "riparian_band_m": 3.0, "bank_profile": "concrete_trapezoidal"},
    "ditch":  {"top_width_m": 2.5, "mean_depth_m": 0.35, "max_depth_m": 0.5,
               "bank_freeboard_m": 0.4, "flow_speed_mps": 0.20,
               "bank_slope_ratio": 1.5, "riparian_band_m": 2.5, "bank_profile": "natural_earth"},
    "lake":   {"top_width_m": None, "mean_depth_m": 2.5, "max_depth_m": 4.5,
               "bank_freeboard_m": 1.2, "flow_speed_mps": 0.0,
               "bank_slope_ratio": 4.0, "riparian_band_m": 12.0, "bank_profile": "natural_earth"},
    "pond":   {"top_width_m": None, "mean_depth_m": 1.2, "max_depth_m": 2.0,
               "bank_freeboard_m": 0.6, "flow_speed_mps": 0.0,
               "bank_slope_ratio": 3.0, "riparian_band_m": 6.0, "bank_profile": "natural_earth"},
    "reservoir": {"top_width_m": None, "mean_depth_m": 3.0, "max_depth_m": 5.0,
                  "bank_freeboard_m": 1.5, "flow_speed_mps": 0.0,
                  "bank_slope_ratio": 3.5, "riparian_band_m": 10.0, "bank_profile": "engineered_wall"},
    "wetland": {"top_width_m": None, "mean_depth_m": 0.3, "max_depth_m": 0.6,
                "bank_freeboard_m": 0.2, "flow_speed_mps": 0.05,
                "bank_slope_ratio": 5.0, "riparian_band_m": 12.0, "bank_profile": "natural_earth"},
}

WINDOWS_WATER_MAT = "/Game/Tricity_UT/Environment/Materials/M_TricityWater_SLW"
ANDROID_WATER_MAT = "/Game/Tricity_UT/Environment/Materials/M_TricityWater_Mobile"


def _parse_width(tags):
    raw = tags.get("width")
    if raw is None:
        return None
    try:
        val = float(str(raw).split()[0].replace("m", ""))
        return val if val > 0.2 else None
    except (ValueError, IndexError):
        return None


def isotonic_non_increasing(values, min_drop_per_m=0.0005, arc_s=None):
    """Pool Adjacent Violators Algorithm (PAVA) enforcing z[i+1] <= z[i].
    If `arc_s` is provided, also enforces a tiny monotonic downhill slope
    so water never stalls on flat quantized shelves."""
    n = len(values)
    if n == 0:
        return []
    if n == 1:
        return [float(values[0])]
    # PAVA for non-increasing = negate -> non-decreasing -> negate
    blocks = []  # [sum, count]
    for v in values:
        blocks.append([-float(v), 1])
        while len(blocks) >= 2 and (blocks[-2][0] / blocks[-2][1]) > (blocks[-1][0] / blocks[-1][1]):
            s2, c2 = blocks.pop()
            blocks[-1][0] += s2
            blocks[-1][1] += c2
    out = []
    for s, c in blocks:
        val = -(s / c)
        out.extend([val] * c)
    if arc_s is not None and min_drop_per_m > 0.0:
        # Enforce gentle downhill gradient without lifting upstream points
        for i in range(1, n):
            ds = max(0.0, arc_s[i] - arc_s[i - 1])
            cap = out[i - 1] - min_drop_per_m * ds
            if out[i] > cap:
                out[i] = cap
    return out


def _seg_intersect_2d(a1, a2, b1, b2):
    """Return (ix, iy, t_a, t_b, sin_angle) if segments a1-a2 and b1-b2 intersect, else None."""
    ax, ay = a2[0] - a1[0], a2[1] - a1[1]
    bx, by = b2[0] - b1[0], b2[1] - b1[1]
    denom = ax * by - ay * bx
    if abs(denom) < 1e-9:
        return None
    dx, dy = b1[0] - a1[0], b1[1] - a1[1]
    ta = (dx * by - dy * bx) / denom
    tb = (dx * ay - dy * ax) / denom
    if 0.0 <= ta <= 1.0 and 0.0 <= tb <= 1.0:
        la = math.hypot(ax, ay)
        lb = math.hypot(bx, by)
        sin_ang = abs(denom) / max(la * lb, 1e-9)
        return (a1[0] + ta * ax, a1[1] + ta * ay, ta, tb, sin_ang)
    return None


def _point_in_ring(x, y, ring):
    inside = False
    n = len(ring)
    j = n - 1
    for i in range(n):
        xi, yi = ring[i]
        xj, yj = ring[j]
        if ((yi > y) != (yj > y)) and (x < (xj - xi) * (y - yi) / ((yj - yi) or 1e-12) + xi):
            inside = not inside
        j = i
    return inside


def _rasterize_ring_mask(ring, x_min, y_max, w, h, spacing_m):
    """Vectorized scanline/point-in-polygon mask on grid (H, W)."""
    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    rx = [p[0] for p in ring]
    ry = [p[1] for p in ring]
    c0 = max(0, int(math.floor((min(rx) - x_min) / spacing_m)) - 1)
    c1 = min(w - 1, int(math.ceil((max(rx) - x_min) / spacing_m)) + 1)
    r0 = max(0, int(math.floor((y_max - max(ry)) / spacing_m)) - 1)
    r1 = min(h - 1, int(math.ceil((y_max - min(ry)) / spacing_m)) + 1)
    mask = np.zeros((h, w), dtype=bool)
    if c1 < c0 or r1 < r0:
        return mask
    gx, gy = np.meshgrid(xs[c0:c1 + 1], ys[r0:r1 + 1])
    inside = np.zeros(gx.shape, dtype=bool)
    n = len(ring)
    j = n - 1
    for i in range(n):
        xi, yi = ring[i]
        xj, yj = ring[j]
        cond = (yi > gy) != (yj > gy)
        x_int = (xj - xi) * (gy - yi) / ((yj - yi) if abs(yj - yi) > 1e-12 else 1e-12) + xi
        inside ^= cond & (gx < x_int)
        j = i
    mask[r0:r1 + 1, c0:c1 + 1] = inside
    return mask


def extract_hydrology_features(data, keep_margin):
    """Extract linear waterways, closed water ways, and multipolygon water relations."""
    features = []
    # 1. Linear waterways
    for wid in sorted(data.ways):
        w = data.ways[wid]
        tags = w.get("tags", {})
        ww = tags.get("waterway")
        if ww in ("river", "stream", "canal", "drain", "ditch", "nala"):
            pts = data.way_points(w)
            if len(pts) >= 2 and any(keep_margin(p) for p in pts):
                features.append({
                    "id": f"wb_osm_way_{wid}",
                    "osm_id": f"osm_way_{wid}",
                    "name": tags.get("name"),
                    "kind": ww,
                    "geometry_type": "polyline",
                    "intermittent": tags.get("intermittent") in ("yes", "1", "true") or ww in ("nala", "drain", "ditch"),
                    "tags": tags,
                    "points": pts,
                })
    # 2. Closed water ways (ponds, small lakes, reservoirs, wetlands)
    seen_water_ways = set()
    for rid in sorted(data.relations):
        rel = data.relations[rid]
        tags = rel.get("tags", {})
        if tags.get("type") != "multipolygon":
            continue
        is_water = (
            tags.get("natural") in ("water", "wetland")
            or tags.get("landuse") in ("reservoir", "basin")
            or tags.get("waterway") == "riverbank"
        )
        if not is_water:
            continue
        outers, inners = data.multipolygon(rel, min_area_m2=25.0)
        if not outers:
            continue
        if not any(keep_margin(p) for r in outers for p in r):
            continue
        for m in rel.get("members", []):
            if m.get("type") == "way":
                seen_water_ways.add(m["ref"])
        kind = "wetland" if tags.get("natural") == "wetland" else (
            "reservoir" if tags.get("landuse") == "reservoir" or tags.get("water") == "reservoir" else (
                "pond" if tags.get("water") == "pond" else "lake"
            )
        )
        islet_ids = [f"osm_way_{m['ref']}" for m in rel.get("members", [])
                     if m.get("type") == "way" and m.get("role") == "inner"]
        features.append({
            "id": f"wb_osm_rel_{rid}",
            "osm_id": f"osm_rel_{rid}",
            "name": tags.get("name"),
            "kind": kind,
            "geometry_type": "multipolygon",
            "intermittent": tags.get("intermittent") in ("yes", "1", "true"),
            "tags": tags,
            "outers": outers,
            "inners": inners,
            "islet_osm_ids": islet_ids,
        })
    for wid in sorted(data.ways):
        if wid in seen_water_ways:
            continue
        w = data.ways[wid]
        tags = w.get("tags", {})
        is_water = (
            tags.get("natural") in ("water", "wetland")
            or tags.get("landuse") in ("reservoir", "basin")
            or tags.get("waterway") == "riverbank"
        )
        if not is_water:
            continue
        ring, _ = data.polygon(w, min_area_m2=25.0)
        if ring is None or not any(keep_margin(p) for p in ring):
            continue
        kind = "wetland" if tags.get("natural") == "wetland" else (
            "reservoir" if tags.get("landuse") == "reservoir" or tags.get("water") == "reservoir" else (
                "pond" if tags.get("water") == "pond" else "lake"
            )
        )
        features.append({
            "id": f"wb_osm_way_{wid}",
            "osm_id": f"osm_way_{wid}",
            "name": tags.get("name"),
            "kind": kind,
            "geometry_type": "polygon",
            "intermittent": tags.get("intermittent") in ("yes", "1", "true"),
            "tags": tags,
            "outers": [ring],
            "inners": [],
            "islet_osm_ids": [],
        })
    return features


def _build_river_water_meshes(wb_id, pts_xyz, half_w, max_depth, flow_speed, tile_size, keep):
    """Build tile-binned river water ribbon meshes with vertex-baked depth/shore/flow."""
    # Overshoot width by +0.9m per side so water surface tucks neatly into carved banks
    mesh_hw = half_w + 0.9
    pts2d = [(p[0], p[1]) for p in pts_xyz]
    zs = [p[2] for p in pts_xyz]
    cum = cumulative(pts2d)
    left = offset_polyline(pts2d, mesh_hw)
    right = offset_polyline(pts2d, -mesh_hw)
    # Use 5 cross-section stations (-1, -0.5, 0, +0.5, +1) so depth vertex color peaks smoothly in centre
    cross_f = (-1.0, -0.5, 0.0, 0.5, 1.0)
    cols = []
    for f in cross_f:
        row = []
        for i in range(len(pts2d)):
            t = (f + 1.0) * 0.5
            x = right[i][0] * (1.0 - t) + left[i][0] * t
            y = right[i][1] * (1.0 - t) + left[i][1] * t
            # tangent vector
            if i == 0:
                tx, ty = pts2d[1][0] - pts2d[0][0], pts2d[1][1] - pts2d[0][1]
            elif i == len(pts2d) - 1:
                tx, ty = pts2d[-1][0] - pts2d[-2][0], pts2d[-1][1] - pts2d[-2][1]
            else:
                tx, ty = pts2d[i + 1][0] - pts2d[i - 1][0], pts2d[i + 1][1] - pts2d[i - 1][1]
            tl = math.hypot(tx, ty) or 1.0
            fx, fy = tx / tl, ty / tl
            # depth_norm: 1.0 at centre, 0.0 at shore/tuck edge
            r_norm = min(1.0, abs(f) * (mesh_hw / max(half_w, 0.5)))
            depth_norm = max(0.0, 1.0 - r_norm * r_norm)
            shore_dist_norm = max(0.0, 1.0 - r_norm)
            # Encode signed unit flow vector into [0, 1]
            fu_enc = 0.5 + 0.5 * fx * min(1.0, flow_speed / 1.5)
            fv_enc = 0.5 + 0.5 * fy * min(1.0, flow_speed / 1.5)
            uv = (round(cum[i] / max(2.0 * half_w, 4.0), 4), round(t, 4))
            vc = (round(depth_norm, 3), round(shore_dist_norm, 3), round(fu_enc, 3), round(fv_enc, 3))
            row.append((x, y, zs[i], uv, vc))
        cols.append(row)

    bins = defaultdict(lambda: {"v": [], "t": [], "uv": [], "vc": []})
    for i in range(len(pts2d) - 1):
        for k in range(len(cross_f) - 1):
            p00 = cols[k][i]
            p10 = cols[k][i + 1]
            p01 = cols[k + 1][i]
            p11 = cols[k + 1][i + 1]
            for tri in ((p00, p10, p11), (p00, p11, p01)):
                cx = (tri[0][0] + tri[1][0] + tri[2][0]) / 3.0
                cy = (tri[0][1] + tri[1][1] + tri[2][1]) / 3.0
                if not keep((cx, cy)):
                    continue
                area = ((tri[1][0] - tri[0][0]) * (tri[2][1] - tri[0][1])
                        - (tri[1][1] - tri[0][1]) * (tri[2][0] - tri[0][0]))
                if abs(area) < 1e-6:
                    continue
                if area < 0:
                    tri = (tri[0], tri[2], tri[1])
                tid = tile_index(cx, cy, tile_size)
                b = bins[tid]
                base = len(b["v"])
                for vx, vy, vz, uv, vc in tri:
                    b["v"].append((vx, vy, vz))
                    b["uv"].append(list(uv))
                    b["vc"].append(list(vc))
                b["t"].append([base, base + 1, base + 2])

    half = tile_size / 2.0
    out = {}
    for (ix, iy) in sorted(bins):
        b = bins[(ix, iy)]
        ox, oy = ix * tile_size + half, iy * tile_size + half
        out[tile_id(ix, iy)] = {
            "waterbody_id": wb_id,
            "origin": [ox, oy],
            "v": [[round(x - ox, 3), round(y - oy, 3), round(z, 3)] for x, y, z in b["v"]],
            "t": b["t"],
            "uv": b["uv"],
            "vc": b["vc"],
        }
    return out


def compile_hydrology(region_id, data, roads, base_dem, x_min, y_max, spacing_m,
                      tile_size, keep, provider_base):
    """Compile waterways & lakes against `base_dem`.

    Returns dict with:
      - `registry`: waterbody_registry.json payload (schema-conformant)
      - `carve_delta`: (H, W) float32 array <= 0.0 (TRC_Hydro_Carve)
      - `water_mask`: (H, W) bool (surface water footprint)
      - `wet_bank_mask`: (H, W) bool (0..3.5m shoreline wet zone)
      - `riparian_mask`: (H, W) bool (riparian vegetation band outside water)
      - `water_meshes`: {waterbody_id: {tile_id: mesh_dict}}
      - `river_profiles`: list of conditioned river profile dicts for bridge clearance
      - `crossings_internal`: detailed crossing records for roads_3d
    """
    h, w = base_dem.shape
    x_max = x_min + (w - 1) * spacing_m
    y_min = y_max - (h - 1) * spacing_m
    margin = 40.0

    def keep_margin(p):
        return (x_min - margin) <= p[0] <= (x_max + margin) and (y_min - margin) <= p[1] <= (y_max + margin)

    features = extract_hydrology_features(data, keep_margin)

    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    gx, gy = np.meshgrid(xs, ys)

    z_carved = base_dem.astype(np.float64).copy()
    water_mask = np.zeros((h, w), dtype=bool)
    wet_bank_mask = np.zeros((h, w), dtype=bool)
    riparian_mask = np.zeros((h, w), dtype=bool)

    waterbodies_out = []
    water_meshes = {}
    river_profiles = []
    crossings_out = []
    crossings_internal = []

    for feat in features:
        kind = feat["kind"]
        cfg = WATERWAY_DEFAULTS[kind]
        tags = feat["tags"]

        if feat["geometry_type"] == "polyline":
            osm_w = _parse_width(tags)
            top_width_m = osm_w if osm_w is not None else cfg["top_width_m"]
            width_prov = "VERIFIED_OSM" if osm_w is not None else "SYNTHETIC_ESTIMATE"
            half_w = top_width_m / 2.0
            freeboard = cfg["bank_freeboard_m"]
            max_depth = cfg["max_depth_m"]
            mean_depth = cfg["mean_depth_m"]
            bank_slope_w = max(3.5, cfg["bank_slope_ratio"] * (freeboard + 0.5))
            riparian_w = cfg["riparian_band_m"]

            # Densify centerline to <= 2.0 m so carving & water ribbon follow bends smoothly
            pts = catmull_rom(feat["points"], step=2.0, closed=False, max_straight_step=2.0)
            # Clip/keep subsequence around region margin (keep 1 vertex outside on each side)
            in_idx = [i for i, p in enumerate(pts) if keep_margin(p)]
            if len(in_idx) < 2:
                continue
            i_lo = max(0, min(in_idx) - 2)
            i_hi = min(len(pts) - 1, max(in_idx) + 2)
            pts = pts[i_lo:i_hi + 1]
            if len(pts) < 2:
                continue

            # Sample base DEM along centerline and verify downhill direction
            raw_z = [provider_base.height_m(p[0], p[1]) for p in pts]
            q = max(1, len(raw_z) // 4)
            z_start_med = float(np.median(raw_z[:q]))
            z_end_med = float(np.median(raw_z[-q:]))
            flow_reversed = False
            if z_end_med > z_start_med + 0.25:
                pts = list(reversed(pts))
                raw_z = list(reversed(raw_z))
                flow_reversed = True

            arc_s = cumulative(pts)
            z_cond = isotonic_non_increasing(raw_z, min_drop_per_m=0.0005, arc_s=arc_s)
            # Smooth gently with 5-sample moving average then re-enforce strict monotonicity
            if len(z_cond) >= 5:
                k = np.array([0.1, 0.2, 0.4, 0.2, 0.1])
                padded = np.pad(np.array(z_cond), 2, mode="edge")
                z_sm = np.convolve(padded, k, mode="valid")
                z_cond = isotonic_non_increasing(z_sm.tolist(), min_drop_per_m=0.0005, arc_s=arc_s)

            z_water = [zc - freeboard for zc in z_cond]
            z_bed = [zw - max_depth for zw in z_water]
            pts_xyz = [(pts[i][0], pts[i][1], z_water[i]) for i in range(len(pts))]

            # Verify strict monotonic downhill
            monotonic_ok = all(z_water[i + 1] <= z_water[i] + 1e-6 for i in range(len(z_water) - 1))

            # Carve parabolic channel + smooth bank batter into terrain grid
            max_reach = half_w + max(bank_slope_w, riparian_w) + 2.0
            min_dist = np.full((h, w), 1e9, dtype=np.float64)
            nearest_zw = np.zeros((h, w), dtype=np.float64)
            nearest_zb = np.zeros((h, w), dtype=np.float64)

            for i in range(len(pts) - 1):
                ax, ay = pts[i]
                bx, by = pts[i + 1]
                c0 = max(0, int(math.floor((min(ax, bx) - max_reach - x_min) / spacing_m)))
                c1 = min(w - 1, int(math.ceil((max(ax, bx) + max_reach - x_min) / spacing_m)))
                r0 = max(0, int(math.floor((y_max - (max(ay, by) + max_reach)) / spacing_m)))
                r1 = min(h - 1, int(math.ceil((y_max - (min(ay, by) - max_reach)) / spacing_m)))
                if c1 < c0 or r1 < r0:
                    continue
                sub_x = gx[r0:r1 + 1, c0:c1 + 1]
                sub_y = gy[r0:r1 + 1, c0:c1 + 1]
                vx, vy = bx - ax, by - ay
                L2 = vx * vx + vy * vy
                if L2 < 1e-9:
                    t = np.zeros_like(sub_x)
                else:
                    t = np.clip(((sub_x - ax) * vx + (sub_y - ay) * vy) / L2, 0.0, 1.0)
                px = ax + t * vx
                py = ay + t * vy
                d = np.hypot(sub_x - px, sub_y - py)
                sub_md = min_dist[r0:r1 + 1, c0:c1 + 1]
                better = d < sub_md
                if np.any(better):
                    sub_md[better] = d[better]
                    zw_seg = z_water[i] + t * (z_water[i + 1] - z_water[i])
                    zb_seg = z_bed[i] + t * (z_bed[i + 1] - z_bed[i])
                    nearest_zw[r0:r1 + 1, c0:c1 + 1][better] = zw_seg[better]
                    nearest_zb[r0:r1 + 1, c0:c1 + 1][better] = zb_seg[better]

            in_water = min_dist <= half_w
            in_bank = (min_dist > half_w) & (min_dist <= half_w + bank_slope_w)
            in_wet = (min_dist > half_w) & (min_dist <= half_w + 3.5)
            in_rip = (min_dist > half_w) & (min_dist <= half_w + riparian_w)

            # Parabolic riverbed inside water
            if np.any(in_water):
                rn = min_dist[in_water] / max(half_w, 0.5)
                z_tgt = nearest_zb[in_water] + (nearest_zw[in_water] - nearest_zb[in_water]) * (rn * rn)
                z_carved[in_water] = np.minimum(z_carved[in_water], z_tgt)

            # Cosine-blended bank slope
            if np.any(in_bank):
                u = (min_dist[in_bank] - half_w) / bank_slope_w
                blend = 0.5 * (1.0 - np.cos(math.pi * u))
                z_tgt = nearest_zw[in_bank] + (base_dem[in_bank] - nearest_zw[in_bank]) * blend
                z_carved[in_bank] = np.minimum(z_carved[in_bank], z_tgt)

            water_mask |= in_water
            wet_bank_mask |= in_wet
            riparian_mask |= in_rip

            meshes = _build_river_water_meshes(
                feat["id"], pts_xyz, half_w, max_depth, cfg["flow_speed_mps"], tile_size, keep
            )
            water_meshes[feat["id"]] = meshes
            tile_ids = sorted(meshes.keys())

            wb_entry = {
                "id": feat["id"],
                "osm_id": feat["osm_id"],
                "name": feat["name"],
                "kind": kind,
                "geometry_type": "polyline",
                "intermittent": bool(feat["intermittent"]),
                "provenance": {
                    "geometry": "VERIFIED_OSM",
                    "width": width_prov,
                    "water_surface_z": "DEM_CONDITIONED",
                    "bathymetry_depth": "SYNTHETIC_ESTIMATE",
                },
                "carve_landscape": True,
                "hydraulics": {
                    "top_width_m": round(top_width_m, 2),
                    "mean_depth_m": round(mean_depth, 2),
                    "max_depth_m": round(max_depth, 2),
                    "bank_freeboard_m": round(freeboard, 2),
                    "water_surface_z_m": None,
                    "flow_speed_mps": round(cfg["flow_speed_mps"], 2),
                    "flow_reversed_from_osm": flow_reversed,
                    "monotonic_downhill_verified": monotonic_ok,
                },
                "shoreline": {
                    "bank_profile": cfg["bank_profile"],
                    "bank_slope_ratio": cfg["bank_slope_ratio"],
                    "riparian_band_m": riparian_w,
                },
                "rendering": {
                    "runtime_mode": "TILED_WATER_MESH",
                    "windows_material": WINDOWS_WATER_MAT,
                    "android_material": ANDROID_WATER_MAT,
                    "mesh_dir": f"water_meshes/{feat['id']}",
                    "bake_vertex_depth_flow": True,
                },
                "gameplay": {
                    "vehicle_wade_max_depth_m": 0.35,
                    "vehicle_stall_depth_m": 0.55,
                    "allow_swimming": False,
                    "spawn_water_volume": True,
                },
                "islet_osm_ids": [],
                "tile_ids": tile_ids,
            }
            waterbodies_out.append(wb_entry)
            river_profiles.append({
                "id": feat["id"],
                "osm_id": feat["osm_id"],
                "kind": kind,
                "top_width_m": top_width_m,
                "half_width_m": half_w,
                "max_depth_m": max_depth,
                "bank_freeboard_m": freeboard,
                "pts_xyz": pts_xyz,
                "z_bed": z_bed,
            })

            # Crossing detection against drivable roads
            road_xings = defaultdict(list)
            for r in roads:
                if r.get("kind") != "road":
                    continue
                rpts = r["points"]
                for ri in range(len(rpts) - 1):
                    a1, a2 = rpts[ri], rpts[ri + 1]
                    for wi in range(len(pts) - 1):
                        b1, b2 = pts[wi], pts[wi + 1]
                        hit = _seg_intersect_2d(a1, a2, b1, b2)
                        if hit is None:
                            continue
                        ix, iy, _, tb, sin_ang = hit
                        if not keep((ix, iy)):
                            continue
                        zw_hit = z_water[wi] + tb * (z_water[wi + 1] - z_water[wi])
                        zb_hit = z_bed[wi] + tb * (z_bed[wi + 1] - z_bed[wi])
                        road_xings[r["id"]].append((ix, iy, zw_hit, zb_hit, sin_ang, r))

            for rid in sorted(road_xings):
                hits = road_xings[rid]
                # Deduplicate crossings within 10 m on the same road
                dedup = []
                for h_item in hits:
                    if all(math.hypot(h_item[0] - d[0], h_item[1] - d[1]) > 10.0 for d in dedup):
                        dedup.append(h_item)
                for idx_x, (ix, iy, zw_hit, zb_hit, sin_ang, r) in enumerate(dedup):
                    is_osm_bridge = bool(r.get("bridge"))
                    if top_width_m >= 5.0 or is_osm_bridge:
                        ctype = "bridge"
                        min_clear = 2.2
                    else:
                        ctype = "culvert"
                        min_clear = 0.8
                    eff_sin = max(sin_ang, 0.45)
                    span_len = max(16.0, min(42.0, (top_width_m / eff_sin) + 8.0))
                    xing_id = f"xing_{feat['osm_id'].replace('osm_way_', '')}_{rid.replace('osm_way_', '')}_{idx_x}"
                    crossings_out.append({
                        "id": xing_id,
                        "waterbody_id": feat["id"],
                        "road_osm_id": rid,
                        "crossing_type": ctype,
                        "at_local_m": [round(ix, 2), round(iy, 2)],
                        "span_length_m": round(span_len, 2),
                        "min_soffit_clearance_m": round(min_clear, 2),
                        "provenance": "VERIFIED_OSM" if is_osm_bridge else "INFERRED_GEOMETRIC_CROSSING",
                    })
                    crossings_internal.append({
                        "id": xing_id,
                        "waterbody_id": feat["id"],
                        "road_osm_id": rid,
                        "crossing_type": ctype,
                        "at_local_m": (ix, iy),
                        "z_water_m": zw_hit,
                        "z_bed_m": zb_hit,
                        "span_length_m": span_len,
                        "min_soffit_clearance_m": min_clear,
                        "top_width_m": top_width_m,
                    })

        else:
            # Lake / pond / reservoir / wetland polygon or multipolygon
            poly_mask = np.zeros((h, w), dtype=bool)
            for ring in feat["outers"]:
                poly_mask |= _rasterize_ring_mask(ring, x_min, y_max, w, h, spacing_m)
            for ring in feat.get("inners", []):
                poly_mask &= ~_rasterize_ring_mask(ring, x_min, y_max, w, h, spacing_m)
            if not np.any(poly_mask):
                continue
            shore_z = float(np.percentile(base_dem[poly_mask], 25))
            zw_lake = shore_z - cfg["bank_freeboard_m"]
            from scipy.ndimage import distance_transform_edt
            dist_in = distance_transform_edt(poly_mask) * spacing_m
            dist_out = distance_transform_edt(~poly_mask) * spacing_m
            max_depth = cfg["max_depth_m"]
            bank_slope_w = max(4.0, cfg["bank_slope_ratio"] * cfg["bank_freeboard_m"])
            depth_grid = np.minimum(max_depth, (dist_in / max(10.0, max_depth * 3.0)) * max_depth)
            z_tgt = zw_lake - depth_grid
            z_carved[poly_mask] = np.minimum(z_carved[poly_mask], z_tgt[poly_mask])
            in_bank = (~poly_mask) & (dist_out <= bank_slope_w)
            if np.any(in_bank):
                u = dist_out[in_bank] / bank_slope_w
                blend = 0.5 * (1.0 - np.cos(math.pi * u))
                z_carved[in_bank] = np.minimum(
                    z_carved[in_bank], zw_lake + (base_dem[in_bank] - zw_lake) * blend
                )
            water_mask |= poly_mask
            wet_bank_mask |= (~poly_mask) & (dist_out <= 3.5)
            riparian_mask |= (~poly_mask) & (dist_out <= cfg["riparian_band_m"])

            tids = sorted({
                tile_id(*tile_index(x, y, tile_size))
                for r_ring in feat["outers"] for x, y in r_ring if keep((x, y))
            })
            waterbodies_out.append({
                "id": feat["id"],
                "osm_id": feat["osm_id"],
                "name": feat["name"],
                "kind": kind,
                "geometry_type": feat["geometry_type"],
                "intermittent": bool(feat["intermittent"]),
                "provenance": {
                    "geometry": "VERIFIED_OSM",
                    "width": "VERIFIED_OSM",
                    "water_surface_z": "DEM_CONDITIONED",
                    "bathymetry_depth": "SYNTHETIC_ESTIMATE",
                },
                "carve_landscape": True,
                "hydraulics": {
                    "top_width_m": None,
                    "mean_depth_m": round(cfg["mean_depth_m"], 2),
                    "max_depth_m": round(max_depth, 2),
                    "bank_freeboard_m": round(cfg["bank_freeboard_m"], 2),
                    "water_surface_z_m": round(zw_lake, 3),
                    "flow_speed_mps": round(cfg["flow_speed_mps"], 2),
                    "flow_reversed_from_osm": False,
                    "monotonic_downhill_verified": True,
                },
                "shoreline": {
                    "bank_profile": cfg["bank_profile"],
                    "bank_slope_ratio": cfg["bank_slope_ratio"],
                    "riparian_band_m": cfg["riparian_band_m"],
                },
                "rendering": {
                    "runtime_mode": "TILED_WATER_MESH",
                    "windows_material": WINDOWS_WATER_MAT,
                    "android_material": ANDROID_WATER_MAT,
                    "mesh_dir": f"water_meshes/{feat['id']}",
                    "bake_vertex_depth_flow": True,
                },
                "gameplay": {
                    "vehicle_wade_max_depth_m": 0.35,
                    "vehicle_stall_depth_m": 0.55,
                    "allow_swimming": kind in ("lake", "reservoir"),
                    "spawn_water_volume": True,
                },
                "islet_osm_ids": feat.get("islet_osm_ids", []),
                "tile_ids": tids,
            })

    carve_delta = (z_carved - base_dem.astype(np.float64)).astype(np.float32)
    registry = {
        "schema": "tricity-waterbody-registry-v1",
        "region_id": region_id,
        "generator_version": HYDRO_GENERATOR_VERSION,
        "waterbodies": waterbodies_out,
        "crossings": crossings_out,
    }
    return {
        "registry": registry,
        "carve_delta": carve_delta,
        "water_mask": water_mask,
        "wet_bank_mask": wet_bank_mask,
        "riparian_mask": riparian_mask,
        "water_meshes": water_meshes,
        "river_profiles": river_profiles,
        "crossings_internal": crossings_internal,
    }
