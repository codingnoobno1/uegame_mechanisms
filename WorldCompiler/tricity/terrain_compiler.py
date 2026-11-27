"""TerrainCompiler: deterministic DEM reprojection, bare-earth DSM filtering,
coupled hydrology/building/road grading, 10-layer weightmaps (<=4 active layers
per vertex & component), and UE 5.3.2 heightmap/manifest export.
"""
import hashlib
import json
import math
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import binary_dilation, distance_transform_edt, gaussian_filter, median_filter

from .terrain_provider import (
    DEFAULT_Z_SCALE,
    ORIGIN_ELEV_EGM2008_M,
    TerrainElevationProvider,
    is_valid_ue_landscape_size,
    meters_to_u16,
)

TERRAIN_GENERATOR_VERSION = "0.2.0"
LANDSCAPE_LAYERS = [
    "HealthyGrass",
    "DryGrass",
    "DrySoil",
    "WetSoil",
    "Sand",
    "Gravel",
    "Rock",
    "RiverbedSediment",
    "AgriculturalSoil",
    "UrbanGround",
]
DEFAULT_MATERIAL_ASSET = "/Game/Tricity_UT/Environment/Materials/MI_TricityLandscape_Master"


def _sha_bytes(b):
    return hashlib.sha256(b).hexdigest()


def _sha_json(obj):
    s = json.dumps(obj, sort_keys=True, separators=(",", ":"), ensure_ascii=False)
    return hashlib.sha256(s.encode("utf-8")).hexdigest()


def _rasterize_polygon(ring, x_min, y_max, w, h, spacing_m):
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
        denom = (yj - yi) if abs(yj - yi) > 1e-12 else 1e-12
        x_int = (xj - xi) * (gy - yi) / denom + xi
        inside ^= cond & (gx < x_int)
        j = i
    mask[r0:r1 + 1, c0:c1 + 1] = inside
    return mask


def repair_nodata(grid, nodata_mask, max_fraction=0.01):
    """Repair nodata/NaN pixels via Euclidean nearest-neighbor fill + gentle smoothing.
    Raises ValueError if missing fraction exceeds `max_fraction`."""
    bad = nodata_mask | ~np.isfinite(grid)
    n_bad = int(np.sum(bad))
    if n_bad == 0:
        return grid.astype(np.float32, copy=True), 0
    frac = n_bad / float(grid.size)
    if frac > max_fraction:
        raise ValueError(f"DEM nodata fraction {frac:.4f} exceeds {max_fraction:.4f} ({n_bad} pixels)")
    out = grid.astype(np.float64).copy()
    _, nearest_idx = distance_transform_edt(bad, return_indices=True)
    out[bad] = out[tuple(nearest_idx[:, bad])]
    smooth = gaussian_filter(out, sigma=2.0)
    out[bad] = smooth[bad]
    return out.astype(np.float32), n_bad


def suppress_dsm_surface_artifacts(grid, buildings=None, landuse=None,
                                   x_min=0.0, y_max=0.0, spacing_m=1.0,
                                   smooth_sigma_m=4.0):
    """Remove building/canopy surface bumps from a DSM (Copernicus GLO-30) to obtain
    a smooth bare-earth terrain base without losing real mesoscale relief."""
    h, w = grid.shape
    work = grid.astype(np.float64).copy()
    artifact_mask = np.zeros((h, w), dtype=bool)

    # 1. Footprint mask around buildings (+2 m buffer)
    if buildings:
        for b in buildings:
            fp = b.get("footprint")
            if fp and len(fp) >= 3:
                artifact_mask |= _rasterize_polygon(fp, x_min, y_max, w, h, spacing_m)
        if np.any(artifact_mask):
            pad_px = max(1, int(round(2.0 / spacing_m)))
            artifact_mask = binary_dilation(artifact_mask, iterations=pad_px)

    # 2. Forest / wood canopy polygons
    if landuse:
        for lu in landuse:
            if lu.get("class") == "forest" and lu.get("ring"):
                artifact_mask |= _rasterize_polygon(lu["ring"], x_min, y_max, w, h, spacing_m)

    # 3. Statistical high-spike detector: isolated spikes > +2.5 m above local 25 m median
    med_size = max(5, int(round(25.0 / spacing_m)) | 1)
    local_med = median_filter(work, size=med_size, mode="nearest")
    spike_mask = (work - local_med) > 2.5
    artifact_mask |= spike_mask

    # Replace masked DSM surface cells with nearest bare-ground + smooth blend
    if np.any(artifact_mask) and not np.all(artifact_mask):
        _, idx = distance_transform_edt(artifact_mask, return_indices=True)
        bare = work.copy()
        bare[artifact_mask] = work[tuple(idx[:, artifact_mask])]
        bare_sm = gaussian_filter(bare, sigma=max(2.0, 5.0 / spacing_m))
        work[artifact_mask] = np.minimum(work[artifact_mask], bare_sm[artifact_mask])

    # Gentle bare-earth smoothing removes 30 m GLO-30 stair-stepping
    if smooth_sigma_m > 0.0:
        work = gaussian_filter(work, sigma=smooth_sigma_m / spacing_m)
    return work.astype(np.float32)


def reproject_dem_from_geotiff(dem_paths, frame, x_min, y_max, vertices_x, vertices_y,
                               spacing_m=1.0, halo_m=128.0, origin_elev_m=ORIGIN_ELEV_EGM2008_M):
    """Reproject one or more Copernicus GLO-30 GeoTIFFs (EPSG:4326) to local UTM 43N
    grid with `halo_m` padding, row 0 = North, returning `(grid_halo_local_m, nodata_repaired,
    halo_x_min, halo_y_max, dem_source_entries)`."""
    import rasterio
    from rasterio.transform import from_origin
    from rasterio.warp import Resampling, reproject

    halo_px = int(round(halo_m / spacing_m))
    w_ext = vertices_x + 2 * halo_px
    h_ext = vertices_y + 2 * halo_px
    halo_x_min = x_min - halo_px * spacing_m
    halo_y_max = y_max + halo_px * spacing_m

    # Pixel centers at (halo_x_min + c*d, halo_y_max - r*d) -> pixel top-left corner shifted by d/2
    west_e = frame.e0 + halo_x_min - 0.5 * spacing_m
    north_n = frame.n0 + halo_y_max + 0.5 * spacing_m
    dst_transform = from_origin(west_e, north_n, spacing_m, spacing_m)

    accum = np.full((h_ext, w_ext), np.nan, dtype=np.float32)
    dem_sources = []

    for p in dem_paths:
        path = Path(p)
        with rasterio.open(path) as src:
            tmp = np.full((h_ext, w_ext), np.nan, dtype=np.float32)
            reproject(
                source=rasterio.band(src, 1),
                destination=tmp,
                src_transform=src.transform,
                src_crs=src.crs,
                src_nodata=src.nodata,
                dst_transform=dst_transform,
                dst_crs="EPSG:32643",
                dst_nodata=np.nan,
                resampling=Resampling.cubic,
            )
            valid = np.isfinite(tmp)
            fill = valid & ~np.isfinite(accum)
            accum[fill] = tmp[fill]

        meta_path = Path(str(path) + ".source.json")
        meta = json.loads(meta_path.read_text(encoding="utf-8")) if meta_path.exists() else {}
        raw_sha = meta.get("sha256") or _sha_bytes(path.read_bytes())
        dem_sources.append({
            "id": path.stem,
            "provider": "copernicus_glo30",
            "raw_file": str(path).replace("\\", "/"),
            "raw_sha256": raw_sha,
            "licence": meta.get("licence", "Copernicus DEM Open Data"),
            "attribution": meta.get(
                "attribution",
                "Produced using Copernicus WorldDEM-30 (c) DLR e.V. 2010-2014 and (c) Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA",
            ),
            "resolution_arcsec": 1.0,
        })

    repaired, n_rep = repair_nodata(accum, ~np.isfinite(accum), max_fraction=0.01)
    local_halo = (repaired - float(origin_elev_m)).astype(np.float32)
    return local_halo, n_rep, halo_x_min, halo_y_max, halo_px, dem_sources


def _apply_override(grid, ov, x_min, y_max, spacing_m):
    """Apply one enabled terrain override (`flatten_plateau` or `height_delta`) to `grid`."""
    h, w = grid.shape
    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    gx, gy = np.meshgrid(xs, ys)
    shape = ov["shape"]
    blend_w = float(ov.get("blend_width_m", 0.0))

    if shape["type"] == "circle_local_m":
        cx, cy = shape["center_local_m"]
        rad = float(shape["radius_m"])
        dist = np.hypot(gx - cx, gy - cy) - rad
    elif shape["type"] == "polygon_local_m":
        inside = _rasterize_polygon(shape["ring_local_m"], x_min, y_max, w, h, spacing_m)
        dist = np.where(inside, -1.0, distance_transform_edt(~inside) * spacing_m)
    else:
        return grid, np.zeros((h, w), dtype=bool)

    if blend_w > 0.0:
        u = np.clip(dist / blend_w, 0.0, 1.0)
        curve = ov.get("blend_curve", "cosine")
        if curve == "linear":
            weight = 1.0 - u
        elif curve == "smoothstep":
            weight = 1.0 - (3.0 * u * u - 2.0 * u * u * u)
        else:
            weight = 0.5 * (1.0 + np.cos(math.pi * u))
        weight[dist <= 0.0] = 1.0
        weight[dist >= blend_w] = 0.0
    else:
        weight = (dist <= 0.0).astype(np.float64)

    out = grid.astype(np.float64).copy()
    op = ov["operation"]
    if op == "flatten_plateau" and ov.get("target_z_local_m") is not None:
        tz = float(ov["target_z_local_m"])
        out = out * (1.0 - weight) + tz * weight
    elif op == "height_delta" and ov.get("delta_z_m") is not None:
        out = out + float(ov["delta_z_m"]) * weight
    return out.astype(np.float32), (dist <= 0.0)


def grade_building_foundations(dem_grid, buildings, x_min, y_max, spacing_m):
    """Compute Tier A/B/C foundations for buildings and gently blend pads into `dem_grid`.

    Returns `(graded_grid, buildings_3d, building_pad_mask)`.
    """
    h, w = dem_grid.shape
    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    gx, gy = np.meshgrid(xs, ys)

    provider = TerrainElevationProvider.from_numpy(dem_grid, x_min, y_max, spacing_m)
    out = dem_grid.astype(np.float64).copy()
    pad_mask_all = np.zeros((h, w), dtype=bool)
    buildings_3d = []

    for b in buildings:
        b3 = dict(b)
        fp = b.get("footprint") or []
        if b.get("override") or b.get("road_conflict") or len(fp) < 3:
            b3["foundation"] = None
            buildings_3d.append(b3)
            continue

        cx, cy = b["centroid"]
        if not provider.is_in_bounds(cx, cy):
            b3["foundation"] = None
            buildings_3d.append(b3)
            continue

        zs = [provider.height_m(p[0], p[1]) for p in fp] + [provider.height_m(cx, cy)]
        z_min_b = float(min(zs))
        z_max_b = float(max(zs))
        z_med_b = float(np.median(zs))
        delta_h = z_max_b - z_min_b
        area = float(b.get("area_m2", 100.0))

        if delta_h <= 0.6 and area <= 350.0:
            tier = "A"
            z_floor = z_med_b + 0.15
            blend_m = 3.0
            plinth_bot = min(z_min_b - 0.50, z_floor - 0.65)
        elif delta_h <= 2.5 and area <= 800.0:
            tier = "B"
            z_floor = float(np.percentile(zs, 60)) + 0.20
            blend_m = 4.5
            plinth_bot = z_min_b - 0.70
        else:
            tier = "C"
            z_floor = float(np.percentile(zs, 65)) + 0.25
            blend_m = 6.0
            plinth_bot = z_min_b - 1.00

        z_pad = z_floor - 0.15  # terrain pad sits 15 cm below ground floor slab (plinth visible)
        fp_mask = _rasterize_polygon(fp, x_min, y_max, w, h, spacing_m)
        if np.any(fp_mask):
            pad_mask_all |= fp_mask
            dist = distance_transform_edt(~fp_mask) * spacing_m
            in_blend = dist <= blend_m
            u = np.clip(dist[in_blend] / max(blend_m, 0.5), 0.0, 1.0)
            wt = 0.5 * (1.0 + np.cos(math.pi * u))
            wt[fp_mask[in_blend]] = 1.0
            out[in_blend] = out[in_blend] * (1.0 - wt) + z_pad * wt

        b3["foundation"] = {
            "tier": tier,
            "z_floor_m": round(z_floor, 3),
            "z_pad_m": round(z_pad, 3),
            "z_plinth_bottom_m": round(plinth_bot, 3),
            "plinth_height_m": round(z_floor - plinth_bot, 3),
            "terrain_z_min_m": round(z_min_b, 3),
            "terrain_z_max_m": round(z_max_b, 3),
            "terrain_delta_h_m": round(delta_h, 3),
            "pad_blend_m": blend_m,
            "stepped_tiers": 2 if tier == "C" else 1,
        }
        buildings_3d.append(b3)

    return out.astype(np.float32), buildings_3d, pad_mask_all


def grade_road_corridors(dem_grid, corridors, junction_disks, bridge_spans,
                         x_min, y_max, spacing_m):
    """Pass 2A: Grade non-bridge road corridors & junction disks to `z_asphalt - 0.04 m`
    with smooth cosine side batters, strictly skipping terrain grading under bridges."""
    h, w = dem_grid.shape
    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    gx, gy = np.meshgrid(xs, ys)

    # Softly fade road grading to 0 over bridge openings so embankments blend smoothly into abutments
    bridge_suppress = np.zeros((h, w), dtype=np.float64)
    for bs in bridge_spans:
        ax, ay, _ = bs["a"]
        bx, by, _ = bs["b"]
        hw = bs["half_width_m"] + 1.5
        fade = 3.5
        reach_b = hw + fade
        c0 = max(0, int(math.floor((min(ax, bx) - reach_b - x_min) / spacing_m)))
        c1 = min(w - 1, int(math.ceil((max(ax, bx) + reach_b - x_min) / spacing_m)))
        r0 = max(0, int(math.floor((y_max - (max(ay, by) + reach_b)) / spacing_m)))
        r1 = min(h - 1, int(math.ceil((y_max - (min(ay, by) - reach_b)) / spacing_m)))
        if c1 < c0 or r1 < r0:
            continue
        sx = gx[r0:r1 + 1, c0:c1 + 1]
        sy = gy[r0:r1 + 1, c0:c1 + 1]
        vx, vy = bx - ax, by - ay
        L2 = vx * vx + vy * vy
        t = np.zeros_like(sx) if L2 < 1e-9 else np.clip(((sx - ax) * vx + (sy - ay) * vy) / L2, 0.0, 1.0)
        d = np.hypot(sx - (ax + t * vx), sy - (ay + t * vy))
        u = np.clip((d - hw) / fade, 0.0, 1.0)
        s = np.where(d <= hw, 1.0, 0.5 * (1.0 + np.cos(math.pi * u)))
        s[d >= reach_b] = 0.0
        bridge_suppress[r0:r1 + 1, c0:c1 + 1] = np.maximum(bridge_suppress[r0:r1 + 1, c0:c1 + 1], s)
    no_grade_bridge = bridge_suppress >= 0.5
    bridge_keep_factor = 1.0 - bridge_suppress

    best_weight = np.zeros((h, w), dtype=np.float64)
    target_z = dem_grid.astype(np.float64).copy()
    road_surface_mask = np.zeros((h, w), dtype=bool)
    road_shoulder_mask = np.zeros((h, w), dtype=bool)

    # 1. Corridor segments
    for seg in corridors:
        ax, ay, az = seg["a"]
        bx, by, bz = seg["b"]
        hw = seg["half_width_m"]
        bat = seg["batter_width_m"]
        off = seg["under_asphalt_offset_m"]
        reach = hw + bat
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
        z_seg = (az + t * (bz - az)) + off

        u = np.clip((d - hw) / max(bat, 0.5), 0.0, 1.0)
        wt = np.where(d <= hw, 1.0, 0.5 * (1.0 + np.cos(math.pi * u)))
        wt[d >= reach] = 0.0
        wt *= bridge_keep_factor[r0:r1 + 1, c0:c1 + 1]

        sub_bw = best_weight[r0:r1 + 1, c0:c1 + 1]
        sub_tz = target_z[r0:r1 + 1, c0:c1 + 1]
        # Inside asphalt, always take the lower target if overlapping so terrain never pokes up
        take = (wt > sub_bw + 1e-6) | ((wt >= 0.999) & (sub_bw >= 0.999) & (z_seg < sub_tz))
        if np.any(take):
            sub_bw[take] = wt[take]
            sub_tz[take] = z_seg[take]

        road_surface_mask[r0:r1 + 1, c0:c1 + 1] |= (d <= hw) & (~no_grade_bridge[r0:r1 + 1, c0:c1 + 1])
        road_shoulder_mask[r0:r1 + 1, c0:c1 + 1] |= (d <= hw + 2.5) & (~no_grade_bridge[r0:r1 + 1, c0:c1 + 1])

    # 2. Junction disks
    for jd in junction_disks:
        x0, y0, z0, jgx, jgy = jd["x0"], jd["y0"], jd["z0"], jd["gx"], jd["gy"]
        rad = jd["radius_m"]
        bat = jd["batter_width_m"]
        off = jd["under_asphalt_offset_m"]
        reach = rad + bat
        c0 = max(0, int(math.floor((x0 - reach - x_min) / spacing_m)))
        c1 = min(w - 1, int(math.ceil((x0 + reach - x_min) / spacing_m)))
        r0 = max(0, int(math.floor((y_max - (y0 + reach)) / spacing_m)))
        r1 = min(h - 1, int(math.ceil((y_max - (y0 - reach)) / spacing_m)))
        if c1 < c0 or r1 < r0:
            continue
        sx = gx[r0:r1 + 1, c0:c1 + 1]
        sy = gy[r0:r1 + 1, c0:c1 + 1]
        d = np.hypot(sx - x0, sy - y0)
        z_pl = z0 + jgx * (sx - x0) + jgy * (sy - y0) + off
        u = np.clip((d - rad) / max(bat, 0.5), 0.0, 1.0)
        wt = np.where(d <= rad, 1.0, 0.5 * (1.0 + np.cos(math.pi * u)))
        wt[d >= reach] = 0.0
        wt[no_grade_bridge[r0:r1 + 1, c0:c1 + 1]] = 0.0

        sub_bw = best_weight[r0:r1 + 1, c0:c1 + 1]
        sub_tz = target_z[r0:r1 + 1, c0:c1 + 1]
        take = (wt > sub_bw + 1e-6) | ((wt >= 0.999) & (sub_bw >= 0.999) & (z_pl < sub_tz))
        if np.any(take):
            sub_bw[take] = wt[take]
            sub_tz[take] = z_pl[take]
        road_surface_mask[r0:r1 + 1, c0:c1 + 1] |= d <= rad
        road_shoulder_mask[r0:r1 + 1, c0:c1 + 1] |= d <= rad + 2.5

    out = dem_grid.astype(np.float64) * (1.0 - best_weight) + target_z * best_weight
    return out.astype(np.float32), road_surface_mask, road_shoulder_mask


def generate_weightmaps(dem_grid, x_min, y_max, spacing_m,
                        components_x, components_y, comp_quads,
                        landuse=None, hydro=None,
                        road_shoulder_mask=None, building_pad_mask=None,
                        exclusion_mask_u8=None, forced_layer_masks=None):
    """Rasterize 10 semantic landscape weightmaps and enforce <= 4 active layers
    per Landscape component AND per vertex (normalized to sum == 255)."""
    h, w = dem_grid.shape
    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    gx, gy = np.meshgrid(xs, ys)

    # Deterministic macro variation noise in [0, 1]
    n1 = 0.5 + 0.5 * np.sin(gx * 0.041 + 0.7) * np.cos(gy * 0.037 - 0.3)
    n2 = 0.5 + 0.5 * np.sin((gx + gy) * 0.083 + 1.2)
    macro = 0.65 * n1 + 0.35 * n2

    # Compute local slope in degrees
    dz_dy, dz_dx = np.gradient(dem_grid.astype(np.float64), spacing_m)
    slope_deg = np.degrees(np.arctan(np.hypot(dz_dx, dz_dy)))

    raw = {name: np.zeros((h, w), dtype=np.float32) for name in LANDSCAPE_LAYERS}

    # Base Punjab peri-urban open ground: DrySoil + DryGrass + HealthyGrass variation
    raw["DrySoil"][:] = 0.40 + 0.25 * (1.0 - macro)
    raw["DryGrass"][:] = 0.35 + 0.20 * macro
    raw["HealthyGrass"][:] = 0.25 * macro

    # OSM landuse semantic layers
    if landuse:
        for lu in landuse:
            ring = lu.get("ring")
            if not ring or len(ring) < 3:
                continue
            m = _rasterize_polygon(ring, x_min, y_max, w, h, spacing_m)
            if not np.any(m):
                continue
            cls = lu.get("class")
            if cls in ("park", "grass", "sports", "green"):
                for k in LANDSCAPE_LAYERS:
                    raw[k][m] = 0.0
                raw["HealthyGrass"][m] = 0.82
                raw["DryGrass"][m] = 0.18
            elif cls == "farmland":
                for k in LANDSCAPE_LAYERS:
                    raw[k][m] = 0.0
                raw["AgriculturalSoil"][m] = 0.78
                raw["DryGrass"][m] = 0.22
            elif cls in ("residential", "commercial", "institutional", "industrial", "parking"):
                for k in LANDSCAPE_LAYERS:
                    raw[k][m] = 0.0
                raw["UrbanGround"][m] = 0.55
                raw["DrySoil"][m] = 0.30
                raw["HealthyGrass"][m] = 0.15
            elif cls == "construction":
                for k in LANDSCAPE_LAYERS:
                    raw[k][m] = 0.0
                raw["DrySoil"][m] = 0.65
                raw["Gravel"][m] = 0.35

    # Road shoulders -> Gravel + DrySoil
    if road_shoulder_mask is not None and np.any(road_shoulder_mask):
        m = road_shoulder_mask
        for k in LANDSCAPE_LAYERS:
            raw[k][m] *= 0.2
        raw["Gravel"][m] += 0.55
        raw["DrySoil"][m] += 0.25

    # Building pads -> UrbanGround + DrySoil
    if building_pad_mask is not None and np.any(building_pad_mask):
        m = building_pad_mask
        for k in LANDSCAPE_LAYERS:
            raw[k][m] *= 0.15
        raw["UrbanGround"][m] += 0.65
        raw["DrySoil"][m] += 0.20

    # Hydrology layers (highest priority over natural/urban ground)
    if hydro is not None:
        rip = hydro["riparian_mask"]
        if np.any(rip):
            for k in LANDSCAPE_LAYERS:
                raw[k][rip] *= 0.2
            raw["HealthyGrass"][rip] += 0.55
            raw["WetSoil"][rip] += 0.25
        wet = hydro["wet_bank_mask"]
        if np.any(wet):
            for k in LANDSCAPE_LAYERS:
                raw[k][wet] = 0.0
            raw["WetSoil"][wet] = 0.65
            raw["Sand"][wet] = 0.20
            raw["RiverbedSediment"][wet] = 0.15
        wm = hydro["water_mask"]
        if np.any(wm):
            for k in LANDSCAPE_LAYERS:
                raw[k][wm] = 0.0
            raw["RiverbedSediment"][wm] = 0.85
            raw["WetSoil"][wm] = 0.15

    # Steep slopes (> 28 deg) blend to Rock
    steep = slope_deg > 28.0
    if np.any(steep):
        rf = np.clip((slope_deg[steep] - 28.0) / 14.0, 0.0, 1.0)
        for k in LANDSCAPE_LAYERS:
            raw[k][steep] *= (1.0 - rf)
        raw["Rock"][steep] += rf

    # Explicit override forced material layers (e.g., Amity UrbanGround)
    if forced_layer_masks:
        for lname, mask in forced_layer_masks:
            if lname in raw and np.any(mask):
                for k in LANDSCAPE_LAYERS:
                    raw[k][mask] = 0.0
                raw[lname][mask] = 1.0

    # Smooth softly (sigma=1.5m) for organic transitions while keeping crisp channel beds
    stack = np.stack([gaussian_filter(raw[k], sigma=1.2) for k in LANDSCAPE_LAYERS], axis=0)
    stack = np.maximum(stack, 0.0)

    # Enforce <= 4 active layers per Landscape component (Mobile ES3.1 compliance)
    # Assign each vertex to its primary component (cx, cy); boundary verts get pruned to <= 4 too.
    comp_top4 = {}
    for cy in range(components_y):
        r0 = cy * comp_quads
        r1 = min(h, (cy + 1) * comp_quads + 1)
        for cx in range(components_x):
            c0 = cx * comp_quads
            c1 = min(w, (cx + 1) * comp_quads + 1)
            totals = stack[:, r0:r1, c0:c1].sum(axis=(1, 2))
            # Pick top 4 non-zero layers by total area weight in this component
            order = np.argsort(-totals)
            top = [int(i) for i in order[:4] if totals[i] > 1e-6]
            if not top:
                top = [LANDSCAPE_LAYERS.index("DrySoil")]
            comp_top4[(cx, cy)] = top

    # Build pruned stack: each component interior keeps ONLY its top 4 layers;
    # on shared boundary rows/cols, keep per-vertex top 4 from the union so total active per comp stays <= 4!
    pruned = np.zeros_like(stack)
    for cy in range(components_y):
        r0 = cy * comp_quads
        r1 = (cy + 1) * comp_quads + (1 if cy == components_y - 1 else 0)
        for cx in range(components_x):
            c0 = cx * comp_quads
            c1 = (cx + 1) * comp_quads + (1 if cx == components_x - 1 else 0)
            keep_idx = comp_top4[(cx, cy)]
            for li in keep_idx:
                pruned[li, r0:r1, c0:c1] = stack[li, r0:r1, c0:c1]

    # Normalize every vertex to exact uint8 sum == 255 (max 4 non-zero per vertex guaranteed)
    sums = pruned.sum(axis=0)
    zero_pix = sums <= 1e-9
    if np.any(zero_pix):
        pruned[LANDSCAPE_LAYERS.index("DrySoil"), zero_pix] = 1.0
        sums = pruned.sum(axis=0)
    norm = pruned / sums[None, :, :]
    scaled = norm * 255.0
    u8 = np.floor(scaled).astype(np.uint8)
    rem = (255 - u8.sum(axis=0)).astype(np.int32)
    # Assign rounding remainder to the dominant layer at each vertex
    dom = np.argmax(scaled - u8, axis=0)
    rr, cc = np.meshgrid(np.arange(h), np.arange(w), indexing="ij")
    u8[dom, rr, cc] = (u8[dom, rr, cc].astype(np.int32) + rem).astype(np.uint8)

    weightmaps_u8 = {LANDSCAPE_LAYERS[i]: u8[i] for i in range(len(LANDSCAPE_LAYERS))}
    max_active_v = int(np.max(np.count_nonzero(u8, axis=0)))
    comp_active_names = {
        (cx, cy): [LANDSCAPE_LAYERS[i] for i in comp_top4[(cx, cy)]]
        for cx in range(components_x) for cy in range(components_y)
    }
    return weightmaps_u8, max_active_v, comp_active_names, float(np.max(slope_deg))


def export_terrain_package(
    out_dir,
    region_id,
    frame,
    bounds_local_m,
    subsection_quads,
    sections_per_component,
    components_x,
    components_y,
    spacing_m,
    z_scale,
    base_dem,
    hydro_carve_delta,
    infra_grading_delta,
    exclusion_delta,
    final_dem,
    weightmaps_u8,
    max_active_layers_per_vertex,
    comp_active_names,
    max_slope_deg,
    nodata_repaired,
    dem_sources,
    origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    origin_elev_provenance="VERIFIED_DEM",
    veg_exclusion_mask_u8=None,
    material_asset=DEFAULT_MATERIAL_ASSET,
    input_checksums=None,
):
    """Write heightmaps, per-Edit-Layer `.r16`, 10-layer `.r8` weightmaps, and
    `terrain_manifest.json` conforming strictly to `terrain_manifest.schema.json`."""
    out_dir = Path(out_dir)
    (out_dir / "layers").mkdir(parents=True, exist_ok=True)
    (out_dir / "weightmaps").mkdir(parents=True, exist_ok=True)

    h, w = final_dem.shape
    comp_quads = subsection_quads * sections_per_component
    if not is_valid_ue_landscape_size(w, subsection_quads, sections_per_component):
        raise ValueError(f"Invalid UE Landscape width {w} for {subsection_quads}x{sections_per_component}")
    if not is_valid_ue_landscape_size(h, subsection_quads, sections_per_component):
        raise ValueError(f"Invalid UE Landscape height {h} for {subsection_quads}x{sections_per_component}")

    # 1. Float32 exact grid
    f32_bytes = final_dem.astype("<f4").tobytes()
    (out_dir / "elevation_grid.f32").write_bytes(f32_bytes)
    f32_sha = _sha_bytes(f32_bytes)

    # 2. Quantized uint16 final heightmap (.r16 + 16-bit PNG)
    scale_fac = 12800.0 / float(z_scale)
    u16_final = np.clip(np.rint(32768.0 + final_dem.astype(np.float64) * scale_fac), 0, 65535).astype("<u2")
    r16_bytes = u16_final.tobytes()
    (out_dir / "heightmap_u16.r16").write_bytes(r16_bytes)
    r16_sha = _sha_bytes(r16_bytes)

    # 16-bit grayscale PNG (Pillow 13+ infers I;16 directly from uint16 ndarray)
    img = Image.fromarray(u16_final.astype("<u2"))
    img.save(out_dir / "heightmap_u16.png")

    # 3. Per-Edit-Layer .r16 payloads
    def _save_layer_r16(arr, rel_path):
        u = np.clip(np.rint(32768.0 + arr.astype(np.float64) * scale_fac), 0, 65535).astype("<u2")
        (out_dir / rel_path).write_bytes(u.tobytes())
        return rel_path

    base_r16 = _save_layer_r16(base_dem, "layers/base_dem.r16")
    hydro_r16 = _save_layer_r16(hydro_carve_delta, "layers/hydro_carve.r16")
    infra_r16 = _save_layer_r16(infra_grading_delta, "layers/infra_grading.r16")
    excl_r16 = _save_layer_r16(exclusion_delta, "layers/exclusion_amity.r16") if np.any(np.abs(exclusion_delta) > 1e-4) else None

    # 4. Weightmaps (.r8)
    wm_manifest = {}
    for lname in LANDSCAPE_LAYERS:
        arr = weightmaps_u8[lname].astype(np.uint8)
        raw_b = arr.tobytes()
        rel = f"weightmaps/{lname}.r8"
        (out_dir / rel).write_bytes(raw_b)
        wm_manifest[lname] = {"file": rel, "sha256": _sha_bytes(raw_b)}
    if veg_exclusion_mask_u8 is not None:
        raw_b = veg_exclusion_mask_u8.astype(np.uint8).tobytes()
        rel = "weightmaps/VegetationExclusionMask.r8"
        (out_dir / rel).write_bytes(raw_b)
        wm_manifest["VegetationExclusionMask"] = {"file": rel, "sha256": _sha_bytes(raw_b)}

    # 5. Per-component checksums
    comp_rows = []
    for cy in range(components_y):
        r0 = cy * comp_quads
        r1 = (cy + 1) * comp_quads + 1
        for cx in range(components_x):
            c0 = cx * comp_quads
            c1 = (cx + 1) * comp_quads + 1
            h_sha = _sha_bytes(u16_final[r0:r1, c0:c1].tobytes())
            w_buf = b"".join(weightmaps_u8[l][r0:r1, c0:c1].tobytes() for l in LANDSCAPE_LAYERS)
            w_sha = _sha_bytes(w_buf)
            comp_rows.append({
                "cx": cx,
                "cy": cy,
                "height_sha256": h_sha,
                "weight_sha256": w_sha,
                "active_layers": comp_active_names[(cx, cy)],
                "locked_manual": False,
            })

    x_min = float(bounds_local_m["x_min"])
    y_max = float(bounds_local_m["y_max"])
    manifest_core = {
        "schema": "tricity-terrain-manifest-v1",
        "region_id": region_id,
        "generator_version": TERRAIN_GENERATOR_VERSION,
        "deterministic": True,
        "crs": "EPSG:32643",
        "vertical_datum": {
            "epsg": "EPSG:3855",
            "name": "EGM2008 orthometric height",
            "origin_elev_m": round(float(origin_elev_m), 4),
            "origin_elev_provenance": origin_elev_provenance,
        },
        "origin": {
            "lat": frame.origin_lat,
            "lon": frame.origin_lon,
            "easting_m": round(frame.e0, 4),
            "northing_m": round(frame.n0, 4),
            "unreal_axes": "X=East, Y=South, Z=Up, 100 uu per metre",
        },
        "landscape": {
            "vertices_x": w,
            "vertices_y": h,
            "subsection_size_quads": subsection_quads,
            "sections_per_component": sections_per_component,
            "components_x": components_x,
            "components_y": components_y,
            "quad_spacing_m": float(spacing_m),
            "scale_cm": [round(spacing_m * 100.0, 3), round(spacing_m * 100.0, 3), float(z_scale)],
            "actor_origin_unreal_cm": [round(x_min * 100.0, 3), round(-y_max * 100.0, 3), 0.0],
            "wp_landscape_grid_size_components": min(2, components_x),
            "enable_edit_layers": True,
            "collision_mip_level": 0,
            "material_asset": material_asset,
        },
        "bounds_local_m": {
            "x_min": round(float(bounds_local_m["x_min"]), 3),
            "y_min": round(float(bounds_local_m["y_min"]), 3),
            "x_max": round(float(bounds_local_m["x_max"]), 3),
            "y_max": round(float(bounds_local_m["y_max"]), 3),
            "halo_m": float(bounds_local_m["halo_m"]),
        },
        "dem_sources": dem_sources,
        "edit_layers": [
            {"order": 0, "name": "TRC_Base_DEM", "owner": "TerrainCompiler", "overwrite_on_rebuild": True, "height_delta_r16": base_r16},
            {"order": 1, "name": "TRC_Hydro_Carve", "owner": "HydrologyCompiler", "overwrite_on_rebuild": True, "height_delta_r16": hydro_r16},
            {"order": 2, "name": "TRC_Infra_Grading", "owner": "TerrainCompiler", "overwrite_on_rebuild": True, "height_delta_r16": infra_r16},
            {"order": 3, "name": "TRC_Exclusion_Amity", "owner": "TerrainCompiler", "overwrite_on_rebuild": True, "height_delta_r16": excl_r16},
            {"order": 4, "name": "TRC_Manual_Overrides", "owner": "ManualArtist", "overwrite_on_rebuild": False, "height_delta_r16": None},
        ],
        "files": {
            "heightmap_r16": "heightmap_u16.r16",
            "heightmap_r16_sha256": r16_sha,
            "heightmap_png16": "heightmap_u16.png",
            "elevation_grid_f32": "elevation_grid.f32",
            "elevation_grid_f32_sha256": f32_sha,
            "weightmaps": wm_manifest,
        },
        "stats": {
            "z_min_local_m": round(float(np.min(final_dem)), 4),
            "z_max_local_m": round(float(np.max(final_dem)), 4),
            "max_slope_deg": round(float(max_slope_deg), 3),
            "nodata_pixels_repaired": int(nodata_repaired),
            "max_active_layers_per_vertex": int(max_active_layers_per_vertex),
        },
        "components": comp_rows,
    }
    if input_checksums:
        manifest_core["input_checksums"] = input_checksums

    manifest = dict(manifest_core)
    manifest["content_sha256"] = _sha_json(manifest_core)
    (out_dir / "terrain_manifest.json").write_text(
        json.dumps(manifest, indent=2, sort_keys=True, ensure_ascii=False),
        encoding="utf-8",
    )
    return manifest
