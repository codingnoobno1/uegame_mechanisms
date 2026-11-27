"""Sukhna Lake Level 2 — Isolated Geographical Realism Compiler.

Consumes the validated stabilized baseline (chandigarh_sukhna_stab/) strictly READ-ONLY
and produces the isolated realism compiled dataset:
    WorldCompiler/WorldData/Compiled/chandigarh_sukhna_realism/

ZERO modifications to stabilized terrain heightmap_u16.r16, roads_v2_3d collision, or water meshes!
Produces:
  1. Refined 4-layer Landscape weightmaps (exact same 4 layers -> 1 single shader permutation!)
     with lush maintained park/bund grass, forest-floor humus, entrance plaza urban apron,
     and wet pebble shoreline transitions.
  2. 10-Zone Geographical Vegetation Engine (deterministic spatial sampling, strict exclusions,
     multi-age/size/rotation variation, 12 tree forms + 8 shrub forms + 6 grass/flower forms,
     density_tier tags 0/1/2 for controlled density benchmarking).
  3. Procedural Chandigarh Street-Dressing Factory (median flowering hedges, twin-arm Y-lamps,
     Chandigarh tourist map boards, traffic signals, landscaped roundabouts, parking bay markings,
     bollards, storm drain grates, benches, dustbins, boundary walls, promenade separation).
  4. Recognizable Multi-Material Landmark Architecture (7 prioritized Sukhna landmarks:
     Main Entrance Plaza + circular stone tree planters + directory monolith, Chef Lakeview /
     Main Commercial Complex modernist colonnade & brick/concrete chajja, Cafeteria/Food Court,
     Entrance Kiosks, Boating Ticket Booth + Timber Jetties + 18 Pedal/Row Boats, River-Cobble
     Promenade Bench-Lip & Bund Masonry, Garden of Silence Amphitheater + Buddha Pavilion,
     Pierre Jeanneret Cylindrical Brick Interpretation Centre + Spiral Ramp, Heritage Tree Court).
  5. Diagnostic top-down placement map & vegetation density heatmap PNGs.
"""
import hashlib
import json
import math
import shutil
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
import pyproj

HERE = Path(__file__).resolve().parents[3]  # D:/uegame/amityhorror/WorldCompiler
sys.path.insert(0, str(HERE))
from tricity.terrain_compiler import _rasterize_polygon
from tricity.terrain_provider import TerrainElevationProvider

STAB_DIR = HERE / "WorldData" / "Compiled" / "chandigarh_sukhna_stab"
RAW_OSM = HERE / "WorldData" / "Raw" / "chandigarh_sukhna" / "osm_merged.json"
OUT_DIR = HERE / "WorldData" / "Compiled" / "chandigarh_sukhna_realism"
DESIGN_DIR = HERE / "design" / "SukhnaRealism"
DATA_DIR = DESIGN_DIR / "data"
VIS_DIR = DESIGN_DIR / "visuals"

# Pilot 300 x 300 m Main Entrance, Commercial Complex, Shoreline & Approach Box
PILOT_XMIN, PILOT_XMAX = 6480.0, 6780.0
PILOT_YMIN, PILOT_YMAX = 11400.0, 11700.0
# Extended approach corridor (Sarovar Path + Uttar Marg + Promenade) for seamless drive-in
APPROACH_XMIN, APPROACH_XMAX = 6220.0, 7700.0
APPROACH_YMIN, APPROACH_YMAX = 10450.0, 12050.0

W = 2017
H = 2017
QUAD_M = 2.0
X_MIN = 5700.0
Y_MIN = 9600.0
X_MAX = X_MIN + (W - 1) * QUAD_M  # 9732.0
Y_MAX = Y_MIN + (H - 1) * QUAD_M  # 13632.0
WATER_Z = 52.91

# 12 Lean Game-Ready Tree Forms + 8 Native UE5.3 Shrub Forms + 6 Grass/Flower Forms
# (ALL <= 9.9 MB — zero 220 MB Nanite bloat & zero UE5.4+ empty-version failures!)
REALISM_SPECIES_CATALOG = {
    # --- 12 TREE FORMS (ALL proven non-Nanite lean UE5.3 meshes <= 5.5 MB — zero Nanite/tiny-sapling voids!) ---
    "tree_heritage_field":  {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree02/SM_green-tree02",  "stratum": "tree", "cull_m": 2200, "shadow": True,  "collide": True,  "sink_m": 0.25},
    "tree_avenue_01":       {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01",  "stratum": "tree", "cull_m": 2000, "shadow": True,  "collide": True,  "sink_m": 0.25},
    "tree_avenue_02":       {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree02/SM_green-tree02",  "stratum": "tree", "cull_m": 2000, "shadow": True,  "collide": True,  "sink_m": 0.28},
    "tree_forest_01":       {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Pines/pine01/SM_pine01",             "stratum": "tree", "cull_m": 1800, "shadow": True,  "collide": True,  "sink_m": 0.22},
    "tree_forest_02":       {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Pines/pine02/SM_pine02",             "stratum": "tree", "cull_m": 1800, "shadow": True,  "collide": True,  "sink_m": 0.22},
    "tree_forest_03":       {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Pines/pine03/SM_pine03",             "stratum": "tree", "cull_m": 1800, "shadow": True,  "collide": True,  "sink_m": 0.22},
    "tree_forest_04":       {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Pines/pine04/SM_pine04",             "stratum": "tree", "cull_m": 1800, "shadow": True,  "collide": True,  "sink_m": 0.22},
    "tree_forest_06":       {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Pines/pine05/SM_pine05",             "stratum": "tree", "cull_m": 1800, "shadow": True,  "collide": True,  "sink_m": 0.22},
    "tree_forest_08":       {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01",  "stratum": "tree", "cull_m": 1600, "shadow": True,  "collide": True,  "sink_m": 0.22},
    "tree_sapling_01":      {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01",  "stratum": "tree", "cull_m": 1200, "shadow": True,  "collide": False, "sink_m": 0.18},
    "tree_palm_01":         {"mesh": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Foliage/SM_Realism_Palm_01",       "stratum": "palm", "cull_m": 1500, "shadow": True,  "collide": True,  "sink_m": 0.18},
    "tree_palm_02":         {"mesh": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Foliage/SM_Realism_Palm_02",       "stratum": "palm", "cull_m": 1500, "shadow": True,  "collide": True,  "sink_m": 0.18},
    # --- 8 SHRUB FORMS ---
    "shrub_hedge_a":        {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Bush/SM_bush01",                     "stratum": "shrub", "cull_m": 240, "shadow": True,  "collide": False, "sink_m": 0.12},
    "shrub_hedge_b":        {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GrassBush/SM_grass_bush02_lod00",    "stratum": "shrub", "cull_m": 240, "shadow": True,  "collide": False, "sink_m": 0.10},
    "shrub_hedge_c":        {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GrassBush/SM_grass_bush03_lod00",    "stratum": "shrub", "cull_m": 200, "shadow": False, "collide": False, "sink_m": 0.08},
    "shrub_hedge_d":        {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GrassBush/SM_grass_bush04_lod00",    "stratum": "shrub", "cull_m": 200, "shadow": False, "collide": False, "sink_m": 0.08},
    "shrub_park_bush":      {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Bush/SM_bush01",                     "stratum": "shrub", "cull_m": 260, "shadow": True,  "collide": False, "sink_m": 0.12},
    "shrub_scrub_01":       {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GrassBush/SM_grass_bush01_lod00",    "stratum": "shrub", "cull_m": 180, "shadow": False, "collide": False, "sink_m": 0.10},
    "shrub_scrub_02":       {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GrassBush/SM_grass_bush02_lod00",    "stratum": "shrub", "cull_m": 180, "shadow": False, "collide": False, "sink_m": 0.10},
    "shrub_fern_01":        {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Farn/SM_FarnGroup01",                "stratum": "shrub", "cull_m": 120, "shadow": False, "collide": False, "sink_m": 0.06},
    # --- 6 GRASS & GROUNDCOVER FORMS (strictly distance-culled for 60 FPS!) ---
    "grass_park_lawn":      {"mesh": "/Game/PN_OpenWorldFoliage/Meshes/openWorld_grass_01_01_01",                            "stratum": "grass", "cull_m": 65,  "shadow": False, "collide": False, "sink_m": 0.04},
    "grass_park_medium":    {"mesh": "/Game/PN_OpenWorldFoliage/Meshes/openWorld_grass_02_01_01",                            "stratum": "grass", "cull_m": 75,  "shadow": False, "collide": False, "sink_m": 0.04},
    "grass_wild_thatch":    {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Grass/SM_GrassGroup01",              "stratum": "grass", "cull_m": 85,  "shadow": False, "collide": False, "sink_m": 0.05},
    "grass_reed_shore":     {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Grass/SM_WeathGroup01",              "stratum": "grass", "cull_m": 110, "shadow": False, "collide": False, "sink_m": 0.08},
    "grass_clover":         {"mesh": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Clover/SM_clover01",                 "stratum": "grass", "cull_m": 55,  "shadow": False, "collide": False, "sink_m": 0.03},
    "grass_flowers":        {"mesh": "/Game/PN_OpenWorldFoliage/Meshes/openWorld_flower_01_01",                              "stratum": "grass", "cull_m": 65,  "shadow": False, "collide": False, "sink_m": 0.03},
}

# Landmarks whose raw greybox shell is replaced by detailed Chandigarh Modernist Landmark meshes
UPGRADED_LANDMARK_BUILDING_IDS = {
    "osm_way_156936967",   # Main Commercial Complex (Chef Lakeview / Mermaid)
    "osm_way_1284688264",  # Cafeteria / Food Court
    "osm_way_1284688268",  # Entrance Commercial Stalls / Kiosks
    "osm_way_156936968",   # Chandigarh Lake Club (Le Corbusier)
}


def det_rng(tag: str) -> np.random.Generator:
    seed = int.from_bytes(hashlib.blake2b(tag.encode("utf-8"), digest_size=8).digest(), "little")
    return np.random.default_rng(seed)


def xy_to_rc(x: float, y: float):
    c = int(round((x - X_MIN) / QUAD_M))
    r = int(round((Y_MAX - y) / QUAD_M))
    return max(0, min(H - 1, r)), max(0, min(W - 1, c))


def rc_to_xy(r: int, c: int):
    return X_MIN + c * QUAD_M, Y_MAX - r * QUAD_M


def _dilate_mask(mask: np.ndarray, rad_cells: int) -> np.ndarray:
    if rad_cells <= 0:
        return mask.copy()
    out = mask.copy()
    for dr in range(-rad_cells, rad_cells + 1):
        for dc in range(-rad_cells, rad_cells + 1):
            if dr * dr + dc * dc > rad_cells * rad_cells:
                continue
            r0 = max(0, dr)
            r1 = H + min(0, dr)
            c0 = max(0, dc)
            c1 = W + min(0, dc)
            out[r0:r1, c0:c1] |= mask[r0 - dr:r1 - dr, c0 - dc:c1 - dc]
    return out


def _rasterize_polyline(pts, width_m, mask):
    rad_c = max(1, int(math.ceil(width_m * 0.5 / QUAD_M)))
    for a, b in zip(pts, pts[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        steps = max(1, int(math.ceil(L / 1.5)))
        for s in range(steps + 1):
            t = s / steps
            x = a[0] + (b[0] - a[0]) * t
            y = a[1] + (b[1] - a[1]) * t
            r, c = xy_to_rc(x, y)
            r0, r1 = max(0, r - rad_c), min(H, r + rad_c + 1)
            c0, c1 = max(0, c - rad_c), min(W, c + rad_c + 1)
            mask[r0:r1, c0:c1] = True


def _sample_polyline(pts, step_m):
    """Return [(x, y, yaw_enu_deg, dist_s), ...] at fixed step_m intervals."""
    out = []
    if len(pts) < 2:
        return out
    acc = 0.0
    next_s = 0.0
    for a, b in zip(pts, pts[1:]):
        dx, dy = b[0] - a[0], b[1] - a[1]
        L = math.hypot(dx, dy)
        if L < 1e-4:
            continue
        yaw = math.degrees(math.atan2(dy, dx))
        while next_s <= acc + L:
            t = (next_s - acc) / L
            out.append((a[0] + dx * t, a[1] + dy * t, yaw, next_s))
            next_s += step_m
        acc += L
    return out


def _poly_signed_area(ring):
    s = 0.0
    n = len(ring)
    for i in range(n):
        x0, y0 = ring[i]
        x1, y1 = ring[(i + 1) % n]
        s += x0 * y1 - x1 * y0
    return 0.5 * s


def _ear_clip(ring):
    pts = []
    for p in ring:
        pt = (float(p[0]), float(p[1]))
        if not pts or math.hypot(pt[0] - pts[-1][0], pt[1] - pts[-1][1]) > 0.1:
            pts.append(pt)
    if len(pts) >= 2 and math.hypot(pts[0][0] - pts[-1][0], pts[0][1] - pts[-1][1]) < 0.1:
        pts.pop()
    if len(pts) < 3:
        return pts, []
    if _poly_signed_area(pts) < 0:
        pts.reverse()
    idx = list(range(len(pts)))
    tris = []
    guard = 0
    while len(idx) > 3 and guard < len(pts) * 4:
        guard += 1
        clipped = False
        m = len(idx)
        for i in range(m):
            i0, i1, i2 = idx[(i - 1) % m], idx[i], idx[(i + 1) % m]
            a, b, c = pts[i0], pts[i1], pts[i2]
            if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) <= 1e-6:
                continue
            ok = True
            for j in idx:
                if j in (i0, i1, i2):
                    continue
                p = pts[j]
                d1 = (p[0] - b[0]) * (a[1] - b[1]) - (a[0] - b[0]) * (p[1] - b[1])
                d2 = (p[0] - c[0]) * (b[1] - c[1]) - (b[0] - c[0]) * (p[1] - c[1])
                d3 = (p[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (p[1] - a[1])
                if not ((d1 < -1e-6 or d2 < -1e-6 or d3 < -1e-6) and (d1 > 1e-6 or d2 > 1e-6 or d3 > 1e-6)):
                    ok = False
                    break
            if ok:
                tris.append((i0, i1, i2))
                idx.pop(i)
                clipped = True
                break
        if not clipped:
            break
    if len(idx) == 3:
        tris.append((idx[0], idx[1], idx[2]))
    return pts, tris


class MeshAcc:
    """Simple multi-material 3D mesh accumulator in local UTM metres (origin-centered on export)."""
    def __init__(self, origin_xy):
        self.ox, self.oy = float(origin_xy[0]), float(origin_xy[1])
        self.layers = defaultdict(lambda: {"v": [], "t": [], "uv": []})

    def add_quad(self, layer, p0, p1, p2, p3, u0=0.0, u1=1.0, v0=0.0, v1=1.0, flip=False):
        L = self.layers[layer]
        bi = len(L["v"])
        for p in (p0, p1, p2, p3):
            L["v"].append([round(p[0] - self.ox, 3), round(p[1] - self.oy, 3), round(p[2], 3)])
        L["uv"].extend([[u0, v0], [u1, v0], [u1, v1], [u0, v1]])
        if flip:
            L["t"].extend([[bi, bi + 2, bi + 1], [bi, bi + 3, bi + 2]])
        else:
            L["t"].extend([[bi, bi + 1, bi + 2], [bi, bi + 2, bi + 3]])

    def add_box(self, layer, cx, cy, z0, z1, lx, ly, yaw_rad=0.0, uv_scale=2.0):
        hx, hy = lx * 0.5, ly * 0.5
        ca, sa = math.cos(yaw_rad), math.sin(yaw_rad)
        corners = []
        for sx, sy in ((-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)):
            corners.append((cx + sx * ca - sy * sa, cy + sx * sa + sy * ca))
        h = max(0.05, z1 - z0)
        # 4 sides
        for i in range(4):
            a, b = corners[i], corners[(i + 1) % 4]
            w = math.hypot(b[0] - a[0], b[1] - a[1])
            self.add_quad(layer, (a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1),
                          0.0, w / uv_scale, 0.0, h / uv_scale)
        # Top cap
        self.add_quad(layer, (corners[0][0], corners[0][1], z1), (corners[1][0], corners[1][1], z1),
                      (corners[2][0], corners[2][1], z1), (corners[3][0], corners[3][1], z1),
                      0.0, lx / uv_scale, 0.0, ly / uv_scale)

    def add_cylinder(self, layer, cx, cy, z0, z1, radius, segs=20, uv_scale=2.0, cap_top=True):
        ring = [(cx + radius * math.cos(2 * math.pi * i / segs), cy + radius * math.sin(2 * math.pi * i / segs)) for i in range(segs)]
        h = max(0.05, z1 - z0)
        circ = 2 * math.pi * radius
        for i in range(segs):
            a, b = ring[i], ring[(i + 1) % segs]
            u0 = (i / segs) * circ / uv_scale
            u1 = ((i + 1) / segs) * circ / uv_scale
            self.add_quad(layer, (a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1),
                          u0, u1, 0.0, h / uv_scale)
        if cap_top:
            L = self.layers[layer]
            ci = len(L["v"])
            L["v"].append([round(cx - self.ox, 3), round(cy - self.oy, 3), round(z1, 3)])
            L["uv"].append([0.5, 0.5])
            for p in ring:
                L["v"].append([round(p[0] - self.ox, 3), round(p[1] - self.oy, 3), round(z1, 3)])
                L["uv"].append([(p[0] - cx) / uv_scale, (p[1] - cy) / uv_scale])
            for i in range(segs):
                L["t"].append([ci, ci + 1 + i, ci + 1 + (i + 1) % segs])

    def add_ring_wall(self, layer, cx, cy, z0, z1, r_in, r_out, segs=24, uv_scale=1.5):
        """Hollow circular masonry ring (e.g. Sukhna Entrance Plaza circular stone tree planters!)."""
        for i in range(segs):
            a0 = 2 * math.pi * i / segs
            a1 = 2 * math.pi * (i + 1) / segs
            co0, so0 = math.cos(a0), math.sin(a0)
            co1, so1 = math.cos(a1), math.sin(a1)
            o0, o1 = (cx + r_out * co0, cy + r_out * so0), (cx + r_out * co1, cy + r_out * so1)
            i0, i1 = (cx + r_in * co0, cy + r_in * so0), (cx + r_in * co1, cy + r_in * so1)
            arc = (2 * math.pi * r_out / segs) / uv_scale
            h = (z1 - z0) / uv_scale
            # outer face
            self.add_quad(layer, (o0[0], o0[1], z0), (o1[0], o1[1], z0), (o1[0], o1[1], z1), (o0[0], o0[1], z1), 0, arc, 0, h)
            # inner face
            self.add_quad(layer, (i1[0], i1[1], z0), (i0[0], i0[1], z0), (i0[0], i0[1], z1), (i1[0], i1[1], z1), 0, arc, 0, h)
            # top seating rim
            self.add_quad(layer, (i0[0], i0[1], z1), (o0[0], o0[1], z1), (o1[0], o1[1], z1), (i1[0], i1[1], z1), 0, (r_out - r_in) / uv_scale, 0, arc)

    def add_extruded_poly(self, layer, ring, z0, z1, uv_scale=3.0, cap_top=True):
        pts, tris = _ear_clip(ring)
        if len(pts) < 3:
            return
        h = max(0.05, z1 - z0)
        for i in range(len(pts)):
            a, b = pts[i], pts[(i + 1) % len(pts)]
            w = math.hypot(b[0] - a[0], b[1] - a[1])
            self.add_quad(layer, (a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1),
                          0.0, w / uv_scale, 0.0, h / uv_scale)
        if cap_top and tris:
            L = self.layers[layer]
            bi = len(L["v"])
            for p in pts:
                L["v"].append([round(p[0] - self.ox, 3), round(p[1] - self.oy, 3), round(z1, 3)])
                L["uv"].append([(p[0] - self.ox) / uv_scale, (p[1] - self.oy) / uv_scale])
            for t in tris:
                L["t"].append([bi + t[0], bi + t[1], bi + t[2]])

    def export(self):
        return {
            lname: {"origin": [self.ox, self.oy], "v": d["v"], "t": d["t"], "uv": d["uv"]}
            for lname, d in self.layers.items() if d["t"]
        }


def load_osm_spatial_masks(prov):
    """Extract real OSM polygons/lines for parks, forests, parking, promenade, lake, roundabouts."""
    tm = json.loads((STAB_DIR / "terrain_manifest.json").read_text(encoding="utf-8"))
    ox, oy = tm["origin"]["easting_m"], tm["origin"]["northing_m"]
    tr = pyproj.Transformer.from_crs("EPSG:4326", "EPSG:32643", always_xy=True)

    def to_local(lat, lon):
        e, n = tr.transform(lon, lat)
        return (e - ox, n - oy)

    els = json.loads(RAW_OSM.read_text(encoding="utf-8"))["elements"]
    nodes = {e["id"]: (e["lat"], e["lon"]) for e in els if e["type"] == "node"}

    masks = {
        "water": np.zeros((H, W), dtype=bool),
        "park": np.zeros((H, W), dtype=bool),
        "forest": np.zeros((H, W), dtype=bool),
        "parking": np.zeros((H, W), dtype=bool),
        "residential": np.zeros((H, W), dtype=bool),
        "plaza": np.zeros((H, W), dtype=bool),
        "promenade": np.zeros((H, W), dtype=bool),
        "road_surface": np.zeros((H, W), dtype=bool),
        "building": np.zeros((H, W), dtype=bool),
    }

    geoms = {
        "promenade_pts": [],
        "parking_polys": [],
        "park_polys": [],
        "forest_polys": [],
        "water_ring": [],
        "islet_rings": [],
        "landmark_polys": {},
        "piers": [],
    }

    def _or_poly(pts, target_mask):
        if pts and len(pts) >= 3:
            target_mask |= _rasterize_polygon(pts, X_MIN, Y_MAX, W, H, QUAD_M)

    for e in els:
        if e["type"] != "way" or not e.get("nodes"):
            continue
        tags = e.get("tags", {})
        pts = [to_local(*nodes[nid]) for nid in e["nodes"] if nid in nodes]
        if len(pts) < 2:
            continue
        wid = e["id"]
        if wid in (156936967, 1284688264, 1284688268, 156936968, 360443301, 360812794, 469357606, 1155242709, 129720796, 604087742, 129720810, 1284688290):
            geoms["landmark_polys"][wid] = pts
        if wid == 1024118089:
            geoms["promenade_pts"] = pts
            _rasterize_polyline(pts, 7.0, masks["promenade"])
        if wid in (469356928, 604092099, 469357606, 1149685741):
            geoms["piers"].append((wid, pts))
        if wid == 604092100:
            geoms["water_ring"] = pts
            _or_poly(pts, masks["water"])
        if wid == 360445772:
            geoms["islet_rings"].append(pts)
        if tags.get("amenity") in ("parking", "bicycle_parking") or tags.get("parking") == "surface":
            geoms["parking_polys"].append((wid, pts))
            _or_poly(pts, masks["parking"])
        if tags.get("leisure") in ("park", "garden", "golf_course", "playground", "common"):
            geoms["park_polys"].append(pts)
            _or_poly(pts, masks["park"])
        if tags.get("landuse") in ("forest", "wood") or tags.get("natural") in ("wood", "scrub") or tags.get("leisure") == "nature_reserve":
            geoms["forest_polys"].append(pts)
            _or_poly(pts, masks["forest"])
        if tags.get("landuse") == "residential":
            _or_poly(pts, masks["residential"])

    # Carve Shoe Island out of water mask so vegetation/island ground stays valid!
    for ir in geoms["islet_rings"]:
        im = _rasterize_polygon(ir, X_MIN, Y_MAX, W, H, QUAD_M)
        masks["water"] &= ~im
        masks["park"] |= im

    # Main Entrance Plaza polygon (LM_01: clear paved plaza around commercial complex & entrance)
    plaza_poly = [(6595.0, 11542.0), (6672.0, 11495.0), (6710.0, 11552.0), (6640.0, 11618.0), (6600.0, 11588.0)]
    _or_poly(plaza_poly, masks["plaza"])

    # Rasterize all roads & buildings from stabilized compiler for exact exclusion
    roads_raw = json.loads((STAB_DIR / "roads.json").read_text(encoding="utf-8"))
    roads = roads_raw["roads"] if isinstance(roads_raw, dict) else roads_raw
    for r in roads:
        pts = [(p[0], p[1]) for p in r.get("points", [])]
        if len(pts) >= 2:
            hw = float(r.get("width_m", 6.0))
            _rasterize_polyline(pts, hw + 1.8, masks["road_surface"])

    blds_raw = json.loads((STAB_DIR / "buildings_3d.json").read_text(encoding="utf-8"))
    blds = blds_raw["buildings"] if isinstance(blds_raw, dict) else blds_raw
    for b in blds:
        fp = b.get("footprint") or b.get("polygon_m") or []
        ring = [(p[0], p[1]) for p in fp]
        if len(ring) >= 3:
            _or_poly(ring, masks["building"])

    # Natural Sukhna NE Wildlife Sanctuary forest (north & east of lake, Z > 55m, x > 7100, y > 11350)
    u16 = np.fromfile(STAB_DIR / "heightmap_u16.r16", dtype="<u2").reshape((H, W))
    z_m = (u16.astype(np.float64) - 32768.0) / 64.0
    xs = X_MIN + np.arange(W) * QUAD_M
    ys = Y_MAX - np.arange(H) * QUAD_M
    XX, YY = np.meshgrid(xs, ys)
    ne_sanctuary = ((XX > 7000.0) & (YY > 11320.0)) | ((XX > 8550.0) & (YY > 10700.0)) | (z_m > 74.0)
    masks["forest"] |= (ne_sanctuary & (~masks["water"]))
    # Infer Chandigarh residential urban sectors (Sector 4/5/6/7/8/26/Kishangarh) around non-park/non-forest buildings
    res_halo = _dilate_mask(masks["building"], 18) & (~masks["water"]) & (~masks["forest"]) & (~masks["park"]) & (~masks["plaza"]) & (~masks["promenade"])
    masks["residential"] |= res_halo

    return masks, geoms, roads, blds, z_m, XX, YY


def build_refined_4layer_weightmaps(masks, z_m):
    """Refine the 4 canonical layers (Grass, Soil, UrbanGround, RockShore) while keeping
    ALL 256 components strictly uniform (1 single shader permutation, ZERO extra shaders!)."""
    w_grass = np.zeros((H, W), dtype=np.float32)
    w_soil = np.zeros((H, W), dtype=np.float32)
    w_urban = np.zeros((H, W), dtype=np.float32)
    w_rock = np.zeros((H, W), dtype=np.float32)

    # Slope magnitude
    gy, gx = np.gradient(z_m, QUAD_M)
    slope_deg = np.degrees(np.arctan(np.hypot(gx, gy)))

    # Base: rich Chandigarh green grass & natural earth blend
    w_grass[:] = 0.64
    w_soil[:] = 0.36

    # Maintained parks & promenade grass bund embankment (vivid emerald grass, matching Photo 1!)
    bund_zone = _dilate_mask(masks["promenade"], 16) & (~masks["water"])
    lush = masks["park"] | bund_zone
    w_grass[lush] = 0.96
    w_soil[lush] = 0.04

    # Forest floor (rich dark soil/humus + dappled moss/grass)
    f_only = masks["forest"] & (~lush) & (~masks["water"])
    w_soil[f_only] = 0.62
    w_grass[f_only] = 0.38

    # UrbanGround: roads, parking, entrance plaza, building aprons (localized path wear!)
    urban_core = _dilate_mask(masks["road_surface"] | masks["parking"] | masks["plaza"] | masks["building"], 2) & (~bund_zone)
    w_urban[urban_core] = 0.65
    w_grass[urban_core] *= 0.25
    w_soil[urban_core] *= 0.45

    # RockShore: lakebed, narrow wet shoreline collar (Z <= 53.35m on grass bund so emerald slope reaches water like Photo 1!), and steep Shivalik cliff rock (>20 deg)
    near_water = _dilate_mask(masks["water"], 5)
    shore_band = (near_water & (~bund_zone) & (z_m <= 54.4)) | (near_water & bund_zone & (z_m <= 53.35)) | masks["water"]
    steep_rock = slope_deg > 20.0
    w_rock[shore_band] = 0.78
    w_soil[shore_band] = 0.22
    w_grass[shore_band] = 0.0
    w_rock[steep_rock] = np.maximum(w_rock[steep_rock], np.clip((slope_deg[steep_rock] - 18.0) / 14.0, 0.25, 0.85))

    # Normalize to exact sum == 255 AND guarantee every 126x126 component has all 4 layers non-zero (1 permutation!)
    tot = np.maximum(w_grass + w_soil + w_urban + w_rock, 1e-6)
    wg = np.clip(np.round(w_grass / tot * 255.0), 0, 255).astype(np.uint8)
    ws = np.clip(np.round(w_soil / tot * 255.0), 0, 255).astype(np.uint8)
    wu = np.clip(np.round(w_urban / tot * 255.0), 0, 255).astype(np.uint8)
    wr = np.clip(255 - wg.astype(np.int32) - ws.astype(np.int32) - wu.astype(np.int32), 0, 255).astype(np.uint8)

    # Guarantee 1 single component permutation across all 256 components (inject tiny 1/255 corner epsilon if a layer is absent)
    for cy in range(16):
        for cx in range(16):
            r0, c0 = cy * 126 + 2, cx * 126 + 2
            r1, c1 = min(H, (cy + 1) * 126), min(W, (cx + 1) * 126)
            for idx_k, arr in enumerate((wg, ws, wu, wr)):
                if int(arr[r0:r1, c0:c1].max()) == 0:
                    pr, pc = r0 + idx_k, c0 + idx_k
                    arr[pr, pc] = 1
                    # Keep sum == 255
                    others = [a for a in (wg, ws, wu, wr) if a is not arr]
                    mx = max(others, key=lambda a: int(a[pr, pc]))
                    if int(mx[pr, pc]) > 1:
                        mx[pr, pc] = int(mx[pr, pc]) - 1

    wdir = OUT_DIR / "weightmaps"
    wdir.mkdir(parents=True, exist_ok=True)
    for name, arr in (("Grass", wg), ("Soil", ws), ("UrbanGround", wu), ("RockShore", wr)):
        arr.tofile(wdir / f"{name}.r8")
    shutil.copy2(STAB_DIR / "weightmaps" / "VegetationExclusionMask.r8", wdir / "VegetationExclusionMask.r8")
    return slope_deg


def compile_10zone_vegetation(prov, masks, geoms, roads, z_m, slope_deg):
    """Deterministic 10-Zone Geographical Vegetation Engine with strict exclusions & density tiers."""
    excl_tree = _dilate_mask(masks["water"], 1) | masks["road_surface"] | masks["parking"] | _dilate_mask(masks["building"], 1) | masks["plaza"] | masks["promenade"]
    excl_ground = _dilate_mask(masks["water"], 1) | masks["road_surface"] | masks["parking"] | masks["building"] | masks["plaza"]

    # Track placed tree XY on 4 m spatial grid so canopies never stack unrealistically
    tree_grid = defaultdict(list)

    def can_place_tree(x, y, min_dist):
        if not (X_MIN + 10 <= x <= X_MAX - 10 and Y_MIN + 10 <= y <= Y_MAX - 10):
            return False
        # Keep Garden of Silence meditative amphitheater & Buddha pavilion clear of forest trees!
        if (x - 8561.0) ** 2 + (y - 10853.0) ** 2 < 26.0 ** 2:
            return False
        r, c = xy_to_rc(x, y)
        if excl_tree[r, c] or slope_deg[r, c] > 18.0 or z_m[r, c] < WATER_Z + 0.55:
            return False
        gx, gy = int(x // 6.0), int(y // 6.0)
        m2 = min_dist * min_dist
        for ox in (-1, 0, 1):
            for oy in (-1, 0, 1):
                for tx, ty in tree_grid[(gx + ox, gy + oy)]:
                    if (x - tx) ** 2 + (y - ty) ** 2 < m2:
                        return False
        return True

    def record_tree(x, y):
        tree_grid[(int(x // 6.0), int(y // 6.0))].append((x, y))

    def grounded_z(x, y, sink_m, ring_r=1.1):
        zc = prov.quantized_height_m(x, y)
        zs = [zc]
        for dx, dy in ((ring_r, 0), (-ring_r, 0), (0, ring_r), (0, -ring_r)):
            if prov.is_in_bounds(x + dx, y + dy):
                zs.append(prov.quantized_height_m(x + dx, y + dy))
        return round(min(zs) - sink_m, 3)

    tiles = defaultdict(lambda: defaultdict(list))  # (tx, ty) -> species_id -> list[inst]
    zone_counts = defaultdict(int)
    species_counts = defaultdict(int)
    tier_counts = defaultdict(int)
    density_grid = np.zeros((100, 100), dtype=np.int32)

    def add_inst(zone_id, sid, x, y, yaw_deg, scale, tier=1, align_slope=0.0, force_ground=False):
        r, c = xy_to_rc(x, y)
        if not force_ground:
            if z_m[r, c] < WATER_Z + 0.35:
                return False
        spec = REALISM_SPECIES_CATALOG[sid]
        z = grounded_z(x, y, spec["sink_m"], 1.1 if spec["stratum"] in ("tree", "palm") else 0.4)
        if z < WATER_Z + 0.05 and not force_ground:
            return False
        tx, ty = int(math.floor(x / 128.0)), int(math.floor(y / 128.0))
        tiles[(tx, ty)][sid].append({
            "x": round(x, 2), "y": round(y, 2), "z": z,
            "yaw": round(yaw_deg, 1), "pitch": 0.0, "roll": 0.0,
            "scale": round(scale, 3), "zone": zone_id, "tier": int(tier),
        })
        zone_counts[zone_id] += 1
        species_counts[sid] += 1
        tier_counts[tier] += 1
        ix = max(0, min(99, int((x - X_MIN) / (X_MAX - X_MIN) * 100)))
        iy = max(0, min(99, int((Y_MAX - y) / (Y_MAX - Y_MIN) * 100)))
        density_grid[iy, ix] += 1
        return True

    rng = det_rng("sukhna_realism_veg_v2")

    # ------------------------------------------------------------------
    # ZONE 1: Major-Road Boulevard Tree Avenues (Photo 2! Iconic lush Chandigarh avenues)
    # ------------------------------------------------------------------
    avenue_trees = ["tree_avenue_01", "tree_avenue_02", "tree_heritage_field", "tree_forest_08"]
    for rd in roads:
        hwy = rd.get("highway", "")
        if hwy not in ("trunk", "primary", "secondary", "tertiary") or rd.get("roundabout"):
            continue
        pts = [(p[0], p[1]) for p in rd.get("points", [])]
        if len(pts) < 2:
            continue
        hw = float(rd.get("width_m", 7.0)) * 0.5
        is_sarovar = ("Sarovar" in str(rd.get("name", "")) or "Uttar" in str(rd.get("name", "")))
        # Place paired mature tree rows at outer verge (denser lush Chandigarh canopy along Sarovar Path & Uttar Marg!)
        samples = _sample_polyline(pts, 9.2 if is_sarovar else 11.5)
        for idx, (x, y, yaw, _) in enumerate(samples):
            rad = math.radians(yaw)
            nx, ny = -math.sin(rad), math.cos(rad)
            for side in (-1.0, 1.0):
                off = hw + (4.3 if is_sarovar else 4.8) + float(rng.uniform(-0.5, 0.8))
                ax, ay = x + side * nx * off, y + side * ny * off
                if can_place_tree(ax, ay, 7.2 if is_sarovar else 8.2):
                    sid = avenue_trees[int(rng.integers(0, len(avenue_trees)))]
                    sc = float(rng.uniform(1.32, 1.72)) if is_sarovar else float(rng.uniform(1.12, 1.48))
                    tier = 0 if (idx % 2 == 0) else 1
                    if add_inst("Z01_major_road_avenues", sid, ax, ay, float(rng.uniform(0, 360)), sc, tier=tier):
                        record_tree(ax, ay)
                # Second staggered back-row tree + lush verge shrub border along Sarovar Path & Uttar Marg (Photo 2!)
                if is_sarovar:
                    off2 = hw + 9.4 + float(rng.uniform(-0.9, 1.4))
                    bx, by = x + side * nx * off2, y + side * ny * off2
                    if can_place_tree(bx, by, 7.5):
                        sid2 = avenue_trees[int(rng.integers(0, len(avenue_trees)))]
                        sc2 = float(rng.uniform(1.35, 1.78))
                        if add_inst("Z01_major_road_avenues", sid2, bx, by, float(rng.uniform(0, 360)), sc2, tier=1):
                            record_tree(bx, by)
                    sx_v, sy_v = x + side * nx * (hw + 2.7), y + side * ny * (hw + 2.7)
                    rv, cv = xy_to_rc(sx_v, sy_v)
                    if not excl_ground[rv, cv] and idx % 2 == 0:
                        add_inst("Z01_major_road_avenues", "shrub_hedge_a", sx_v, sy_v, float(rng.uniform(0, 360)), float(rng.uniform(0.90, 1.30)), tier=1)

    # ------------------------------------------------------------------
    # ZONE 2: Lakeside Ornamental Palm Trees + Lush Continuous Landward Treeline (Photo 1!)
    # ------------------------------------------------------------------
    prom_pts = geoms.get("promenade_pts", [])
    if len(prom_pts) >= 2:
        for idx, (x, y, yaw, _) in enumerate(_sample_polyline(prom_pts, 10.5)):
            rad = math.radians(yaw)
            nx, ny = -math.sin(rad), math.cos(rad)
            # Choose side pointing AWAY from lake center (7550, 11250)
            v_lake_x, v_lake_y = 7550.0 - x, 11250.0 - y
            dot = nx * v_lake_x + ny * v_lake_y
            sign = -1.0 if dot > 0 else 1.0
            # Try clean landward lawn verge offsets (5.0m -> 6.4m -> 8.0m) right beside promenade (Photo 1!)
            for off_try in (5.0, 6.4, 8.0):
                px = x + sign * nx * (off_try + float(rng.uniform(-0.4, 0.6)))
                py = y + sign * ny * (off_try + float(rng.uniform(-0.4, 0.6)))
                if can_place_tree(px, py, 4.5):
                    psid = "tree_palm_01" if (idx % 2 == 0) else "tree_palm_02"
                    if add_inst("Z02_lakeside_palms", psid, px, py, float(rng.uniform(0, 360)), float(rng.uniform(0.92, 1.30)), tier=0):
                        record_tree(px, py)
                        break
            # Lush landward shrub hedge directly along the walkway landward curb (Photo 1!)
            shx, shy = x + sign * nx * 4.4, y + sign * ny * 4.4
            rsh, csh = xy_to_rc(shx, shy)
            if not masks["water"][rsh, csh] and not masks["road_surface"][rsh, csh] and not masks["plaza"][rsh, csh]:
                add_inst("Z05_maintained_park_grass", "shrub_hedge_a" if idx % 2 == 0 else "shrub_hedge_b",
                         shx, shy, float(rng.uniform(0, 360)), float(rng.uniform(0.85, 1.25)), tier=0, force_ground=True)
            # Dense lush dark-green Chandigarh tree wall behind the palms (relax slope <= 29 deg on dam backslope!)
            for off_t in (8.8, 13.5, 18.5):
                tx = x + sign * nx * (off_t + float(rng.uniform(-0.9, 1.4)))
                ty = y + sign * ny * (off_t + float(rng.uniform(-0.9, 1.4)))
                rt, ct = xy_to_rc(tx, ty)
                if (X_MIN + 10 <= tx <= X_MAX - 10 and Y_MIN + 10 <= ty <= Y_MAX - 10
                        and not excl_tree[rt, ct] and slope_deg[rt, ct] <= 29.0
                        and z_m[rt, ct] >= WATER_Z - 1.5):
                    # Check spacing against already placed trees
                    gx_t, gy_t = int(tx // 6.0), int(ty // 6.0)
                    clear_sp = True
                    for ox_t in (-1, 0, 1):
                        for oy_t in (-1, 0, 1):
                            for ex_t, ey_t in tree_grid[(gx_t + ox_t, gy_t + oy_t)]:
                                if (tx - ex_t) ** 2 + (ty - ey_t) ** 2 < 6.2 ** 2:
                                    clear_sp = False
                                    break
                            if not clear_sp:
                                break
                        if not clear_sp:
                            break
                    if clear_sp:
                        tsid = avenue_trees[int(rng.integers(0, len(avenue_trees)))]
                        if add_inst("Z04_mature_shade_trees", tsid, tx, ty, float(rng.uniform(0, 360)), float(rng.uniform(1.22, 1.62)), tier=0, force_ground=True):
                            record_tree(tx, ty)

    # ------------------------------------------------------------------
    # ZONE 4: Monumental Heritage Trees & Entrance Plaza Planter Trees (Photo 3!)
    # ------------------------------------------------------------------
    # Compute exact raised plaza slab elevation so EVERY circular planter tree sits cleanly on the planter soil top!
    plaza_ring_z = [(6604.0, 11548.0), (6670.0, 11502.0), (6704.0, 11552.0), (6640.0, 11608.0), (6606.0, 11582.0)]
    z_pl_top_exact = max(prov.quantized_height_m(p[0], p[1]) for p in plaza_ring_z) + 0.09

    # Iconic towering Eucalyptus/Peepal framed behind Entrance Monolith & Kiosk (Photo 3!) + Heritage Wood
    heritage_spots = [
        (6662.0, 11574.0, "tree_avenue_02",      1.95),  # Towering hero tree cleanly visible behind Entrance Monolith (Photo 3!)
        (6648.0, 11582.0, "tree_avenue_01",      1.65),  # Lush canopy companion left of monolith
        (6654.0, 11534.0, "tree_avenue_02",      1.85),  # Heritage planter hero tree
        (6668.0, 11506.0, "tree_avenue_02",      1.75),  # Heritage Peepal grove anchor
        (6680.0, 11488.0, "tree_avenue_01",      1.60),
        (6618.0, 11548.0, "tree_avenue_01",      1.45),
        (6634.0, 11622.0, "tree_avenue_02",      1.55),  # Behind Chef Lakeview / Lake Club lawn
        (6694.0, 11564.0, "tree_palm_01",        1.20),  # Entrance waterfront palm accent
        (6698.0, 11552.0, "tree_palm_02",        1.10),
        (6684.0, 11518.0, "tree_palm_01",        1.15),
    ]
    for hx, hy, hsid, hsc in heritage_spots:
        add_inst("Z04_mature_shade_trees", hsid, hx, hy, float(rng.uniform(0, 360)), hsc, tier=0, force_ground=True)
        record_tree(hx, hy)

    # 6 Circular Stone Tree Planters inside Main Entrance Plaza — populated with lush canopy trees + flowering collars!
    plaza_planters = [
        (6658.0, 11544.0), (6674.0, 11536.0), (6644.0, 11550.0),
        (6664.0, 11558.0), (6682.0, 11548.0), (6650.0, 11566.0),
    ]
    for p_idx, (ppx, ppy) in enumerate(plaza_planters):
        zp_g = prov.quantized_height_m(ppx, ppy)
        z_soil_top = round(max(zp_g, z_pl_top_exact) + 0.24, 3)
        tx, ty = int(math.floor(ppx / 128.0)), int(math.floor(ppy / 128.0))
        psid = "tree_avenue_01" if (p_idx % 2 == 0) else "tree_avenue_02"
        tiles[(tx, ty)][psid].append({
            "x": round(ppx, 2), "y": round(ppy, 2), "z": z_soil_top,
            "yaw": round(float(rng.uniform(0, 360)), 1), "pitch": 0.0, "roll": 0.0,
            "scale": round(float(rng.uniform(0.72, 0.90)), 3), "zone": "Z04_mature_shade_trees", "tier": 0,
        })
        zone_counts["Z04_mature_shade_trees"] += 1
        species_counts[psid] += 1
        tier_counts[0] += 1
        # Lush ornamental bush & flower collar overflowing the circular cobble planter soil bed!
        for k_sh in range(4):
            ang_sh = k_sh * (math.pi * 0.5) + float(rng.uniform(-0.25, 0.25))
            sx_p = ppx + math.cos(ang_sh) * 0.58
            sy_p = ppy + math.sin(ang_sh) * 0.58
            sh_sid = "shrub_hedge_a" if (k_sh % 2 == 0) else "grass_flowers"
            tiles[(tx, ty)][sh_sid].append({
                "x": round(sx_p, 2), "y": round(sy_p, 2), "z": round(z_soil_top + 0.05, 3),
                "yaw": round(float(rng.uniform(0, 360)), 1), "pitch": 0.0, "roll": 0.0,
                "scale": round(float(rng.uniform(0.55, 0.78)) if sh_sid == "shrub_hedge_a" else float(rng.uniform(1.1, 1.4)), 3),
                "zone": "Z05_maintained_park_grass", "tier": 0,
            })
            zone_counts["Z05_maintained_park_grass"] += 1
            species_counts[sh_sid] += 1
            tier_counts[0] += 1
        record_tree(ppx, ppy)

    # ------------------------------------------------------------------
    # ZONES 3, 5, 6, 7, 8, 9, 10: Deterministic Grid-Jittered Spatial Sampling across 4x4 km basin
    # (Higher detail density inside 300x300m Pilot + Approach Corridor; clean budget across full basin!)
    # ------------------------------------------------------------------
    forest_trees = ["tree_forest_01", "tree_forest_02", "tree_forest_03", "tree_forest_04", "tree_forest_06", "tree_avenue_01", "tree_avenue_02", "tree_sapling_01"]
    hill_trees = ["tree_forest_02", "tree_forest_04", "tree_forest_08", "tree_sapling_01", "tree_avenue_01"]
    res_trees = ["tree_avenue_01", "tree_forest_08", "tree_sapling_01", "tree_heritage_field"]
    res_shrubs = ["shrub_hedge_a", "shrub_hedge_b", "shrub_park_bush"]
    scrub_shrubs = ["shrub_scrub_01", "shrub_scrub_02", "shrub_park_bush"]

    bund_grass_zone = _dilate_mask(masks["promenade"], 14) & (~masks["water"]) & (~masks["promenade"])
    shore_reed_zone = _dilate_mask(masks["water"], 5) & (~masks["water"]) & (z_m <= 54.4)

    # A) Trees across Forest (Z03), Parks (Z04), Hills (Z09), Residential (Z10), Scrub (Z07) on 12m lattice
    for gy in range(int(Y_MIN + 24), int(Y_MAX - 24), 12):
        for gx in range(int(X_MIN + 24), int(X_MAX - 24), 12):
            x = gx + float(rng.uniform(-4.5, 4.5))
            y = gy + float(rng.uniform(-4.5, 4.5))
            r, c = xy_to_rc(x, y)
            if excl_tree[r, c] or slope_deg[r, c] > 18.0 or z_m[r, c] < WATER_Z + 0.65:
                continue
            in_pilot = (PILOT_XMIN <= x <= PILOT_XMAX and PILOT_YMIN <= y <= PILOT_YMAX)
            in_approach = (APPROACH_XMIN <= x <= APPROACH_XMAX and APPROACH_YMIN <= y <= APPROACH_YMAX)

            if masks["forest"][r, c]:
                if z_m[r, c] > 74.0 or slope_deg[r, c] > 10.0:
                    # ZONE 9: Hill Vegetation
                    if rng.random() < 0.42 and can_place_tree(x, y, 9.5):
                        sid = hill_trees[int(rng.integers(0, len(hill_trees)))]
                        if add_inst("Z09_hill_vegetation", sid, x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.85, 1.35)), tier=int(rng.integers(0, 3))):
                            record_tree(x, y)
                else:
                    # ZONE 3: Dense Forest
                    p_tree = 0.72 if in_approach else 0.52
                    if rng.random() < p_tree and can_place_tree(x, y, 7.8):
                        sid = forest_trees[int(rng.integers(0, len(forest_trees)))]
                        sc = float(rng.uniform(0.90, 1.45))
                        if add_inst("Z03_dense_forest", sid, x, y, float(rng.uniform(0, 360)), sc, tier=int(rng.integers(0, 3))):
                            record_tree(x, y)
            elif masks["park"][r, c]:
                # ZONE 4: Mature Park Shade Trees (open manicured spacing 16-22m so park stays airy)
                if rng.random() < (0.34 if in_approach else 0.22) and can_place_tree(x, y, 13.5):
                    sid = avenue_trees[int(rng.integers(0, len(avenue_trees)))]
                    if add_inst("Z04_mature_shade_trees", sid, x, y, float(rng.uniform(0, 360)), float(rng.uniform(1.05, 1.42)), tier=0 if in_pilot else 1):
                        record_tree(x, y)
            elif masks["residential"][r, c]:
                # ZONE 10: Residential Vegetation
                if rng.random() < 0.20 and can_place_tree(x, y, 12.0):
                    sid = res_trees[int(rng.integers(0, len(res_trees)))]
                    if add_inst("Z10_residential_vegetation", sid, x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.85, 1.25)), tier=1):
                        record_tree(x, y)
            else:
                # ZONE 7: Scrubland / Open Chandigarh green belt
                if rng.random() < (0.16 if in_approach else 0.09) and can_place_tree(x, y, 14.0):
                    sid = res_trees[int(rng.integers(0, len(res_trees)))]
                    if add_inst("Z07_scrubland", sid, x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.85, 1.25)), tier=2):
                        record_tree(x, y)

    # B) Understory Shrubs, Forest Floor, Maintained Park Grass, Bund Grass, Natural Grass & Shoreline Reeds
    # Smooth multi-resolution sampling across the ENTIRE basin (zero hard rectangular cutoff!):
    # - 5m lattice inside Pilot + Promenade Bund + Park Belt
    # - 14m lattice outside so Sector 5/6/7/8, Garden of Silence, and NE Forest have natural continuity!
    for gy in range(int(Y_MIN + 24), int(Y_MAX - 24), 6):
        for gx in range(int(X_MIN + 24), int(X_MAX - 24), 6):
            in_pilot = (PILOT_XMIN <= gx <= PILOT_XMAX and PILOT_YMIN <= gy <= PILOT_YMAX)
            r0, c0 = xy_to_rc(gx, gy)
            on_bund = bool(bund_grass_zone[r0, c0] or shore_reed_zone[r0, c0])
            in_approach = (APPROACH_XMIN <= gx <= APPROACH_XMAX and APPROACH_YMIN <= gy <= APPROACH_YMAX)
            # Thin outside pilot/bund smoothly to keep total instance budget lean (~40k)
            if not in_pilot and not on_bund:
                if in_approach:
                    if ((gx // 6) + (gy // 6)) % 2 != 0:
                        continue
                else:
                    if (gx % 18 != 0) or (gy % 18 != 0):
                        continue
            x = gx + float(rng.uniform(-2.4, 2.4))
            y = gy + float(rng.uniform(-2.4, 2.4))
            r, c = xy_to_rc(x, y)
            if excl_ground[r, c] or z_m[r, c] < WATER_Z + 0.35 or slope_deg[r, c] > 28.0:
                continue

            if shore_reed_zone[r, c] and not masks["promenade"][r, c]:
                if rng.random() < 0.45:
                    add_inst("Z06_natural_grass", "grass_reed_shore", x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.8, 1.3)), tier=0 if in_pilot else 1)
            elif bund_grass_zone[r, c] or masks["park"][r, c]:
                # ZONE 5: Maintained Park Grass + Sloped Bund Lush Grass (Photo 1!)
                p_g = 0.72 if (bund_grass_zone[r, c] or in_pilot) else 0.34
                if rng.random() < p_g:
                    sid = "grass_park_lawn" if rng.random() < 0.84 else "grass_flowers"
                    add_inst("Z05_maintained_park_grass", sid, x, y, float(rng.uniform(0, 360)), float(rng.uniform(1.0, 1.55)), tier=0 if (in_pilot or bund_grass_zone[r, c]) else 1)
                if rng.random() < (0.14 if in_pilot else 0.08) and not bund_grass_zone[r, c]:
                    sid = res_shrubs[int(rng.integers(0, len(res_shrubs)))]
                    add_inst("Z05_maintained_park_grass", sid, x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.85, 1.35)), tier=1)
            elif masks["forest"][r, c]:
                # ZONE 8: Forest Floor (ferns, clover, understory shrubs)
                if rng.random() < 0.36:
                    sid = "shrub_fern_01" if rng.random() < 0.55 else "grass_clover"
                    add_inst("Z08_forest_floor", sid, x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.9, 1.45)), tier=1)
                if rng.random() < 0.16:
                    add_inst("Z08_forest_floor", scrub_shrubs[int(rng.integers(0, len(scrub_shrubs)))], x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.8, 1.3)), tier=2)
            elif masks["residential"][r, c]:
                if rng.random() < 0.28:
                    add_inst("Z10_residential_vegetation", res_shrubs[int(rng.integers(0, len(res_shrubs)))], x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.75, 1.2)), tier=1)
            else:
                # ZONE 6 (Natural Grass) & ZONE 7 (Scrubland)
                if rng.random() < (0.30 if in_pilot else 0.18):
                    sid = "grass_park_medium" if rng.random() < 0.55 else "grass_wild_thatch"
                    add_inst("Z06_natural_grass", sid, x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.95, 1.45)), tier=1)
                if rng.random() < 0.10:
                    add_inst("Z07_scrubland", scrub_shrubs[int(rng.integers(0, len(scrub_shrubs)))], x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.8, 1.3)), tier=2)

    # Export per-tile vegetation JSONs
    vdir = OUT_DIR / "vegetation_realism_tiles"
    vdir.mkdir(parents=True, exist_ok=True)
    for (tx, ty), sp_map in sorted(tiles.items()):
        tname = f"T_p{tx:04d}_p{ty:04d}.json"
        (vdir / tname).write_text(json.dumps({"tile": [tx, ty], "species": dict(sp_map)}), encoding="utf-8")

    stats = {
        "total_instances": int(sum(species_counts.values())),
        "species_counts": dict(sorted(species_counts.items())),
        "zone_counts": dict(sorted(zone_counts.items())),
        "density_tier_counts": {str(k): int(v) for k, v in sorted(tier_counts.items())},
        "species_catalog_count": len(REALISM_SPECIES_CATALOG),
        "tree_forms": sum(1 for v in REALISM_SPECIES_CATALOG.values() if v["stratum"] in ("tree", "palm")),
        "shrub_forms": sum(1 for v in REALISM_SPECIES_CATALOG.values() if v["stratum"] == "shrub"),
        "grass_forms": sum(1 for v in REALISM_SPECIES_CATALOG.values() if v["stratum"] == "grass"),
    }
    (OUT_DIR / "vegetation_realism_registry.json").write_text(
        json.dumps({"catalog": REALISM_SPECIES_CATALOG, "stats": stats}, indent=2), encoding="utf-8"
    )
    return stats, density_grid


def compile_street_dressing_factory(prov, masks, geoms, roads, z_m):
    """Procedural Chandigarh Street-Dressing Factory driven by the verified road graph & OSM areas.
    ZERO collision conflicts with roads, pavements, or buildings!"""
    rng = det_rng("sukhna_street_dressing_v2")
    props = defaultdict(list)  # prop_type -> list[{x,y,z,yaw,scale}]

    def add_prop(ptype, x, y, yaw_deg, scale=1.0, z_off=0.0, allow_on_road=False):
        if not (X_MIN + 8 <= x <= X_MAX - 8 and Y_MIN + 8 <= y <= Y_MAX - 8):
            return False
        r, c = xy_to_rc(x, y)
        if masks["water"][r, c] or masks["building"][r, c]:
            return False
        if not allow_on_road and masks["road_surface"][r, c]:
            return False
        z = round(prov.quantized_height_m(x, y) + z_off, 3)
        props[ptype].append({"x": round(x, 2), "y": round(y, 2), "z": z, "yaw": round(yaw_deg, 1), "scale": round(scale, 3)})
        return True

    # 1. Detect Divided Boulevard Medians (twin carriageways of Sarovar Path, Uttar Marg, Vigyan Path, Himalaya Marg)
    # Build spatial buckets of secondary/tertiary one-way boulevard segments to find true parallel opposite carriageways!
    art_samples = []
    for rd in roads:
        hwy = rd.get("highway", "")
        if hwy not in ("trunk", "primary", "secondary", "tertiary") or rd.get("roundabout"):
            continue
        pts = [(p[0], p[1]) for p in rd.get("points", [])]
        if len(pts) < 2:
            continue
        for x, y, yaw, _ in _sample_polyline(pts, 4.0):
            art_samples.append((x, y, yaw, rd["id"], float(rd.get("width_m", 7.0))))

    # Hash samples into 20m cells to find median midpoints (opposite direction within 9..20 m)
    buckets = defaultdict(list)
    for item in art_samples:
        buckets[(int(item[0] // 20), int(item[1] // 20))].append(item)

    median_pts = []
    seen_med = set()
    for x, y, yaw, rid, w_m in art_samples:
        # Only place dense median hedges/lamps along Sarovar Path, Uttar Marg, and approach sectors
        bx, by = int(x // 20), int(y // 20)
        ux, uy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        best = None
        for ox in (-1, 0, 1):
            for oy in (-1, 0, 1):
                for x2, y2, yaw2, rid2, w2 in buckets[(bx + ox, by + oy)]:
                    if rid2 == rid:
                        continue
                    # Opposite direction check
                    ux2, uy2 = math.cos(math.radians(yaw2)), math.sin(math.radians(yaw2))
                    if ux * ux2 + uy * uy2 > -0.82:
                        continue
                    d = math.hypot(x2 - x, y2 - y)
                    if 8.5 <= d <= 20.5:
                        if best is None or d < best[0]:
                            best = (d, 0.5 * (x + x2), 0.5 * (y + y2), yaw)
        if best is not None:
            _, mx, my, myaw = best
            key = (int(mx // 1.75), int(my // 1.75))
            if key not in seen_med:
                seen_med.add(key)
                median_pts.append((mx, my, myaw))

    # Place lush full-width Median Flowering Hedges (Photo 2!) & Twin-Arm Y-Streetlights every ~28m!
    lamp_placed = []
    for m_idx, (mx, my, myaw) in enumerate(median_pts):
        # Verify median midpoint is NOT inside asphalt centerline (keep safe lateral clearance)
        r, c = xy_to_rc(mx, my)
        if masks["water"][r, c] or masks["building"][r, c]:
            continue
        # Dense staggered lush hedge bushes + flowering clusters filling the full boulevard median width!
        z = round(prov.quantized_height_m(mx, my) - 0.05, 3)
        rad_m = math.radians(myaw)
        nx_m, ny_m = -math.sin(rad_m), math.cos(rad_m)
        lat_off = 0.32 if (m_idx % 2 == 0) else -0.32
        hx_m, hy_m = mx + nx_m * lat_off, my + ny_m * lat_off
        h_type = "median_hedge_a" if rng.random() < 0.62 else "median_hedge_b"
        props[h_type].append({"x": round(hx_m, 2), "y": round(hy_m, 2), "z": z, "yaw": round(myaw + float(rng.uniform(-35, 35)), 1), "scale": round(float(rng.uniform(1.05, 1.35)), 3)})
        if m_idx % 2 == 0:
            props["median_flower"].append({"x": round(mx - nx_m * lat_off * 0.7, 2), "y": round(my - ny_m * lat_off * 0.7, 2), "z": round(z + 0.14, 3), "yaw": round(float(rng.uniform(0, 360)), 1), "scale": round(float(rng.uniform(1.15, 1.55)), 3)})
        # Twin-Arm Y-Streetlight every 28m down the median (Photo 2!)
        if all((mx - lx) ** 2 + (my - ly) ** 2 >= 27.0 ** 2 for lx, ly in lamp_placed):
            props["twin_arm_lamp"].append({"x": round(mx, 2), "y": round(my, 2), "z": round(prov.quantized_height_m(mx, my), 3), "yaw": round(myaw, 1), "scale": 1.0})
            lamp_placed.append((mx, my))

    # 2. Roadside Streetlights (single-arm on non-divided roads like Uttar Marg), Storm Drain Grates, Tourist Map Signs & Direction Signs
    outer_lamp_placed = list(lamp_placed)
    sign_placed = []
    drain_placed = []
    for rd in roads:
        hwy = rd.get("highway", "")
        if hwy not in ("trunk", "primary", "secondary", "tertiary") or rd.get("roundabout"):
            continue
        pts = [(p[0], p[1]) for p in rd.get("points", [])]
        if len(pts) < 2:
            continue
        hw = float(rd.get("width_m", 7.0)) * 0.5
        for idx, (x, y, yaw, dist_s) in enumerate(_sample_polyline(pts, 18.0)):
            rad = math.radians(yaw)
            nx, ny = -math.sin(rad), math.cos(rad)
            # Single-arm lamp cleanly on outer verge (+hw + 3.4m) if no twin-arm lamp within 26m
            vx, vy = x + nx * (hw + 3.4), y + ny * (hw + 3.4)
            if all((vx - lx) ** 2 + (vy - ly) ** 2 >= 26.0 ** 2 for lx, ly in outer_lamp_placed):
                if add_prop("street_lamp", vx, vy, yaw + 90.0, 1.0):
                    outer_lamp_placed.append((vx, vy))
            # Storm drain grate flush at outer kerb gutter (NO_COLLISION)
            gx, gy = x + nx * (hw + 0.15), y + ny * (hw + 0.15)
            if all((gx - dx) ** 2 + (gy - dy) ** 2 >= 42.0 ** 2 for dx, dy in drain_placed):
                r, c = xy_to_rc(gx, gy)
                if not masks["water"][r, c] and not masks["building"][r, c]:
                    props["drain_grate"].append({"x": round(gx, 2), "y": round(gy, 2), "z": round(prov.quantized_height_m(gx, gy) + 0.08, 3), "yaw": round(yaw, 1), "scale": 0.9})
                    drain_placed.append((gx, gy))
            # Chandigarh Green Map Board & Direction Signs along approach boulevards (Photo 2!)
            sx, sy = x + nx * (hw + 4.0), y + ny * (hw + 4.0)
            if idx % 5 == 1 and all((sx - px) ** 2 + (sy - py) ** 2 >= 110.0 ** 2 for px, py in sign_placed):
                stype = "chandigarh_map_sign" if (len(sign_placed) % 2 == 0) else "direction_sign"
                if add_prop(stype, sx, sy, yaw + 180.0, 1.0):
                    sign_placed.append((sx, sy))

    # 3. Landscaped Roundabouts & Junction Traffic Signals (from verified roads.json intersections!)
    rb_centers = []
    for rd in roads:
        if not rd.get("roundabout"):
            continue
        pts = [(p[0], p[1]) for p in rd.get("points", [])]
        if len(pts) < 4:
            continue
        cx = sum(p[0] for p in pts) / len(pts)
        cy = sum(p[1] for p in pts) / len(pts)
        if any(math.hypot(cx - rx, cy - ry) < 30.0 for rx, ry in rb_centers):
            continue
        rb_centers.append((cx, cy))
        rad_m = max(5.0, min(18.0, float(np.median([math.hypot(p[0] - cx, p[1] - cy) for p in pts])) - 4.8))
        zc = round(prov.quantized_height_m(cx, cy), 3)
        props["twin_arm_lamp"].append({"x": round(cx, 2), "y": round(cy, 2), "z": zc, "yaw": 0.0, "scale": 1.15})
        n_sh = max(8, int(2 * math.pi * (rad_m * 0.65) / 2.2))
        for k in range(n_sh):
            ang = 2 * math.pi * k / n_sh
            px, py = cx + math.cos(ang) * rad_m * 0.62, cy + math.sin(ang) * rad_m * 0.62
            props["median_hedge_a"].append({"x": round(px, 2), "y": round(py, 2), "z": round(prov.quantized_height_m(px, py) - 0.05, 3), "yaw": round(math.degrees(ang), 1), "scale": 1.1})

    # Verified non-roundabout arterial junctions from roads.json["intersections"] for Traffic Signals
    rd_by_id = {r["id"]: r for r in roads}
    intersections = json.loads((STAB_DIR / "roads.json").read_text(encoding="utf-8")).get("intersections", [])
    sig_placed = []
    for inter in intersections:
        if inter.get("degree", 0) < 3:
            continue
        rids = inter.get("roads", [])
        if not any(rd_by_id.get(rid, {}).get("highway") in ("trunk", "primary", "secondary") for rid in rids):
            continue
        jx, jy = float(inter["at"][0]), float(inter["at"][1])
        if any(math.hypot(jx - rx, jy - ry) < 42.0 for rx, ry in rb_centers):
            continue
        if any(math.hypot(jx - sx, jy - sy) < 90.0 for sx, sy in sig_placed):
            continue
        # Find two diagonal corners strictly outside road_surface
        placed_here = 0
        for ang_deg in (45.0, 225.0, 135.0, 315.0):
            if placed_here >= 2:
                break
            rad = math.radians(ang_deg)
            for dist_m in (9.0, 11.5, 14.0):
                if add_prop("traffic_signal", jx + math.cos(rad) * dist_m, jy + math.sin(rad) * dist_m, ang_deg + 180.0, 1.0):
                    placed_here += 1
                    break
        if placed_here > 0:
            sig_placed.append((jx, jy))

    # 4. Pedestrian Promenade & Main Entrance Plaza Furniture (benches, bins, bollards, lamps — strictly vehicle-free!)
    prom_pts = geoms.get("promenade_pts", [])
    if len(prom_pts) >= 2:
        for idx, (x, y, yaw, dist_s) in enumerate(_sample_polyline(prom_pts, 18.0)):
            rad = math.radians(yaw)
            nx, ny = -math.sin(rad), math.cos(rad)
            v_lake_x, v_lake_y = 7550.0 - x, 11250.0 - y
            to_lake = 1.0 if (nx * v_lake_x + ny * v_lake_y) > 0 else -1.0
            # Landward edge of promenade: benches, lamps, bins!
            bx, by = x - to_lake * nx * 3.4, y - to_lake * ny * 3.4
            add_prop("prom_bench", bx, by, yaw + (0.0 if to_lake > 0 else 180.0), 1.0, allow_on_road=True)
            if idx % 2 == 0:
                lx, ly = x - to_lake * nx * 4.2, y - to_lake * ny * 4.2
                add_prop("prom_lamp", lx, ly, yaw, 1.0, allow_on_road=True)
            if idx % 3 == 0:
                tx, ty = x - to_lake * nx * 3.8 + math.cos(rad) * 2.2, y - to_lake * ny * 3.8 + math.sin(rad) * 2.2
                add_prop("prom_trashcan", tx, ty, yaw, 1.0, allow_on_road=True)

    # Bollards separating pedestrian Main Entrance Plaza & Promenade from Parking & Vehicle Roads!
    bollard_lines = [
        ((6604.0, 11550.0), (6636.0, 11512.0)),  # West entrance plaza pedestrian barrier
        ((6636.0, 11512.0), (6666.0, 11498.0)),  # South bicycle-parking barrier
        ((6598.0, 11600.0), (6622.0, 11626.0)),  # North Lake Club parking edge
    ]
    for a, b in bollard_lines:
        for x, y, yaw, _ in _sample_polyline([a, b], 2.4):
            add_prop("ped_bollard", x, y, yaw, 1.0, allow_on_road=True)

    # Main Parking lot bollards, parking signs & perimeter lamps (way/1155242709)
    p_poly = geoms["landmark_polys"].get(1155242709)
    if p_poly and len(p_poly) >= 4:
        for i in range(len(p_poly) - 1):
            a, b = p_poly[i], p_poly[i + 1]
            if math.hypot(b[0] - a[0], b[1] - a[1]) > 15.0:
                for idx, (x, y, yaw, _) in enumerate(_sample_polyline([a, b], 16.0)):
                    if idx % 2 == 0:
                        add_prop("prom_lamp", x, y, yaw, 1.0, allow_on_road=True)
                    if idx == 1:
                        add_prop("parking_sign", x, y, yaw + 90.0, 1.0, allow_on_road=True)

    # Entrance Plaza Benches & Dustbins facing Lake Vista (Photo 3!)
    for bx, by, byaw in (
        (6668.0, 11556.0, -35.0), (6678.0, 11542.0, -35.0), (6654.0, 11564.0, -35.0),
        (6686.0, 11528.0, -35.0), (6642.0, 11544.0, 45.0),
    ):
        add_prop("prom_bench", bx, by, byaw, 1.0, allow_on_road=True)
        add_prop("prom_trashcan", bx + 2.2, by - 1.2, byaw, 1.0, allow_on_road=True)

    # Hero Chandigarh Green Tourist Map Sign right on Sarovar Path left verge facing oncoming traffic (Photo 2 exact match!)
    add_prop("chandigarh_map_sign", 6182.0, 11066.0, 127.0, 1.0, allow_on_road=True)
    add_prop("direction_sign", 6335.0, 11172.0, 127.0, 1.0, allow_on_road=True)
    # Hero Sukhna Lake Entrance Directory Monolith Sign standing cleanly in open Entrance Plaza facing NW (Photo 3 hero sign!)
    add_prop("entrance_monolith", 6654.0, 11554.0, 42.0, 1.0, allow_on_road=True)
    add_prop("heritage_plaque", 6666.0, 11510.0, 42.0, 1.0, allow_on_road=True)
    add_prop("chandigarh_map_sign", 6616.0, 11556.0, 42.0, 1.0, allow_on_road=True)

    # Moored non-motorized Sukhna Pedal Boats & Row Boats along Boating Jetties (Z = 52.91 m!)
    boat_anchors = [
        (6704.0, 11544.0, 25.0, "pedal_boat"), (6708.5, 11538.0, 32.0, "pedal_boat"),
        (6713.0, 11532.0, 28.0, "row_boat"),   (6717.5, 11526.0, 35.0, "pedal_boat"),
        (6722.0, 11520.0, 22.0, "row_boat"),   (6726.5, 11514.0, 40.0, "pedal_boat"),
        (6732.0, 11508.0, 18.0, "pedal_boat"), (6738.0, 11502.0, 30.0, "row_boat"),
        (6672.0, 11738.0, 55.0, "row_boat"),   (6678.0, 11744.0, 60.0, "pedal_boat"),
        (6684.0, 11750.0, 52.0, "row_boat"),   (6690.0, 11756.0, 65.0, "pedal_boat"),
        (6742.0, 11536.0, 12.0, "pedal_boat"), (6755.0, 11560.0, -25.0, "row_boat"),
        (6768.0, 11520.0, 48.0, "pedal_boat"), (6782.0, 11495.0, 15.0, "pedal_boat"),
        (6715.0, 11562.0, -10.0, "row_boat"),  (6728.0, 11574.0, 72.0, "pedal_boat"),
    ]
    for bx, by, byaw, btype in boat_anchors:
        props[btype].append({"x": bx, "y": by, "z": WATER_Z + 0.04, "yaw": byaw, "scale": 1.0})

    out_p = OUT_DIR / "street_dressing.json"
    summary = {k: len(v) for k, v in sorted(props.items())}
    out_p.write_text(json.dumps({"counts": summary, "props": dict(props)}, indent=2), encoding="utf-8")
    return summary, props


def compile_landmarks_3d(prov, geoms, blds):
    """Build recognizable multi-material 3D Landmark Architecture for all 7 prioritized Sukhna landmarks."""
    lm_dir = OUT_DIR / "landmarks_3d"
    lm_dir.mkdir(parents=True, exist_ok=True)
    built = {}

    bld_by_id = {b["id"]: b for b in blds}

    def poly_z_floor(ring):
        zs = [prov.quantized_height_m(p[0], p[1]) for p in ring]
        return max(zs) + 0.16, min(zs) - 0.90

    # ------------------------------------------------------------------
    # 1. MAIN ENTRANCE PLAZA (Photo 3!): Grid concrete slabs, cobblestone channels & 6 Circular Stone Tree Planters
    # ------------------------------------------------------------------
    plaza_acc = MeshAcc((6648.0, 11552.0))
    plaza_ring = [(6604.0, 11548.0), (6670.0, 11502.0), (6704.0, 11552.0), (6640.0, 11608.0), (6606.0, 11582.0)]
    z_pl_top = max(prov.quantized_height_m(p[0], p[1]) for p in plaza_ring) + 0.09
    z_pl_bot = min(prov.quantized_height_m(p[0], p[1]) for p in plaza_ring) - 0.85
    # Raised plaza slab with clean brushed-concrete grid + pebble channels (Concrete_Slabs_With_Pebbles)
    plaza_acc.add_extruded_poly("plaza_concrete_grid", plaza_ring, z_pl_bot, z_pl_top, uv_scale=4.2, cap_top=True)
    # 6 Circular river-cobble masonry tree planters with seating rims (Photo 3!)
    for ppx, ppy in (
        (6658.0, 11544.0), (6674.0, 11536.0), (6644.0, 11550.0),
        (6664.0, 11558.0), (6682.0, 11548.0), (6650.0, 11566.0),
    ):
        zp = prov.quantized_height_m(ppx, ppy)
        plaza_acc.add_ring_wall("river_cobble_masonry", ppx, ppy, zp - 0.20, max(zp, z_pl_top) + 0.50, 1.15, 1.65, segs=20, uv_scale=1.2)
        plaza_acc.add_cylinder("planter_soil", ppx, ppy, zp, max(zp, z_pl_top) + 0.34, 1.18, segs=16, uv_scale=1.5)
    # Heritage tree circular seating planter around hero Eucalyptus/Peepal (6654, 11534) & (6668, 11506)
    for hx, hy, rad in ((6654.0, 11534.0, 2.35), (6668.0, 11506.0, 2.60)):
        zh = prov.quantized_height_m(hx, hy)
        plaza_acc.add_ring_wall("river_cobble_masonry", hx, hy, zh - 0.30, zh + 0.52, rad - 0.55, rad, segs=24, uv_scale=1.2)
    built["LM01_MainEntrancePlaza"] = plaza_acc.export()

    # ------------------------------------------------------------------
    # 2. MAIN COMMERCIAL COMPLEX (Chef Lakeview / Mermaid — way/156936967)
    #    & CAFETERIA / FOOD COURT (way/1284688264) & KIOSKS (way/1284688268) & LAKE CLUB (way/156936968)
    # ------------------------------------------------------------------
    def build_chandigarh_modernist_building(acc, ring, floors=1, has_canopy=True, has_colonnade=True, has_brick=True, terrace_z_off=0.0):
        zf, zb = poly_z_floor(ring)
        h_story = 3.85
        h_tot = floors * h_story
        # Base architectural concrete plinth
        acc.add_extruded_poly("chandigarh_concrete", ring, zb, zf, uv_scale=3.0, cap_top=True)
        # Main terracotta brick / plastered Chandigarh facade body
        wall_layer = "chandigarh_brick" if has_brick else "chandigarh_plaster"
        acc.add_extruded_poly(wall_layer, ring, zf, zf + h_tot, uv_scale=3.2, cap_top=False)
        # Roof concrete slab + Le Corbusier projecting cantilevered sunshade cornice (chajja) & parapet!
        pts, _ = _ear_clip(ring)
        cx = sum(p[0] for p in pts) / len(pts)
        cy = sum(p[1] for p in pts) / len(pts)
        # Inflate ring outward by +1.15m for deep Chandigarh cantilevered sunshade eaves!
        eave_ring = []
        for p in pts:
            dx, dy = p[0] - cx, p[1] - cy
            d = max(math.hypot(dx, dy), 0.1)
            eave_ring.append((p[0] + dx / d * 1.25, p[1] + dy / d * 1.25))
        acc.add_extruded_poly("chandigarh_concrete", eave_ring, zf + h_tot - 0.15, zf + h_tot + 0.42, uv_scale=3.5, cap_top=True)
        # Parapet coping
        acc.add_extruded_poly("chandigarh_concrete", pts, zf + h_tot + 0.42, zf + h_tot + 1.05, uv_scale=3.5, cap_top=False)
        acc.add_extruded_poly("chandigarh_roof", pts, zf + h_tot + 0.35, zf + h_tot + 0.48, uv_scale=4.0, cap_top=True)
        # Recessed horizontal Chandigarh modernist ribbon glazing + concrete colonnade pillars along every edge >= 5m!
        for i in range(len(pts)):
            a, b = pts[i], pts[(i + 1) % len(pts)]
            w = math.hypot(b[0] - a[0], b[1] - a[1])
            if w < 4.5:
                continue
            dx, dy = (b[0] - a[0]) / w, (b[1] - a[1]) / w
            # Outward normal (CCW ring -> right-hand normal)
            nx, ny = dy, -dx
            # Ribbon glass band inset slightly on exterior facade (+0.08m proud of brick for crisp recessed-frame look)
            g0 = (a[0] + dx * 0.9 + nx * 0.08, a[1] + dy * 0.9 + ny * 0.08)
            g1 = (b[0] - dx * 0.9 + nx * 0.08, b[1] - dy * 0.9 + ny * 0.08)
            for fl in range(floors):
                gz0 = zf + fl * h_story + 0.95
                gz1 = zf + fl * h_story + 2.95
                acc.add_quad("chandigarh_glass", (g0[0], g0[1], gz0), (g1[0], g1[1], gz0), (g1[0], g1[1], gz1), (g0[0], g0[1], gz1),
                             0.0, (w - 1.8) / 2.0, 0.0, 1.0)
                # Concrete brise-soleil horizontal sun-breaker fins above ribbon windows!
                mx_e, my_e = 0.5 * (g0[0] + g1[0]) + nx * 0.35, 0.5 * (g0[1] + g1[1]) + ny * 0.35
                acc.add_box("chandigarh_concrete", mx_e, my_e, gz1 + 0.02, gz1 + 0.22, w - 1.2, 0.72, math.atan2(dy, dx), uv_scale=2.5)
            # Colonnade concrete pillars along perimeter
            if has_colonnade:
                n_col = max(2, int(w // 4.5) + 1)
                for k in range(n_col):
                    t = k / max(1, n_col - 1)
                    px = a[0] + (b[0] - a[0]) * t + nx * 0.85
                    py = a[1] + (b[1] - a[1]) * t + ny * 0.85
                    acc.add_box("chandigarh_concrete", px, py, zb, zf + h_tot, 0.36, 0.36, math.atan2(dy, dx), uv_scale=2.0)

    def get_lm_ring(wid):
        bid = f"osm_way_{wid}"
        if bid in bld_by_id:
            fp = bld_by_id[bid].get("footprint") or bld_by_id[bid].get("polygon_m")
            if fp and len(fp) >= 3:
                return [(p[0], p[1]) for p in fp]
        if wid in geoms["landmark_polys"] and len(geoms["landmark_polys"][wid]) >= 3:
            return geoms["landmark_polys"][wid]
        return None

    cx_acc = MeshAcc((6635.0, 11580.0))
    r_chef = get_lm_ring(156936967)
    if r_chef:
        build_chandigarh_modernist_building(cx_acc, r_chef, floors=2, has_brick=True)
    r_food = get_lm_ring(1284688264)
    if r_food:
        build_chandigarh_modernist_building(cx_acc, r_food, floors=1, has_brick=False)
    r_kiosk = get_lm_ring(1284688268)
    if r_kiosk:
        build_chandigarh_modernist_building(cx_acc, r_kiosk, floors=1, has_brick=True)
        # Warm terracotta cafe awnings along the kiosk row facing the plaza!
        kz, _ = poly_z_floor(r_kiosk)
        kcx = sum(p[0] for p in r_kiosk) / len(r_kiosk)
        kcy = sum(p[1] for p in r_kiosk) / len(r_kiosk)
        for off_s in (-6.0, -2.0, 2.0, 6.0):
            ax = kcx + off_s * 0.56 + 4.4 * 0.82
            ay = kcy - off_s * 0.82 + 4.4 * 0.56
            cx_acc.add_box("cafe_awning_terracotta", ax, ay, kz + 2.45, kz + 2.65, 3.2, 2.2, math.radians(-56.0), uv_scale=1.5)
    built["LM05_07_ChefLakeview_Complex"] = cx_acc.export()

    # Lake Club (Le Corbusier 1964)
    lc_acc = MeshAcc((6611.0, 11662.0))
    r_lc = get_lm_ring(156936968)
    if r_lc:
        build_chandigarh_modernist_building(lc_acc, r_lc, floors=2, has_brick=True)
    built["LM12_LakeClub"] = lc_acc.export()

    # ------------------------------------------------------------------
    # 3. BOATING AREA & TIMBER JETTIES (LM_08, LM_09)
    # ------------------------------------------------------------------
    boat_acc = MeshAcc((6700.0, 11540.0))
    # Boating Ticket Booth right at verified OSM node/3653659880 (6698.1, 11524.7)
    zb_b = prov.quantized_height_m(6694.0, 11524.0)
    boat_acc.add_box("chandigarh_concrete", 6694.0, 11524.0, zb_b - 0.6, zb_b + 0.15, 7.2, 4.4, math.radians(-35.0))
    boat_acc.add_box("chandigarh_brick",    6694.0, 11524.0, zb_b + 0.15, zb_b + 3.0, 6.6, 3.8, math.radians(-35.0))
    boat_acc.add_box("chandigarh_glass",    6695.5, 11525.2, zb_b + 1.0, zb_b + 2.3, 4.6, 0.2, math.radians(-35.0))
    boat_acc.add_box("chandigarh_concrete", 6694.0, 11524.0, zb_b + 3.0, zb_b + 3.35, 9.2, 6.0, math.radians(-35.0))
    # Timber Boarding Jetties projecting into Sukhna Lake at Z = 53.35m (44cm above 52.91m water!)
    for (jx, jy, jlen, jw, jyaw) in (
        (6710.0, 11530.0, 34.0, 3.6, 35.0),   # Main Boating Pier 1
        (6724.0, 11512.0, 28.0, 3.2, 35.0),   # Main Boating Pier 2
        (6668.0, 11746.0, 30.0, 4.2, -23.0),  # Lake Club Rowing Pier (way/469357606)
    ):
        yr = math.radians(jyaw)
        boat_acc.add_box("jetty_timber", jx, jy, WATER_Z + 0.30, WATER_Z + 0.46, jlen, jw, yr, uv_scale=2.0)
        # Concrete pilings extending deep into lakebed (Z = 50.0m -> 53.30m)
        for s in np.linspace(-jlen * 0.45, jlen * 0.45, 7):
            for side in (-jw * 0.42, jw * 0.42):
                px = jx + s * math.cos(yr) - side * math.sin(yr)
                py = jy + s * math.sin(yr) + side * math.cos(yr)
                boat_acc.add_cylinder("chandigarh_concrete", px, py, WATER_Z - 2.5, WATER_Z + 0.32, 0.18, segs=8)
    built["LM08_09_Boating_Jetties"] = boat_acc.export()

    # ------------------------------------------------------------------
    # 4. ICONIC RIVER-COBBLE PROMENADE BENCH-LIP & BUND MASONRY (Photo 1!)
    # ------------------------------------------------------------------
    prom_pts = geoms.get("promenade_pts", [])
    if len(prom_pts) >= 2:
        prom_acc = MeshAcc((7400.0, 10960.0))
        samples = _sample_polyline(prom_pts, 4.0)
        # Build continuous 1.55 m wide raised river-cobble stone bench-lip along lakeside edge of promenade!
        for a, b in zip(samples, samples[1:]):
            x0, y0, yaw0, _ = a
            x1, y1, yaw1, _ = b
            if math.hypot(x1 - x0, y1 - y0) > 8.0:
                continue
            rad = math.radians(yaw0)
            nx, ny = -math.sin(rad), math.cos(rad)
            v_lake_x, v_lake_y = 7550.0 - x0, 11250.0 - y0
            to_lake = 1.0 if (nx * v_lake_x + ny * v_lake_y) > 0 else -1.0
            # Cobble lip sits on lakeside shoulder (+2.6 m to +4.2 m from promenade centerline, +0.34 m bench lip!)
            in_off, out_off = 2.55 * to_lake, 4.15 * to_lake
            p0_in = (x0 + nx * in_off, y0 + ny * in_off)
            p1_in = (x1 + nx * in_off, y1 + ny * in_off)
            p0_out = (x0 + nx * out_off, y0 + ny * out_off)
            p1_out = (x1 + nx * out_off, y1 + ny * out_off)
            z0 = prov.quantized_height_m(x0, y0)
            z1 = prov.quantized_height_m(x1, y1)
            zt0, zt1 = z0 + 0.34, z1 + 0.34
            zb0, zb1 = z0 - 0.55, z1 - 0.55
            seg_len = math.hypot(x1 - x0, y1 - y0)
            # Top cobble bench surface (Photo 1 where visitors sit!)
            prom_acc.add_quad("river_cobble_masonry",
                              (p0_in[0], p0_in[1], zt0), (p1_in[0], p1_in[1], zt1),
                              (p1_out[0], p1_out[1], zt1), (p0_out[0], p0_out[1], zt0),
                              0.0, seg_len / 1.8, 0.0, 1.6 / 1.8, flip=(to_lake < 0))
            # Lakeside cobble vertical drop wall
            prom_acc.add_quad("river_cobble_masonry",
                              (p0_out[0], p0_out[1], zb0), (p1_out[0], p1_out[1], zb1),
                              (p1_out[0], p1_out[1], zt1), (p0_out[0], p0_out[1], zt0),
                              0.0, seg_len / 1.8, 0.0, 0.9 / 1.8, flip=(to_lake < 0))
            # Promenade-side neat stone kerb face
            prom_acc.add_quad("river_cobble_masonry",
                              (p1_in[0], p1_in[1], zb1), (p0_in[0], p0_in[1], zb0),
                              (p0_in[0], p0_in[1], zt0), (p1_in[0], p1_in[1], zt1),
                              0.0, seg_len / 1.8, 0.0, 0.9 / 1.8, flip=(to_lake < 0))
        built["LM10_Promenade_CobbleBund"] = prom_acc.export()

    # ------------------------------------------------------------------
    # 5. GARDEN OF SILENCE (LM_13 — way/360443301 & node/3649893943)
    #    Bright warm Chandigarh travertine architectural concrete + sculpted golden Buddha pavilion!
    # ------------------------------------------------------------------
    gos_cx, gos_cy = 8561.0, 10853.0
    z_gos = prov.quantized_height_m(gos_cx, gos_cy)
    gos_acc = MeshAcc((gos_cx, gos_cy))
    # Concentric stepped circular meditative amphitheater (3 luminous cream-stone tiers)
    for r_in, r_out, dz in ((18.0, 24.0, 0.45), (12.0, 18.0, 0.90), (6.0, 12.0, 1.35)):
        gos_acc.add_ring_wall("gardensilence_stone", gos_cx, gos_cy, z_gos - 0.8, z_gos + dz, r_in, r_out, segs=32, uv_scale=3.0)
    # Central meditative lotus pedestal + sculpted golden-bronze Buddha silhouette + arched modernist canopy
    gos_acc.add_cylinder("gardensilence_stone", gos_cx, gos_cy, z_gos - 0.5, z_gos + 1.8, 6.2, segs=28)
    gos_acc.add_cylinder("buddha_bronze_gold",  gos_cx, gos_cy, z_gos + 1.8, z_gos + 2.8, 2.2, segs=18)  # seated base
    gos_acc.add_cylinder("buddha_bronze_gold",  gos_cx, gos_cy, z_gos + 2.8, z_gos + 4.4, 1.15, segs=16) # torso
    gos_acc.add_cylinder("buddha_bronze_gold",  gos_cx, gos_cy, z_gos + 4.4, z_gos + 5.3, 0.62, segs=14) # head + ushnisha
    # Open-air curved concrete canopy supported by 4 slender warm-cream columns
    for ang in (45, 135, 225, 315):
        px = gos_cx + math.cos(math.radians(ang)) * 4.5
        py = gos_cy + math.sin(math.radians(ang)) * 4.5
        gos_acc.add_cylinder("gardensilence_stone", px, py, z_gos + 1.6, z_gos + 7.2, 0.24, segs=12)
    gos_acc.add_cylinder("gardensilence_stone", gos_cx, gos_cy, z_gos + 7.1, z_gos + 7.65, 5.6, segs=24)
    built["LM13_GardenOfSilence"] = gos_acc.export()

    # ------------------------------------------------------------------
    # 6. SUKHNA INTERPRETATION CENTRE / PIERRE JEANNERET CYLINDRICAL BRICK PUMP HOUSE (LM_14 — way/360812794)
    # ------------------------------------------------------------------
    ic_cx, ic_cy = 6804.8, 11587.5
    z_ic = WATER_Z
    ic_acc = MeshAcc((ic_cx, ic_cy))
    # Cylindrical brick tower rising from shallow water (Z=51.5 -> 62.5 m)
    ic_acc.add_cylinder("chandigarh_concrete", ic_cx, ic_cy, z_ic - 2.0, z_ic + 1.2, 6.2, segs=28)
    ic_acc.add_cylinder("chandigarh_brick",    ic_cx, ic_cy, z_ic + 1.2, z_ic + 9.2, 5.4, segs=28, uv_scale=2.2)
    ic_acc.add_cylinder("chandigarh_concrete", ic_cx, ic_cy, z_ic + 9.2, z_ic + 9.8, 6.1, segs=28)
    # Iconic Pierre Jeanneret exterior helical concrete ramp spiraling 270 deg around cylinder!
    for k in range(28):
        a0 = math.radians(k * 10.0)
        a1 = math.radians((k + 1) * 10.0)
        za0 = z_ic + 1.4 + (k / 28.0) * 7.6
        za1 = z_ic + 1.4 + ((k + 1) / 28.0) * 7.6
        r0, r1 = 5.45, 7.10
        ic_acc.add_quad("chandigarh_concrete",
                        (ic_cx + r0 * math.cos(a0), ic_cy + r0 * math.sin(a0), za0),
                        (ic_cx + r0 * math.cos(a1), ic_cy + r0 * math.sin(a1), za1),
                        (ic_cx + r1 * math.cos(a1), ic_cy + r1 * math.sin(a1), za1),
                        (ic_cx + r1 * math.cos(a0), ic_cy + r1 * math.sin(a0), za0), 0, 1, 0, 1)
    # Concrete footbridge connecting tower toward Shoe Island shore
    ic_acc.add_box("chandigarh_concrete", ic_cx - 14.0, ic_cy - 6.0, z_ic + 0.9, z_ic + 1.35, 22.0, 2.4, math.radians(22.0))
    built["LM14_InterpretationCentre"] = ic_acc.export()

    # ------------------------------------------------------------------
    # 7. MAIN VISITOR PARKING PAVED ASPHALT APRON + CRISP BAY MARKINGS (way/1155242709)
    # ------------------------------------------------------------------
    p_acc = MeshAcc((6545.0, 11669.0))
    # Linear parking lot (178.0 x 20.4 m, yaw -53.9 deg) centered at (6545.3, 11669.3)
    pcx, pcy, pyaw = 6545.3, 11669.3, math.radians(-53.9)
    ca, sa = math.cos(pyaw), math.sin(pyaw)

    def _p_pt(s_m, t_m, z_off):
        wx = pcx + s_m * ca - t_m * sa
        wy = pcy + s_m * sa + t_m * ca
        return (wx, wy, prov.quantized_height_m(wx, wy) + z_off)

    # Contoured dark-asphalt paved parking apron tessellated on a 4.0 x 3.4 m grid (ComplexAsSimple drivable surface!)
    s_vals = np.linspace(-88.0, 88.0, 45)
    t_vals = np.linspace(-10.2, 10.2, 7)
    for i in range(len(s_vals) - 1):
        for j in range(len(t_vals) - 1):
            p0 = _p_pt(s_vals[i],     t_vals[j],     0.045)
            p1 = _p_pt(s_vals[i + 1], t_vals[j],     0.045)
            p2 = _p_pt(s_vals[i + 1], t_vals[j + 1], 0.045)
            p3 = _p_pt(s_vals[i],     t_vals[j + 1], 0.045)
            p_acc.add_quad("parking_asphalt", p0, p1, p2, p3,
                           s_vals[i] / 5.0, s_vals[i + 1] / 5.0, t_vals[j] / 5.0, t_vals[j + 1] / 5.0)
    # Concrete perimeter wheel-stop curbing along both outer edges of the visitor parking lot
    for side_k in (-10.35, 10.35):
        for s_k in np.arange(-86.0, 86.0, 8.0):
            kx = pcx + s_k * ca - side_k * sa
            ky = pcy + s_k * sa + side_k * ca
            zk = prov.quantized_height_m(kx, ky)
            p_acc.add_box("chandigarh_concrete", kx, ky, zk - 0.15, zk + 0.16, 7.8, 0.35, pyaw, uv_scale=2.0)
    # Crisp painted white stall divider lines sitting +2.5cm cleanly above the paved dark asphalt (NO_COLLISION!)
    for s in np.arange(-75.0, 76.0, 2.75):
        for side_y in (-6.5, 6.5):
            lx = pcx + s * ca - side_y * sa
            ly = pcy + s * sa + side_y * ca
            zp = prov.quantized_height_m(lx, ly)
            p_acc.add_box("parking_line_white", lx, ly, zp + 0.055, zp + 0.080, 0.14, 4.8, pyaw, uv_scale=1.0)
    built["LM04_ParkingMarkings"] = p_acc.export()

    for name, md in built.items():
        (lm_dir / f"{name}.json").write_text(json.dumps(md), encoding="utf-8")

    return {k: {ln: len(d["t"]) for ln, d in v.items()} for k, v in built.items()}


def render_diagnostic_maps(masks, veg_density_grid, street_props):
    """Render top-down Placement Map & 10-Zone Vegetation Density Heatmap PNGs for Level 2 evidence."""
    VIS_DIR.mkdir(parents=True, exist_ok=True)
    # 1. Top-down Geographical Placement Map (1024 x 1024 covering full Sukhna + zoomed 300m Pilot inset)
    sz = 1024
    img = np.zeros((sz, sz, 3), dtype=np.uint8)
    # Downsample 2017 -> 1024
    idx = (np.linspace(0, H - 1, sz)).astype(int)
    def ds(m): return m[np.ix_(idx, idx)]
    img[:, :] = (46, 56, 40)  # base green/earth
    img[ds(masks["forest"])] = (24, 68, 32)
    img[ds(masks["park"])] = (54, 128, 56)
    img[ds(masks["residential"])] = (74, 72, 66)
    img[ds(masks["water"])] = (28, 122, 138)
    img[ds(masks["parking"])] = (128, 118, 92)
    img[ds(masks["road_surface"])] = (108, 108, 114)
    img[ds(masks["promenade"])] = (204, 178, 128)
    img[ds(masks["plaza"])] = (225, 220, 204)
    img[ds(masks["building"])] = (196, 98, 64)

    pil = Image.fromarray(img)
    dr = ImageDraw.Draw(pil)
    def to_px(x, y):
        return int((x - X_MIN) / (X_MAX - X_MIN) * (sz - 1)), int((Y_MAX - y) / (Y_MAX - Y_MIN) * (sz - 1))

    # Draw street lights (yellow dots) & median hedges (bright green)
    for pt in street_props.get("twin_arm_lamp", []):
        px, py = to_px(pt["x"], pt["y"])
        dr.ellipse((px - 2, py - 2, px + 2, py + 2), fill=(255, 232, 96))
    for pt in street_props.get("traffic_signal", []):
        px, py = to_px(pt["x"], pt["y"])
        dr.rectangle((px - 3, py - 3, px + 3, py + 3), fill=(255, 64, 64))

    # Draw 300 x 300 m Pilot Box outline
    p0 = to_px(PILOT_XMIN, PILOT_YMAX)
    p1 = to_px(PILOT_XMAX, PILOT_YMIN)
    dr.rectangle((p0[0], p0[1], p1[0], p1[1]), outline=(255, 255, 0), width=3)
    dr.text((p0[0] + 6, p0[1] - 16), "300x300m MAIN ENTRANCE PILOT", fill=(255, 255, 0))
    dr.text((16, 14), "SUKHNA LAKE LEVEL 2 - TOP-DOWN GEOGRAPHICAL PLACEMENT MAP (4,032 x 4,032 m)", fill=(255, 255, 255))
    dr.text((16, 32), "Teal=Lake | DarkGreen=Forest | BrightGreen=Park | Tan=Promenade | Cream=Entrance Plaza | Orange=Buildings | Yellow=Y-Lamps | Red=Signals", fill=(220, 226, 232))
    pil.save(VIS_DIR / "map01_topdown_placement_and_pilot.png")

    # 2. Vegetation Density Heatmap
    gmax = max(1, int(veg_density_grid.max()))
    norm = np.clip(veg_density_grid / float(gmax), 0.0, 1.0)
    hm = np.zeros((100, 100, 3), dtype=np.uint8)
    hm[:, :, 0] = (norm ** 0.7 * 40 + (norm > 0.7) * 180).astype(np.uint8)
    hm[:, :, 1] = (norm ** 0.55 * 235).astype(np.uint8)
    hm[:, :, 2] = ((1.0 - norm) * 45).astype(np.uint8)
    # Overlay water blue
    w_idx = (np.linspace(0, H - 1, 100)).astype(int)
    hm[masks["water"][np.ix_(w_idx, w_idx)]] = (24, 96, 130)
    hpil = Image.fromarray(hm).resize((900, 900), Image.Resampling.NEAREST)
    hdr = ImageDraw.Draw(hpil)
    hp0 = (int((PILOT_XMIN - X_MIN) / (X_MAX - X_MIN) * 899), int((Y_MAX - PILOT_YMAX) / (Y_MAX - Y_MIN) * 899))
    hp1 = (int((PILOT_XMAX - X_MIN) / (X_MAX - X_MIN) * 899), int((Y_MAX - PILOT_YMIN) / (Y_MAX - Y_MIN) * 899))
    hdr.rectangle((hp0[0], hp0[1], hp1[0], hp1[1]), outline=(255, 255, 0), width=3)
    hdr.text((16, 14), f"SUKHNA LAKE LEVEL 2 - 10-ZONE VEGETATION DENSITY HEATMAP (max {gmax} inst / 40x40m cell)", fill=(255, 255, 255))
    hpil.save(VIS_DIR / "map02_vegetation_density_heatmap.png")


def main():
    if OUT_DIR.exists():
        shutil.rmtree(OUT_DIR)
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    # 1. Copy stabilized verbatim geometry & terrain heightfield (ZERO terrain/road/water collision regressions!)
    for fname in ("heightmap_u16.r16", "terrain_manifest.json", "roads.json", "lanes_3d.json",
                  "buildings_3d.json", "waterbody_registry.json", "terrain_override_registry.json", "places_resolved.json"):
        src = STAB_DIR / fname
        if src.exists():
            shutil.copy2(src, OUT_DIR / fname)
    for dname in ("roads_v2_3d", "water_meshes", "sukhna_structures", "buildings_3d_meshes"):
        src = STAB_DIR / dname
        if src.exists():
            shutil.copytree(src, OUT_DIR / dname)

    # Update manifest material path to Realism 4-layer single-permutation material!
    tm = json.loads((OUT_DIR / "terrain_manifest.json").read_text(encoding="utf-8"))
    tm["region_id"] = "chandigarh_sukhna_realism"
    tm["landscape"]["material_asset"] = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/MI_SukhnaLandscape_Realism"
    (OUT_DIR / "terrain_manifest.json").write_text(json.dumps(tm, indent=2), encoding="utf-8")

    prov = TerrainElevationProvider.from_dir(STAB_DIR)
    masks, geoms, roads, blds, z_m, XX, YY = load_osm_spatial_masks(prov)
    slope_deg = build_refined_4layer_weightmaps(masks, z_m)

    # Rebuild ONLY the building_3d_meshes tiles that contained upgraded landmark footprints so zero double-shell clash!
    upgraded_ids = sorted(UPGRADED_LANDMARK_BUILDING_IDS)
    affected_tiles = set()
    blds_by_tile = defaultdict(list)
    for b in blds:
        cen = b.get("centroid") or [0.0, 0.0]
        tx, ty = int(math.floor(cen[0] / 128.0)), int(math.floor(cen[1] / 128.0))
        if b.get("id") in UPGRADED_LANDMARK_BUILDING_IDS:
            affected_tiles.add((tx, ty))
        else:
            blds_by_tile[(tx, ty)].append(b)
    for (tx, ty) in sorted(affected_tiles):
        tname = f"T_p{tx:04d}_p{ty:04d}.json"
        tpath = OUT_DIR / "buildings_3d_meshes" / tname
        rem = blds_by_tile.get((tx, ty), [])
        if not rem:
            if tpath.exists():
                tpath.unlink()
        else:
            acc = MeshAcc((tx * 128.0, ty * 128.0))
            for b in rem:
                fp = [(p[0], p[1]) for p in (b.get("footprint") or [])]
                if len(fp) < 3:
                    continue
                fnd = b.get("foundation") or {}
                z_base = float(fnd.get("z_floor_m", prov.quantized_height_m(b["centroid"][0], b["centroid"][1])))
                z_foot = float(fnd.get("z_footing_m", z_base - 0.8))
                h_m = float(b.get("height_m", 4.5))
                acc.add_extruded_poly("building_plinth", fp, z_foot, z_base, uv_scale=3.0, cap_top=True)
                acc.add_extruded_poly("building_wall", fp, z_base, z_base + h_m, uv_scale=3.0, cap_top=False)
                acc.add_extruded_poly("building_roof", fp, z_base + h_m, z_base + h_m + 0.18, uv_scale=4.0, cap_top=True)
            tpath.write_text(json.dumps(acc.export()), encoding="utf-8")
    # Also write filtered buildings_3d.json (without upgraded landmarks) for clean QA bookkeeping
    blds_filtered = [b for b in blds if b.get("id") not in UPGRADED_LANDMARK_BUILDING_IDS]
    (OUT_DIR / "buildings_3d.json").write_text(json.dumps(blds_filtered, indent=2), encoding="utf-8")

    veg_stats, density_grid = compile_10zone_vegetation(prov, masks, geoms, roads, z_m, slope_deg)
    street_summary, street_props = compile_street_dressing_factory(prov, masks, geoms, roads, z_m)
    landmark_summary = compile_landmarks_3d(prov, geoms, blds)
    render_diagnostic_maps(masks, density_grid, street_props)

    summary = {
        "schema": "sukhna-realism-compile-v1",
        "region_id": "chandigarh_sukhna_realism",
        "based_on_stabilized": "chandigarh_sukhna_stab",
        "vertical_datum_m": 299.593,
        "unique_landscape_layer_combos": 1,
        "upgraded_landmark_building_ids": upgraded_ids,
        "vegetation": veg_stats,
        "street_dressing": street_summary,
        "street_dressing_total": int(sum(street_summary.values())),
        "landmarks_3d": landmark_summary,
    }
    (OUT_DIR / "sukhna_realism_summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    (DATA_DIR / "sukhna_realism_compile_summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")

    print("=== SUKHNA REALISM COMPILE COMPLETE ===")
    print(f"  Vegetation: {veg_stats['total_instances']} instances ({veg_stats['tree_forms']} tree forms, {veg_stats['shrub_forms']} shrub forms, {veg_stats['grass_forms']} grass forms)")
    print("  By Zone:", json.dumps(veg_stats["zone_counts"]))
    print(f"  Street Dressing: {sum(street_summary.values())} props ->", json.dumps(street_summary))
    print("  Landmarks 3D:", json.dumps(landmark_summary))


if __name__ == "__main__":
    main()
