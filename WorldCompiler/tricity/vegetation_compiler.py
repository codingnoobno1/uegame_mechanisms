"""VegetationCompiler: geographically driven, deterministic Poisson-disc vegetation
placement using verified local amityhorror assets, strict hard exclusion bitmasks,
slope/elevation/layer filters, and tile-grouped HISM export (zero single-actor-per-plant).
"""
import hashlib
import math
from collections import defaultdict

import numpy as np
from scipy.ndimage import binary_dilation

from .geo import tile_id, tile_index
from .terrain_compiler import _rasterize_polygon

VEGETATION_REGISTRY_VERSION = "1.0.0"

EXCLUSION_POLICY = {
    "building_buffer_m": 1.5,
    "road_buffer_m": 1.0,
    "parking_buffer_m": 0.5,
    "water_buffer_m": 0.5,
    "enforce_amity_exclusion": True,
    "forbid_single_actor_per_instance": True,
}

# Verified local amityhorror meshes (from Content/ asset audit; zero downloads required).
VERIFIED_SPECIES_CATALOG = [
    {
        "id": "tree_broadleaf_stf_01",
        "botanical_role": "North Indian shade tree stand-in (Neem/Peepal placeholder)",
        "stratum": "tree_large",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": True,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 15872, "lod_count": 5, "nanite_enabled": False, "approx_height_cm": 745},
        "collision_policy": "SIMPLE_TRUNK_ONLY",
        "placement_constraints": {
            "min_spacing_m": 9.0, "max_slope_deg": 25.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 250.0,
            "scale_range": [0.85, 1.20], "sink_z_m": 0.25, "align_to_normal_factor": 0.0,
            "allowed_landscape_layers": ["HealthyGrass", "DryGrass", "DrySoil", "WetSoil", "UrbanGround"],
        },
        "platform_rules": {
            "windows_enabled": True, "android_enabled": True, "android_fallback_species_id": "tree_oak_lowpoly_01",
            "cull_distance_win_m": 650.0, "cull_distance_android_m": 180.0,
            "cast_shadow_win": True, "cast_shadow_android": True,
            "wpo_wind_win": True, "wpo_wind_android": False,
        },
    },
    {
        "id": "tree_broadleaf_stf_02",
        "botanical_role": "Broadleaf park/avenue canopy tree stand-in (Arjun/Banyan placeholder)",
        "stratum": "tree_large",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": True,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree02/SM_green-tree02",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 20977, "lod_count": 5, "nanite_enabled": False, "approx_height_cm": 906},
        "collision_policy": "SIMPLE_TRUNK_ONLY",
        "placement_constraints": {
            "min_spacing_m": 10.5, "max_slope_deg": 25.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 250.0,
            "scale_range": [0.80, 1.15], "sink_z_m": 0.28, "align_to_normal_factor": 0.0,
            "allowed_landscape_layers": ["HealthyGrass", "DryGrass", "DrySoil", "WetSoil"],
        },
        "platform_rules": {
            "windows_enabled": True, "android_enabled": True, "android_fallback_species_id": "tree_oak_lowpoly_01",
            "cull_distance_win_m": 650.0, "cull_distance_android_m": 180.0,
            "cast_shadow_win": True, "cast_shadow_android": True,
            "wpo_wind_win": True, "wpo_wind_android": False,
        },
    },
    {
        "id": "tree_beech_forest_08",
        "botanical_role": "Medium multi-variety park/verge tree stand-in (Shisham/Amaltas placeholder)",
        "stratum": "tree_medium",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": True,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Forest_08",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 2657, "lod_count": 7, "nanite_enabled": True, "approx_height_cm": 762},
        "collision_policy": "SIMPLE_TRUNK_ONLY",
        "placement_constraints": {
            "min_spacing_m": 7.5, "max_slope_deg": 25.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 300.0,
            "scale_range": [0.85, 1.25], "sink_z_m": 0.20, "align_to_normal_factor": 0.0,
            "allowed_landscape_layers": ["HealthyGrass", "DryGrass", "DrySoil", "WetSoil", "UrbanGround"],
        },
        "platform_rules": {
            "windows_enabled": True, "android_enabled": True, "android_fallback_species_id": None,
            "cull_distance_win_m": 550.0, "cull_distance_android_m": 160.0,
            "cast_shadow_win": True, "cast_shadow_android": True,
            "wpo_wind_win": True, "wpo_wind_android": False,
        },
    },
    {
        "id": "tree_beech_sapling_01",
        "botanical_role": "Young ornamental / riverbank sapling stand-in",
        "stratum": "tree_medium",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": True,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Sapling_01",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 4194, "lod_count": 4, "nanite_enabled": True, "approx_height_cm": 318},
        "collision_policy": "SIMPLE_TRUNK_ONLY",
        "placement_constraints": {
            "min_spacing_m": 5.5, "max_slope_deg": 28.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 300.0,
            "scale_range": [0.85, 1.30], "sink_z_m": 0.15, "align_to_normal_factor": 0.0,
            "allowed_landscape_layers": ["HealthyGrass", "DryGrass", "DrySoil", "WetSoil"],
        },
        "platform_rules": {
            "windows_enabled": True, "android_enabled": True, "android_fallback_species_id": None,
            "cull_distance_win_m": 400.0, "cull_distance_android_m": 120.0,
            "cast_shadow_win": True, "cast_shadow_android": False,
            "wpo_wind_win": True, "wpo_wind_android": False,
        },
    },
    {
        "id": "tree_oak_lowpoly_01",
        "botanical_role": "Low-poly Android fallback canopy tree",
        "stratum": "tree_large",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": True,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/EnvironmentPack1/Meshes/Props/SM_Oaktree",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 2498, "lod_count": 1, "nanite_enabled": False, "approx_height_cm": 956},
        "collision_policy": "SIMPLE_TRUNK_ONLY",
        "placement_constraints": {
            "min_spacing_m": 11.0, "max_slope_deg": 25.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 250.0,
            "scale_range": [0.75, 1.05], "sink_z_m": 0.25, "align_to_normal_factor": 0.0,
            "allowed_landscape_layers": ["HealthyGrass", "DryGrass", "DrySoil"],
        },
        "platform_rules": {
            "windows_enabled": False, "android_enabled": True, "android_fallback_species_id": None,
            "cull_distance_win_m": 600.0, "cull_distance_android_m": 200.0,
            "cast_shadow_win": True, "cast_shadow_android": True,
            "wpo_wind_win": False, "wpo_wind_android": False,
        },
    },
    {
        "id": "shrub_bush_stf_01",
        "botanical_role": "Peri-urban / park broadleaf shrub (Bougainvillea/Lantana stand-in)",
        "stratum": "shrub",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": True,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Bush/SM_bush01",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 4293, "lod_count": 3, "nanite_enabled": False, "approx_height_cm": 126},
        "collision_policy": "NO_COLLISION",
        "placement_constraints": {
            "min_spacing_m": 3.0, "max_slope_deg": 35.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 300.0,
            "scale_range": [0.75, 1.35], "sink_z_m": 0.12, "align_to_normal_factor": 0.3,
            "allowed_landscape_layers": ["HealthyGrass", "DryGrass", "DrySoil", "WetSoil", "UrbanGround"],
        },
        "platform_rules": {
            "windows_enabled": True, "android_enabled": True, "android_fallback_species_id": None,
            "cull_distance_win_m": 220.0, "cull_distance_android_m": 75.0,
            "cast_shadow_win": True, "cast_shadow_android": False,
            "wpo_wind_win": True, "wpo_wind_android": False,
        },
    },
    {
        "id": "shrub_grassbush_stf_01",
        "botanical_role": "Dense scrub & riverbank clump bush",
        "stratum": "shrub",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": False,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GrassBush/SM_grass_bush01_lod00",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 1398, "lod_count": 4, "nanite_enabled": False, "approx_height_cm": 98},
        "collision_policy": "NO_COLLISION",
        "placement_constraints": {
            "min_spacing_m": 2.4, "max_slope_deg": 35.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 300.0,
            "scale_range": [0.75, 1.30], "sink_z_m": 0.10, "align_to_normal_factor": 0.4,
            "allowed_landscape_layers": ["HealthyGrass", "DryGrass", "DrySoil", "WetSoil", "Sand"],
        },
        "platform_rules": {
            "windows_enabled": True, "android_enabled": True, "android_fallback_species_id": None,
            "cull_distance_win_m": 180.0, "cull_distance_android_m": 60.0,
            "cast_shadow_win": False, "cast_shadow_android": False,
            "wpo_wind_win": True, "wpo_wind_android": False,
        },
    },
    {
        "id": "reed_wheat_stf_01",
        "botanical_role": "Riverbank reed / Saccharum spontaneum (Kans grass) stand-in",
        "stratum": "reed",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": True,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Grass/SM_WeathGroup01",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 1002, "lod_count": 3, "nanite_enabled": False, "approx_height_cm": 118},
        "collision_policy": "NO_COLLISION",
        "placement_constraints": {
            "min_spacing_m": 1.6, "max_slope_deg": 38.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 300.0,
            "scale_range": [0.80, 1.35], "sink_z_m": 0.10, "align_to_normal_factor": 0.4,
            "allowed_landscape_layers": ["WetSoil", "HealthyGrass", "Sand", "RiverbedSediment", "DryGrass"],
        },
        "platform_rules": {
            "windows_enabled": True, "android_enabled": True, "android_fallback_species_id": None,
            "cull_distance_win_m": 150.0, "cull_distance_android_m": 55.0,
            "cast_shadow_win": False, "cast_shadow_android": False,
            "wpo_wind_win": True, "wpo_wind_android": False,
        },
    },
    {
        "id": "fern_stf_01",
        "botanical_role": "Riparian moist-bank fern cluster",
        "stratum": "shrub",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": False,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Farn/SM_FarnGroup01",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 142, "lod_count": 3, "nanite_enabled": False, "approx_height_cm": 58},
        "collision_policy": "NO_COLLISION",
        "placement_constraints": {
            "min_spacing_m": 1.8, "max_slope_deg": 38.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 300.0,
            "scale_range": [0.75, 1.25], "sink_z_m": 0.06, "align_to_normal_factor": 0.5,
            "allowed_landscape_layers": ["WetSoil", "HealthyGrass", "DryGrass", "Sand"],
        },
        "platform_rules": {
            "windows_enabled": True, "android_enabled": True, "android_fallback_species_id": None,
            "cull_distance_win_m": 120.0, "cull_distance_android_m": 45.0,
            "cast_shadow_win": False, "cast_shadow_android": False,
            "wpo_wind_win": True, "wpo_wind_android": False,
        },
    },
    {
        "id": "grass_thatching_ms_v1",
        "botanical_role": "Punjab dry verge & riverbank wild grass (Megascans)",
        "stratum": "grass",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": False,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/Megascans/3D_Plants/Thatching_Grass_uddmcgbia/S_Thatching_Grass_uddmcgbia_Var1_lod1",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 678, "lod_count": 4, "nanite_enabled": False, "approx_height_cm": 64},
        "collision_policy": "NO_COLLISION",
        "placement_constraints": {
            "min_spacing_m": 1.8, "max_slope_deg": 40.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 300.0,
            "scale_range": [0.80, 1.40], "sink_z_m": 0.05, "align_to_normal_factor": 0.7,
            "allowed_landscape_layers": ["HealthyGrass", "DryGrass", "DrySoil", "WetSoil", "Gravel"],
        },
        "platform_rules": {
            "windows_enabled": True, "android_enabled": True, "android_fallback_species_id": None,
            "cull_distance_win_m": 95.0, "cull_distance_android_m": 35.0,
            "cast_shadow_win": False, "cast_shadow_android": False,
            "wpo_wind_win": True, "wpo_wind_android": False,
        },
    },
    {
        "id": "grass_openworld_01",
        "botanical_role": "Park lawn & open grass tuft",
        "stratum": "grass",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": False,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/PN_OpenWorldFoliage/Meshes/openWorld_grass_01_01_01",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 86, "lod_count": 4, "nanite_enabled": False, "approx_height_cm": 42},
        "collision_policy": "NO_COLLISION",
        "placement_constraints": {
            "min_spacing_m": 1.6, "max_slope_deg": 40.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 300.0,
            "scale_range": [0.85, 1.40], "sink_z_m": 0.05, "align_to_normal_factor": 0.7,
            "allowed_landscape_layers": ["HealthyGrass", "DryGrass", "DrySoil", "WetSoil"],
        },
        "platform_rules": {
            "windows_enabled": True, "android_enabled": True, "android_fallback_species_id": None,
            "cull_distance_win_m": 90.0, "cull_distance_android_m": 30.0,
            "cast_shadow_win": False, "cast_shadow_android": False,
            "wpo_wind_win": True, "wpo_wind_android": False,
        },
    },
    {
        "id": "weed_verge_05",
        "botanical_role": "Roadside & empty-plot weeds",
        "stratum": "weed",
        "asset_status": "IMPORTED_READY",
        "is_stand_in": False,
        "instancing_mode": "HISM_TILE",
        "mesh_path": "/Game/AutomotiveBridgeScene/Meshes/Foliage/SM_Weeds_05",
        "material_override": None,
        "mesh_stats": {"lod0_triangles": 542, "lod_count": 1, "nanite_enabled": False, "approx_height_cm": 14},
        "collision_policy": "NO_COLLISION",
        "placement_constraints": {
            "min_spacing_m": 1.8, "max_slope_deg": 40.0,
            "elevation_rel_min_m": -50.0, "elevation_rel_max_m": 300.0,
            "scale_range": [1.20, 2.20], "sink_z_m": 0.02, "align_to_normal_factor": 0.8,
            "allowed_landscape_layers": ["DrySoil", "DryGrass", "Gravel", "UrbanGround"],
        },
        "platform_rules": {
            "windows_enabled": True, "android_enabled": True, "android_fallback_species_id": None,
            "cull_distance_win_m": 75.0, "cull_distance_android_m": 25.0,
            "cast_shadow_win": False, "cast_shadow_android": False,
            "wpo_wind_win": False, "wpo_wind_android": False,
        },
    },
]

ZONE_BIOMES = [
    {
        "zone_id": "park",
        "source_selector": "osm:leisure=park,leisure=garden,leisure=playground",
        "layers": [
            {"species_id": "tree_broadleaf_stf_01", "density_per_1000m2": 3.5, "weight": 1.0},
            {"species_id": "tree_broadleaf_stf_02", "density_per_1000m2": 2.5, "weight": 1.0},
            {"species_id": "tree_beech_forest_08", "density_per_1000m2": 3.0, "weight": 1.0},
            {"species_id": "shrub_bush_stf_01", "density_per_1000m2": 8.0, "weight": 1.0},
            {"species_id": "grass_openworld_01", "density_per_1000m2": 28.0, "weight": 1.0},
        ],
    },
    {
        "zone_id": "riverbank",
        "source_selector": "hydro:riparian_band_0.6m_to_12m",
        "layers": [
            {"species_id": "tree_beech_sapling_01", "density_per_1000m2": 4.5, "weight": 1.0},
            {"species_id": "tree_broadleaf_stf_01", "density_per_1000m2": 2.0, "weight": 1.0},
            {"species_id": "reed_wheat_stf_01", "density_per_1000m2": 24.0, "weight": 1.0},
            {"species_id": "fern_stf_01", "density_per_1000m2": 18.0, "weight": 1.0},
            {"species_id": "shrub_grassbush_stf_01", "density_per_1000m2": 12.0, "weight": 1.0},
            {"species_id": "grass_thatching_ms_v1", "density_per_1000m2": 22.0, "weight": 1.0},
        ],
    },
    {
        "zone_id": "road_verge",
        "source_selector": "roads:offset_1.5m_to_7.0m_non_bridge",
        "layers": [
            {"species_id": "tree_beech_forest_08", "density_per_1000m2": 2.5, "weight": 1.0},
            {"species_id": "tree_broadleaf_stf_01", "density_per_1000m2": 1.8, "weight": 1.0},
            {"species_id": "shrub_bush_stf_01", "density_per_1000m2": 5.0, "weight": 1.0},
            {"species_id": "weed_verge_05", "density_per_1000m2": 14.0, "weight": 1.0},
        ],
    },
    {
        "zone_id": "residential_plot",
        "source_selector": "osm:landuse=residential,building_halo_18m",
        "layers": [
            {"species_id": "tree_beech_sapling_01", "density_per_1000m2": 2.2, "weight": 1.0},
            {"species_id": "shrub_bush_stf_01", "density_per_1000m2": 6.0, "weight": 1.0},
            {"species_id": "grass_openworld_01", "density_per_1000m2": 15.0, "weight": 1.0},
        ],
    },
    {
        "zone_id": "empty_plot_scrub",
        "source_selector": "default:unexcluded_open_land",
        "layers": [
            {"species_id": "tree_broadleaf_stf_02", "density_per_1000m2": 1.2, "weight": 1.0},
            {"species_id": "tree_beech_forest_08", "density_per_1000m2": 1.5, "weight": 1.0},
            {"species_id": "shrub_grassbush_stf_01", "density_per_1000m2": 7.5, "weight": 1.0},
            {"species_id": "grass_thatching_ms_v1", "density_per_1000m2": 20.0, "weight": 1.0},
            {"species_id": "grass_openworld_01", "density_per_1000m2": 14.0, "weight": 1.0},
        ],
    },
]


def _det_rng(seed_key):
    h = hashlib.sha1(seed_key.encode("utf-8")).digest()
    seed_u64 = int.from_bytes(h[:8], "little")
    return np.random.default_rng(seed_u64)


def _rasterize_polyline_buffer(pts, half_w, x_min, y_max, w, h, spacing_m):
    xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
    ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
    gx, gy = np.meshgrid(xs, ys)
    mask = np.zeros((h, w), dtype=bool)
    for i in range(len(pts) - 1):
        ax, ay = pts[i][0], pts[i][1]
        bx, by = pts[i + 1][0], pts[i + 1][1]
        c0 = max(0, int(math.floor((min(ax, bx) - half_w - x_min) / spacing_m)))
        c1 = min(w - 1, int(math.ceil((max(ax, bx) + half_w - x_min) / spacing_m)))
        r0 = max(0, int(math.floor((y_max - (max(ay, by) + half_w)) / spacing_m)))
        r1 = min(h - 1, int(math.ceil((y_max - (min(ay, by) - half_w)) / spacing_m)))
        if c1 < c0 or r1 < r0:
            continue
        sx = gx[r0:r1 + 1, c0:c1 + 1]
        sy = gy[r0:r1 + 1, c0:c1 + 1]
        vx, vy = bx - ax, by - ay
        L2 = vx * vx + vy * vy
        t = np.zeros_like(sx) if L2 < 1e-9 else np.clip(((sx - ax) * vx + (sy - ay) * vy) / L2, 0.0, 1.0)
        d = np.hypot(sx - (ax + t * vx), sy - (ay + t * vy))
        mask[r0:r1 + 1, c0:c1 + 1] |= d <= half_w
    return mask


def build_exclusion_mask(x_min, y_max, w, h, spacing_m,
                         buildings=None, roads=None, landuse=None,
                         water_mask=None, amity_center=(0.0, 0.0), amity_radius_m=230.0):
    """Build 1 m hard exclusion mask (bool: True = FORBIDDEN for all vegetation)."""
    excl = np.zeros((h, w), dtype=bool)

    # 1. Buildings + 1.5 m buffer
    if buildings:
        bmask = np.zeros((h, w), dtype=bool)
        for b in buildings:
            fp = b.get("footprint")
            if fp and len(fp) >= 3:
                bmask |= _rasterize_polygon(fp, x_min, y_max, w, h, spacing_m)
        if np.any(bmask):
            excl |= binary_dilation(bmask, iterations=max(1, int(math.ceil(EXCLUSION_POLICY["building_buffer_m"] / spacing_m))))

    # 2. Roads + kerbs/pavements + 1.0 m buffer; footpaths + 0.6 m
    if roads:
        for r in roads:
            pts = r.get("points") or []
            if len(pts) < 2:
                continue
            hw = r.get("width_m", 6.0) / 2.0
            if r.get("kind") == "road":
                extra = 2.05 if r.get("highway") in ("trunk", "primary", "secondary", "tertiary") else 0.0
                buf = hw + extra + EXCLUSION_POLICY["road_buffer_m"]
            else:
                buf = hw + 0.6
            excl |= _rasterize_polyline_buffer(pts, buf, x_min, y_max, w, h, spacing_m)

    # 3. Parking polygons + 0.5 m buffer
    if landuse:
        pmask = np.zeros((h, w), dtype=bool)
        for lu in landuse:
            if lu.get("class") == "parking" and lu.get("ring"):
                pmask |= _rasterize_polygon(lu["ring"], x_min, y_max, w, h, spacing_m)
        if np.any(pmask):
            excl |= binary_dilation(pmask, iterations=max(1, int(math.ceil(EXCLUSION_POLICY["parking_buffer_m"] / spacing_m))))

    # 4. Water surface + 0.5 m buffer
    if water_mask is not None and np.any(water_mask):
        excl |= binary_dilation(water_mask, iterations=max(1, int(math.ceil(EXCLUSION_POLICY["water_buffer_m"] / spacing_m))))

    # 5. Amity campus hard exclusion circle (always enforced)
    if EXCLUSION_POLICY["enforce_amity_exclusion"] and amity_radius_m > 0:
        xs = x_min + np.arange(w, dtype=np.float64) * spacing_m
        ys = y_max - np.arange(h, dtype=np.float64) * spacing_m
        gx, gy = np.meshgrid(xs, ys)
        excl |= np.hypot(gx - amity_center[0], gy - amity_center[1]) <= amity_radius_m

    return excl


def compile_vegetation(region_id, provider, x_min, y_max, w, h, spacing_m, tile_size,
                       buildings=None, roads=None, landuse=None, hydro=None,
                       amity_center=(0.0, 0.0), amity_radius_m=230.0):
    """Deterministically scatter verified local vegetation meshes into tile-grouped
    HISM payloads with zero exclusion violations."""
    water_mask = hydro["water_mask"] if hydro is not None else np.zeros((h, w), dtype=bool)
    riparian_mask = hydro["riparian_mask"] if hydro is not None else np.zeros((h, w), dtype=bool)

    excl = build_exclusion_mask(
        x_min, y_max, w, h, spacing_m,
        buildings=buildings, roads=roads, landuse=landuse,
        water_mask=water_mask, amity_center=amity_center, amity_radius_m=amity_radius_m,
    )
    # Also pad a 1-pixel safety check mask for sub-meter jitter checks
    excl_u8 = (excl.astype(np.uint8) * 255)

    # Build ecological zone masks (non-overlapping priority order)
    park_mask = np.zeros((h, w), dtype=bool)
    res_mask = np.zeros((h, w), dtype=bool)
    if landuse:
        for lu in landuse:
            ring = lu.get("ring")
            if not ring or len(ring) < 3:
                continue
            cls = lu.get("class")
            if cls in ("park", "grass", "green"):
                park_mask |= _rasterize_polygon(ring, x_min, y_max, w, h, spacing_m)
            elif cls == "residential":
                res_mask |= _rasterize_polygon(ring, x_min, y_max, w, h, spacing_m)

    # Road verge: 1.5 m .. 7.0 m outside road edge
    verge_mask = np.zeros((h, w), dtype=bool)
    if roads:
        for r in roads:
            if r.get("kind") != "road" or len(r.get("points") or []) < 2:
                continue
            hw = r.get("width_m", 6.0) / 2.0
            verge_mask |= _rasterize_polyline_buffer(r["points"], hw + 7.0, x_min, y_max, w, h, spacing_m)
    verge_mask &= ~excl

    # Building residential halo (18 m around buildings)
    if buildings:
        b_core = np.zeros((h, w), dtype=bool)
        for b in buildings:
            fp = b.get("footprint")
            if fp and len(fp) >= 3:
                b_core |= _rasterize_polygon(fp, x_min, y_max, w, h, spacing_m)
        if np.any(b_core):
            res_mask |= binary_dilation(b_core, iterations=max(1, int(round(12.0 / spacing_m))))

    # Priority assignment so each unexcluded pixel belongs to one clear zone
    zone_masks = {}
    allowed = ~excl
    zone_masks["riverbank"] = allowed & riparian_mask
    rem = allowed & ~zone_masks["riverbank"]
    zone_masks["park"] = rem & park_mask
    rem = rem & ~zone_masks["park"]
    zone_masks["road_verge"] = rem & verge_mask
    rem = rem & ~zone_masks["road_verge"]
    zone_masks["residential_plot"] = rem & res_mask
    rem = rem & ~zone_masks["residential_plot"]
    zone_masks["empty_plot_scrub"] = rem

    species_by_id = {s["id"]: s for s in VERIFIED_SPECIES_CATALOG}
    # Spatial-hash occupancy grids (cell = 16 m) for O(1) spacing checks even on 4x4 km regions
    CELL_M = 16.0
    placed_trees_grid = defaultdict(list)   # (gx, gy) -> [(x, y, r)]
    placed_shrubs_grid = defaultdict(list)  # (gx, gy) -> [(x, y, r)]
    tile_instances = defaultdict(lambda: defaultdict(list))
    counts_by_species = defaultdict(int)
    counts_by_zone = defaultdict(int)

    def _grid_too_close(grid, x, y, min_sp, factor):
        gx0, gy0 = int(math.floor(x / CELL_M)), int(math.floor(y / CELL_M))
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for px, py, pr in grid.get((gx0 + dx, gy0 + dy), ()):
                    req = max(min_sp, pr) * factor
                    if (x - px) ** 2 + (y - py) ** 2 < req * req:
                        return True
        return False

    def _grid_add(grid, x, y, r):
        grid[(int(math.floor(x / CELL_M)), int(math.floor(y / CELL_M)))].append((x, y, r))

    def _is_excluded_point(x, y):
        c = int(round((x - x_min) / spacing_m))
        r = int(round((y_max - y) / spacing_m))
        if c < 1 or c >= w - 1 or r < 1 or r >= h - 1:
            return True
        # Check exact cell AND 4-neighbors for zero sub-pixel leakage
        if excl[r, c] or excl[r - 1, c] or excl[r + 1, c] or excl[r, c - 1] or excl[r, c + 1]:
            return True
        return False

    for biome in ZONE_BIOMES:
        zid = biome["zone_id"]
        zmask = zone_masks.get(zid)
        if zmask is None or not np.any(zmask):
            continue
        ys_idx, xs_idx = np.nonzero(zmask)
        area_m2 = float(len(xs_idx)) * (spacing_m * spacing_m)
        if area_m2 < 4.0:
            continue

        for layer in biome["layers"]:
            sid = layer["species_id"]
            sp = species_by_id[sid]
            if not sp["platform_rules"]["windows_enabled"]:
                continue
            pc = sp["placement_constraints"]
            min_sp = float(pc["min_spacing_m"])
            max_slope = float(pc["max_slope_deg"])
            z_lo, z_hi = float(pc["elevation_rel_min_m"]), float(pc["elevation_rel_max_m"])
            s_lo, s_hi = pc["scale_range"]
            sink_z = float(pc["sink_z_m"])
            align_f = float(pc["align_to_normal_factor"])
            allowed_layers = set(pc["allowed_landscape_layers"])
            is_tree = sp["stratum"].startswith("tree")
            is_shrub = sp["stratum"] in ("shrub", "hedge", "reed")

            target_n = int(round(area_m2 * (layer["density_per_1000m2"] / 1000.0)))
            if target_n <= 0:
                continue

            rng = _det_rng(f"{region_id}|{zid}|{sid}|{VEGETATION_REGISTRY_VERSION}")
            # Deterministic shuffled candidate stream over valid pixels in zone
            order = rng.permutation(len(xs_idx))
            local_grid = defaultdict(list)
            placed_here = 0
            # Cap candidate attempts for speed
            max_tries = min(len(order), max(target_n * 18, 60))

            for k_idx in range(max_tries):
                if placed_here >= target_n:
                    break
                pi = int(order[k_idx])
                row, col = int(ys_idx[pi]), int(xs_idx[pi])
                jx = float(rng.uniform(-0.35, 0.35)) * spacing_m
                jy = float(rng.uniform(-0.35, 0.35)) * spacing_m
                x = x_min + col * spacing_m + jx
                y = y_max - row * spacing_m + jy

                if _is_excluded_point(x, y):
                    continue
                slope = provider.slope_deg(x, y)
                if slope > max_slope:
                    continue
                z_surf = provider.quantized_height_m(x, y)
                if not (z_lo <= z_surf <= z_hi):
                    continue

                # Layer weight filter (if weightmaps loaded)
                lw = provider.layer_weights(x, y)
                if lw:
                    if sum(lw.get(l, 0.0) for l in allowed_layers) < 0.08:
                        continue

                # O(1) spatial-hash spacing checks
                if is_tree and _grid_too_close(placed_trees_grid, x, y, min_sp, 0.85):
                    continue
                if is_shrub and _grid_too_close(placed_shrubs_grid, x, y, min_sp, 0.75):
                    continue
                if _grid_too_close(local_grid, x, y, min_sp, 1.0):
                    continue

                nx, ny, nz = provider.normal(x, y)
                yaw = float(rng.uniform(0.0, 360.0))
                scale = float(rng.uniform(s_lo, s_hi))
                # Gentle slope tilt matching align_to_normal_factor
                pitch = round(math.degrees(math.asin(max(-0.5, min(0.5, -nx)))) * align_f, 2)
                roll = round(math.degrees(math.asin(max(-0.5, min(0.5, ny)))) * align_f, 2)

                tid = tile_id(*tile_index(x, y, tile_size))
                tile_instances[tid][sid].append({
                    "x": round(x, 3),
                    "y": round(y, 3),
                    "z": round(z_surf - sink_z, 3),
                    "yaw": round(yaw, 2),
                    "pitch": pitch,
                    "roll": roll,
                    "scale": round(scale, 3),
                    "zone": zid,
                })
                _grid_add(local_grid, x, y, min_sp)
                if is_tree:
                    _grid_add(placed_trees_grid, x, y, min_sp)
                elif is_shrub:
                    _grid_add(placed_shrubs_grid, x, y, min_sp)
                placed_here += 1
                counts_by_species[sid] += 1
                counts_by_zone[zid] += 1

    registry = {
        "schema": "tricity-vegetation-registry-v1",
        "version": VEGETATION_REGISTRY_VERSION,
        "exclusion_policy": EXCLUSION_POLICY,
        "species_catalog": VERIFIED_SPECIES_CATALOG,
        "zone_biomes": ZONE_BIOMES,
    }
    tiles_export = {
        tid: {
            "tile_id": tid,
            "instancing_mode": "HISM_TILE",
            "species": {sid: insts for sid, insts in sorted(sp_map.items())},
        }
        for tid, sp_map in sorted(tile_instances.items())
    }
    stats = {
        "total_instances": sum(counts_by_species.values()),
        "tiles_with_vegetation": len(tiles_export),
        "species_placed": len(counts_by_species),
        "by_species": dict(sorted(counts_by_species.items())),
        "by_zone": dict(sorted(counts_by_zone.items())),
    }
    return {
        "registry": registry,
        "tiles": tiles_export,
        "exclusion_mask_u8": excl_u8,
        "exclusion_mask_bool": excl,
        "stats": stats,
    }
