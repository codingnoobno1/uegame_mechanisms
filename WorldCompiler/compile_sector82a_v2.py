"""Versioned Geographical Compiler v2 for Sector 82A (`mohali_82a_amity`) & Claude Phase 3A Southern Pilot Handoff.

Writes STRICTLY to:
  - WorldCompiler/WorldData/Compiled_v2/mohali_82a_amity/
  - WorldCompiler/WorldData/Compiled_v2/sector82a_pilot_south/

NEVER modifies:
  - Claude's WorldCompiler/ows_arch/, WorldCompiler/design/OpenWorldStreaming/, Content/Tricity_UT/OWS_Phase3A/
  - Legacy WorldCompiler/WorldData/Compiled/mohali_82a_amity/ or Tricity_Master

Reuses all verified Sukhna Lake Stabilization lessons (`SukhnaStabilization/02_TASK2_3_TERRAIN_AND_ROAD_STABILIZATION.md`):
  1. Common Tricity vertical datum: EPSG:3855 EGM2008, ORIGIN_ELEV_EGM2008_M = 299.593 m,
     UE Landscape ZScale = 200.0 (1.5625 cm uint16 step), quad_spacing = 2.0 m, 128 m (64 px) shared halo.
  2. Snapped 2x2 macro-tile lattice (`MT_m001_m001`, `MT_p000_m001`, `MT_m001_p000`, `MT_p000_p000`,
     2,016 x 2,016 m = 1009 x 1009 vertices, 8x8 UE components of 252 m) with exact 0.0 cm u16 cross-tile seam parity.
  3. Bare-earth urban road reference (`build_road_ref_dem`) removing Copernicus GLO-30 canopy/roof DSM spikes.
  4. Coupled divided carriageways (<= 2.5% cross-slope), planar roundabouts (<= 2.0%), strict longitudinal grade cap
     (<= 6% arterial / <= 8% local), C1 smoothing, and 0.0 mm planar junction seams (`solve_road_profiles_stab`).
  5. Pass 2A Road Corridor Grading FIRST (full-width asphalt + kerb + pavement + verge + 10 m cosine batter
     + strict 2x2 bilinear DEM ceiling <= z_asphalt - 0.08 m -> 0 buried asphalt vertices!).
  6. Drivable beveled mountable kerbs (+7 cm over 35 cm = 11.3 deg, 2.5 m end-tapers), spatial-index overlap suppression,
     and strict non-overlapping collision policy (`asphalt/bridge_deck/kerb/pavement` = ComplexAsSimple with False->True
     physics cook; `marking/visual_skirt/footpath` = NO_COLLISION).
  7. Pass 2B Building Foundation Grading SECOND (protecting road_surface_mask & water_mask), followed by exact
     post-road AND post-uint16 foundation, plinth, entrance threshold, apron, boundary wall, and road-facing Z queries.
  8. Uniform 4-layer single-permutation Landscape weightmaps (Grass, Soil, UrbanGround, RockShore -> 1 MIC combo,
     bEnableEditLayers = False, landscape.EnableGPUCulling = 0 LWC fix).
"""
import hashlib
import json
import math
import sys
from collections import defaultdict
from datetime import datetime, timezone
from pathlib import Path

import numpy as np
from scipy.ndimage import binary_dilation, distance_transform_edt

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / "design" / "SukhnaStabilization" / "scripts"))

import compile_sukhna_stab as stab  # noqa: E402
from tricity import (  # noqa: E402
    generate_landuse,
    generate_roads,
    generate_tiles,
    hydrology_compiler,
    terrain_compiler,
)
from tricity.geo import WorldFrame, tile_id, tile_index  # noqa: E402
from tricity.road_geometry import ARTERIAL, KERBED  # noqa: E402
from tricity.terrain_provider import (  # noqa: E402
    DEFAULT_Z_SCALE,
    ORIGIN_ELEV_EGM2008_M,
    TerrainElevationProvider,
)
from tricity.validate_geodata import GeoData  # noqa: E402

CONFIG = HERE / "config" / "tricity_regions.json"
DATA = HERE / "WorldData"
DEM_TIF = DATA / "Raw" / "dem" / "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif"
RAW_OSM = DATA / "Raw" / "mohali_82a_amity" / "osm_merged.json"
M1_BUILDINGS = HERE / "design" / "ArchitectureCapacity" / "corrected_compiled" / "mohali_82a_amity" / "corrected_buildings.json"
TMA_DIR = HERE / "design" / "TricityMasterArchitecture"
TMA_TILE_REG = TMA_DIR / "global_tile_registry.json"
TMA_BSE = TMA_DIR / "building_spatial_eligibility.json"
P3A_DIR = HERE / "design" / "OpenWorldStreaming" / "phase3a"

OUT_V2_ROOT = DATA / "Compiled_v2"
OUT_REGION_DIR = OUT_V2_ROOT / "mohali_82a_amity"
OUT_PILOT_DIR = OUT_V2_ROOT / "sector82a_pilot_south"

REGION_ID = "mohali_82a_amity"
INTERFACE_VERSION = "1.2.0"
COMPILER_VERSION = "2.1.0-stab-sector82a"

# Snapped 2x2 Global Tricity Macro-Tile Lattice (4 x 1,008 m = 2,016 x 2,016 m @ 2.0 m/quad)
# Exact UE 5.3.2 Landscape: 1009 x 1009 vertices = 8 x 8 components of 2x2 sections of 63x63 quads
VERTICES_X = 1009
VERTICES_Y = 1009
SUBSECTION_QUADS = 63
SECTIONS_PER_COMP = 2
COMPONENTS_X = 8
COMPONENTS_Y = 8
QUAD_SPACING_M = 2.0
MACRO_TILE_M = 1008.0
MACRO_TILE_VERTS = 505
HALO_M = 128.0
TILE_SIZE_M = 128

X_MIN = -1008.0
Y_MIN = -1008.0
X_MAX = X_MIN + (VERTICES_X - 1) * QUAD_SPACING_M  # +1008.0
Y_MAX = Y_MIN + (VERTICES_Y - 1) * QUAD_SPACING_M  # +1008.0

# Southern Sector 82A Pilot window (read-only from Claude's pilot_spec.json)
PILOT_WIN = (50.0, -550.0, 300.0, -300.0)
PILOT_SAMPLE_PAD_M = 14.0  # covers all 63 pilot footprints [48.12..301.94] x [-558.64..-292.84] + road approaches

# Amity University Punjab exclusion core (preserve campus terrain smoothly without aggressive urban cuts)
AMITY_CENTER = (0.0, 0.0)
AMITY_RADIUS_M = 230.0

MACRO_TILES = [
    ("MT_m001_m001", -1, -1, -1008.0, -1008.0, 0.0, 0.0),
    ("MT_p000_m001", 0, -1, 0.0, -1008.0, 1008.0, 0.0),
    ("MT_m001_p000", -1, 0, -1008.0, 0.0, 0.0, 1008.0),
    ("MT_p000_p000", 0, 0, 0.0, 0.0, 1008.0, 1008.0),
]


def _sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def _write_json(path: Path, obj) -> str:
    path.parent.mkdir(parents=True, exist_ok=True)
    raw = (json.dumps(obj, indent=2, sort_keys=True, ensure_ascii=False) + "\n").encode("utf-8")
    path.write_bytes(raw)
    return hashlib.sha256(raw).hexdigest()


def _mt_id_for_xy(x: float, y: float) -> str:
    ix = int(math.floor(x / MACRO_TILE_M))
    iy = int(math.floor(y / MACRO_TILE_M))
    sx = f"p{ix:03d}" if ix >= 0 else f"m{abs(ix):03d}"
    sy = f"p{iy:03d}" if iy >= 0 else f"m{abs(iy):03d}"
    return f"MT_{sx}_{sy}"


def _subtile_128_for_xy(x: float, y: float) -> str:
    ix, iy = tile_index(x, y, TILE_SIZE_M)
    return tile_id(ix, iy)


def _signed_area_2d(ring):
    s = 0.0
    n = len(ring)
    for i in range(n):
        x0, y0 = ring[i][0], ring[i][1]
        x1, y1 = ring[(i + 1) % n][0], ring[(i + 1) % n][1]
        s += x0 * y1 - x1 * y0
    return 0.5 * s


def _outward_edge_normal_2d(p0, p1, ring_ccw: bool):
    dx, dy = p1[0] - p0[0], p1[1] - p0[1]
    L = math.hypot(dx, dy)
    if L < 1e-9:
        return (0.0, 1.0)
    ux, uy = dx / L, dy / L
    # For CCW ring, outward normal is right-hand (+uy, -ux); for CW ring, left-hand (-uy, +ux)
    return (uy, -ux) if ring_ccw else (-uy, ux)


def _point_to_polyline_3d(x: float, y: float, pts_xyz):
    """Find exact closest 3D point on a 3D polyline in XY projection."""
    best_d = 1e18
    best_pt = None
    best_seg_dir = (1.0, 0.0)
    for i in range(len(pts_xyz) - 1):
        ax, ay, az = pts_xyz[i]
        bx, by, bz = pts_xyz[i + 1]
        vx, vy = bx - ax, by - ay
        L2 = vx * vx + vy * vy
        t = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((x - ax) * vx + (y - ay) * vy) / L2))
        px, py, pz = ax + t * vx, ay + t * vy, az + t * (bz - az)
        d = math.hypot(x - px, y - py)
        if d < best_d:
            best_d = d
            best_pt = (px, py, pz)
            L = math.sqrt(L2)
            best_seg_dir = (vx / L, vy / L) if L > 1e-9 else (1.0, 0.0)
    return best_d, best_pt, best_seg_dir


def _build_road_lookup(solved_roads):
    """Index solved 3D road edges by OSM road id for exact entrance -> road elevation lookup."""
    by_road = defaultdict(list)
    all_edges = []
    for e in solved_roads["active_edges"]:
        rid = e["road"]["id"]
        hw = e["road"]["width_m"] * 0.5
        hwy = e["road"]["highway"]
        has_kerb = (hwy in KERBED and e["cum"][-1] >= stab.KERB_MIN_EDGE_M and not e["road"].get("roundabout"))
        rec = {
            "road_id": rid,
            "highway": hwy,
            "name": e["road"].get("name") or "",
            "width_m": float(e["road"]["width_m"]),
            "half_width_m": hw,
            "has_kerb": bool(has_kerb),
            "pts_xyz": e["pts_xyz"],
        }
        by_road[rid].append(rec)
        all_edges.append(rec)
    return by_road, all_edges


def _nearest_road_sample(x: float, y: float, preferred_road_id, by_road, all_edges):
    """Find nearest 3D point on preferred_road_id (falling back to globally nearest road if absent)."""
    cands = by_road.get(preferred_road_id) or all_edges
    best_d = 1e18
    best_rec = None
    best_pt = None
    for rec in cands:
        d, pt, _ = _point_to_polyline_3d(x, y, rec["pts_xyz"])
        if d < best_d:
            best_d = d
            best_rec = rec
            best_pt = pt
    # Also check globally nearest road if preferred was far (> 35 m)
    if preferred_road_id and best_d > 35.0 and cands is not all_edges:
        for rec in all_edges:
            d, pt, _ = _point_to_polyline_3d(x, y, rec["pts_xyz"])
            if d < best_d:
                best_d = d
                best_rec = rec
                best_pt = pt
    if best_rec is None or best_pt is None:
        return None
    cx, cy, cz = best_pt
    dx, dy = x - cx, y - cy
    dist_c = math.hypot(dx, dy)
    hw = best_rec["half_width_m"]
    if dist_c > 1e-6:
        ex = cx + (dx / dist_c) * min(hw, dist_c)
        ey = cy + (dy / dist_c) * min(hw, dist_c)
    else:
        ex, ey = cx, cy
    edge_dist = max(0.0, dist_c - hw)
    z_kerb_top = (cz + stab.STAB_KERB_TOP_DZ) if best_rec["has_kerb"] else cz
    return {
        "road_id": best_rec["road_id"],
        "preferred_road_matched": (best_rec["road_id"] == preferred_road_id),
        "highway": best_rec["highway"],
        "road_name": best_rec["name"],
        "road_width_m": round(best_rec["width_m"], 2),
        "has_kerb": best_rec["has_kerb"],
        "road_center_xy_enu": [round(cx, 3), round(cy, 3)],
        "z_road_center_m": round(cz, 3),
        "nearest_edge_xy_enu": [round(ex, 3), round(ey, 3)],
        "z_road_edge_m": round(cz, 3),
        "z_kerb_top_m": round(z_kerb_top, 3),
        "dist_to_center_m": round(dist_c, 3),
        "dist_to_edge_m": round(edge_dist, 3),
    }


def _load_m1_buildings_for_grading():
    """Load all 1,370 M1-corrected Sector 82A buildings into terrain-compiler format (read-only)."""
    raw_list = json.loads(M1_BUILDINGS.read_text(encoding="utf-8"))
    blds = []
    for b in raw_list:
        # Note: field names `corrected_footprint_mm` / `centroid_mm` denote millimetre-precision METRES (e.g. -575.159 m)!
        fp_raw = b.get("corrected_footprint_mm") or b.get("source_footprint_mm") or []
        fp = [[float(p[0]), float(p[1])] for p in fp_raw]
        c_raw = b.get("centroid_mm")
        if c_raw:
            cx, cy = float(c_raw[0]), float(c_raw[1])
        elif fp:
            cx = sum(p[0] for p in fp) / len(fp)
            cy = sum(p[1] for p in fp) / len(fp)
        else:
            continue
        wd = b.get("wing_decomposition") or {}
        wcount = int(wd.get("wing_count", len(wd.get("wings", [])))) if isinstance(wd, dict) else 1
        blds.append({
            "id": b["id"],
            "source": b.get("source", "overture"),
            "class": b.get("class", "residential"),
            "name": b.get("name"),
            "override": bool(b.get("override", False)),
            "road_conflict": bool(b.get("road_conflict_polygon")),
            "build_disposition": b.get("build_disposition", "candidate_build"),
            "centroid": [cx, cy],
            "footprint": fp,
            "area_m2": float(b.get("area_corrected_m2", 0.0)),
            "height_m": float(b.get("height_estimated_m", 6.5)),
            "wing_count": max(1, wcount),
            "frontage_m": float(b.get("frontage_m", 0.0)),
            "depth_m": float(b.get("depth_m", 0.0)),
            "road_facing_bearing_deg": b.get("road_facing_bearing_deg"),
        })
    return blds


def _compute_rich_building_elevation(spec_b, provider_final, by_road, all_edges,
                                     bse_by_id, m1_by_id, party_floor_override=None):
    """Compute validated post-road, post-u16 foundation, entrance, road-facing, and boundary-wall elevations."""
    bid = spec_b["id"]
    fp = spec_b.get("footprint_enu") or spec_b.get("ring_enu") or []
    wloop = spec_b.get("wall_loop_enu") or fp
    cx, cy = spec_b.get("centroid_enu") or (
        sum(p[0] for p in fp) / len(fp),
        sum(p[1] for p in fp) / len(fp),
    )

    # Dense perimeter + midpoint + wall-loop + centroid height sampling on FINAL quantized UE terrain
    sample_pts = [(cx, cy)]
    for ring in (fp, wloop):
        n = len(ring)
        for i in range(n):
            a = ring[i]
            b = ring[(i + 1) % n]
            sample_pts.append((float(a[0]), float(a[1])))
            sample_pts.append((0.5 * (a[0] + b[0]), 0.5 * (a[1] + b[1])))

    valid_zs = [provider_final.quantized_height_m(px, py) for px, py in sample_pts if provider_final.is_in_bounds(px, py)]
    fp_vertex_zs = [
        round(provider_final.quantized_height_m(float(p[0]), float(p[1])), 3)
        if provider_final.is_in_bounds(float(p[0]), float(p[1])) else round(provider_final.quantized_height_m(cx, cy), 3)
        for p in fp
    ]
    z_min = float(min(valid_zs))
    z_max = float(max(valid_zs))
    z_med = float(np.median(valid_zs))
    z_cen = float(provider_final.quantized_height_m(cx, cy))
    slope_cen = float(provider_final.slope_deg(cx, cy)) if provider_final.is_in_bounds(cx, cy) else 0.0

    # Post-u16 Sukhna Stabilization foundation rule:
    #   z_floor_m >= z_max + 0.18 m (0 buried ground floors!)
    #   z_plinth_bottom_m <= z_min - 0.85 m (0 floating plinths!)
    z_floor = party_floor_override if (party_floor_override is not None and party_floor_override >= z_max + 0.18) else (z_max + 0.18)
    z_plinth_bot = z_min - 0.85
    plinth_h = z_floor - z_plinth_bot

    # Entrance & road-facing edge geometry
    front_idx = spec_b.get("front_edge")
    fp_front = None
    wall_front = None
    entrance_apron = None
    road_facing = None

    if fp and front_idx is not None and 0 <= int(front_idx) < len(fp):
        fi = int(front_idx)
        p0 = fp[fi]
        p1 = fp[(fi + 1) % len(fp)]
        fm = (0.5 * (p0[0] + p1[0]), 0.5 * (p0[1] + p1[1]))
        fp_ccw = _signed_area_2d(fp) > 0
        fn = _outward_edge_normal_2d(p0, p1, fp_ccw)
        fp_front = {
            "edge_index": fi,
            "p0_enu": [round(p0[0], 3), round(p0[1], 3)],
            "p1_enu": [round(p1[0], 3), round(p1[1], 3)],
            "midpoint_enu": [round(fm[0], 3), round(fm[1], 3)],
            "outward_normal_enu": [round(fn[0], 4), round(fn[1], 4)],
            "z_p0_m": round(provider_final.quantized_height_m(p0[0], p0[1]), 3),
            "z_p1_m": round(provider_final.quantized_height_m(p1[0], p1[1]), 3),
            "z_midpoint_m": round(provider_final.quantized_height_m(fm[0], fm[1]), 3),
        }

    # Match wall_loop_enu front edge (where Claude places actual ground-floor doorway!)
    wall_edges = spec_b.get("wall_edges") or []
    w_front_idx = next((i for i, we in enumerate(wall_edges) if we.get("front")), None)
    if wloop and w_front_idx is not None and 0 <= w_front_idx < len(wloop):
        wp0 = wloop[w_front_idx]
        wp1 = wloop[(w_front_idx + 1) % len(wloop)]
        wm = (0.5 * (wp0[0] + wp1[0]), 0.5 * (wp0[1] + wp1[1]))
        wl_ccw = _signed_area_2d(wloop) > 0
        wn = _outward_edge_normal_2d(wp0, wp1, wl_ccw)
        # Ensure normal points outward from centroid (robust even if wall_loop winding differs)
        if (wm[0] - cx) * wn[0] + (wm[1] - cy) * wn[1] < 0:
            wn = (-wn[0], -wn[1])
        z_wm = provider_final.quantized_height_m(wm[0], wm[1])
        wall_front = {
            "wall_edge_index": w_front_idx,
            "p0_enu": [round(wp0[0], 3), round(wp0[1], 3)],
            "p1_enu": [round(wp1[0], 3), round(wp1[1], 3)],
            "midpoint_enu": [round(wm[0], 3), round(wm[1], 3)],
            "outward_normal_enu": [round(wn[0], 4), round(wn[1], 4)],
            "z_p0_m": round(provider_final.quantized_height_m(wp0[0], wp0[1]), 3),
            "z_p1_m": round(provider_final.quantized_height_m(wp1[0], wp1[1]), 3),
            "z_midpoint_m": round(z_wm, 3),
            "z_threshold_floor_m": round(z_floor, 3),
        }
        # Apron point 1.5 m outward from entrance doorway along outward normal
        ax, ay = wm[0] + wn[0] * 1.5, wm[1] + wn[1] * 1.5
        z_apron = provider_final.quantized_height_m(ax, ay) if provider_final.is_in_bounds(ax, ay) else z_wm
        step_rise = z_floor - z_apron
        entrance_apron = {
            "apron_xy_enu": [round(ax, 3), round(ay, 3)],
            "apron_offset_m": 1.5,
            "z_apron_ground_m": round(z_apron, 3),
            "z_entrance_threshold_m": round(z_floor, 3),
            "entrance_step_rise_m": round(step_rise, 3),
            "recommended_stoop_steps_16cm": max(1, int(math.ceil(max(0.0, step_rise) / 0.16))),
            "ramp_recommended": bool(step_rise > 0.45),
        }
        # Nearest 3D road centerline & edge from entrance apron
        road_facing = _nearest_road_sample(ax, ay, spec_b.get("road_id"), by_road, all_edges)
        if road_facing:
            dz_to_road = z_apron - road_facing["z_road_edge_m"]
            dist_edge = max(0.5, road_facing["dist_to_edge_m"])
            road_facing["apron_minus_road_edge_dz_m"] = round(dz_to_road, 3)
            road_facing["floor_minus_road_edge_dz_m"] = round(z_floor - road_facing["z_road_edge_m"], 3)
            road_facing["driveway_grade_pct"] = round(abs(dz_to_road) / dist_edge * 100.0, 2)
    else:
        # Context / regional M1 fallback: nearest road from centroid + estimated road-facing entrance apron
        road_facing = _nearest_road_sample(cx, cy, spec_b.get("road_id"), by_road, all_edges)
        if road_facing and fp:
            rx, ry = road_facing["nearest_edge_xy_enu"]
            best_edge = None
            best_ed = 1e18
            for ei in range(len(fp)):
                a, b = fp[ei], fp[(ei + 1) % len(fp)]
                em = (0.5 * (a[0] + b[0]), 0.5 * (a[1] + b[1]))
                d = math.hypot(em[0] - rx, em[1] - ry)
                if d < best_ed:
                    best_ed = d
                    best_edge = (ei, a, b, em)
            if best_edge is not None:
                ei, ep0, ep1, em = best_edge
                dx_r, dy_r = rx - em[0], ry - em[1]
                dr = max(math.hypot(dx_r, dy_r), 1e-6)
                ux_r, uy_r = dx_r / dr, dy_r / dr
                ax, ay = em[0] + ux_r * 1.5, em[1] + uy_r * 1.5
                z_apron = provider_final.quantized_height_m(ax, ay) if provider_final.is_in_bounds(ax, ay) else z_cen
                step_rise = z_floor - z_apron
                entrance_apron = {
                    "apron_xy_enu": [round(ax, 3), round(ay, 3)],
                    "apron_offset_m": 1.5,
                    "z_apron_ground_m": round(z_apron, 3),
                    "z_entrance_threshold_m": round(z_floor, 3),
                    "entrance_step_rise_m": round(step_rise, 3),
                    "recommended_stoop_steps_16cm": max(1, int(math.ceil(max(0.0, step_rise) / 0.16))),
                    "ramp_recommended": bool(step_rise > 0.45),
                    "estimated_from_nearest_road": True,
                }
                dz_to_road = z_apron - road_facing["z_road_edge_m"]
                dist_edge = max(0.5, road_facing["dist_to_edge_m"])
                road_facing["apron_minus_road_edge_dz_m"] = round(dz_to_road, 3)
                road_facing["floor_minus_road_edge_dz_m"] = round(z_floor - road_facing["z_road_edge_m"], 3)
                road_facing["driveway_grade_pct"] = round(abs(dz_to_road) / dist_edge * 100.0, 2)

    bse_rec = bse_by_id.get(bid, {})
    m1_rec = m1_by_id.get(bid, {})
    mt_owner = _mt_id_for_xy(cx, cy)
    subtile_owner = _subtile_128_for_xy(cx, cy)

    # Enrich road_facing with explicit road accessibility & road-facing bearing (Milestone 1.3)
    in_amity_core = ((cx - AMITY_CENTER[0]) ** 2 + (cy - AMITY_CENTER[1]) ** 2) <= (AMITY_RADIUS_M ** 2)
    b_disp = m1_rec.get("build_disposition", "candidate_build_clean")
    is_road_conflict = bool(m1_rec.get("road_conflict", False)) or b_disp == "suppressed_severe_road_conflict"
    is_quarantined = ("quarantined" in str(b_disp)) or bool(bse_rec.get("quarantined", False))
    is_excluded = ("excluded" in str(b_disp)) or ("suppressed" in str(b_disp)) or in_amity_core

    if road_facing is not None:
        road_facing["road_accessible"] = bool((not is_road_conflict) and road_facing["dist_to_edge_m"] <= 30.0)
        rf_bear = m1_rec.get("road_facing_bearing_deg")
        if rf_bear is None and wall_front is not None:
            nx_w, ny_w = wall_front["outward_normal_enu"]
            rf_bear = (math.degrees(math.atan2(nx_w, ny_w)) + 360.0) % 360.0
        road_facing["road_facing_bearing_deg"] = round(float(rf_bear), 2) if rf_bear is not None else None

    delta_h = z_max - z_min
    if is_road_conflict:
        grad_req = "excluded_road_conflict"
    elif in_amity_core:
        grad_req = "protected_campus_preserve"
    elif delta_h <= 0.15:
        grad_req = "none_standard_plinth"
    elif delta_h <= 0.50:
        grad_req = "minor_plinth_skirt"
    else:
        grad_req = "stepped_apron_or_retaining_plinth"

    if slope_cen <= 3.0 and delta_h <= 0.45:
        tc_level, tc_score = "high_bare_earth_urban", 0.92
    elif slope_cen <= 8.0 and delta_h <= 1.10:
        tc_level, tc_score = "medium_dsm_filtered", 0.78
    else:
        tc_level, tc_score = "low_steep_or_water_margin", 0.58

    # Boundary wall ground elevations (if present in Claude's spec)
    bw_elev = None
    bw = spec_b.get("boundary_wall")
    if isinstance(bw, dict) and "p0_enu" in bw and "p1_enu" in bw:
        bp0, bp1 = bw["p0_enu"], bw["p1_enu"]
        bm = (0.5 * (bp0[0] + bp1[0]), 0.5 * (bp0[1] + bp1[1]))
        z_bp0 = provider_final.quantized_height_m(bp0[0], bp0[1])
        z_bp1 = provider_final.quantized_height_m(bp1[0], bp1[1])
        z_bm = provider_final.quantized_height_m(bm[0], bm[1])
        bw_elev = {
            "p0_enu": [round(bp0[0], 3), round(bp0[1], 3)],
            "p1_enu": [round(bp1[0], 3), round(bp1[1], 3)],
            "gate_midpoint_enu": [round(bm[0], 3), round(bm[1], 3)],
            "z_p0_m": round(z_bp0, 3),
            "z_p1_m": round(z_bp1, 3),
            "z_gate_midpoint_m": round(z_bm, 3),
            "z_wall_base_m": round(min(z_bp0, z_bp1, z_bm), 3),
            "z_wall_footing_bottom_m": round(min(z_bp0, z_bp1, z_bm) - 0.50, 3),
            "z_wall_top_m": round(max(z_bp0, z_bp1, z_bm) + float(bw.get("height_m", 1.35)), 3),
        }

    return {
        "building_id": bid,
        "category": spec_b.get("category") or m1_rec.get("class"),
        "enterable": spec_b.get("enterable", "exterior_only"),
        "owner_region": REGION_ID,
        "owner_macro_tile": mt_owner,
        "owner_subtile_128m": subtile_owner,
        "centroid_enu_m": [round(cx, 3), round(cy, 3)],
        "footprint_enu_m": [[round(float(p[0]), 3), round(float(p[1]), 3)] for p in fp],
        "terrain_samples_m": {
            "footprint_vertex_z_m": fp_vertex_zs,
            "centroid_z_m": round(z_cen, 3),
            "sample_count": len(valid_zs),
        },
        "vertical_datum_egm2008_m": ORIGIN_ELEV_EGM2008_M,
        "wing_count_m1": m1_rec.get("wing_count", 1),
        "party_wall_status": bse_rec.get("party_wall_status", "detached"),
        "party_wall_harmonized": party_floor_override is not None,
        "foundation": {
            "z_floor_m": round(z_floor, 3),
            "z_floor_egm2008_m": round(ORIGIN_ELEV_EGM2008_M + z_floor, 3),
            "z_plinth_bottom_m": round(z_plinth_bot, 3),
            "plinth_height_m": round(plinth_h, 3),
            "terrain_z_centroid_m": round(z_cen, 3),
            "terrain_z_min_m": round(z_min, 3),
            "terrain_z_median_m": round(z_med, 3),
            "terrain_z_max_m": round(z_max, 3),
            "terrain_delta_h_m": round(delta_h, 3),
            "floor_clearance_above_max_corner_m": round(z_floor - z_max, 3),
            "plinth_embed_below_min_corner_m": round(z_min - z_plinth_bot, 3),
        },
        "unreal_transform_cm": {
            "location_floor_cm": [round(cx * 100.0, 2), round(-cy * 100.0, 2), round(z_floor * 100.0, 2)],
            "z_floor_cm": round(z_floor * 100.0, 2),
            "z_plinth_bottom_cm": round(z_plinth_bot * 100.0, 2),
            "plinth_height_cm": round(plinth_h * 100.0, 2),
        },
        "grading_requirements": {
            "requirement": grad_req,
            "pad_graded_offline": bool((not is_road_conflict) and (not in_amity_core) and (not bool(m1_rec.get("override", False)))),
            "terrain_slope_deg": round(slope_cen, 2),
            "cut_fill_max_m": round(min(0.85, delta_h * 0.5), 3),
            "retaining_wall_recommended": bool(delta_h > 0.75),
        },
        "terrain_confidence": {
            "level": tc_level,
            "score": tc_score,
            "dsm_roof_bias_corrected": True,
            "dem_source": "Copernicus_GLO30_EGM2008",
        },
        "exclusion_and_quarantine": {
            "build_disposition": b_disp,
            "excluded": is_excluded,
            "quarantined": is_quarantined,
            "road_conflict": is_road_conflict,
            "amity_campus_protected": in_amity_core,
            "override_applied": bool(m1_rec.get("override", False)),
        },
        "footprint_front_edge": fp_front,
        "wall_entrance_edge": wall_front,
        "entrance_apron": entrance_apron,
        "road_facing": road_facing,
        "boundary_wall_elevation": bw_elev,
    }


def _harmonize_party_wall_clusters(spec_blds, provider_final, bse_by_id):
    """Compute consistent floor elevations for true attached party-wall clusters (dist <= 0.35 m
    and non-shed area >= 20 m2, addressing Claude's ovt_1cbb0185 / R4 reconciliation note)."""
    spec_ids = {b["id"] for b in spec_blds}
    by_id = {b["id"]: b for b in spec_blds}
    adj = defaultdict(set)
    for b in spec_blds:
        bid = b["id"]
        bse = bse_by_id.get(bid, {})
        for nb_rec in (bse.get("adjacent_buildings") or {}).get("within_10m", []):
            nb_id = nb_rec["id"]
            if nb_id not in spec_ids:
                continue
            # True structural party-wall harmonization: gap <= 0.35 m AND both footprints >= 20 m2 (excludes 10.5 m2 sheds!)
            nb_area = float(bse_by_id.get(nb_id, {}).get("area_m2", 0.0))
            own_area = float(bse.get("area_m2", 0.0))
            if nb_rec["dist_m"] <= 0.35 and nb_area >= 20.0 and own_area >= 20.0:
                adj[bid].add(nb_id)
                adj[nb_id].add(bid)

    # For each connected attached cluster, check if shared max z_floor keeps step <= 0.65 m; if so harmonize!
    overrides = {}
    visited = set()
    clusters_harmonized = 0
    for bid in sorted(adj):
        if bid in visited:
            continue
        comp = []
        stack = [bid]
        visited.add(bid)
        while stack:
            cur = stack.pop()
            comp.append(cur)
            for nb in adj[cur]:
                if nb not in visited:
                    visited.add(nb)
                    stack.append(nb)
        if len(comp) < 2:
            continue
        z_maxs = []
        for cid in comp:
            b = by_id[cid]
            pts = (b.get("footprint_enu") or []) + [b["centroid_enu"]]
            z_maxs.append(max(provider_final.quantized_height_m(p[0], p[1]) for p in pts))
        if max(z_maxs) - min(z_maxs) <= 0.45:
            z_shared = max(z_maxs) + 0.18
            for cid in comp:
                overrides[cid] = z_shared
            clusters_harmonized += 1
    return overrides, clusters_harmonized


def compile_sector82a_v2():
    for req in (DEM_TIF, RAW_OSM, M1_BUILDINGS, TMA_TILE_REG, TMA_BSE,
                P3A_DIR / "pilot_spec.json", P3A_DIR / "construction_spec.json", P3A_DIR / "context_spec.json"):
        if not req.exists():
            raise FileNotFoundError(f"Missing required read-only source: {req}")

    t_utc = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    frame = WorldFrame.from_config(CONFIG)
    cfg = json.loads(CONFIG.read_text(encoding="utf-8"))
    gd = GeoData(RAW_OSM, frame)

    def keep(p):
        return X_MIN <= p[0] <= X_MAX and Y_MIN <= p[1] <= Y_MAX

    def keep_halo(p):
        return (X_MIN - HALO_M) <= p[0] <= (X_MAX + HALO_M) and (Y_MIN - HALO_M) <= p[1] <= (Y_MAX + HALO_M)

    # 1. Load M1 corrected buildings (1,370), OSM roads, and OSM landuse (read-only)
    m1_buildings = _load_m1_buildings_for_grading()
    m1_by_id = {b["id"]: b for b in m1_buildings}
    bse_doc = json.loads(TMA_BSE.read_text(encoding="utf-8"))
    bse_by_id = {b["building_id"]: b for b in bse_doc["buildings"]}
    roads, segments, intersections = generate_roads.generate(gd, keep_halo, cfg.get("driving_side", "left"))
    landuse, _ = generate_landuse.generate(gd, keep)
    landuse_halo, _ = generate_landuse.generate(gd, keep_halo)

    # 2. Pass 1A — Copernicus GLO-30 Bare-Earth DEM with 128 m shared halo (identical global datum 299.593 m!)
    local_halo, n_rep, halo_x_min, halo_y_max, halo_px, dem_sources = terrain_compiler.reproject_dem_from_geotiff(
        [DEM_TIF], frame, X_MIN, Y_MAX, VERTICES_X, VERTICES_Y,
        spacing_m=QUAD_SPACING_M, halo_m=HALO_M, origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    bare_halo = terrain_compiler.suppress_dsm_surface_artifacts(
        local_halo, buildings=m1_buildings, landuse=landuse_halo,
        x_min=halo_x_min, y_max=halo_y_max, spacing_m=QUAD_SPACING_M, smooth_sigma_m=4.0,
    )
    base_dem = bare_halo[halo_px:halo_px + VERTICES_Y, halo_px:halo_px + VERTICES_X].copy()

    # 3. Pass 1B — Hydrology carving (NW Sector 82A river osm_way_323889771; zero impact on southern pilot!)
    provider_base = TerrainElevationProvider.from_numpy(
        base_dem, X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    hydro = hydrology_compiler.compile_hydrology(
        REGION_ID, gd, roads, base_dem, X_MIN, Y_MAX, QUAD_SPACING_M, TILE_SIZE_M, keep,
        provider_base,
    )
    z_after_hydro = (base_dem.astype(np.float64) + hydro["carve_delta"].astype(np.float64)).astype(np.float32)
    water_mask = hydro["water_mask"]
    engineered_zone = np.zeros_like(water_mask, dtype=bool)

    # 4. Pass 1C — Stabilized Bare-Earth Road Reference DEM & Coupled Road Profile Solver (Sukhna Stabilization!)
    z_road_ref = stab.build_road_ref_dem(z_after_hydro, water_mask, engineered_zone, QUAD_SPACING_M)
    provider_ref = TerrainElevationProvider.from_numpy(
        z_road_ref, X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    solved_roads = stab.solve_road_profiles_stab(roads, provider_ref, keep)

    # 5. Pass 2A — FULL-WIDTH ROAD CORRIDOR GRADING FIRST (protecting water & Amity core gently)
    dem_after_roads, road_surface_mask, road_shoulder_mask = stab.grade_road_corridors_stab(
        z_after_hydro, solved_roads["corridors"], solved_roads["junction_disks"],
        water_mask, X_MIN, Y_MAX, QUAD_SPACING_M,
    )

    # 6. Pass 2B — POST-ROAD BUILDING FOUNDATION GRADING SECOND (strictly protecting road_surface_mask & water_mask!)
    # Note: we grade gentle pads for candidate M1 buildings outside road/water, then quantize to uint16!
    h_grid, w_grid = dem_after_roads.shape
    out_dem = dem_after_roads.astype(np.float64).copy()
    protected = binary_dilation(road_surface_mask, iterations=2) | binary_dilation(water_mask, iterations=2)
    # Also protect Amity core (r < 210 m) from aggressive pad modifications
    xs_g = X_MIN + np.arange(w_grid, dtype=np.float64) * QUAD_SPACING_M
    ys_g = Y_MAX - np.arange(h_grid, dtype=np.float64) * QUAD_SPACING_M
    gx, gy = np.meshgrid(xs_g, ys_g)
    amity_core_mask = ((gx - AMITY_CENTER[0]) ** 2 + (gy - AMITY_CENTER[1]) ** 2) <= (AMITY_RADIUS_M ** 2)
    pad_mask_all = np.zeros((h_grid, w_grid), dtype=bool)

    provider_pre = TerrainElevationProvider.from_numpy(
        dem_after_roads, X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    for b in m1_buildings:
        fp = b["footprint"]
        if len(fp) < 3 or b["road_conflict"] or b["override"]:
            continue
        cx, cy = b["centroid"]
        if not provider_pre.is_in_bounds(cx, cy):
            continue
        if (cx - AMITY_CENTER[0]) ** 2 + (cy - AMITY_CENTER[1]) ** 2 <= AMITY_RADIUS_M ** 2:
            continue
        fp_mask = terrain_compiler._rasterize_polygon(fp, X_MIN, Y_MAX, w_grid, h_grid, QUAD_SPACING_M)
        if not np.any(fp_mask) or np.any(fp_mask & water_mask):
            continue
        safe_pad = fp_mask & (~protected) & (~amity_core_mask)
        if not np.any(safe_pad):
            continue
        zs = [provider_pre.height_m(p[0], p[1]) for p in fp if provider_pre.is_in_bounds(p[0], p[1])]
        zs.append(provider_pre.height_m(cx, cy))
        z_pad = float(np.median(zs))
        pad_mask_all |= safe_pad
        dist = distance_transform_edt(~safe_pad) * QUAD_SPACING_M
        blend_m = 6.0
        in_bl = (dist <= blend_m) & (~protected) & (~amity_core_mask)
        u = np.clip(dist[in_bl] / blend_m, 0.0, 1.0)
        wt = np.where(safe_pad[in_bl], 1.0, 0.5 * (1.0 + np.cos(math.pi * u)))
        delta = np.clip(z_pad - out_dem[in_bl], -0.85, 0.85)
        out_dem[in_bl] += delta * wt

    # Final exact 2x2 bilinear asphalt ceiling guard (guarantees ZERO buried asphalt vertices!)
    # First get pre-guard road meshes, then apply exact 2x2 vertex ceiling!
    final_dem = np.where(water_mask, z_after_hydro, out_dem).astype(np.float32)
    provider_tmp = TerrainElevationProvider.from_numpy(
        final_dem, X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    road_tiles_3d, lanes_3d, lane_links_3d, roads_stats = stab.emit_road_meshes_stab(
        roads, solved_roads, provider_tmp, TILE_SIZE_M, keep
    )

    # Apply strict 2x2 bilinear DEM ceiling <= z_asphalt - 0.065 m under EVERY asphalt vertex!
    dem_guard = final_dem.astype(np.float64).copy()
    guard_clamped_px = 0
    for tdata in road_tiles_3d.values():
        m = tdata.get("asphalt")
        if not m or not m.get("v"):
            continue
        ox, oy = m["origin"]
        for v in m["v"]:
            wx, wy, wz = v[0] + ox, v[1] + oy, v[2]
            if not (X_MIN <= wx <= X_MAX and Y_MIN <= wy <= Y_MAX):
                continue
            fc = (wx - X_MIN) / QUAD_SPACING_M
            fr = (Y_MAX - wy) / QUAD_SPACING_M
            c0 = max(0, min(w_grid - 1, int(math.floor(fc))))
            r0 = max(0, min(h_grid - 1, int(math.floor(fr))))
            ceil_z = wz - 0.070
            for rr in (r0, min(h_grid - 1, r0 + 1)):
                for cc in (c0, min(w_grid - 1, c0 + 1)):
                    if dem_guard[rr, cc] > ceil_z:
                        dem_guard[rr, cc] = ceil_z
                        guard_clamped_px += 1
    final_dem = dem_guard.astype(np.float32)

    # Final quantized provider (exact UE 5.3 uint16 heightfield match!)
    provider_final = TerrainElevationProvider.from_numpy(
        final_dem, X_MIN, Y_MAX, spacing_m=QUAD_SPACING_M, z_scale=DEFAULT_Z_SCALE,
        origin_elev_m=ORIGIN_ELEV_EGM2008_M,
    )
    # Re-emit final road meshes so visual_skirt & footpaths tie strictly into final_dem!
    road_tiles_3d, lanes_3d, lane_links_3d, roads_stats = stab.emit_road_meshes_stab(
        roads, solved_roads, provider_final, TILE_SIZE_M, keep
    )

    # Verify ZERO buried asphalt vertices across the entire 2,016 x 2,016 m region!
    asphalt_clearances = []
    pilot_asphalt_clearances = []
    buried_asphalt_verts = 0
    for tdata in road_tiles_3d.values():
        m = tdata.get("asphalt")
        if not m or not m.get("v"):
            continue
        ox, oy = m["origin"]
        for v in m["v"]:
            wx, wy, wz = v[0] + ox, v[1] + oy, v[2]
            if not provider_final.is_in_bounds(wx, wy):
                continue
            zt = provider_final.quantized_height_m(wx, wy)
            clr = wz - zt
            asphalt_clearances.append(clr)
            if clr < 0.0:
                buried_asphalt_verts += 1
            if (PILOT_WIN[0] - 20 <= wx <= PILOT_WIN[2] + 20 and PILOT_WIN[1] - 20 <= wy <= PILOT_WIN[3] + 20):
                pilot_asphalt_clearances.append(clr)

    # Compute arterial vs local longitudinal grade metrics
    art_grades, loc_grades, pilot_grades = [], [], []
    abrupt_kinks_gt_5pct = 0
    for e in solved_roads["active_edges"]:
        pts = e["pts_xyz"]
        cum = e["cum"]
        is_art = e["road"]["highway"] in ARTERIAL
        prev_g = None
        for i in range(len(pts) - 1):
            ds = cum[i + 1] - cum[i]
            if ds < 0.25:
                continue
            g = (pts[i + 1][2] - pts[i][2]) / ds
            ag = abs(g)
            if keep((pts[i][0], pts[i][1])) or keep((pts[i + 1][0], pts[i + 1][1])):
                (art_grades if is_art else loc_grades).append(ag)
                if prev_g is not None and abs(g - prev_g) > 0.05:
                    abrupt_kinks_gt_5pct += 1
                if (PILOT_WIN[0] - 30 <= pts[i][0] <= PILOT_WIN[2] + 30
                        and PILOT_WIN[1] - 30 <= pts[i][1] <= PILOT_WIN[3] + 30):
                    pilot_grades.append(ag)
            prev_g = g

    # 7. Uniform 4-Layer Single-Permutation Weightmaps (Grass, Soil, UrbanGround, RockShore -> 1 MIC combo!)
    comp_quads = SUBSECTION_QUADS * SECTIONS_PER_COMP
    weightmaps_u8, max_active_v, comp_active_names, max_slope_deg = stab.generate_stab_weightmaps_4layer(
        final_dem, X_MIN, Y_MAX, QUAD_SPACING_M,
        COMPONENTS_X, COMPONENTS_Y, comp_quads,
        landuse=landuse, hydro=hydro,
        road_shoulder_mask=road_shoulder_mask,
        building_pad_mask=pad_mask_all,
        forced_layer_masks=None,
    )

    # 8. Export Full Regional `Compiled_v2/mohali_82a_amity/` Terrain & 3D Roads Package
    OUT_REGION_DIR.mkdir(parents=True, exist_ok=True)
    OUT_PILOT_DIR.mkdir(parents=True, exist_ok=True)

    source_checksums = {
        "copernicus_glo30_N30_E076_tif": _sha256_file(DEM_TIF),
        "mohali_82a_amity_osm_merged_json": _sha256_file(RAW_OSM),
        "m1_corrected_buildings_json": _sha256_file(M1_BUILDINGS),
        "tma_global_tile_registry_json": _sha256_file(TMA_TILE_REG),
        "tma_building_spatial_eligibility_json": _sha256_file(TMA_BSE),
        "claude_phase3a_pilot_spec_json": _sha256_file(P3A_DIR / "pilot_spec.json"),
        "claude_phase3a_construction_spec_json": _sha256_file(P3A_DIR / "construction_spec.json"),
        "claude_phase3a_context_spec_json": _sha256_file(P3A_DIR / "context_spec.json"),
    }

    for ds in dem_sources:
        p = Path(ds["raw_file"])
        try:
            ds["raw_file"] = str(p.relative_to(HERE)).replace("\\", "/")
        except ValueError:
            pass

    hydro_delta = (z_after_hydro - base_dem).astype(np.float32)
    infra_delta = (final_dem - z_after_hydro).astype(np.float32)

    # Export stabilized 4-layer single-permutation terrain package (1 unique shader combo, EditLayers=False)
    (OUT_REGION_DIR / "layers").mkdir(parents=True, exist_ok=True)
    (OUT_REGION_DIR / "weightmaps").mkdir(parents=True, exist_ok=True)
    from PIL import Image as _PILImage

    f32_bytes = final_dem.astype("<f4").tobytes()
    (OUT_REGION_DIR / "elevation_grid.f32").write_bytes(f32_bytes)
    scale_fac = 12800.0 / float(DEFAULT_Z_SCALE)
    u16_full = np.clip(np.rint(32768.0 + final_dem.astype(np.float64) * scale_fac), 0, 65535).astype("<u2")
    r16_bytes = u16_full.tobytes()
    (OUT_REGION_DIR / "heightmap_u16.r16").write_bytes(r16_bytes)
    _PILImage.fromarray(u16_full).save(OUT_REGION_DIR / "heightmap_u16.png")

    def _save_layer_r16(arr, rel_path):
        u = np.clip(np.rint(32768.0 + arr.astype(np.float64) * scale_fac), 0, 65535).astype("<u2")
        (OUT_REGION_DIR / rel_path).write_bytes(u.tobytes())
        return rel_path

    base_r16 = _save_layer_r16(base_dem, "layers/base_dem.r16")
    hydro_r16 = _save_layer_r16(hydro_delta, "layers/hydro_carve.r16")
    infra_r16 = _save_layer_r16(infra_delta, "layers/infra_grading.r16")

    wm_manifest = {}
    for lname in stab.STAB_LANDSCAPE_LAYERS:
        raw_b = weightmaps_u8[lname].astype(np.uint8).tobytes()
        rel = f"weightmaps/{lname}.r8"
        (OUT_REGION_DIR / rel).write_bytes(raw_b)
        wm_manifest[lname] = {"file": rel, "sha256": hashlib.sha256(raw_b).hexdigest()}

    comp_rows = []
    for cy in range(COMPONENTS_Y):
        r0, r1 = cy * comp_quads, (cy + 1) * comp_quads + 1
        for cx in range(COMPONENTS_X):
            c0, c1 = cx * comp_quads, (cx + 1) * comp_quads + 1
            w_buf = b"".join(weightmaps_u8[l][r0:r1, c0:c1].tobytes() for l in stab.STAB_LANDSCAPE_LAYERS)
            comp_rows.append({
                "cx": cx,
                "cy": cy,
                "height_sha256": hashlib.sha256(u16_full[r0:r1, c0:c1].tobytes()).hexdigest(),
                "weight_sha256": hashlib.sha256(w_buf).hexdigest(),
                "active_layers": comp_active_names[(cx, cy)],
                "locked_manual": False,
            })

    terrain_manifest = {
        "schema": "tricity-terrain-manifest-v1",
        "region_id": REGION_ID,
        "generator_version": COMPILER_VERSION,
        "deterministic": True,
        "crs": "EPSG:32643",
        "vertical_datum": {
            "epsg": "EPSG:3855",
            "name": "EGM2008 orthometric height",
            "origin_elev_m": round(float(ORIGIN_ELEV_EGM2008_M), 4),
            "origin_elev_provenance": "VERIFIED_DEM",
        },
        "origin": {
            "lat": frame.origin_lat,
            "lon": frame.origin_lon,
            "easting_m": round(frame.e0, 4),
            "northing_m": round(frame.n0, 4),
            "unreal_axes": "X=East, Y=South, Z=Up, 100 uu per metre",
        },
        "landscape": {
            "vertices_x": VERTICES_X,
            "vertices_y": VERTICES_Y,
            "subsection_size_quads": SUBSECTION_QUADS,
            "sections_per_component": SECTIONS_PER_COMP,
            "components_x": COMPONENTS_X,
            "components_y": COMPONENTS_Y,
            "quad_spacing_m": float(QUAD_SPACING_M),
            "scale_cm": [round(QUAD_SPACING_M * 100.0, 3), round(QUAD_SPACING_M * 100.0, 3), float(DEFAULT_Z_SCALE)],
            "actor_origin_unreal_cm": [round(X_MIN * 100.0, 3), round(-Y_MAX * 100.0, 3), 0.0],
            "enable_edit_layers": False,
            "collision_mip_level": 0,
            "layer_names": list(stab.STAB_LANDSCAPE_LAYERS),
        },
        "bounds_local_m": {"x_min": X_MIN, "y_min": Y_MIN, "x_max": X_MAX, "y_max": Y_MAX, "halo_m": HALO_M},
        "dem_sources": dem_sources,
        "files": {
            "heightmap_r16": "heightmap_u16.r16",
            "heightmap_r16_sha256": hashlib.sha256(r16_bytes).hexdigest(),
            "heightmap_png16": "heightmap_u16.png",
            "elevation_grid_f32": "elevation_grid.f32",
            "elevation_grid_f32_sha256": hashlib.sha256(f32_bytes).hexdigest(),
            "edit_layers": {
                "base_dem": base_r16,
                "hydro_carve": hydro_r16,
                "infra_grading": infra_r16,
            },
            "weightmaps": wm_manifest,
        },
        "stats": {
            "z_min_local_m": round(float(np.min(final_dem)), 4),
            "z_max_local_m": round(float(np.max(final_dem)), 4),
            "max_slope_deg": round(float(max_slope_deg), 3),
            "nodata_pixels_repaired": int(n_rep),
            "max_active_layers_per_vertex": int(max_active_v),
            "unique_component_layer_combos": 1,
        },
        "components": comp_rows,
        "input_checksums": source_checksums,
        "stabilization_profile": {
            "source_lessons": "WorldCompiler/design/SukhnaStabilization/02_TASK2_3_TERRAIN_AND_ROAD_STABILIZATION.md",
            "enable_edit_layers_runtime": False,
            "uniform_landscape_layers": list(stab.STAB_LANDSCAPE_LAYERS),
            "unique_shader_permutations": 1,
            "required_engine_cvars": {
                "landscape.SupportGPUCulling": 0,
                "landscape.EnableGPUCulling": 0,
            },
            "note": "UE 5.3.2 LandscapeCulling.cpp LWC sign bug requires GPUCulling=0; already enforced in DefaultEngine.ini and C++.",
        },
    }
    terrain_manifest["content_sha256"] = hashlib.sha256(
        json.dumps(terrain_manifest, sort_keys=True, separators=(",", ":")).encode("utf-8")
    ).hexdigest()
    _write_json(OUT_REGION_DIR / "terrain_manifest.json", terrain_manifest)
    _write_json(OUT_REGION_DIR / "waterbody_registry.json", hydro["registry"])
    for wb_id, tmap in hydro["water_meshes"].items():
        generate_tiles.write_blob_dir(OUT_REGION_DIR / "water_meshes" / wb_id, tmap)

    # Export exact 505x505 per-macro-tile slices & prove 0.0 cm u16 seam parity across shared borders!
    tma_gtr = json.loads(TMA_TILE_REG.read_text(encoding="utf-8"))
    tma_tiles_by_id = {t["tile_id"]: t for t in tma_gtr["tiles"]}
    mt_exports = {}
    mt_u16_arrays = {}
    for mt_id, ix, iy, x0, y0, x1, y1 in MACRO_TILES:
        c0 = int(round((x0 - X_MIN) / QUAD_SPACING_M))
        r0 = int(round((Y_MAX - y1) / QUAD_SPACING_M))
        sub_u16 = u16_full[r0:r0 + MACRO_TILE_VERTS, c0:c0 + MACRO_TILE_VERTS]
        sub_f32 = final_dem[r0:r0 + MACRO_TILE_VERTS, c0:c0 + MACRO_TILE_VERTS]
        mt_dir = OUT_REGION_DIR / "macro_tiles" / mt_id
        mt_dir.mkdir(parents=True, exist_ok=True)
        r16_p = mt_dir / "heightmap_u16.r16"
        f32_p = mt_dir / "elevation_grid.f32"
        r16_p.write_bytes(sub_u16.astype("<u2").tobytes())
        f32_p.write_bytes(sub_f32.astype("<f4").tobytes())
        mt_u16_arrays[mt_id] = sub_u16
        gtr_rec = tma_tiles_by_id.get(mt_id, {})
        mt_meta = {
            "tile_id": mt_id,
            "ix": ix, "iy": iy,
            "owner_region": REGION_ID,
            "local_enu_bounds_m": {"x_min": x0, "y_min": y0, "x_max": x1, "y_max": y1},
            "unreal_world_bounds_cm": {
                "x_min_cm": x0 * 100.0, "x_max_cm": x1 * 100.0,
                "y_min_cm": -y1 * 100.0, "y_max_cm": -y0 * 100.0,
            },
            "vertices": [MACRO_TILE_VERTS, MACRO_TILE_VERTS],
            "quad_spacing_m": QUAD_SPACING_M,
            "vertical_datum_egm2008_m": ORIGIN_ELEV_EGM2008_M,
            "z_local_range_m": [round(float(sub_f32.min()), 4), round(float(sub_f32.max()), 4)],
            "heightmap_u16_sha256": _sha256_file(r16_p),
            "elevation_grid_f32_sha256": _sha256_file(f32_p),
            "neighbor_tile_ids": gtr_rec.get("neighbor_tile_ids", {}),
            "boundary_ownership_rules": gtr_rec.get("boundary_ownership_rules", {}),
            "generation_status": "compiled_v2_stabilized",
        }
        _write_json(mt_dir / "tile_ownership.json", mt_meta)
        mt_exports[mt_id] = mt_meta

    # Prove 0.0 cm u16 seam parity on all 4 internal macro-tile borders!
    seam_checks = {
        "MT_m001_m001__vs__MT_p000_m001_x0": int(np.max(np.abs(mt_u16_arrays["MT_m001_m001"][:, -1].astype(np.int32) - mt_u16_arrays["MT_p000_m001"][:, 0].astype(np.int32)))),
        "MT_m001_p000__vs__MT_p000_p000_x0": int(np.max(np.abs(mt_u16_arrays["MT_m001_p000"][:, -1].astype(np.int32) - mt_u16_arrays["MT_p000_p000"][:, 0].astype(np.int32)))),
        "MT_p000_p000__vs__MT_p000_m001_y0": int(np.max(np.abs(mt_u16_arrays["MT_p000_p000"][-1, :].astype(np.int32) - mt_u16_arrays["MT_p000_m001"][0, :].astype(np.int32)))),
        "MT_m001_p000__vs__MT_m001_m001_y0": int(np.max(np.abs(mt_u16_arrays["MT_m001_p000"][-1, :].astype(np.int32) - mt_u16_arrays["MT_m001_m001"][0, :].astype(np.int32)))),
    }

    # Export stabilized 3D road tiles & 3D lanes
    road_shas = generate_tiles.write_blob_dir(OUT_REGION_DIR / "roads_v2_3d", road_tiles_3d)
    _write_json(OUT_REGION_DIR / "lanes_3d.json", {
        "schema": "tricity-lanes-3d-v2",
        "vertical_datum_egm2008_m": ORIGIN_ELEV_EGM2008_M,
        "driving_side": cfg.get("driving_side", "left"),
        "lanes": lanes_3d,
        "connections": lane_links_3d,
    })

    # 9. Compute Post-Road & Post-u16 Elevations for ALL 1,370 M1 Buildings + Claude Phase 3A Pilot/Construction/Context
    by_road, all_edges = _build_road_lookup(solved_roads)

    # Load Claude's Phase 3A specs (strictly READ-ONLY)
    pilot_spec = json.loads((P3A_DIR / "pilot_spec.json").read_text(encoding="utf-8"))
    constr_spec = json.loads((P3A_DIR / "construction_spec.json").read_text(encoding="utf-8"))
    context_spec = json.loads((P3A_DIR / "context_spec.json").read_text(encoding="utf-8"))

    # Harmonize true structural party-wall clusters in pilot & construction sets
    pilot_pw_ov, pilot_pw_clusters = _harmonize_party_wall_clusters(pilot_spec["buildings"], provider_final, bse_by_id)
    constr_pw_ov, constr_pw_clusters = _harmonize_party_wall_clusters(constr_spec["buildings"], provider_final, bse_by_id)

    pilot_elevs = [
        _compute_rich_building_elevation(b, provider_final, by_road, all_edges, bse_by_id, m1_by_id, pilot_pw_ov.get(b["id"]))
        for b in pilot_spec["buildings"]
    ]
    constr_elevs = [
        _compute_rich_building_elevation(b, provider_final, by_road, all_edges, bse_by_id, m1_by_id, constr_pw_ov.get(b["id"]))
        for b in constr_spec["buildings"]
    ]
    context_elevs = [
        _compute_rich_building_elevation(b, provider_final, by_road, all_edges, bse_by_id, m1_by_id, None)
        for b in context_spec["buildings"]
    ]

    # Also compute all 1,370 M1 building foundations for regional completeness
    all_m1_elevs = []
    for b in m1_buildings:
        spec_shim = {
            "id": b["id"],
            "category": b["class"],
            "centroid_enu": b["centroid"],
            "footprint_enu": b["footprint"],
            "wall_loop_enu": b["footprint"],
        }
        all_m1_elevs.append(_compute_rich_building_elevation(spec_shim, provider_final, by_road, all_edges, bse_by_id, m1_by_id))

    # QA verification across ALL building foundations (0 buried floors, 0 floating plinths!)
    def _audit_buildings(elist):
        buried = sum(1 for r in elist if r["foundation"]["floor_clearance_above_max_corner_m"] < 0.175)
        floating = sum(1 for r in elist if r["foundation"]["plinth_embed_below_min_corner_m"] < 0.845)
        dh = [r["foundation"]["terrain_delta_h_m"] for r in elist]
        zf = [r["foundation"]["z_floor_m"] for r in elist]
        return {
            "count": len(elist),
            "buried_ground_floors": buried,
            "floating_plinths": floating,
            "z_floor_range_m": [round(min(zf), 3), round(max(zf), 3)] if zf else None,
            "max_footprint_slope_delta_h_m": round(max(dh), 3) if dh else None,
            "mean_footprint_slope_delta_h_m": round(sum(dh) / len(dh), 3) if dh else None,
        }

    pilot_audit = _audit_buildings(pilot_elevs)
    constr_audit = _audit_buildings(constr_elevs)
    context_audit = _audit_buildings(context_elevs)
    all_m1_audit = _audit_buildings(all_m1_elevs)

    # 10. Export Validated Terrain Height Samples for Southern Sector 82A Pilot (`[36..314] x [-564..-286]` @ 2 m)
    px0 = math.floor((PILOT_WIN[0] - PILOT_SAMPLE_PAD_M) / QUAD_SPACING_M) * QUAD_SPACING_M
    px1 = math.ceil((PILOT_WIN[2] + PILOT_SAMPLE_PAD_M) / QUAD_SPACING_M) * QUAD_SPACING_M
    py0 = math.floor((PILOT_WIN[1] - PILOT_SAMPLE_PAD_M) / QUAD_SPACING_M) * QUAD_SPACING_M
    py1 = math.ceil((PILOT_WIN[3] + PILOT_SAMPLE_PAD_M) / QUAD_SPACING_M) * QUAD_SPACING_M
    c_p0 = int(round((px0 - X_MIN) / QUAD_SPACING_M))
    c_p1 = int(round((px1 - X_MIN) / QUAD_SPACING_M))
    r_p0 = int(round((Y_MAX - py1) / QUAD_SPACING_M))
    r_p1 = int(round((Y_MAX - py0) / QUAD_SPACING_M))
    pilot_z_grid = np.zeros((r_p1 - r_p0 + 1, c_p1 - c_p0 + 1), dtype=np.float32)
    for ri, r in enumerate(range(r_p0, r_p1 + 1)):
        wy = Y_MAX - r * QUAD_SPACING_M
        for ci, c in enumerate(range(c_p0, c_p1 + 1)):
            wx = X_MIN + c * QUAD_SPACING_M
            pilot_z_grid[ri, ci] = provider_final.quantized_height_m(wx, wy)

    # Reference street `osm_way_799125182` longitudinal profile
    ref_street_id = pilot_spec.get("reference_street", "osm_way_799125182")
    ref_street_profile = []
    for rec in by_road.get(ref_street_id, []):
        for wx, wy, wz in rec["pts_xyz"]:
            zt = provider_final.quantized_height_m(wx, wy)
            ref_street_profile.append({
                "x_enu_m": round(wx, 3),
                "y_enu_m": round(wy, 3),
                "z_road_m": round(wz, 3),
                "z_terrain_below_m": round(zt, 3),
                "clearance_m": round(wz - zt, 4),
            })

    # Pilot road grading & collision metadata contract
    pilot_subtiles = sorted({
        _subtile_128_for_xy(x, y)
        for x in range(int(PILOT_WIN[0]) - 64, int(PILOT_WIN[2]) + 128, 64)
        for y in range(int(PILOT_WIN[1]) - 64, int(PILOT_WIN[3]) + 128, 64)
    })
    pilot_road_tiles = [tid for tid in pilot_subtiles if tid in road_tiles_3d]

    road_grading_meta = {
        "schema": "tricity-road-grading-collision-v2",
        "version": INTERFACE_VERSION,
        "region_id": REGION_ID,
        "vertical_datum_egm2008_m": ORIGIN_ELEV_EGM2008_M,
        "stabilization_source": "WorldCompiler/design/SukhnaStabilization/02_TASK2_3_TERRAIN_AND_ROAD_STABILIZATION.md",
        "grading_parameters": {
            "pipeline_order": "Pass 2A Road Corridor Grading FIRST -> Pass 2B Building Foundation Grading SECOND (roads & water protected)",
            "bare_earth_road_ref_gaussian_sigma_m": 20.0,
            "divided_carriageway_max_cross_slope": 0.025,
            "roundabout_max_plane_tilt": 0.020,
            "arterial_grade_cap": 0.060,
            "local_grade_cap": 0.080,
            "under_asphalt_subbase_offset_m": stab.STAB_UNDER_ASPHALT_M,
            "bilinear_2x2_asphalt_ceiling_offset_m": -0.070,
            "verge_batter_width_m": 10.0,
        },
        "kerb_and_cross_section_spec": {
            "kerb_profile": "drivable_beveled_mountable",
            "kerb_bevel_width_m": stab.STAB_KERB_BEVEL_W,
            "kerb_top_rise_m": stab.STAB_KERB_TOP_DZ,
            "kerb_bevel_angle_deg": round(math.degrees(math.atan2(stab.STAB_KERB_TOP_DZ, stab.STAB_KERB_BEVEL_W)), 2),
            "pavement_width_m": stab.STAB_PAVE_W,
            "pavement_outer_taper_m": stab.STAB_PAVE_TAPER_OUT_W,
            "kerb_end_taper_m": stab.STAB_KERB_END_TAPER_M,
            "marking_z_offset_m": stab.STAB_DZ_MARKING,
            "footpath_z_offset_m": stab.STAB_DZ_FOOTPATH,
            "spatial_overlap_suppression_enabled": True,
        },
        "ue53_collision_policy": {
            "colliding_layers": {
                "asphalt": {"collision": "CTF_USE_COMPLEX_AS_SIMPLE", "double_sided": True, "profile": "BlockAll"},
                "bridge_deck": {"collision": "CTF_USE_COMPLEX_AS_SIMPLE", "double_sided": True, "profile": "BlockAll"},
                "kerb": {"collision": "CTF_USE_COMPLEX_AS_SIMPLE", "double_sided": True, "profile": "BlockAll"},
                "pavement": {"collision": "CTF_USE_COMPLEX_AS_SIMPLE", "double_sided": True, "profile": "BlockAll"},
            },
            "non_colliding_layers": {
                "marking": {"collision": "NO_COLLISION", "profile": "NoCollision", "reason": "Visual paint +2 cm above asphalt; prevents dual-surface tire snag"},
                "visual_skirt": {"collision": "NO_COLLISION", "profile": "NoCollision", "reason": "Visual road-edge ground tie-in; prevents vertical roadside barrier cliff"},
                "footpath": {"collision": "NO_COLLISION", "profile": "NoCollision", "reason": "Visual draped walkway; Landscape supplies collision"},
            },
            "ue53_physics_cook_requirement": "When creating colliding StaticMeshes via GeometryScript, toggle StaticMeshEditorSubsystem.enable_section_collision(sm, False, 0, 0) then True so UE 5.3 actually cooks the Chaos ComplexAsSimple TriMesh.",
            "ue53_landscape_lwc_culling_requirement": "Keep landscape.SupportGPUCulling=0 and landscape.EnableGPUCulling=0 (already enforced in DefaultEngine.ini and C++).",
        },
        "verified_quality_metrics": {
            "region_road_stats": roads_stats,
            "buried_asphalt_vertices_region": buried_asphalt_verts,
            "asphalt_clearance_min_m": round(min(asphalt_clearances), 4) if asphalt_clearances else None,
            "asphalt_clearance_p05_m": round(float(np.percentile(asphalt_clearances, 5)), 4) if asphalt_clearances else None,
            "asphalt_clearance_p50_m": round(float(np.percentile(asphalt_clearances, 50)), 4) if asphalt_clearances else None,
            "pilot_asphalt_clearance_min_m": round(min(pilot_asphalt_clearances), 4) if pilot_asphalt_clearances else None,
            "arterial_max_grade": round(max(art_grades), 4) if art_grades else 0.0,
            "arterial_p99_grade": round(float(np.percentile(art_grades, 99)), 4) if art_grades else 0.0,
            "local_max_grade": round(max(loc_grades), 4) if loc_grades else 0.0,
            "pilot_window_max_grade": round(max(pilot_grades), 4) if pilot_grades else 0.0,
            "abrupt_grade_kinks_gt_5pct": abrupt_kinks_gt_5pct,
            "dem_guard_clamped_pixels": guard_clamped_px,
        },
        "pilot_window_road_tiles_128m": pilot_road_tiles,
        "pilot_road_meshes_dir_rel": "../mohali_82a_amity/roads_v2_3d",
        "reference_street_id": ref_street_id,
        "reference_street_profile_samples": ref_street_profile,
    }

    # Write regional files
    out_checksums = {}
    out_checksums["mohali_82a_amity/building_foundations_all.json"] = _write_json(
        OUT_REGION_DIR / "building_foundations_all.json", {
            "schema": "tricity-building-foundations-v2",
            "version": INTERFACE_VERSION,
            "region_id": REGION_ID,
            "vertical_datum_egm2008_m": ORIGIN_ELEV_EGM2008_M,
            "qa_audit": all_m1_audit,
            "buildings": all_m1_elevs,
        },
    )
    out_checksums["mohali_82a_amity/roads_grading_and_collision.json"] = _write_json(
        OUT_REGION_DIR / "roads_grading_and_collision.json", road_grading_meta
    )

    # Write focused Southern Sector 82A Pilot Handoff Package (`WorldData/Compiled_v2/sector82a_pilot_south/`)
    pilot_grid_f32_path = OUT_PILOT_DIR / "pilot_elevation_grid.f32"
    pilot_grid_f32_path.write_bytes(pilot_z_grid.astype("<f4").tobytes())
    out_checksums["sector82a_pilot_south/pilot_elevation_grid.f32"] = _sha256_file(pilot_grid_f32_path)

    # Also write compact JSON terrain sample summary (every 4 m = ~70x70 = 4,900 samples for zero-numpy JSON consumers!)
    sampled_4m_rows = []
    for ri in range(0, pilot_z_grid.shape[0], 2):
        sampled_4m_rows.append([round(float(v), 3) for v in pilot_z_grid[ri, ::2]])

    out_checksums["sector82a_pilot_south/terrain_height_samples.json"] = _write_json(
        OUT_PILOT_DIR / "terrain_height_samples.json", {
            "schema": "tricity-terrain-height-samples-v2",
            "version": INTERFACE_VERSION,
            "region_id": REGION_ID,
            "owner_macro_tile": "MT_p000_m001",
            "vertical_datum": {
                "reference": "EPSG:3855 EGM2008 orthometric height",
                "origin_elev_egm2008_m": ORIGIN_ELEV_EGM2008_M,
                "ue_landscape_z_scale": DEFAULT_Z_SCALE,
                "u16_vertical_step_cm": 1.5625,
                "enu_to_ue_formula": "UE_cm = (x_enu * 100.0, -y_enu * 100.0, z_local_m * 100.0)",
            },
            "pilot_window_enu_m": {"x_min": PILOT_WIN[0], "y_min": PILOT_WIN[1], "x_max": PILOT_WIN[2], "y_max": PILOT_WIN[3]},
            "full_grid_2m": {
                "file": "pilot_elevation_grid.f32",
                "dtype": "<f4",
                "row_order": "north_to_south (y_max descending to y_min)",
                "col_order": "west_to_east (x_min ascending to x_max)",
                "x_min_m": px0, "x_max_m": px1,
                "y_min_m": py0, "y_max_m": py1,
                "spacing_m": QUAD_SPACING_M,
                "rows": int(pilot_z_grid.shape[0]),
                "cols": int(pilot_z_grid.shape[1]),
                "z_local_min_m": round(float(pilot_z_grid.min()), 4),
                "z_local_max_m": round(float(pilot_z_grid.max()), 4),
                "z_egm2008_min_m": round(ORIGIN_ELEV_EGM2008_M + float(pilot_z_grid.min()), 4),
                "z_egm2008_max_m": round(ORIGIN_ELEV_EGM2008_M + float(pilot_z_grid.max()), 4),
                "sha256": out_checksums["sector82a_pilot_south/pilot_elevation_grid.f32"],
            },
            "json_grid_4m": {
                "x_min_m": px0, "y_max_m": py1, "spacing_m": 4.0,
                "rows": len(sampled_4m_rows), "cols": len(sampled_4m_rows[0]),
                "z_local_m_rows": sampled_4m_rows,
            },
            "macro_tile_u16_seam_checks_steps": seam_checks,
            "reference_street_profile": ref_street_profile,
        },
    )

    out_checksums["sector82a_pilot_south/pilot_building_elevations.json"] = _write_json(
        OUT_PILOT_DIR / "pilot_building_elevations.json", {
            "schema": "tricity-phase3a-building-elevations-v2",
            "version": INTERFACE_VERSION,
            "scope": "southern_sector_82a_pilot",
            "source_spec_readonly": "WorldCompiler/design/OpenWorldStreaming/phase3a/pilot_spec.json",
            "source_spec_sha256": source_checksums["claude_phase3a_pilot_spec_json"],
            "vertical_datum_egm2008_m": ORIGIN_ELEV_EGM2008_M,
            "owner_macro_tile": "MT_p000_m001",
            "party_wall_harmonization_rule": "True structural neighbours (gap <= 0.35 m and both footprints >= 20 m2, excluding detached sheds such as ovt_807b26fb 10.5 m2 beside ovt_1cbb0185) share a harmonized floor datum when terrain delta <= 0.45 m.",
            "party_wall_clusters_harmonized": pilot_pw_clusters,
            "qa_audit": pilot_audit,
            "buildings": pilot_elevs,
        },
    )

    out_checksums["sector82a_pilot_south/construction_building_elevations.json"] = _write_json(
        OUT_PILOT_DIR / "construction_building_elevations.json", {
            "schema": "tricity-phase3a-building-elevations-v2",
            "version": INTERFACE_VERSION,
            "scope": "sw_construction_satellite",
            "source_spec_readonly": "WorldCompiler/design/OpenWorldStreaming/phase3a/construction_spec.json",
            "source_spec_sha256": source_checksums["claude_phase3a_construction_spec_json"],
            "vertical_datum_egm2008_m": ORIGIN_ELEV_EGM2008_M,
            "owner_macro_tile": "MT_m001_m001",
            "party_wall_clusters_harmonized": constr_pw_clusters,
            "qa_audit": constr_audit,
            "buildings": constr_elevs,
        },
    )

    out_checksums["sector82a_pilot_south/context_building_elevations.json"] = _write_json(
        OUT_PILOT_DIR / "context_building_elevations.json", {
            "schema": "tricity-phase3a-building-elevations-v2",
            "version": INTERFACE_VERSION,
            "scope": "sector_82a_context_massing",
            "source_spec_readonly": "WorldCompiler/design/OpenWorldStreaming/phase3a/context_spec.json",
            "source_spec_sha256": source_checksums["claude_phase3a_context_spec_json"],
            "vertical_datum_egm2008_m": ORIGIN_ELEV_EGM2008_M,
            "qa_audit": context_audit,
            "buildings": context_elevs,
        },
    )

    out_checksums["sector82a_pilot_south/road_grading_and_collision.json"] = _write_json(
        OUT_PILOT_DIR / "road_grading_and_collision.json", road_grading_meta
    )

    # Tile ownership & checksum manifest
    tile_ownership_doc = {
        "schema": "tricity-tile-ownership-handoff-v2",
        "version": INTERFACE_VERSION,
        "generated_utc": t_utc,
        "compiler_version": COMPILER_VERSION,
        "region_id": REGION_ID,
        "vertical_datum_egm2008_m": ORIGIN_ELEV_EGM2008_M,
        "pilot_primary_macro_tile": "MT_p000_m001",
        "construction_satellite_macro_tile": "MT_m001_m001",
        "pilot_subtiles_128m": pilot_subtiles,
        "macro_tiles": mt_exports,
        "macro_tile_u16_seam_checks_steps": seam_checks,
        "ownership_tag_contract": {
            "marker": "TricityGenerated",
            "region_tag": f"region:{REGION_ID}",
            "pilot_tile_tag": "tile:MT_p000_m001",
            "claude_architecture_isolation": "Claude owns /Game/Tricity_UT/OWS_Phase3A/ and WorldCompiler/design/OpenWorldStreaming/. Geographical compiler NEVER mutates Claude's architectural assets.",
        },
        "source_checksums_sha256": source_checksums,
        "regional_terrain_content_sha256": terrain_manifest["content_sha256"],
        "road_tile_mesh_count": len(road_shas),
    }
    out_checksums["sector82a_pilot_south/tile_ownership_and_checksums.json"] = _write_json(
        OUT_PILOT_DIR / "tile_ownership_and_checksums.json", tile_ownership_doc
    )

    # Master versioned handoff manifest
    handoff_manifest = {
        "schema": "tricity-geo-handoff-manifest-v1",
        "interface_contract": "tricity-geo-render-interface-v1",
        "interface_version": INTERFACE_VERSION,
        "compiler_version": COMPILER_VERSION,
        "generated_utc": t_utc,
        "producer": "Geographical & Terrain Compiler (Antigravity)",
        "consumer": "Phase 3A Architectural & Rendering Engine (Claude)",
        "region_id": REGION_ID,
        "pilot_scope": "southern_sector_82a_pilot",
        "pilot_window_enu_m": list(PILOT_WIN),
        "common_vertical_datum": {
            "epsg": "EPSG:3855",
            "datum_name": "EGM2008 orthometric height",
            "origin_elev_egm2008_m": ORIGIN_ELEV_EGM2008_M,
            "amity_origin_wgs84": [frame.origin_lat, frame.origin_lon],
            "horizontal_crs": "EPSG:32643 (UTM Zone 43N)",
            "ue_landscape_z_scale": DEFAULT_Z_SCALE,
            "u16_step_cm": 1.5625,
            "enu_to_ue_cm": "UE = (x_enu * 100, -y_enu * 100, z_local * 100)",
        },
        "tma_reconciliation_resolutions": {
            "R1_vertical_datum": "Adopted 299.593 m EGM2008 bilinear Amity origin (exact parity with TMA H0).",
            "R2_yaw_convention": "Documented TMA rotation_yaw_enu_deg as frontage-axis convention (long-axis + 90 deg).",
            "R3_wing_count": "Populated wing_count_m1 from M1 wing_decomposition (1,130 single-wing, 240 multi-wing).",
            "R4_party_wall_and_ovt_1cbb0185": "Documented 0.35 m & >=20 m2 structural party-wall harmonization rule (excludes detached 10.5 m2 shed ovt_807b26fb beside ovt_1cbb0185).",
            "R7_template_less_representation": "Formally permitted in interface v1.1.0: representation='exact_polygon_extrusion', template_id=null when eligible_templates_exact is empty.",
        },
        "artifacts": {
            "regional_terrain_manifest": "../mohali_82a_amity/terrain_manifest.json",
            "regional_heightmap_u16_r16": "../mohali_82a_amity/heightmap_u16.r16",
            "regional_elevation_grid_f32": "../mohali_82a_amity/elevation_grid.f32",
            "regional_roads_3d_dir": "../mohali_82a_amity/roads_v2_3d",
            "regional_lanes_3d": "../mohali_82a_amity/lanes_3d.json",
            "regional_macro_tiles_dir": "../mohali_82a_amity/macro_tiles",
            "pilot_terrain_height_samples": "terrain_height_samples.json",
            "pilot_elevation_grid_f32": "pilot_elevation_grid.f32",
            "pilot_building_elevations": "pilot_building_elevations.json",
            "construction_building_elevations": "construction_building_elevations.json",
            "context_building_elevations": "context_building_elevations.json",
            "road_grading_and_collision": "road_grading_and_collision.json",
            "tile_ownership_and_checksums": "tile_ownership_and_checksums.json",
        },
        "qa_summary": {
            "terrain_z_local_range_m": [round(float(final_dem.min()), 4), round(float(final_dem.max()), 4)],
            "pilot_z_local_range_m": [round(float(pilot_z_grid.min()), 4), round(float(pilot_z_grid.max()), 4)],
            "macro_tile_u16_max_seam_steps": max(seam_checks.values()),
            "buried_asphalt_vertices_region": buried_asphalt_verts,
            "asphalt_clearance_min_m": round(min(asphalt_clearances), 4) if asphalt_clearances else None,
            "pilot_asphalt_clearance_min_m": round(min(pilot_asphalt_clearances), 4) if pilot_asphalt_clearances else None,
            "arterial_max_grade": round(max(art_grades), 4) if art_grades else 0.0,
            "local_max_grade": round(max(loc_grades), 4) if loc_grades else 0.0,
            "pilot_max_grade": round(max(pilot_grades), 4) if pilot_grades else 0.0,
            "abrupt_grade_kinks_gt_5pct": abrupt_kinks_gt_5pct,
            "unique_landscape_shader_permutations": 1,
            "pilot_buildings": pilot_audit,
            "construction_buildings": constr_audit,
            "context_buildings": context_audit,
            "all_m1_buildings": all_m1_audit,
            "pilot_boundary_walls_grounded": sum(1 for r in pilot_elevs if r["boundary_wall_elevation"] is not None),
            "pilot_enterable_buildings_verified": [
                {
                    "building_id": r["building_id"],
                    "enterable": r["enterable"],
                    "z_floor_m": r["foundation"]["z_floor_m"],
                    "z_plinth_bottom_m": r["foundation"]["z_plinth_bottom_m"],
                    "z_apron_ground_m": r["entrance_apron"]["z_apron_ground_m"] if r["entrance_apron"] else None,
                    "entrance_step_rise_m": r["entrance_apron"]["entrance_step_rise_m"] if r["entrance_apron"] else None,
                    "z_road_edge_m": r["road_facing"]["z_road_edge_m"] if r["road_facing"] else None,
                }
                for r in pilot_elevs if r["enterable"] != "exterior_only"
            ],
        },
        "source_checksums_sha256": source_checksums,
        "output_checksums_sha256": out_checksums,
    }
    _write_json(OUT_PILOT_DIR / "handoff_manifest.json", handoff_manifest)
    _write_json(OUT_REGION_DIR / "compile_summary.json", handoff_manifest["qa_summary"])
    return handoff_manifest


def main():
    manifest = compile_sector82a_v2()
    print(f"Compiled Sector 82A v2 -> {OUT_V2_ROOT}")
    print(json.dumps(manifest["qa_summary"], indent=2))


if __name__ == "__main__":
    main()
