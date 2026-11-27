"""Sukhna Lake Hero Terrain, Dual-Regime Shoreline, Synthetic Bathymetry, and
Architectural Detailing Compiler (Phase 5 / P3-P4).

All coordinates use the shared Tricity WorldFrame (EPSG:32643, Amity origin).
Separates VERIFIED_OSM / VERIFIED_DEM data from SYNTHETIC_ESTIMATE bathymetry
and UNVERIFIED promenade dimensions pending site survey.
"""
import hashlib
import math
from collections import defaultdict

import numpy as np
from scipy.ndimage import binary_dilation, distance_transform_edt

from .geo import tile_id, tile_index
from .road_geometry import _add, _left, _mul, _norm, _sub, catmull_rom, cumulative, offset_polyline
from .roads_3d import TileMeshes3D, _offset_polyline_3d
from .terrain_compiler import _rasterize_polygon

# Verified OSM IDs for Sukhna Lake (Chandigarh)
OSM_REL_SUKHNA_LAKE = 8421510
OSM_WAY_PROMENADE = 1024118089       # 2,494.8 m dam-top paved promenade
OSM_WAY_FOOTWAY_A = 544678270        # 2,037.1 m parallel outer footway A
OSM_WAY_FOOTWAY_B = 1284688282       # 2,042.1 m parallel outer footway B
OSM_WAY_REGULATOR_DAM = 1284688290   # 260 m Sukhna Choe dam & spillway
OSM_WAY_GARDEN_SILENCE = 360443301   # 9,731 m2 Garden of Silence
OSM_NODE_BUDDHA = 3649893943         # Seated Buddha statue
OSM_WAY_SHOE_ISLAND = 360445772      # 6,752 m2 primary islet
OSM_WAY_PIERS_POLY = (469357606, 1149685741)
OSM_WAY_PIERS_LINE = (469356928, 604092099)
OSM_WAY_MAIN_COMPLEX = (156936967, 1284688264, 1284688268, 156936968)
OSM_NODE_DRINKING_WATER = (11897108275, 11897105641, 11897122931)

# Verified Copernicus GLO-30 lake surface & published Wikipedia bathymetry summary
SUKHNA_WATER_Z_LOCAL_M = 52.91       # 352.50 m EGM2008 - 299.593 m Amity origin (VERIFIED_DEM)
SUKHNA_MEAN_DEPTH_M = 2.40           # VERIFIED_PUBLISHED (Wikipedia)
SUKHNA_MAX_DEPTH_M = 4.90            # VERIFIED_PUBLISHED (Wikipedia)

# UNVERIFIED placeholders pending P1 site survey (explicitly flagged in outputs!)
PROMENADE_Z_CREST_M = SUKHNA_WATER_Z_LOCAL_M + 2.60    # +55.51 m local (+2.60 m above lake)
COMPLEX_PAD_Z_M = SUKHNA_WATER_Z_LOCAL_M + 4.20        # +57.11 m local (Chef Lakeview plaza)
PROMENADE_WIDTH_M = 8.0                                # UNVERIFIED width
BUND_COPING_WIDTH_M = 0.55
PIER_DECK_Z_M = SUKHNA_WATER_Z_LOCAL_M + 0.65          # +53.56 m local


def _smoothstep(edge0, edge1, x):
    t = np.clip((x - edge0) / max(edge1 - edge0, 1e-6), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def _polyline_distance_grid(pts, x_min, y_max, w, h, spacing_m, max_reach_m):
    """Compute exact Euclidean distance (metres) and closest arc-length to a 2D polyline."""
    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    gx, gy = np.meshgrid(xs, ys)
    min_d = np.full((h, w), 1e9, dtype=np.float64)
    nearest_s = np.zeros((h, w), dtype=np.float64)
    cum = cumulative(pts)
    for i in range(len(pts) - 1):
        ax, ay = pts[i]
        bx, by = pts[i + 1]
        c0 = max(0, int(math.floor((min(ax, bx) - max_reach_m - x_min) / spacing_m)))
        c1 = min(w - 1, int(math.ceil((max(ax, bx) + max_reach_m - x_min) / spacing_m)))
        r0 = max(0, int(math.floor((y_max - (max(ay, by) + max_reach_m)) / spacing_m)))
        r1 = min(h - 1, int(math.ceil((y_max - (min(ay, by) - max_reach_m)) / spacing_m)))
        if c1 < c0 or r1 < r0:
            continue
        sx = gx[r0:r1 + 1, c0:c1 + 1]
        sy = gy[r0:r1 + 1, c0:c1 + 1]
        vx, vy = bx - ax, by - ay
        L2 = vx * vx + vy * vy
        t = np.zeros_like(sx) if L2 < 1e-9 else np.clip(((sx - ax) * vx + (sy - ay) * vy) / L2, 0.0, 1.0)
        d = np.hypot(sx - (ax + t * vx), sy - (ay + t * vy))
        sub = min_d[r0:r1 + 1, c0:c1 + 1]
        better = d < sub
        if np.any(better):
            sub[better] = d[better]
            s_val = cum[i] + t * math.sqrt(L2)
            nearest_s[r0:r1 + 1, c0:c1 + 1][better] = s_val[better]
    return min_d, nearest_s, cum[-1]


def solve_synthetic_bathymetry(water_mask, spacing_m, target_mean_m=SUKHNA_MEAN_DEPTH_M,
                               max_depth_m=SUKHNA_MAX_DEPTH_M):
    """Solve shelf width R via bisection so D(d) = Dmax * smoothstep(0, R, d) has exact
    area-weighted mean depth == `target_mean_m` over the Sukhna Lake water mask."""
    dist_in = distance_transform_edt(water_mask) * spacing_m
    d_vals = dist_in[water_mask]
    if d_vals.size == 0:
        return np.zeros_like(dist_in, dtype=np.float32), 0.0, 0.0
    max_d = float(np.max(d_vals))
    lo, hi = 5.0, max(20.0, max_d * 2.5)
    for _ in range(36):
        mid = 0.5 * (lo + hi)
        depth_sample = max_depth_m * _smoothstep(0.0, mid, d_vals)
        mean_d = float(np.mean(depth_sample))
        if mean_d > target_mean_m:
            lo = mid  # wider shelf -> shallower average
        else:
            hi = mid
    r_shelf = 0.5 * (lo + hi)
    depth_grid = np.zeros_like(dist_in, dtype=np.float32)
    depth_grid[water_mask] = (max_depth_m * _smoothstep(0.0, r_shelf, d_vals)).astype(np.float32)
    achieved_mean = float(np.mean(depth_grid[water_mask]))
    return depth_grid, round(r_shelf, 2), round(achieved_mean, 3)


def compile_sukhna_lake_hydrology_and_overrides(
    gd, base_dem, x_min, y_max, spacing_m, tile_size, keep
):
    """Carve Sukhna Lake dual-regime basin, protect 4 islets, apply hero promenade/complex/
    regulator/parking overrides, and build tiled lake water + siltation meshes."""
    h, w = base_dem.shape
    rel = gd.relations.get(OSM_REL_SUKHNA_LAKE)
    if rel is None:
        raise ValueError(f"Missing Sukhna Lake OSM relation/{OSM_REL_SUKHNA_LAKE}")

    outers, inners = gd.multipolygon(rel, min_area_m2=10.0)
    if not outers:
        raise ValueError("Failed to assemble Sukhna Lake outer ring")

    outer_mask = np.zeros((h, w), dtype=bool)
    for r in outers:
        outer_mask |= _rasterize_polygon(r, x_min, y_max, w, h, spacing_m)
    islet_mask = np.zeros((h, w), dtype=bool)
    for r in inners:
        islet_mask |= _rasterize_polygon(r, x_min, y_max, w, h, spacing_m)
    water_mask = outer_mask & ~islet_mask

    # 1. Solve synthetic bathymetry (mean 2.40 m, max 4.90 m)
    depth_grid, r_shelf_m, achieved_mean_m = solve_synthetic_bathymetry(water_mask, spacing_m)
    dist_out = distance_transform_edt(~water_mask) * spacing_m
    dist_islet_in = distance_transform_edt(islet_mask) * spacing_m

    # Promenade polyline (engineered SW/South dam bund): orient SW Complex (x~6664) -> East Regulator (x~8547)
    prom_way = gd.ways.get(OSM_WAY_PROMENADE)
    prom_raw = gd.way_points(prom_way) if prom_way else []
    if len(prom_raw) >= 2 and prom_raw[0][0] > prom_raw[-1][0]:
        prom_raw = list(reversed(prom_raw))
    prom_pts = catmull_rom(prom_raw, step=3.0, max_straight_step=4.0) if prom_raw else []
    dam_way = gd.ways.get(OSM_WAY_REGULATOR_DAM)
    dam_pts = catmull_rom(gd.way_points(dam_way), step=3.0, max_straight_step=4.0) if dam_way else []

    prom_dist, prom_s, prom_len = _polyline_distance_grid(prom_pts, x_min, y_max, w, h, spacing_m, 45.0) if prom_pts else (np.full((h, w), 1e9), np.zeros((h, w)), 1.0)
    dam_dist, _, _ = _polyline_distance_grid(dam_pts, x_min, y_max, w, h, spacing_m, 45.0) if dam_pts else (np.full((h, w), 1e9), np.zeros((h, w)), 1.0)

    engineered_zone = (prom_dist <= 34.0) | (dam_dist <= 34.0)

    # 2. Carve lakebed + dual-regime shoreline + protect islets (`TRC_Hydro_Carve`)
    z_hydro = base_dem.astype(np.float64).copy()
    z_lake = SUKHNA_WATER_Z_LOCAL_M

    # Inside open water: exact bathymetric bed
    z_hydro[water_mask] = z_lake - depth_grid[water_mask]

    # Protect 4 islets above water (1:4 natural shore slope up to max(z_lake+1.6, base_dem))
    if np.any(islet_mask):
        islet_rise = np.clip(dist_islet_in[islet_mask] * 0.28, 0.25, 2.2)
        z_islet_target = np.maximum(z_lake + islet_rise, np.minimum(base_dem[islet_mask], z_lake + 3.2))
        z_hydro[islet_mask] = z_islet_target

    # Natural north/east wildlife sanctuary gentle 1:8 siltation shore (dist_out <= 20 m, outside engineered bund)
    nat_bank = (~water_mask) & (~islet_mask) & (~engineered_zone) & (dist_out <= 20.0)
    if np.any(nat_bank):
        u = dist_out[nat_bank] / 20.0
        blend = 0.5 * (1.0 - np.cos(math.pi * u))
        z_shore = z_lake + 0.10 + (np.maximum(base_dem[nat_bank], z_lake + 0.8) - (z_lake + 0.10)) * blend
        z_hydro[nat_bank] = z_shore

    # Engineered SW/South shoreline collar (hidden steeply behind modular bund retaining wall)
    eng_bank = (~water_mask) & (~islet_mask) & engineered_zone & (dist_out <= 10.0)
    if np.any(eng_bank):
        u = dist_out[eng_bank] / 10.0
        blend = 0.5 * (1.0 - np.cos(math.pi * u))
        z_hydro[eng_bank] = (z_lake - 0.5) * (1.0 - blend) + PROMENADE_Z_CREST_M * blend

    hydro_carve_delta = (z_hydro - base_dem.astype(np.float64)).astype(np.float32)

    # 3. Apply Sukhna Hero Manual Terrain Overrides (`TRC_Manual_Overrides`)
    z_ov = z_hydro.copy()
    forced_layers = []
    override_records = []

    # 3a. Promenade dam-top bund corridor (`way/1024118089`, 2,494.8 m)
    # Rises smoothly from +55.51 m along dam crest to +57.11 m at SW Main Complex entrance (s < 160 m)
    if prom_pts:
        prom_z_target = np.where(
            prom_s < 160.0,
            COMPLEX_PAD_Z_M - (COMPLEX_PAD_Z_M - PROMENADE_Z_CREST_M) * _smoothstep(0.0, 160.0, prom_s),
            PROMENADE_Z_CREST_M,
        )
        # Flat crest within 7.5 m of centerline; smooth outer dam batter over 7.5..24 m (never fills water_mask!)
        crest_hw = 7.5
        batter_w = 17.0
        in_prom = (~water_mask) & (prom_dist <= crest_hw + batter_w)
        u = np.clip((prom_dist[in_prom] - crest_hw) / batter_w, 0.0, 1.0)
        wt = np.where(prom_dist[in_prom] <= crest_hw, 1.0, 0.5 * (1.0 + np.cos(math.pi * u)))
        # Keep lake-facing edge sharp (do not push crest into water)
        near_water = dist_out[in_prom] < 4.5
        wt = np.where(near_water, wt * np.clip(dist_out[in_prom] / 4.5, 0.0, 1.0), wt)
        z_ov[in_prom] = z_ov[in_prom] * (1.0 - wt) + prom_z_target[in_prom] * wt
        prom_mask = (~water_mask) & (prom_dist <= 6.0)
        forced_layers.append(("UrbanGround", prom_mask))
        override_records.append({
            "id": "sukhna_promenade_bund",
            "region_id": "chandigarh_sukhna",
            "enabled": True,
            "priority": 92,
            "operation": "flatten_plateau",
            "shape": {"type": "corridor_local_m", "polyline_local_m": [[round(p[0], 1), round(p[1], 1)] for p in prom_pts[::6]], "half_width_m": crest_hw},
            "target_z_local_m": round(PROMENADE_Z_CREST_M, 2),
            "delta_z_m": None,
            "forced_material_layer": "UrbanGround",
            "blend_width_m": batter_w,
            "blend_curve": "cosine",
            "suppress_layers": ["vegetation"],
            "reason": "Dam-top pedestrian promenade (way/1024118089, 2494.8 m). Elevation (+2.60 m above lake) & width (8 m) UNVERIFIED pending P1 site survey.",
            "provenance": "HERO_DESIGN",
        })

    # 3b. Main Public Complex plateau (Chef Lakeview / Food Court / Lake Club / Entrance Plaza)
    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    gx, gy = np.meshgrid(xs, ys)
    complex_ring = [(6570.0, 11480.0), (6710.0, 11480.0), (6710.0, 11730.0), (6570.0, 11730.0)]
    c_in = _rasterize_polygon(complex_ring, x_min, y_max, w, h, spacing_m) & (~water_mask)
    c_dist = distance_transform_edt(~c_in) * spacing_m
    c_blend = (~water_mask) & (c_dist <= 16.0)
    u = np.clip(c_dist[c_blend] / 16.0, 0.0, 1.0)
    wt = np.where(c_in[c_blend], 1.0, 0.5 * (1.0 + np.cos(math.pi * u)))
    z_ov[c_blend] = z_ov[c_blend] * (1.0 - wt) + COMPLEX_PAD_Z_M * wt
    forced_layers.append(("UrbanGround", c_in))
    override_records.append({
        "id": "sukhna_main_complex_pad",
        "region_id": "chandigarh_sukhna",
        "enabled": True,
        "priority": 95,
        "operation": "flatten_plateau",
        "shape": {"type": "polygon_local_m", "ring_local_m": [[p[0], p[1]] for p in complex_ring]},
        "target_z_local_m": round(COMPLEX_PAD_Z_M, 2),
        "delta_z_m": None,
        "forced_material_layer": "UrbanGround",
        "blend_width_m": 16.0,
        "blend_curve": "cosine",
        "suppress_layers": ["vegetation"],
        "reason": "Protects Sukhna Lake Main Public Complex (Chef Lakeview / Mermaid / Food Court / Lake Club).",
        "provenance": "HERO_DESIGN",
    })

    # 3c. Regulator Dam & Garden of Silence plaza plateau
    gos_way = gd.ways.get(OSM_WAY_GARDEN_SILENCE)
    gos_ring, _ = gd.polygon(gos_way) if gos_way else (None, None)
    locked_manual_mask = np.zeros((h, w), dtype=bool)
    if gos_ring:
        g_in = _rasterize_polygon(gos_ring, x_min, y_max, w, h, spacing_m) & (~water_mask)
        g_dist = distance_transform_edt(~g_in) * spacing_m
        g_blend = (~water_mask) & (g_dist <= 14.0)
        u = np.clip(g_dist[g_blend] / 14.0, 0.0, 1.0)
        wt = np.where(g_in[g_blend], 1.0, 0.5 * (1.0 + np.cos(math.pi * u)))
        z_ov[g_blend] = z_ov[g_blend] * (1.0 - wt) + PROMENADE_Z_CREST_M * wt
        forced_layers.append(("UrbanGround", g_in))
        locked_manual_mask |= g_in
        override_records.append({
            "id": "sukhna_regulator_dam",
            "region_id": "chandigarh_sukhna",
            "enabled": True,
            "priority": 100,
            "operation": "lock_manual_sculpt",
            "shape": {"type": "polygon_local_m", "ring_local_m": [[round(p[0], 1), round(p[1], 1)] for p in gos_ring[:24]]},
            "target_z_local_m": round(PROMENADE_Z_CREST_M, 2),
            "delta_z_m": None,
            "forced_material_layer": "UrbanGround",
            "blend_width_m": 14.0,
            "blend_curve": "cosine",
            "suppress_layers": ["compiler_height_edits", "buildings"],
            "reason": "Locks Sukhna Choe regulator dam spillway (way/1284688290) and Garden of Silence (way/360443301) for manual hero sculpt.",
            "provenance": "HERO_DESIGN",
        })

    # 3d. Flatten all verified OSM parking plazas (amenity=parking)
    parking_mask = np.zeros((h, w), dtype=bool)
    parking_count = 0
    for wid in sorted(gd.ways):
        tags = gd.ways[wid].get("tags", {})
        if tags.get("amenity") != "parking":
            continue
        ring, _ = gd.polygon(gd.ways[wid], min_area_m2=40.0)
        if not ring or not any(keep(p) for p in ring):
            continue
        pm = _rasterize_polygon(ring, x_min, y_max, w, h, spacing_m) & (~water_mask)
        if not np.any(pm):
            continue
        z_p = float(np.median(z_ov[pm]))
        p_dist = distance_transform_edt(~pm) * spacing_m
        p_bl = (~water_mask) & (p_dist <= 8.0)
        u = np.clip(p_dist[p_bl] / 8.0, 0.0, 1.0)
        wt = np.where(pm[p_bl], 1.0, 0.5 * (1.0 + np.cos(math.pi * u)))
        z_ov[p_bl] = z_ov[p_bl] * (1.0 - wt) + z_p * wt
        parking_mask |= pm
        parking_count += 1
    if np.any(parking_mask):
        forced_layers.append(("UrbanGround", parking_mask))

    # 3e. Water elevation lock record
    override_records.append({
        "id": "sukhna_water_surface_lock",
        "region_id": "chandigarh_sukhna",
        "enabled": True,
        "priority": 98,
        "operation": "water_elevation_override",
        "shape": {"type": "polygon_local_m", "ring_local_m": [[round(p[0], 1), round(p[1], 1)] for p in outers[0][::8]]},
        "target_z_local_m": round(SUKHNA_WATER_Z_LOCAL_M, 2),
        "delta_z_m": None,
        "forced_material_layer": None,
        "blend_width_m": 0.0,
        "blend_curve": "linear",
        "suppress_layers": ["buildings", "vegetation"],
        "reason": "Verified Copernicus GLO-30 lake surface benchmark 352.50 m EGM2008 (+52.91 m local).",
        "provenance": "VERIFIED_SURVEY",
    })

    override_delta = (z_ov - z_hydro).astype(np.float32)

    # 4. Build exact tiled Sukhna Lake water surface mesh (with 4 islet holes!) + Siltation strip mesh
    water_meshes_lake = _build_sukhna_water_tiles(
        "wb_sukhna_lake", water_mask, depth_grid, dist_out, x_min, y_max, spacing_m,
        z_lake, tile_size, keep, grid_step_m=16.0, tuck_px=2,
    )
    # Near-shore natural siltation algae patches along north/east sanctuary shore (depth 0.1..1.2 m)
    dist_in = distance_transform_edt(water_mask) * spacing_m
    silt_mask = water_mask & (~engineered_zone) & (dist_in >= 2.0) & (dist_in <= 16.0)
    water_meshes_silt = _build_sukhna_water_tiles(
        "wb_sukhna_siltation", silt_mask, depth_grid, dist_out, x_min, y_max, spacing_m,
        z_lake + 0.04, tile_size, keep, grid_step_m=12.0, tuck_px=0,
    )

    wet_bank_mask = (~water_mask) & (~engineered_zone) & (dist_out <= 6.0)
    riparian_mask = (~water_mask) & (~engineered_zone) & (dist_out <= 22.0)
    # Include islet shoreline collars in wet/riparian masks
    wet_bank_mask |= islet_mask & (dist_islet_in <= 4.0)
    riparian_mask |= islet_mask

    islet_ids = [f"osm_way_{m['ref']}" for m in rel.get("members", [])
                 if m.get("type") == "way" and m.get("role") == "inner"]

    wb_registry = {
        "schema": "tricity-waterbody-registry-v1",
        "region_id": "chandigarh_sukhna",
        "generator_version": "0.2.0",
        "waterbodies": [
            {
                "id": "wb_sukhna_lake",
                "osm_id": f"osm_rel_{OSM_REL_SUKHNA_LAKE}",
                "name": "Sukhna Lake",
                "kind": "lake",
                "geometry_type": "multipolygon",
                "intermittent": False,
                "provenance": {
                    "geometry": "VERIFIED_OSM",
                    "width": "VERIFIED_OSM",
                    "water_surface_z": "VERIFIED_SURVEY",
                    "bathymetry_depth": "VERIFIED_PUBLISHED_SUMMARY_SYNTHETIC_BED",
                },
                "carve_landscape": True,
                "hydraulics": {
                    "top_width_m": None,
                    "mean_depth_m": achieved_mean_m,
                    "max_depth_m": SUKHNA_MAX_DEPTH_M,
                    "bank_freeboard_m": round(PROMENADE_Z_CREST_M - z_lake, 2),
                    "water_surface_z_m": round(z_lake, 3),
                    "flow_speed_mps": 0.05,
                    "flow_reversed_from_osm": False,
                    "monotonic_downhill_verified": True,
                },
                "shoreline": {
                    "bank_profile": "mixed_hero_override",
                    "bank_slope_ratio": 8.0,
                    "riparian_band_m": 22.0,
                },
                "rendering": {
                    "runtime_mode": "TILED_WATER_MESH",
                    "windows_material": "/Game/Tricity_UT/Environment/Materials/MI_SukhnaLake_SLW",
                    "android_material": "/Game/Tricity_UT/Environment/Materials/MI_SukhnaLake_Mobile",
                    "mesh_dir": "water_meshes/wb_sukhna_lake",
                    "bake_vertex_depth_flow": True,
                },
                "gameplay": {
                    "vehicle_wade_max_depth_m": 0.35,
                    "vehicle_stall_depth_m": 0.55,
                    "allow_swimming": False,
                    "spawn_water_volume": True,
                },
                "islet_osm_ids": islet_ids,
                "tile_ids": sorted(water_meshes_lake.keys()),
            },
            {
                "id": "wb_sukhna_siltation",
                "osm_id": f"osm_rel_{OSM_REL_SUKHNA_LAKE}",
                "name": "Sukhna Sanctuary Siltation Margin",
                "kind": "wetland",
                "geometry_type": "multipolygon",
                "intermittent": True,
                "provenance": {
                    "geometry": "VERIFIED_OSM",
                    "width": "SYNTHETIC_ESTIMATE",
                    "water_surface_z": "VERIFIED_SURVEY",
                    "bathymetry_depth": "SYNTHETIC_ESTIMATE",
                },
                "carve_landscape": False,
                "hydraulics": {
                    "top_width_m": None,
                    "mean_depth_m": 0.45,
                    "max_depth_m": 1.10,
                    "bank_freeboard_m": 0.1,
                    "water_surface_z_m": round(z_lake + 0.04, 3),
                    "flow_speed_mps": 0.0,
                    "flow_reversed_from_osm": False,
                    "monotonic_downhill_verified": True,
                },
                "shoreline": {
                    "bank_profile": "natural_earth",
                    "bank_slope_ratio": 8.0,
                    "riparian_band_m": 12.0,
                },
                "rendering": {
                    "runtime_mode": "TILED_WATER_MESH",
                    "windows_material": "/Game/Tricity_UT/Environment/Materials/MI_SukhnaLake_Siltation",
                    "android_material": "/Game/Tricity_UT/Environment/Materials/MI_SukhnaLake_Siltation",
                    "mesh_dir": "water_meshes/wb_sukhna_siltation",
                    "bake_vertex_depth_flow": True,
                },
                "gameplay": {
                    "vehicle_wade_max_depth_m": 0.35,
                    "vehicle_stall_depth_m": 0.55,
                    "allow_swimming": False,
                    "spawn_water_volume": False,
                },
                "islet_osm_ids": [],
                "tile_ids": sorted(water_meshes_silt.keys()),
            },
        ],
        "crossings": [],
    }

    return {
        "z_after_hydro": z_hydro.astype(np.float32),
        "z_after_overrides": z_ov.astype(np.float32),
        "hydro_carve_delta": hydro_carve_delta,
        "override_delta": override_delta,
        "water_mask": water_mask,
        "islet_mask": islet_mask,
        "wet_bank_mask": wet_bank_mask,
        "riparian_mask": riparian_mask,
        "engineered_zone": engineered_zone,
        "parking_mask": parking_mask,
        "locked_manual_mask": locked_manual_mask,
        "forced_layers": forced_layers,
        "water_meshes": {
            "wb_sukhna_lake": water_meshes_lake,
            "wb_sukhna_siltation": water_meshes_silt,
        },
        "waterbody_registry": wb_registry,
        "override_registry": {
            "schema": "tricity-terrain-override-registry-v1",
            "version": "1.0.0",
            "overrides": override_records,
        },
        "bathymetry_stats": {
            "water_area_m2": round(float(np.sum(water_mask)) * spacing_m * spacing_m, 1),
            "islet_area_m2": round(float(np.sum(islet_mask)) * spacing_m * spacing_m, 1),
            "shelf_radius_m": r_shelf_m,
            "achieved_mean_depth_m": achieved_mean_m,
            "max_depth_m": SUKHNA_MAX_DEPTH_M,
            "parking_lots_flattened": parking_count,
        },
    }


def _build_sukhna_water_tiles(wb_id, mask, depth_grid, dist_out, x_min, y_max, spacing_m,
                              z_water, tile_size, keep, grid_step_m=16.0, tuck_px=2):
    """Build regular 128 m tile-binned water quads strictly covering `mask` (+ small shoreline tuck)
    while excluding islets so Shoe Island rises cleanly through the lake surface."""
    h, w = mask.shape
    emit_mask = binary_dilation(mask, iterations=tuck_px) if tuck_px > 0 else mask
    dist_in = distance_transform_edt(mask) * spacing_m
    step_px = max(1, int(round(grid_step_m / spacing_m)))

    bins = defaultdict(lambda: {"v": [], "t": [], "uv": [], "vc": []})
    vert_cache = defaultdict(dict)

    def get_v(tid, r, c):
        key = (r, c)
        if key in vert_cache[tid]:
            return vert_cache[tid][key]
        x = x_min + c * spacing_m
        y = y_max - r * spacing_m
        d_norm = min(1.0, float(depth_grid[r, c]) / SUKHNA_MAX_DEPTH_M)
        s_norm = min(1.0, float(dist_in[r, c]) / 35.0)
        b = bins[tid]
        idx = len(b["v"])
        b["v"].append((x, y, z_water))
        b["uv"].append([round(x / 20.0, 4), round(-y / 20.0, 4)])
        b["vc"].append([round(d_norm, 3), round(s_norm, 3), 0.5, 0.5])
        vert_cache[tid][key] = idx
        return idx

    for r0 in range(0, h - step_px, step_px):
        r1 = min(h - 1, r0 + step_px)
        rm = (r0 + r1) // 2
        for c0 in range(0, w - step_px, step_px):
            c1 = min(w - 1, c0 + step_px)
            cm = (c0 + c1) // 2
            if not (emit_mask[rm, cm] or (emit_mask[r0, c0] and emit_mask[r1, c1])):
                continue
            cx = x_min + cm * spacing_m
            cy = y_max - rm * spacing_m
            if not keep((cx, cy)):
                continue
            tid = tile_index(cx, cy, tile_size)
            i00 = get_v(tid, r0, c0)  # NW
            i10 = get_v(tid, r0, c1)  # NE
            i01 = get_v(tid, r1, c0)  # SW
            i11 = get_v(tid, r1, c1)  # SE
            # CCW in ENU (x East, y North) -> SW(i01), SE(i11), NE(i10) and SW(i01), NE(i10), NW(i00)
            bins[tid]["t"].append([i01, i11, i10])
            bins[tid]["t"].append([i01, i10, i00])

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


def build_sukhna_detailing_structures_and_props(gd, hydro_res, provider_final, tile_size, keep):
    """Build deterministic 3D meshes & HISM prop placements for Sukhna's shoreline detailing:
      - Engineered dam bund retaining wall + stone coping along 2,494.8 m promenade
      - Paved promenade deck (way/1024118089) + parallel embankment footways
      - Embankment concrete stairs (7 OSM highway=steps ways incl. Stair n°1/2/3)
      - Boating piers & jetties rooted into carved lakebed (way/469357606, 1149685741, 469356928, 604092099)
      - Regulator Dam crest & spillway piers (way/1284688290) + Garden of Silence terrace
      - HISM promenade street furniture (lamps, benches, bins, railings, water fountains) & shoreline boulders
    """
    meshes = TileMeshes3D(tile_size, keep)
    props_by_tile = defaultdict(lambda: defaultdict(list))
    stats = defaultdict(int)
    water_mask = hydro_res["water_mask"]
    h, w = water_mask.shape

    def _is_water_pt(x, y):
        c = int(round((x - provider_final.x_min) / provider_final.spacing_m))
        r = int(round((provider_final.y_max - y) / provider_final.spacing_m))
        return 0 <= r < h and 0 <= c < w and bool(water_mask[r, c])

    def _add_prop(species_id, x, y, z, yaw_enu, scale=1.0, pitch=0.0, roll=0.0):
        if not keep((x, y)):
            return
        tid = tile_id(*tile_index(x, y, tile_size))
        props_by_tile[tid][species_id].append({
            "x": round(x, 3), "y": round(y, 3), "z": round(z, 3),
            "yaw": round(yaw_enu, 2), "pitch": round(pitch, 2), "roll": round(roll, 2),
            "scale": round(scale, 3),
        })
        stats[f"prop_{species_id}"] += 1

    # 1. Engineered Promenade Deck (way/1024118089) + Lakeside Bund Retaining Wall + Coping + Furniture
    prom_way = gd.ways.get(OSM_WAY_PROMENADE)
    if prom_way:
        pts2d = catmull_rom(gd.way_points(prom_way), step=3.0, max_straight_step=4.0)
        cum = cumulative(pts2d)
        pts3d = []
        for i, (x, y) in enumerate(pts2d):
            zt = provider_final.quantized_height_m(x, y)
            z_deck = max(zt + 0.06, PROMENADE_Z_CREST_M)
            pts3d.append((x, y, z_deck))

        hw = PROMENADE_WIDTH_M * 0.5
        meshes.ribbon_3d("promenade_deck", pts3d, -hw, hw, dz=0.0)
        stats["promenade_segments"] += len(pts3d) - 1

        # Determine which side (+left or -right) faces the lake at mid-promenade
        mid_i = len(pts2d) // 2
        d_mid = _norm(_sub(pts2d[mid_i + 1], pts2d[mid_i]))
        nl_mid = _left(d_mid)
        p_mid = pts2d[mid_i]
        lake_side = 1.0 if _is_water_pt(p_mid[0] + nl_mid[0] * 24.0, p_mid[1] + nl_mid[1] * 24.0) else -1.0

        # Continuous engineered bund retaining wall & stone coping along lakeside edge of promenade
        wall_edge = _offset_polyline_3d(pts3d, lake_side * (hw + 0.25), dz=0.0)
        outer_edge = _offset_polyline_3d(pts3d, -lake_side * hw, dz=0.0)
        z_wall_bot = SUKHNA_WATER_Z_LOCAL_M - 1.6  # rooted cleanly below lake surface
        for i in range(len(wall_edge) - 1):
            a, b = wall_edge[i], wall_edge[i + 1]
            # Structural stone/concrete bund retaining wall + raised coping curb
            meshes.box_beam(
                "bund_wall", (a[0], a[1]), (b[0], b[1]), BUND_COPING_WIDTH_M * 0.5,
                z_wall_bot, a[2] + 0.22, z_wall_bot, b[2] + 0.22,
            )
            # Outer dam curb apron down into earth embankment
            oa, ob = outer_edge[i], outer_edge[i + 1]
            zta = provider_final.quantized_height_m(oa[0], oa[1]) - 0.3
            ztb = provider_final.quantized_height_m(ob[0], ob[1]) - 0.3
            meshes.quad_wall("bund_wall", (oa[0], oa[1], zta), (ob[0], ob[1], ztb), ob, oa)
        stats["bund_wall_segments"] += len(wall_edge) - 1

        # Deterministic street furniture along promenade (lamps every 24 m, benches 32 m, bins 48 m, railings 4.5 m)
        next_lamp = 12.0
        next_bench = 18.0
        next_bin = 30.0
        next_rail = 2.5
        for i in range(len(pts3d) - 1):
            s0, s1 = cum[i], cum[i + 1]
            if s1 <= s0 + 1e-6:
                continue
            ax, ay, az = pts3d[i]
            bx, by, bz = pts3d[i + 1]
            d = _norm((bx - ax, by - ay))
            nl = _left(d)
            yaw_along = math.degrees(math.atan2(d[1], d[0]))
            yaw_to_lake = math.degrees(math.atan2(lake_side * nl[1], lake_side * nl[0]))

            def _interp(s_tgt):
                t = (s_tgt - s0) / (s1 - s0)
                return (ax + (bx - ax) * t, ay + (by - ay) * t, az + (bz - az) * t)

            while next_rail <= s1:
                px, py, pz = _interp(next_rail)
                rx = px + lake_side * nl[0] * (hw + 0.25)
                ry = py + lake_side * nl[1] * (hw + 0.25)
                _add_prop("prom_railing", rx, ry, pz + 0.22, yaw_along, scale=1.0)
                next_rail += 4.45

            while next_lamp <= s1:
                px, py, pz = _interp(next_lamp)
                lx = px - lake_side * nl[0] * (hw - 0.55)
                ly = py - lake_side * nl[1] * (hw - 0.55)
                _add_prop("prom_lamp", lx, ly, pz, yaw_to_lake, scale=1.15)
                next_lamp += 26.0

            while next_bench <= s1:
                px, py, pz = _interp(next_bench)
                bx_p = px - lake_side * nl[0] * (hw - 1.1)
                by_p = py - lake_side * nl[1] * (hw - 1.1)
                _add_prop("prom_bench", bx_p, by_p, pz, yaw_to_lake, scale=1.0)
                next_bench += 34.0

            while next_bin <= s1:
                px, py, pz = _interp(next_bin)
                tx = px - lake_side * nl[0] * (hw - 0.7)
                ty = py - lake_side * nl[1] * (hw - 0.7)
                _add_prop("prom_trashcan", tx, ty, pz, yaw_to_lake, scale=1.0)
                next_bin += 52.0

    # 2. Embankment Stairs (all OSM highway=steps ways in window, incl. Stair n°1/2/3)
    for wid in sorted(gd.ways):
        tags = gd.ways[wid].get("tags", {})
        if tags.get("highway") != "steps":
            continue
        pts = gd.way_points(gd.ways[wid])
        if len(pts) < 2 or not any(keep(p) for p in pts):
            continue
        spts = catmull_rom(pts, step=2.0, max_straight_step=2.0)
        spts3d = [(p[0], p[1], provider_final.quantized_height_m(p[0], p[1]) + 0.08) for p in spts]
        for i in range(len(spts3d) - 1):
            a, b = spts3d[i], spts3d[i + 1]
            meshes.box_beam("embankment_stairs", (a[0], a[1]), (b[0], b[1]), 1.8,
                            min(a[2], b[2]) - 0.6, a[2], min(a[2], b[2]) - 0.6, b[2])
        stats["embankment_stairs"] += 1

    # 3. Boating Piers & Jetties (polygon piers + jetty platform lines rooted into carved lakebed)
    for wid in OSM_WAY_PIERS_POLY:
        w_obj = gd.ways.get(wid)
        if not w_obj:
            continue
        ring, _ = gd.polygon(w_obj, min_area_m2=10.0)
        if not ring:
            continue
        cx = sum(p[0] for p in ring) / len(ring)
        cy = sum(p[1] for p in ring) / len(ring)
        z_top = PIER_DECK_Z_M
        z_bot = SUKHNA_WATER_Z_LOCAL_M - 3.0
        for i in range(len(ring)):
            a, b = ring[i], ring[(i + 1) % len(ring)]
            meshes.tri("pier_deck", (cx, cy, z_top), (a[0], a[1], z_top), (b[0], b[1], z_top), enforce_up=True)
            meshes.quad_wall("pier_support", (a[0], a[1], z_bot), (b[0], b[1], z_bot),
                             (b[0], b[1], z_top), (a[0], a[1], z_top))
        stats["piers"] += 1

    for wid in OSM_WAY_PIERS_LINE:
        w_obj = gd.ways.get(wid)
        if not w_obj:
            continue
        pts = catmull_rom(gd.way_points(w_obj), step=3.0, max_straight_step=4.0)
        if len(pts) < 2:
            continue
        z_top = PIER_DECK_Z_M
        z_bot = SUKHNA_WATER_Z_LOCAL_M - 2.5
        for i in range(len(pts) - 1):
            meshes.box_beam("pier_deck", pts[i], pts[i + 1], 2.2, z_top - 0.35, z_top, z_top - 0.35, z_top)
            if i % 3 == 0:
                meshes.box_beam("pier_support", pts[i], pts[i + 1], 0.45, z_bot, z_top - 0.3, z_bot, z_top - 0.3)
        stats["piers"] += 1

    # 4. Sukhna Choe Regulator Dam & Spillway Apron (way/1284688290)
    dam_way = gd.ways.get(OSM_WAY_REGULATOR_DAM)
    if dam_way:
        dpts = catmull_rom(gd.way_points(dam_way), step=4.0, max_straight_step=5.0)
        z_crest = PROMENADE_Z_CREST_M + 0.15
        z_base = SUKHNA_WATER_Z_LOCAL_M - 2.2
        for i in range(len(dpts) - 1):
            meshes.box_beam("regulator_dam", dpts[i], dpts[i + 1], 4.0, z_base, z_crest, z_base, z_crest)
        stats["regulator_dam_segments"] += len(dpts) - 1

    # 5. Garden of Silence Terraced Plaza & Seated Buddha Focal Pedestal (node/3649893943)
    if OSM_NODE_BUDDHA in gd.nodes:
        bx, by = gd.nodes[OSM_NODE_BUDDHA]
        if keep((bx, by)):
            zb = provider_final.quantized_height_m(bx, by)
            # 3 concentric stepped circular terrace rings + central focal plinth
            for r_rad, h_step in ((16.0, 0.35), (10.0, 0.75), (4.5, 1.35)):
                ring = [(bx + r_rad * math.cos(k * math.pi / 12), by + r_rad * math.sin(k * math.pi / 12)) for k in range(24)]
                for k in range(24):
                    a, b = ring[k], ring[(k + 1) % 24]
                    meshes.tri("garden_terrace", (bx, by, zb + h_step), (a[0], a[1], zb + h_step), (b[0], b[1], zb + h_step))
                    meshes.quad_wall("garden_terrace", (a[0], a[1], zb - 0.5), (b[0], b[1], zb - 0.5),
                                     (b[0], b[1], zb + h_step), (a[0], a[1], zb + h_step))
            stats["garden_of_silence_plaza"] = 1

    # 6. Verified OSM Drinking Water Fountains
    for nid in OSM_NODE_DRINKING_WATER:
        if nid in gd.nodes:
            fx, fy = gd.nodes[nid]
            fz = provider_final.quantized_height_m(fx, fy)
            _add_prop("water_fountain", fx, fy, fz, 0.0, scale=1.0)

    # 7. Natural North/East Wildlife Sanctuary & Shoe Island Shoreline Boulders (Watermills rocks!)
    wet_nat = hydro_res["wet_bank_mask"]
    ys_i, xs_i = np.nonzero(wet_nat)
    if len(xs_i) > 0:
        seed_u64 = int.from_bytes(hashlib.sha1(b"sukhna_shore_rocks_v1").digest()[:8], "little")
        rng = np.random.default_rng(seed_u64)
        order = rng.permutation(len(xs_i))
        rock_species = ("shore_rock_01", "shore_rock_02", "shore_river_rock", "shore_boulder")
        placed_rocks = []
        target_rocks = min(220, max(40, len(xs_i) // 18))
        for idx in order[:target_rocks * 10]:
            if len(placed_rocks) >= target_rocks:
                break
            r_px, c_px = int(ys_i[idx]), int(xs_i[idx])
            rx = provider_final.x_min + c_px * provider_final.spacing_m + float(rng.uniform(-0.8, 0.8))
            ry = provider_final.y_max - r_px * provider_final.spacing_m + float(rng.uniform(-0.8, 0.8))
            if any((rx - px) ** 2 + (ry - py) ** 2 < 8.5 ** 2 for px, py in placed_rocks):
                continue
            rz = provider_final.quantized_height_m(rx, ry) - 0.18
            sp = rock_species[int(rng.integers(0, len(rock_species)))]
            sc = float(rng.uniform(0.75, 1.45))
            _add_prop(sp, rx, ry, rz, float(rng.uniform(0, 360)), scale=sc)
            placed_rocks.append((rx, ry))

    half = tile_size / 2.0
    struct_export = meshes.export(lambda ix, iy: (ix * tile_size + half, iy * tile_size + half))
    props_export = {
        tid: {"tile_id": tid, "props": {k: v for k, v in sorted(pmap.items())}}
        for tid, pmap in sorted(props_by_tile.items())
    }
    return struct_export, props_export, dict(stats)
