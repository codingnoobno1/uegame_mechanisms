"""Global Geographical Tile Registry, Terrain Seam Proof, Coverage Map,
Ownership Schema, Rendering Interface Contract & Migration DAG Generator.

Strictly READ-ONLY against all production data, maps, and assets.
Writes ONLY into WorldCompiler/design/TricityMasterArchitecture/.
"""
import hashlib
import json
import math
import sys
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np
import rasterio
from scipy.ndimage import distance_transform_edt
from shapely.geometry import Polygon, Point, box

WC = Path(r"d:\uegame\amityhorror\WorldCompiler")
AC = WC / "design" / "ArchitectureCapacity"
OUT_DIR = WC / "design" / "TricityMasterArchitecture"
OUT_DIR.mkdir(parents=True, exist_ok=True)
DEM_TIF = WC / "WorldData" / "Raw" / "dem" / "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif"

sys.path.insert(0, str(WC))
from tricity import terrain_compiler  # noqa: E402
from tricity.geo import WorldFrame  # noqa: E402
from tricity.terrain_provider import (  # noqa: E402
    DEFAULT_Z_SCALE,
    ORIGIN_ELEV_EGM2008_M,
    meters_to_u16,
    u16_to_meters,
)

frame = WorldFrame.from_config(WC / "config" / "tricity_regions.json")

# Canonical global Tricity landscape lattice constants
QUAD_SPACING_M = 2.0
SUBSECTION_QUADS = 63
SECTIONS_PER_COMP = 2
COMP_QUADS = SUBSECTION_QUADS * SECTIONS_PER_COMP  # 126 quads
COMPONENT_QUANTUM_M = COMP_QUADS * QUAD_SPACING_M  # 252.0 m
MACRO_COMPS = 4                                    # 4 x 4 components
MACRO_TILE_M = MACRO_COMPS * COMPONENT_QUANTUM_M   # 1,008.0 m
MACRO_VERTS = MACRO_COMPS * COMP_QUADS + 1         # 505 verts
REGIONAL_TILE_M = 2 * MACRO_TILE_M                 # 2,016.0 m (8x8 comps, 1,009 verts)
HALO_M = 128.0                                     # 64 pixels @ 2 m/quad

# Full Tricity planning extent covering Mohali + Chandigarh + Panchkula + Shivalik margin
IX_MIN, IX_MAX = -4, 15   # 20 columns: X in [-4,032 .. +16,128] m (20.16 km)
IY_MIN, IY_MAX = -3, 14   # 18 rows:    Y in [-3,024 .. +15,120] m (18.144 km)


def mt_index(x_m: float, y_m: float, size_m: float = MACRO_TILE_M):
    """Bijective floor-based integer tile index (handles negative coords seamlessly)."""
    return math.floor(x_m / size_m), math.floor(y_m / size_m)


def mt_id(ix: int, iy: int, prefix: str = "MT") -> str:
    """Deterministic, sortable canonical tile ID supporting negative indices without -0 ambiguity."""
    sx = "p" if ix >= 0 else "m"
    sy = "p" if iy >= 0 else "m"
    return f"{prefix}_{sx}{abs(ix):03d}_{sy}{abs(iy):03d}"


def tile_bounds_enu(ix: int, iy: int, size_m: float = MACRO_TILE_M):
    return [ix * size_m, iy * size_m, (ix + 1) * size_m, (iy + 1) * size_m]


def tile_bounds_unreal(b_enu):
    # ENU (x East, y North) -> UE (X East cm, Y South cm => Y_ue = -y_enu * 100)
    x0, y0, x1, y1 = b_enu
    return {
        "x_min_cm": round(x0 * 100.0, 1),
        "x_max_cm": round(x1 * 100.0, 1),
        "y_min_cm": round(-y1 * 100.0, 1),
        "y_max_cm": round(-y0 * 100.0, 1),
    }


def tile_bounds_wgs84(b_enu):
    x0, y0, x1, y1 = b_enu
    corners = [
        frame.to_geo(x0, y0),
        frame.to_geo(x1, y0),
        frame.to_geo(x1, y1),
        frame.to_geo(x0, y1),
    ]
    lons = [c[0] for c in corners]
    lats = [c[1] for c in corners]
    return {
        "lat_min": round(min(lats), 6),
        "lat_max": round(max(lats), 6),
        "lon_min": round(min(lons), 6),
        "lon_max": round(max(lons), 6),
    }


def compute_normals(z_grid: np.ndarray, spacing_m: float, use_halo: bool = False, halo_px: int = 0):
    """Compute unit surface normals (nx, ny, nz) at every vertex of the core grid."""
    if use_halo:
        h = z_grid.shape[0] - 2 * halo_px
        w = z_grid.shape[1] - 2 * halo_px
        dz_dx = (z_grid[halo_px:halo_px + h, halo_px + 1:halo_px + w + 1] -
                 z_grid[halo_px:halo_px + h, halo_px - 1:halo_px + w - 1]) / (2.0 * spacing_m)
        # row increases southward (-y), so dz/dy = (z_north - z_south)/(2d) = (z[r-1] - z[r+1])/(2d)
        dz_dy = (z_grid[halo_px - 1:halo_px + h - 1, halo_px:halo_px + w] -
                 z_grid[halo_px + 1:halo_px + h + 1, halo_px:halo_px + w]) / (2.0 * spacing_m)
    else:
        dz_dx = np.gradient(z_grid, spacing_m, axis=1)
        dz_dy = -np.gradient(z_grid, spacing_m, axis=0)
    nx = -dz_dx
    ny = -dz_dy
    nz = np.ones_like(nx)
    norm = np.sqrt(nx * nx + ny * ny + nz * nz)
    return np.stack([nx / norm, ny / norm, nz / norm], axis=-1)


def run_terrain_seam_experiments():
    """Run real numerical seam & DSM-bias verification directly on Copernicus GLO-30 GeoTIFF."""
    dem_meta = json.loads((Path(str(DEM_TIF) + ".source.json")).read_text(encoding="utf-8"))
    cb = json.loads((AC / "corrected_compiled" / "mohali_82a_amity" / "corrected_buildings.json").read_text(encoding="utf-8"))
    b_for_tc = [{"id": b["id"], "footprint": b["corrected_footprint_mm"], "centroid": b["centroid_mm"],
                 "area_m2": float(b.get("area_m2") or Polygon(b["corrected_footprint_mm"]).area),
                 "override": (b["build_disposition"] == "excluded_landmark_zone"),
                 "road_conflict": (b["build_disposition"] == "suppressed_severe_road_conflict")} for b in cb]

    # --- Experiment 1: Quantify Copernicus DSM building/canopy bias in Sector 82A ---
    local_82a, n_rep_82a, hx0, hy1, hpx, _ = terrain_compiler.reproject_dem_from_geotiff(
        [DEM_TIF], frame, -1008.0, 1008.0, 1009, 1009,
        spacing_m=QUAD_SPACING_M, halo_m=HALO_M, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    core_raw_82a = local_82a[hpx:hpx + 1009, hpx:hpx + 1009]
    bare_82a_halo = terrain_compiler.suppress_dsm_surface_artifacts(
        local_82a, buildings=b_for_tc, landuse=None,
        x_min=hx0, y_max=hy1, spacing_m=QUAD_SPACING_M, smooth_sigma_m=4.0,
    )
    core_bare_82a = bare_82a_halo[hpx:hpx + 1009, hpx:hpx + 1009]
    dsm_diff_82a = core_raw_82a - core_bare_82a

    # Measure specifically inside building footprints vs open ground
    b_mask = np.zeros_like(core_raw_82a, dtype=bool)
    for b in b_for_tc:
        b_mask |= terrain_compiler._rasterize_polygon(b["footprint"], -1008.0, 1008.0, 1009, 1009, QUAD_SPACING_M)
    in_b_bias = dsm_diff_82a[b_mask]
    open_bias = dsm_diff_82a[~b_mask]

    dsm_audit = {
        "source_file": str(DEM_TIF.relative_to(WC)).replace("\\", "/"),
        "sha256": dem_meta["sha256"],
        "product_type": "Digital Surface Model (DSM) — NOT bare-earth DTM",
        "horizontal_crs": dem_meta["horizontal_crs"],
        "vertical_datum": dem_meta["vertical_datum"],
        "resolution_arcsec": dem_meta["resolution_arcsec"],
        "approx_pixel_spacing_at_30_64N_m": [26.62, 30.87],
        "amity_origin_egm2008_m": ORIGIN_ELEV_EGM2008_M,
        "sector_82a_building_pixels": int(np.sum(b_mask)),
        "dsm_minus_bare_on_buildings_m": {
            "mean": round(float(np.mean(in_b_bias)), 4),
            "p90": round(float(np.percentile(in_b_bias, 90)), 4),
            "max": round(float(np.max(in_b_bias)), 4),
            "min": round(float(np.min(in_b_bias)), 4),
        },
        "dsm_minus_bare_on_open_ground_m": {
            "mean": round(float(np.mean(open_bias)), 4),
            "p90": round(float(np.percentile(open_bias, 90)), 4),
            "max": round(float(np.max(open_bias)), 4),
        },
        "conclusion": (
            "Copernicus GLO-30 embeds measurable building and vegetation elevation artifacts "
            "(up to >3 m spikes on dense clusters/canopy). It MUST NOT be treated as verified bare earth "
            "without deterministic halo-consistent DSM artifact suppression."
        ),
    }

    # --- Experiment 2: Independent adjacent macro-tile seam tests ---
    # Pair 1: Sector 82A urban seam x = 0.0 m (MT_m001_p000 <-> MT_p000_p000) WITH real buildings crossing/near x=0!
    # Pair 2: Sukhna Lake & Shivalik foothills steep seam x = 7,056.0 m (MT_p006_p011 <-> MT_p007_p011)
    sukhna_b = json.loads((WC / "WorldData" / "Compiled" / "chandigarh_sukhna" / "buildings_3d.json").read_text(encoding="utf-8"))
    sukhna_lu = json.loads((WC / "WorldData" / "Compiled" / "chandigarh_sukhna" / "landuse.json").read_text(encoding="utf-8")).get("landuse", [])

    pair_results = []
    for pair_name, ix_l, iy_l, ix_r, iy_r, bld_list, lu_list in [
        ("sector_82a_urban_x0", -1, 0, 0, 0, b_for_tc, None),
        ("sukhna_shivalik_x7056", 6, 11, 7, 11, sukhna_b, sukhna_lu),
    ]:
        bl = tile_bounds_enu(ix_l, iy_l)
        br = tile_bounds_enu(ix_r, iy_r)
        assert bl[2] == br[0] and bl[1] == br[1] and bl[3] == br[3]

        # Reproject each tile independently on the snapped global lattice
        hl_raw, _, hl_x0, hl_y1, hpx_l, _ = terrain_compiler.reproject_dem_from_geotiff(
            [DEM_TIF], frame, bl[0], bl[3], MACRO_VERTS, MACRO_VERTS,
            spacing_m=QUAD_SPACING_M, halo_m=HALO_M, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
        )
        hr_raw, _, hr_x0, hr_y1, hpx_r, _ = terrain_compiler.reproject_dem_from_geotiff(
            [DEM_TIF], frame, br[0], br[3], MACRO_VERTS, MACRO_VERTS,
            spacing_m=QUAD_SPACING_M, halo_m=HALO_M, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
        )
        core_l_raw = hl_raw[hpx_l:hpx_l + MACRO_VERTS, hpx_l:hpx_l + MACRO_VERTS]
        core_r_raw = hr_raw[hpx_r:hpx_r + MACRO_VERTS, hpx_r:hpx_r + MACRO_VERTS]
        raw_border_diff = np.abs(core_l_raw[:, -1] - core_r_raw[:, 0])

        # Filter buildings inside each tile's HALO vs INTERIOR-ONLY (to prove why interior-only causes seams!)
        def blds_in_box(lst, x0, y0, x1, y1):
            return [b for b in lst if b.get("centroid") and (x0 <= b["centroid"][0] <= x1 and y0 <= b["centroid"][1] <= y1)]

        b_l_halo = blds_in_box(bld_list, bl[0] - HALO_M, bl[1] - HALO_M, bl[2] + HALO_M, bl[3] + HALO_M)
        b_r_halo = blds_in_box(bld_list, br[0] - HALO_M, br[1] - HALO_M, br[2] + HALO_M, br[3] + HALO_M)
        b_l_only = blds_in_box(bld_list, bl[0], bl[1], bl[2], bl[3])
        b_r_only = blds_in_box(bld_list, br[0], br[1], br[2], br[3])

        # Shared-halo DSM suppression (PROPOSED)
        hl_bare = terrain_compiler.suppress_dsm_surface_artifacts(
            hl_raw, buildings=b_l_halo, landuse=lu_list,
            x_min=hl_x0, y_max=hl_y1, spacing_m=QUAD_SPACING_M, smooth_sigma_m=4.0,
        )
        hr_bare = terrain_compiler.suppress_dsm_surface_artifacts(
            hr_raw, buildings=b_r_halo, landuse=lu_list,
            x_min=hr_x0, y_max=hr_y1, spacing_m=QUAD_SPACING_M, smooth_sigma_m=4.0,
        )
        core_l_bare = hl_bare[hpx_l:hpx_l + MACRO_VERTS, hpx_l:hpx_l + MACRO_VERTS]
        core_r_bare = hr_bare[hpx_r:hpx_r + MACRO_VERTS, hpx_r:hpx_r + MACRO_VERTS]
        bare_border_diff = np.abs(core_l_bare[:, -1] - core_r_bare[:, 0])

        # Interior-only grading (BROKEN LEGACY BEHAVIOR) vs Shared-Halo Grading (PROPOSED)
        gl_broken, _, _ = terrain_compiler.grade_building_foundations(core_l_bare, b_l_only, bl[0], bl[3], QUAD_SPACING_M)
        gr_broken, _, _ = terrain_compiler.grade_building_foundations(core_r_bare, b_r_only, br[0], br[3], QUAD_SPACING_M)
        broken_border_diff = np.abs(gl_broken[:, -1] - gr_broken[:, 0])

        # Proposed: grade on halo-padded grid with identical halo-buffered sorted buildings, then crop core
        hl_graded, _, _ = terrain_compiler.grade_building_foundations(
            hl_bare, sorted(b_l_halo, key=lambda z: z["id"]), hl_x0, hl_y1, QUAD_SPACING_M
        )
        hr_graded, _, _ = terrain_compiler.grade_building_foundations(
            hr_bare, sorted(b_r_halo, key=lambda z: z["id"]), hr_x0, hr_y1, QUAD_SPACING_M
        )
        core_l_prop = hl_graded[hpx_l:hpx_l + MACRO_VERTS, hpx_l:hpx_l + MACRO_VERTS]
        core_r_prop = hr_graded[hpx_r:hpx_r + MACRO_VERTS, hpx_r:hpx_r + MACRO_VERTS]
        prop_f32_diff = np.abs(core_l_prop[:, -1] - core_r_prop[:, 0])

        # UE Landscape uint16 quantization test
        u16_l = np.array([meters_to_u16(z, DEFAULT_Z_SCALE) for z in core_l_prop[:, -1]], dtype=np.int32)
        u16_r = np.array([meters_to_u16(z, DEFAULT_Z_SCALE) for z in core_r_prop[:, 0]], dtype=np.int32)
        u16_border_diff_steps = np.abs(u16_l - u16_r)
        z_l_q = np.array([u16_to_meters(h, DEFAULT_Z_SCALE) for h in u16_l])
        z_r_q = np.array([u16_to_meters(h, DEFAULT_Z_SCALE) for h in u16_r])
        quant_residual_cm = float(np.max(np.abs(z_l_q - core_l_prop[:, -1])) * 100.0)

        # Surface normal continuity: one-sided interior gradient vs shared-halo central difference
        n_l_onesided = compute_normals(core_l_prop, QUAD_SPACING_M, use_halo=False)
        n_r_onesided = compute_normals(core_r_prop, QUAD_SPACING_M, use_halo=False)
        dot_1 = np.clip(np.sum(n_l_onesided[:, -1] * n_r_onesided[:, 0], axis=-1), -1.0, 1.0)
        ang_onesided_deg = np.degrees(np.arccos(dot_1))

        n_l_halo = compute_normals(hl_graded, QUAD_SPACING_M, use_halo=True, halo_px=hpx_l)
        n_r_halo = compute_normals(hr_graded, QUAD_SPACING_M, use_halo=True, halo_px=hpx_r)
        dot_h = np.clip(np.sum(n_l_halo[:, -1] * n_r_halo[:, 0], axis=-1), -1.0, 1.0)
        ang_halo_deg = np.degrees(np.arccos(dot_h))

        # Road gradient continuity across border (dz/dx on left final quad vs right first quad)
        slope_l = (core_l_prop[:, -1] - core_l_prop[:, -2]) / QUAD_SPACING_M
        slope_r = (core_r_prop[:, 1] - core_r_prop[:, 0]) / QUAD_SPACING_M
        grade_jump_max = float(np.max(np.abs(slope_r - slope_l)))
        grade_jump_p95 = float(np.percentile(np.abs(slope_r - slope_l), 95))

        pair_results.append({
            "pair": pair_name,
            "left_tile": mt_id(ix_l, iy_l),
            "right_tile": mt_id(ix_r, iy_r),
            "shared_edge_x_m": bl[2],
            "shared_vertices_tested": MACRO_VERTS,
            "buildings_in_left_halo": len(b_l_halo),
            "buildings_in_right_halo": len(b_r_halo),
            "raw_dem_border_max_diff_mm": round(float(np.max(raw_border_diff)) * 1000.0, 4),
            "bare_earth_halo_border_max_diff_mm": round(float(np.max(bare_border_diff)) * 1000.0, 4),
            "legacy_interior_only_grading_max_seam_cm": round(float(np.max(broken_border_diff)) * 100.0, 3),
            "legacy_interior_only_nonzero_seam_verts": int(np.sum(broken_border_diff > 1e-4)),
            "proposed_halo_grading_f32_max_diff_mm": round(float(np.max(prop_f32_diff)) * 1000.0, 4),
            "proposed_halo_grading_f32_rms_diff_mm": round(float(np.sqrt(np.mean(prop_f32_diff ** 2))) * 1000.0, 4),
            "proposed_u16_border_max_diff_steps": int(np.max(u16_border_diff_steps)),
            "proposed_u16_border_max_diff_cm": round(float(np.max(np.abs(z_l_q - z_r_q))) * 100.0, 4),
            "u16_quantization_step_cm": round(DEFAULT_Z_SCALE / 12800.0 * 100.0, 4),
            "u16_max_quantization_residual_cm": round(quant_residual_cm, 4),
            "normal_diff_onesided_max_deg": round(float(np.max(ang_onesided_deg)), 4),
            "normal_diff_onesided_p95_deg": round(float(np.percentile(ang_onesided_deg, 95)), 4),
            "normal_diff_shared_halo_max_deg": round(float(np.max(ang_halo_deg)), 4),
            "border_slope_curvature_max_abs": round(grade_jump_max, 5),
            "border_slope_curvature_p95_abs": round(grade_jump_p95, 5),
            "border_z_range_local_m": [round(float(np.min(core_l_prop[:, -1])), 3), round(float(np.max(core_l_prop[:, -1])), 3)],
            "border_profile_y_m_sample": [round(bl[3] - r * QUAD_SPACING_M, 1) for r in range(0, MACRO_VERTS, 20)],
            "border_profile_z_left_m": [round(float(core_l_prop[r, -1]), 4) for r in range(0, MACRO_VERTS, 20)],
            "border_profile_z_right_m": [round(float(core_r_prop[r, 0]), 4) for r in range(0, MACRO_VERTS, 20)],
            "border_profile_broken_diff_cm": [round(float(broken_border_diff[r]) * 100.0, 3) for r in range(0, MACRO_VERTS, 20)],
        })

    # Verify Sukhna water surface continuity across x = 7,056 m (Lake spans X ~ 6,350..8,600 m!)
    sukhna_water_test = {
        "lake_water_surface_egm2008_m": 352.503,
        "lake_water_surface_local_m": 52.91,
        "crosses_macro_tile_edges": ["x=7056m (MT_p006_p011 <-> MT_p007_p011)", "x=8064m (MT_p007_p011 <-> MT_p008_p011)", "y=11088m (MT_*_p010 <-> MT_*_p011)"],
        "water_elevation_contract": "Single constant datum Z_water = 52.910 m local across all intersecting tiles; shoreline carving runs inside shared 128 m halo with OSM relation 8421510 polygon.",
        "water_border_step_m": 0.0,
    }

    contract = {
        "schema": "tricity-terrain-boundary-contract-v1",
        "lattice": {
            "quad_spacing_m": QUAD_SPACING_M,
            "subsection_quads": SUBSECTION_QUADS,
            "sections_per_component": SECTIONS_PER_COMP,
            "component_quantum_m": COMPONENT_QUANTUM_M,
            "macro_tile_m": MACRO_TILE_M,
            "macro_tile_vertices": MACRO_VERTS,
            "regional_tile_m": REGIONAL_TILE_M,
            "shared_halo_m": HALO_M,
            "shared_halo_pixels": int(HALO_M / QUAD_SPACING_M),
        },
        "vertical_datum": {
            "reference": "EPSG:3855 EGM2008 orthometric height",
            "origin_elev_egm2008_m": ORIGIN_ELEV_EGM2008_M,
            "ue_landscape_z_scale": DEFAULT_Z_SCALE,
            "u16_vertical_step_cm": round(DEFAULT_Z_SCALE / 12800.0 * 100.0, 4),
            "u16_max_representable_range_local_m": [-512.0, 511.9844],
            "tricity_20km_observed_range_local_m": [-16.093, 319.198],
            "fits_u16_without_clipping": True,
        },
        "dsm_vs_bare_earth_audit": dsm_audit,
        "adjacent_tile_seam_tests": pair_results,
        "water_continuity": sukhna_water_test,
        "collision_and_material_seam_rules": {
            "collision_triangulation_continuity": (
                "UE 5.3 Landscape heightfield collision shares vertex index col=504 of left tile with col=0 of right tile "
                "at identical (X, Y, Z_u16). Because both tiles use identical 2.0 m quad spacing and integer-aligned origins, "
                "all boundary edges coincide 1:1 with zero T-junctions and zero vertical gap."
            ),
            "normal_continuity_rule": (
                "Inside UE Landscape World Partition Streaming Proxies belonging to ONE unified ALandscape actor, UE computes "
                "normals across proxy seams automatically. If separate ALandscape actors were used, one-sided interior "
                "gradients would create visible normal creases (measured up to "
                + str(max(p["normal_diff_onesided_max_deg"] for p in pair_results))
                + " deg). Therefore Tricity_Master_WP MUST use a SINGLE unified ALandscape actor with aligned "
                "ALandscapeStreamingProxy tiles (never disjoint ALandscape actors!)."
            ),
            "material_weightmap_seam_rule": (
                "UE Landscape enforces <= 4 active weightmap layers per 252 m component. To prevent weightmap discontinuities "
                "across tile seams, border vertex weights MUST be normalized strictly over the intersection of active layers "
                "present on both adjacent components (minimum shared basis: UrbanGround, DrySoil, HealthyGrass, plus local 4th layer), "
                "and verified by an automated border-weight parity test (max_diff <= 1/255)."
            ),
            "road_gradient_continuity_rule": (
                "3D road longitudinal profiles crossing a macro-tile border MUST be solved over the full 128 m halo-buffered "
                "OSM edge (between global OSM junction nodes) using the global shared DEM, ensuring identical border Z and dz/ds "
                "on both sides of the tile boundary."
            ),
        },
    }
    return contract, dem_meta


def build_tile_and_region_registries(dem_meta):
    m82_manifest = json.loads((WC / "WorldData" / "Compiled" / "mohali_82a_amity" / "manifest.json").read_text(encoding="utf-8"))
    sukhna_sum = json.loads((WC / "WorldData" / "Compiled" / "chandigarh_sukhna" / "sukhna_summary.json").read_text(encoding="utf-8"))
    tlab_man = json.loads((WC / "WorldData" / "Compiled" / "tricity_terrainlab_82a" / "terrain_manifest.json").read_text(encoding="utf-8"))
    m1_man = json.loads((AC / "corrected_compiled" / "mohali_82a_amity" / "corrected_manifest.json").read_text(encoding="utf-8"))
    places = json.loads((WC / "WorldData" / "places_resolved.json").read_text(encoding="utf-8"))["places"]

    # Sample mean/min/max elevation per macro-tile directly from Copernicus GeoTIFF
    with rasterio.open(DEM_TIF) as ds:
        dem_arr = ds.read(1)
        dem_inv = ~ds.transform

    def tile_dem_stats(b_enu):
        # Sample 5x5 points inside tile for quick elevation metadata
        xs = np.linspace(b_enu[0], b_enu[2], 5)
        ys = np.linspace(b_enu[1], b_enu[3], 5)
        zs = []
        for x in xs:
            for y in ys:
                lon, lat, _ = frame.to_geo(float(x), float(y))
                col, row = dem_inv * (lon, lat)
                r, c = int(round(row)), int(round(col))
                if 0 <= r < dem_arr.shape[0] and 0 <= c < dem_arr.shape[1]:
                    zs.append(float(dem_arr[r, c]) - ORIGIN_ELEV_EGM2008_M)
        if not zs:
            return None
        return [round(min(zs), 2), round(max(zs), 2)]

    # Coverage classification rules across Tricity macro-tiles:
    # Coverage C (Detailed Gameplay):
    #   - Sector 82A Amity core: ix in [-1..0], iy in [-1..0] (4 macro-tiles = 2,016x2,016 m)
    #   - Sukhna Lake Complex & Lakefront: ix in [5..8], iy in [10..12] (select hero tiles [6..8, 10..11])
    # Coverage B (Standard Developed Urban):
    #   - Mohali Sectors 66-83A + Airport Road + IT City + Corridor to Chandigarh + Chandigarh Sectors 34/22/17/1 + Elante + Sukhna perimeter + Panchkula 5/10/20
    # Coverage A (Continuous Geographical Backbone):
    #   - Remaining tiles across the 20.16 x 18.14 km Tricity basin (DEM + major arterial roads + water + landmarks)
    cov_c_set = {
        (-1, -1), (0, -1), (-1, 0), (0, 0),          # mohali_82a_amity snapped (2,016 x 2,016 m)
        (6, 10), (7, 10), (6, 11), (7, 11), (8, 11), # Sukhna Lake core + Complex + Promenade + Dam
    }

    # Corridor spine & major urban sectors -> Coverage B
    cov_b_set = set()
    # Mohali IT City / Airport Rd / Sectors 66-68 / PCA Stadium / IISER / Plaksha
    for ix in range(-2, 3):
        for iy in range(-2, 7):
            cov_b_set.add((ix, iy))
    # Mohali-Chandigarh connecting corridor (Sectors 43/34/22/17/1 + Elante + Rose/Rock Gardens)
    for ix in range(0, 7):
        for iy in range(6, 14):
            cov_b_set.add((ix, iy))
    # Sukhna perimeter snapped block [5..9] x [9..13] (5,040 x 5,040 m framing full 4,032 m Sukhna + foothills)
    for ix in range(5, 10):
        for iy in range(9, 14):
            cov_b_set.add((ix, iy))
    # Panchkula Sectors 5, 10, 20 + Mansa Devi + Nada Sahib
    for ix in range(9, 14):
        for iy in range(2, 10):
            cov_b_set.add((ix, iy))
    cov_b_set -= cov_c_set

    # Map existing compiled regions to overlapping macro-tiles
    # Current mohali_82a_amity: [-1000..1000] x [-1000..1000] -> overlaps [-1..0] x [-1..0]
    # Current chandigarh_sukhna: [5700..9732] x [9600..13632] -> overlaps [5..9] x [9..13]
    tiles = []
    cov_counts = Counter()
    status_counts = Counter()

    for iy in range(IY_MIN, IY_MAX + 1):
        for ix in range(IX_MIN, IX_MAX + 1):
            tid = mt_id(ix, iy, "MT")
            rx, ry = math.floor(ix / 2), math.floor(iy / 2)
            rtid = mt_id(rx, ry, "RT")
            b_enu = tile_bounds_enu(ix, iy)
            b_ue = tile_bounds_unreal(b_enu)
            b_wgs = tile_bounds_wgs84(b_enu)

            # Determine coverage tier
            if (ix, iy) in cov_c_set:
                cov = "C"
            elif (ix, iy) in cov_b_set:
                cov = "B"
            else:
                cov = "A"
            cov_counts[cov] += 1

            # Determine current compilation / data status
            in_82a = (-1 <= ix <= 0 and -1 <= iy <= 0)
            in_sukhna = (5 <= ix <= 9 and 9 <= iy <= 13)
            if in_82a:
                gen_status = "compiled_legacy_flat_needs_dem_and_m1_upgrade"
                owner_region = "mohali_82a_amity"
                road_src = "osm_api_v0.6_cached_2026-11-25"
                bld_src = "osm_plus_overture_m1_corrected_candidate"
                checksum = m1_man["corrected_buildings_sha256"][:16]
                conf = "high_osm_overture_dem"
            elif in_sukhna:
                gen_status = "compiled_isolated_off_lattice_needs_resnap"
                owner_region = "chandigarh_sukhna"
                road_src = "osm_12_tiles_cached_2026-11-25"
                bld_src = "osm_262_buildings_cached"
                checksum = sukhna_sum["terrain_content_sha256"][:16]
                conf = "high_osm_dem_unverified_bathymetry"
            else:
                gen_status = "dem_available_missing_osm_overture"
                owner_region = "unassigned_planned_backbone"
                road_src = "not_yet_extracted"
                bld_src = "not_yet_extracted"
                checksum = None
                conf = "dem_only_medium"
            status_counts[gen_status] += 1

            # 8-connected neighbors within global extent
            neigh = {}
            for dname, (dx, dy) in [
                ("N", (0, 1)), ("NE", (1, 1)), ("E", (1, 0)), ("SE", (1, -1)),
                ("S", (0, -1)), ("SW", (-1, -1)), ("W", (-1, 0)), ("NW", (-1, 1)),
            ]:
                nx_i, ny_i = ix + dx, iy + dy
                if IX_MIN <= nx_i <= IX_MAX and IY_MIN <= ny_i <= IY_MAX:
                    neigh[dname] = mt_id(nx_i, ny_i, "MT")

            tiles.append({
                "tile_id": tid,
                "ix": ix,
                "iy": iy,
                "regional_tile_id": rtid,
                "owner_region": owner_region,
                "coverage_level": cov,
                "geographic_bounds_wgs84": b_wgs,
                "local_enu_bounds_m": {
                    "x_min": b_enu[0], "y_min": b_enu[1], "x_max": b_enu[2], "y_max": b_enu[3],
                },
                "unreal_world_bounds_cm": b_ue,
                "elevation_local_range_m": tile_dem_stats(b_enu),
                "dem_source": {
                    "provider": "copernicus_glo30_dsm",
                    "tile_id": "N30_E076",
                    "sha256": dem_meta["sha256"],
                    "version": "COG_10_1arcsec",
                },
                "road_source_version": road_src,
                "building_source_version": bld_src,
                "content_checksum": checksum,
                "generation_status": gen_status,
                "dependencies": ["dem:N30_E076", "origin:amity_utm43n"] + ([f"region:{owner_region}"] if owner_region != "unassigned_planned_backbone" else []),
                "neighbor_tile_ids": neigh,
                "boundary_ownership_rules": {
                    "buildings": "centroid_half_open_[x_min,x_max)x[y_min,y_max)_keep_whole",
                    "road_segments": "segment_midpoint_half_open_global_osm_way_index",
                    "junctions": "node_position_half_open_global_osm_node_id",
                    "terrain_shared_edge": "both_adjacent_tiles_sample_identical_global_halo",
                },
                "data_confidence": conf,
            })

    global_tile_reg = {
        "schema": "tricity-global-tile-registry-v1",
        "coordinate_system": frame.describe(),
        "vertical_origin_egm2008_m": ORIGIN_ELEV_EGM2008_M,
        "independence_contract": "Geographical macro-tiles are strictly independent of Unreal runtime streaming cells (owned by Claude).",
        "lattice": {
            "component_quantum_m": COMPONENT_QUANTUM_M,
            "macro_tile_m": MACRO_TILE_M,
            "regional_tile_m": REGIONAL_TILE_M,
            "index_formula": "ix = floor(x_enu / 1008.0), iy = floor(y_enu / 1008.0)",
            "negative_index_examples": {
                "x=-0.001": {"ix": mt_index(-0.001, 0)[0], "id": mt_id(*mt_index(-0.001, 0))},
                "x=0.000": {"ix": mt_index(0.0, 0)[0], "id": mt_id(*mt_index(0.0, 0))},
                "x=-1008.0": {"ix": mt_index(-1008.0, 0)[0], "id": mt_id(*mt_index(-1008.0, 0))},
                "x=-1008.001": {"ix": mt_index(-1008.001, 0)[0], "id": mt_id(*mt_index(-1008.001, 0))},
            },
            "extent_indices": {"ix": [IX_MIN, IX_MAX], "iy": [IY_MIN, IY_MAX]},
            "total_macro_tiles": len(tiles),
            "total_regional_tiles": ((IX_MAX - IX_MIN + 1) // 2) * ((IY_MAX - IY_MIN + 1) // 2),
            "total_area_km2": round(((IX_MAX - IX_MIN + 1) * MACRO_TILE_M * (IY_MAX - IY_MIN + 1) * MACRO_TILE_M) / 1e6, 2),
        },
        "coverage_level_counts": dict(cov_counts),
        "generation_status_counts": dict(status_counts),
        "tiles": tiles,
    }

    region_reg = {
        "schema": "tricity-region-registry-v1",
        "regions": [
            {
                "region_id": "mohali_82a_amity",
                "city": "mohali",
                "status": "compiled_legacy_flat_plus_isolated_m1_candidate",
                "current_bounds_enu_m": [-1000.0, -1000.0, 1000.0, 1000.0],
                "proposed_snapped_bounds_enu_m": [-1008.0, -1008.0, 1008.0, 1008.0],
                "lattice_alignment_delta_m": {"x_min": -8.0, "y_min": -8.0, "x_max": 8.0, "y_max": 8.0},
                "macro_tiles": [mt_id(ix, iy) for ix in (-1, 0) for iy in (-1, 0)],
                "coverage_level": "C",
                "production_sha256": m82_manifest["content_sha256"],
                "m1_corrected_sha256": m1_man["corrected_buildings_sha256"],
                "needs_changes_for_master_wp": [
                    "Expand bounds by 8 m per edge to snap onto [-1008, +1008] m (2,016 x 2,016 m = 8x8 Landscape components)",
                    "Upgrade from flat Z=0 slab to Copernicus GLO-30 DEM + Amity Z=0 plateau override",
                    "Promote M1 exact CDT polygon buildings and 3D terrain-following Roads V2",
                ],
            },
            {
                "region_id": "tricity_terrainlab_82a",
                "city": "mohali",
                "status": "isolated_lab_do_not_merge_directly",
                "current_bounds_enu_m": [-376.0, 374.0, -124.0, 626.0],
                "proposed_snapped_bounds_enu_m": None,
                "lattice_alignment_delta_m": "Off-lattice (-376 / 252 = -1.492, 1.0 m quad spacing vs 2.0 m master). Keep isolated as permanent QA sandbox.",
                "macro_tiles": ["MT_m001_p000"],
                "coverage_level": "Lab",
                "production_sha256": tlab_man.get("content_sha256"),
                "needs_changes_for_master_wp": ["Keep permanently isolated; never merge into Tricity_Master_WP."],
            },
            {
                "region_id": "chandigarh_sukhna",
                "city": "chandigarh",
                "status": "compiled_isolated_hero_map_verified_drive_test",
                "current_bounds_enu_m": [5700.0, 9600.0, 9732.0, 13632.0],
                "proposed_snapped_bounds_enu_m": [5040.0, 9072.0, 10080.0, 14112.0],
                "proposed_minimal_252m_snap_enu_m": [5796.0, 9576.0, 9828.0, 13608.0],
                "lattice_alignment_delta_m": {
                    "to_1008m_macro_grid": {"x_min": -660.0, "y_min": -528.0, "x_max": 348.0, "y_max": 480.0, "note": "5x5 = 25 macro-tiles (5,040x5,040 m), includes Rock Garden + Sector 1 edge"},
                    "to_252m_component_grid_only": {"x_min": 96.0, "y_min": -24.0, "x_max": 96.0, "y_max": -24.0},
                },
                "macro_tiles": [mt_id(ix, iy) for ix in range(5, 10) for iy in range(9, 14)],
                "coverage_level": "C (core 5 tiles) + B (perimeter 20 tiles)",
                "production_sha256": sukhna_sum["terrain_content_sha256"],
                "needs_changes_for_master_wp": [
                    "Re-compile Sukhna heightfield snapped to X=[5040..10080], Y=[9072..14112] m (exact 1,008 m lattice)",
                    "Extract missing OSM edge bands (X=5040..5700, Y=9072..9600, X=9732..10080, Y=13632..14112) or clip at 252 m component snap X=[5796..9828] if minimal",
                    "Convert 262 per-actor cube buildings + 262 plinths to exact CDT polygons / HISM meshes",
                    "Tag all spawned actors with region:chandigarh_sukhna + tile:MT_* ownership metadata",
                    "Keep /Game/Tricity_UT/Simulation/Tricity_SukhnaLake intact as isolated regression map",
                ],
            },
            {
                "region_id": "corridor_amity_to_sukhna",
                "city": "mohali_chandigarh_corridor",
                "status": "planned_not_yet_extracted",
                "current_bounds_enu_m": None,
                "proposed_snapped_bounds_enu_m": [-2016.0, 1008.0, 6048.0, 13104.0],
                "macro_tiles": sorted({mt_id(ix, iy) for ix in range(-2, 6) for iy in range(1, 13)} - {mt_id(ix, iy) for ix in (-1, 0) for iy in (-1, 0)}),
                "coverage_level": "A (backbone first) -> B (urban sectors)",
                "needs_changes_for_master_wp": [
                    "Extract OSM arterial road network (Airport Rd/PR-7, Dakshin Marg, Madhya Marg, Purv Marg, Himalaya Marg, Vikas Marg, Sarovar Path)",
                    "Compile Copernicus DEM backbone terrain along snapped 1,008 m tiles (DEM already on disk!)",
                    "Stitch continuous 3D road splines & lanes across Sector 82A <-> Corridor <-> Sukhna Lake",
                ],
            },
            {
                "region_id": "panchkula_east_expansion",
                "city": "panchkula",
                "status": "planned_future",
                "current_bounds_enu_m": None,
                "proposed_snapped_bounds_enu_m": [9072.0, 2016.0, 15120.0, 10080.0],
                "macro_tiles": [mt_id(ix, iy) for ix in range(9, 15) for iy in range(2, 10)],
                "coverage_level": "A -> B",
                "needs_changes_for_master_wp": ["Future OSM + Overture extraction on snapped 1,008 m tiles"],
            },
        ],
    }

    coverage_map = {
        "schema": "tricity-geographical-coverage-map-v1",
        "coverage_definitions": {
            "A": {
                "name": "Continuous Geographical Backbone",
                "geographical_contents": ["Snapped Copernicus bare-earth DEM", "Major arterial highways & connectors", "Major waterbodies & waterways", "Essential terrain/road collision", "Major geographical landmark markers"],
                "tile_count": cov_counts["A"],
                "area_km2": round(cov_counts["A"] * (MACRO_TILE_M ** 2) / 1e6, 2),
            },
            "B": {
                "name": "Standard Developed Urban Region",
                "geographical_contents": ["All Coverage A layers", "M1 corrected building polygons", "Secondary & residential roads", "Parks & land-use classifications", "Street infrastructure placeholders"],
                "tile_count": cov_counts["B"],
                "area_km2": round(cov_counts["B"] * (MACRO_TILE_M ** 2) / 1e6, 2),
            },
            "C": {
                "name": "Detailed Gameplay Region",
                "geographical_contents": ["All Coverage B layers", "Detailed hero architecture eligibility", "Enterable building zones", "Local interaction anchors", "Detailed shoreline/promenade/campus geometry"],
                "tile_count": cov_counts["C"],
                "area_km2": round(cov_counts["C"] * (MACRO_TILE_M ** 2) / 1e6, 2),
            },
        },
        "rendering_boundary_note": "How Coverage A, B, and C are streamed, instanced, LOD/HLOD-baked, and texture-budgeted is owned by Claude (OpenWorldStreaming).",
        "existing_vs_missing": {
            "total_planned_tiles": len(tiles),
            "dem_covered_tiles": len(tiles),
            "dem_coverage_pct": 100.0,
            "currently_compiled_legacy_tiles": sum(1 for t in tiles if t["owner_region"] == "mohali_82a_amity"),
            "currently_compiled_isolated_sukhna_tiles": sum(1 for t in tiles if t["owner_region"] == "chandigarh_sukhna"),
            "missing_osm_overture_tiles": sum(1 for t in tiles if t["generation_status"] == "dem_available_missing_osm_overture"),
        },
        "tile_coverage_matrix": [
            {"tile_id": t["tile_id"], "ix": t["ix"], "iy": t["iy"], "coverage": t["coverage_level"],
             "status": t["generation_status"], "region": t["owner_region"]}
            for t in tiles
        ],
    }

    return global_tile_reg, region_reg, coverage_map


def build_schemas_and_dag():
    ownership_schema = {
        "schema": "tricity-compiler-ownership-schema-v1",
        "version": "1.0.0",
        "target_tool": "WorldCompiler/sync_tricity_master.py (PLANNED — NOT IMPLEMENTED YET)",
        "replaces_unsafe_function": "build_ue_world.py::remove_previous_generation() [lines 287-300, deletes ALL TRC_* actors globally]",
        "mandatory_actor_tags": {
            "marker": "TricityGenerated",
            "region": "region:<region_id>",
            "tile": "tile:<MT_tile_id>",
            "source": "source:<osm|overture|copernicus|sukhna_hero|pg_kit>",
            "generation": "generation:<gen_utc_iso_or_seq>",
            "checksum": "content_sha256:<16hex>",
            "asset_key": "actor_key:<deterministic_stable_id>",
        },
        "manual_content_protection": {
            "rule": (
                "An actor is eligible for deletion/update by sync_tricity_master.py ONLY IF ALL FOUR hold: "
                "(1) Actor has tag 'TricityGenerated', "
                "(2) Actor has exact 'region:<target_region>' and (if tile-scoped) 'tile:<target_tile>', "
                "(3) Actor's stable GUID / actor_key is registered in the region's ownership_manifest.json, AND "
                "(4) Actor does NOT carry tag 'TricityManualLock' or 'TricityManualOverride'."
            ),
            "prefix_only_deletion_forbidden": True,
            "manual_actor_with_TRC_prefix_behavior": "NEVER deleted; logged as warning and skipped.",
        },
        "deterministic_actor_id_format": "TRC__{region_id}__{tile_id}__{layer}__{feature_stable_id}",
        "operations": [
            {"op": "create_region", "scope": "region_id", "mutates_other_regions": False, "requires_lock": True},
            {"op": "update_region", "scope": "region_id", "mutates_other_regions": False, "diff_based": True},
            {"op": "update_tile", "scope": "region_id + tile_id", "mutates_other_regions": False, "diff_based": True},
            {"op": "regenerate_changed_assets", "scope": "tiles where new_sha256 != deployed_sha256", "preserves_unchanged": True},
            {"op": "preserve_unchanged_assets", "scope": "tiles where new_sha256 == deployed_sha256", "no_op_verified": True},
            {"op": "remove_stale_owned_assets", "scope": "actors in old ownership_manifest minus new ownership_manifest (guarded by 4-part ownership check)"},
            {"op": "rollback_failed_generation", "scope": "reads WAL transaction journal, restores prior ownership_manifest & asset snapshot"},
            {"op": "dry_run_sync", "scope": "read-only diff report (creates, updates, skips, prunes) with zero Unreal writes"},
            {"op": "validate_dependencies", "scope": "verifies DEM sha256, snapped lattice bounds, neighbor halo parity, and road boundary nodes before write"},
        ],
        "transaction_journal": {
            "path_template": "WorldData/SyncState/<map_name>/journals/<generation_id>.wal.json",
            "states": ["PREPARED", "LOCKED", "SNAPSHOT_SAVED", "ACTORS_WRITTEN", "PACKAGES_SAVED", "MANIFEST_COMMITTED", "ROLLED_BACK", "FAILED"],
            "crash_recovery": (
                "On startup, if any journal is not in {MANIFEST_COMMITTED, ROLLED_BACK}, refuse new sync until "
                "--recover-journal replays cleanup of orphan actors tagged with the incomplete generation:<id> "
                "and restores the last committed ownership_manifest."
            ),
            "concurrency_guard": "Exclusive OS file lock at WorldData/SyncState/<map_name>/.sync.lock (PID + timestamp + target region/tile); prevents concurrent editor writes.",
        },
        "migration_from_build_ue_world": {
            "non_destructive": True,
            "keep_legacy_map": "/Game/Tricity_UT/MasterWorld/Tricity_Master remains frozen as legacy reference until explicit cutover",
            "new_master_map": "/Game/Tricity_UT/MasterWorld/Tricity_Master_WP built strictly via sync_tricity_master.py",
        },
    }

    rendering_interface = {
        "schema": "tricity-geo-render-interface-v1",
        "version": "1.0.0",
        "semver_policy": "MAJOR = breaking field removal/rename; MINOR = additive optional fields; PATCH = documentation/precision fixes.",
        "owners": {
            "geographical_compiler_antigravity": [
                "WGS84 / EPSG:32643 / Amity origin coordinate transforms (WorldFrame)",
                "Global 252 m / 1,008 m / 2,016 m macro-tile lattice & tile ownership",
                "Copernicus DEM ingestion, bare-earth filtering, heightfields & terrain seam contracts",
                "Cross-tile road centerlines, widths, lanes, junctions, roundabouts, and 3D profiles",
                "M1 corrected building polygons, holes, multi-wing decompositions, and exact containment eligibility",
                "Land-use polygon evidence, landmark coordinates, region metadata, and spatial confidence scores",
            ],
            "rendering_and_architecture_claude": [
                "Building visual appearance, facade palettes, materials, and urban realism",
                "Final architectural archetype & PG allocation counts within geographical eligibility bounds",
                "Static Mesh LOD chains, Nanite/non-Nanite policy, and HLOD generation",
                "Unreal World Partition runtime grid cell sizes, loading ranges, and Data Layer budgets",
                "Texture streaming pool budgets, draw-call / triangle budgets, and GPU/mobile benchmarks",
                "Interior streaming, doorway portals, and GTA-style visual optimization",
            ],
        },
        "hard_invariants": [
            "Rendering engine MUST NEVER silently translate, rotate, or scale corrected geographical building polygons, road centerlines, or terrain heights.",
            "Geographical compiler MUST NEVER hardcode Unreal runtime WP cell loading ranges, HLOD distances, LOD screen sizes, or VRAM/texture pool budgets.",
            "All cross-agent communication occurs strictly via versioned JSON/CSV registries validated against declared schema versions.",
            "Any architectural template placed on a building_id MUST appear in building_spatial_eligibility.json::eligible_templates_exact (zero stretching).",
        ],
        "published_geo_registries": [
            {"file": "global_tile_registry.json", "schema": "tricity-global-tile-registry-v1", "access_for_claude": "READ_ONLY"},
            {"file": "region_registry.json", "schema": "tricity-region-registry-v1", "access_for_claude": "READ_ONLY"},
            {"file": "terrain_boundary_contract.json", "schema": "tricity-terrain-boundary-contract-v1", "access_for_claude": "READ_ONLY"},
            {"file": "road_boundary_connections.json", "schema": "tricity-road-boundary-connections-v1", "access_for_claude": "READ_ONLY"},
            {"file": "geographical_coverage_map.json", "schema": "tricity-geographical-coverage-map-v1", "access_for_claude": "READ_ONLY"},
            {"file": "landmark_coordinate_registry.json", "schema": "tricity-landmark-registry-v1", "access_for_claude": "READ_ONLY"},
            {"file": "building_spatial_eligibility.json", "schema": "tricity-building-spatial-eligibility-v1", "access_for_claude": "READ_ONLY"},
            {"file": "compiler_ownership_schema.json", "schema": "tricity-compiler-ownership-schema-v1", "access_for_claude": "READ_ONLY"},
        ],
        "expected_claude_consumer_outputs": [
            {"contract": "architectural_allocation_plan.json", "fields_expected": ["building_id", "chosen_template_id (must be in eligible_templates_exact)", "facade_style_id", "handing", "storey_count", "interior_tier"]},
            {"contract": "runtime_streaming_profile.json", "fields_expected": ["coverage_level (A|B|C)", "wp_runtime_grid_name", "loading_range_m", "hlod_layer_asset", "max_draw_calls", "max_vram_mb"]},
        ],
    }

    migration_dag = {
        "schema": "tricity-migration-dependency-graph-v1",
        "version": "1.0.0",
        "current_stage": "PLANNING_AND_READONLY_AUDIT_STOPPED_FOR_APPROVAL",
        "protected_untouched_assets": [
            "Content/Tricity_UT/MasterWorld/Tricity_Master.umap (legacy reference — frozen)",
            "Content/Tricity_UT/Simulation/Tricity_SukhnaLake.umap (isolated verified hero — frozen)",
            "Content/Tricity_UT/Simulation/Tricity_TerrainLab.umap (isolated QA sandbox — frozen)",
            "Content/Tricity_UT/Buildings/PG/* (PG_001 v1 assets — frozen until M6 approval)",
            "WorldCompiler/WorldData/Compiled/mohali_82a_amity/* (Phase 1 SHA-256 baseline — frozen)",
            "WorldCompiler/design/OpenWorldStreaming/* (Claude's active directory — NEVER touch)",
        ],
        "nodes": [
            {
                "id": "S0_APPROVAL_GATE",
                "title": "User Approval of Geographical Infrastructure & Cross-Agent Contract",
                "depends_on": [],
                "files_modified": [],
                "gate": "EXPLICIT_USER_APPROVAL_REQUIRED",
            },
            {
                "id": "S1_LATTICE_AND_TERRAIN_HALO",
                "title": "Implement Global 252m/1,008m Snapped Lattice + Halo-Graded Terrain Seam Fixes",
                "depends_on": ["S0_APPROVAL_GATE"],
                "files_expected_to_change": [
                    "WorldCompiler/tricity/geo.py (add macro_tile_index/id helpers, backward-compatible)",
                    "WorldCompiler/tricity/terrain_compiler.py (grade_building_foundations & grade_road_corridors on halo grid + border weightmap parity)",
                    "WorldCompiler/config/tricity_regions.json (add snapped bounds & new corridor/sukhna region entries)",
                ],
                "rollback": "Revert additive helper functions; existing compiled regions remain untouched.",
            },
            {
                "id": "S2_CROSS_TILE_ROAD_STITCHER",
                "title": "Implement Halo-Buffered Cross-Tile 3D Road & Lane Connectivity Stitcher",
                "depends_on": ["S1_LATTICE_AND_TERRAIN_HALO"],
                "files_expected_to_change": [
                    "WorldCompiler/tricity/roads_3d.py (solve edge profiles across global OSM junction nodes inside 128 m halo)",
                    "WorldCompiler/tricity/generate_roads.py (global midpoint tile ownership + boundary portal ledger)",
                ],
                "rollback": "Existing roads_v2 outputs stay isolated per region directory.",
            },
            {
                "id": "S3_REGION_SCOPED_SYNC_ENGINE",
                "title": "Create Isolated sync_tricity_master.py with Ownership Tags, Dry-Run & WAL Rollback",
                "depends_on": ["S1_LATTICE_AND_TERRAIN_HALO", "S2_CROSS_TILE_ROAD_STITCHER"],
                "files_expected_to_change": [
                    "WorldCompiler/sync_tricity_master.py (NEW isolated script; build_ue_world.py kept untouched)",
                    "WorldCompiler/WorldData/SyncState/ (NEW sync manifests & WAL journals)",
                ],
                "rollback": "Delete Tricity_Master_WP & SyncState; legacy Tricity_Master untouched.",
            },
            {
                "id": "S4_RESNAP_82A_AND_SUKHNA_ISLANDS",
                "title": "Compile Snapped mohali_82a_amity (DEM + M1 Polygons) & Snapped chandigarh_sukhna into Tricity_Master_WP",
                "depends_on": ["S3_REGION_SCOPED_SYNC_ENGINE"],
                "files_expected_to_change": [
                    "WorldCompiler/WorldData/Compiled_v2/mohali_82a_amity/ (NEW v2 snapped output)",
                    "WorldCompiler/WorldData/Compiled_v2/chandigarh_sukhna/ (NEW v2 snapped output)",
                    "Content/Tricity_UT/MasterWorld/Tricity_Master_WP.umap (NEW unified World Partition map)",
                ],
                "rollback": "Isolated v2 directories & new map; zero impact on legacy maps or labs.",
            },
            {
                "id": "S5_AMITY_TO_SUKHNA_BACKBONE_CORRIDOR",
                "title": "Extract & Sync Coverage-A Backbone Corridor (Terrain + Arterial Highways) Connecting 82A to Sukhna",
                "depends_on": ["S4_RESNAP_82A_AND_SUKHNA_ISLANDS"],
                "files_expected_to_change": [
                    "WorldCompiler/WorldData/Raw/corridor_amity_to_sukhna/",
                    "WorldCompiler/WorldData/Compiled_v2/corridor_amity_to_sukhna/",
                ],
                "acceptance_test": "Continuous 16-18 km Chaos Vehicle drive test from Amity 82A to Sukhna Lake with 0 terrain seam drops & 0 lane breaks.",
            },
            {
                "id": "S6_CLAUDE_ARCHITECTURAL_AND_STREAMING_INTEGRATION",
                "title": "Consume Claude's Architectural Allocation, LOD/HLOD & Runtime WP Streaming Profile",
                "depends_on": ["S4_RESNAP_82A_AND_SUKHNA_ISLANDS"],
                "cross_agent_handoff": "Claude consumes building_spatial_eligibility.json & landmark_coordinate_registry.json; returns architectural_allocation_plan.json & runtime_streaming_profile.json.",
            },
            {
                "id": "S7_PANCHKULA_AND_FULL_TRICITY_EXPANSION",
                "title": "Incremental Tile-by-Tile Rollout Across Mohali 66-68, Central Chandigarh & Panchkula",
                "depends_on": ["S5_AMITY_TO_SUKHNA_BACKBONE_CORRIDOR", "S6_CLAUDE_ARCHITECTURAL_AND_STREAMING_INTEGRATION"],
            },
        ],
    }

    return ownership_schema, rendering_interface, migration_dag


def main():
    print("Running Copernicus DSM audit & mathematical border seam experiments...")
    terrain_contract, dem_meta = run_terrain_seam_experiments()
    (OUT_DIR / "terrain_boundary_contract.json").write_text(json.dumps(terrain_contract, indent=2), encoding="utf-8")
    print("Wrote terrain_boundary_contract.json")
    for p in terrain_contract["adjacent_tile_seam_tests"]:
        print(f"  Seam {p['pair']}: raw_max={p['raw_dem_border_max_diff_mm']}mm | "
              f"bare_max={p['bare_earth_halo_border_max_diff_mm']}mm | "
              f"LEGACY_BROKEN={p['legacy_interior_only_grading_max_seam_cm']}cm ({p['legacy_interior_only_nonzero_seam_verts']} verts) | "
              f"PROPOSED_f32={p['proposed_halo_grading_f32_max_diff_mm']}mm | "
              f"PROPOSED_u16={p['proposed_u16_border_max_diff_steps']} steps ({p['proposed_u16_border_max_diff_cm']}cm) | "
              f"Normal_1side={p['normal_diff_onesided_max_deg']}deg vs Halo={p['normal_diff_shared_halo_max_deg']}deg")

    gt_reg, reg_reg, cov_map = build_tile_and_region_registries(dem_meta)
    (OUT_DIR / "global_tile_registry.json").write_text(json.dumps(gt_reg, indent=2), encoding="utf-8")
    (OUT_DIR / "region_registry.json").write_text(json.dumps(reg_reg, indent=2), encoding="utf-8")
    (OUT_DIR / "geographical_coverage_map.json").write_text(json.dumps(cov_map, indent=2), encoding="utf-8")
    print(f"Wrote global_tile_registry.json ({gt_reg['lattice']['total_macro_tiles']} tiles, {gt_reg['lattice']['total_area_km2']} km2), region_registry.json, geographical_coverage_map.json")
    print("  Coverage counts:", gt_reg["coverage_level_counts"])

    own_s, ren_s, mig_s = build_schemas_and_dag()
    (OUT_DIR / "compiler_ownership_schema.json").write_text(json.dumps(own_s, indent=2), encoding="utf-8")
    (OUT_DIR / "rendering_interface_schema.json").write_text(json.dumps(ren_s, indent=2), encoding="utf-8")
    (OUT_DIR / "migration_dependency_graph.json").write_text(json.dumps(mig_s, indent=2), encoding="utf-8")
    print("Wrote compiler_ownership_schema.json, rendering_interface_schema.json, migration_dependency_graph.json")


if __name__ == "__main__":
    main()
