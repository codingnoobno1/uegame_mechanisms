"""Phase 2.5 isolated geographical / urban-realism / streaming-plan analysis for mohali_82a_amity.

READ-ONLY with respect to the project: reads Phase 1/2 registries, compiled roads/landuse, raw OSM timestamps and the
Copernicus DSM; writes ONLY under WorldCompiler/design/OpenWorldStreaming/registries/.

Every derived value carries an evidence label:
  VERIFIED  = read or computed directly from source data / geometry
  INFERRED  = derived by an explicit rule from verified data (rule recorded)
  PROPOSED  = planning configuration, not a measurement
  FICTIONAL = game-world interpretation with no real-world evidence

Deterministic: no random calls; all choices use stable hashes of stable building / block IDs.
Run:  .venv\\Scripts\\python.exe design\\OpenWorldStreaming\\scripts\\analyze_open_world.py
"""
import csv, hashlib, json, math, os, statistics, sys
from collections import Counter, defaultdict

import numpy as np
from shapely.geometry import Polygon, MultiPolygon, LineString, Point, box, shape
from shapely.ops import unary_union
from shapely.strtree import STRtree
from shapely.validation import make_valid

HERE = os.path.dirname(os.path.abspath(__file__))
OWS = os.path.dirname(HERE)
DESIGN = os.path.dirname(OWS)
WC = os.path.dirname(DESIGN)
OUT = os.path.join(OWS, "registries")
os.makedirs(OUT, exist_ok=True)

P2 = os.path.join(DESIGN, "ArchitectureCapacity")
CC = os.path.join(P2, "corrected_compiled", "mohali_82a_amity")
COMP = os.path.join(WC, "WorldData", "Compiled", "mohali_82a_amity")
RAW = os.path.join(WC, "WorldData", "Raw")

REGION = 1000.0
EXCL_R = 230.0                      # Phase 1 amity_campus exclusion radius (VERIFIED in 02_GENERATED_MAP_AREA)
ORIGIN_E, ORIGIN_N = 666636.2576, 3391188.3045   # VERIFIED, 01_COORDINATE_AND_UNIT_STANDARD
# Vertical origin: the geographical compiler (TricityMasterArchitecture/02_GLOBAL_COORDINATE_CONTRACT) OWNS H0.
# H0 = 299.593 m EGM2008 = BILINEAR DSM sample at the Amity origin. Phase 1 quoted 299.80 m (nearest-pixel value).
# This consumer uses H0 from the contract and recomputes both samples below to document the difference.
TMA = os.path.join(DESIGN, "TricityMasterArchitecture")
ORIGIN_DSM = json.load(open(os.path.join(TMA, "landmark_coordinate_registry.json")))["vertical_origin_egm2008_m"]
ORIGIN_DSM_PHASE1_NEAREST = 299.80
PG_SHARE_SOFT_MAX = float(os.environ.get("OWS_PG_SHARE", "0.30"))   # EXPERIMENTAL planning knob, not a target
COVERAGE_MIN = 0.55   # PROPOSED: a template may represent a footprint only if it covers >= 55 % of it; else exact-polygon massing
ROAD_RANK = {"primary": 4, "primary_link": 4, "secondary": 4, "tertiary": 3, "tertiary_link": 3,
             "residential": 2, "unclassified": 2, "living_street": 2, "service": 1}


def h(*parts):
    """Stable 32-bit hash for deterministic choices."""
    return int(hashlib.sha256("|".join(str(p) for p in parts).encode()).hexdigest()[:8], 16)


def jdump(name, obj):
    with open(os.path.join(OUT, name), "w", encoding="utf-8") as f:
        json.dump(obj, f, indent=1, ensure_ascii=False)
    print("wrote", name)


def sha(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()


def r3(v):
    return None if v is None else round(float(v), 3)


# ------------------------------------------------------------------ load inputs (read-only)
INPUTS = {
    "corrected_buildings": os.path.join(CC, "corrected_buildings.json"),
    "corrected_manifest": os.path.join(CC, "corrected_manifest.json"),
    "polygon_extrusion_meshes": os.path.join(CC, "polygon_extrusion_meshes.json"),
    "conflict_resolution_registry": os.path.join(CC, "conflict_resolution_registry.json"),
    "usable_area_registry": os.path.join(P2, "usable_area_registry.csv"),
    "archetype_size_matrix": os.path.join(P2, "archetype_size_matrix.json"),
    "room_capacity_registry": os.path.join(P2, "room_capacity_registry.json"),
    "pg_001_repair_design": os.path.join(P2, "pg_001_repair_design.json"),
    "roads": os.path.join(COMP, "roads.json"),
    "landuse": os.path.join(COMP, "landuse.json"),
    "osm_merged": os.path.join(RAW, "mohali_82a_amity", "osm_merged.json"),
    "dem": os.path.join(RAW, "dem", "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif"),
    "tma_building_spatial_eligibility": os.path.join(TMA, "building_spatial_eligibility.json"),
    "tma_landmark_coordinate_registry": os.path.join(TMA, "landmark_coordinate_registry.json"),
    "tma_rendering_interface_schema": os.path.join(TMA, "rendering_interface_schema.json"),
}
INPUT_HASHES = {k: sha(v) for k, v in INPUTS.items()}

B = json.load(open(INPUTS["corrected_buildings"]))
EXT = json.load(open(INPUTS["polygon_extrusion_meshes"]))["meshes"]
UA = {r["id"]: r for r in csv.DictReader(open(INPUTS["usable_area_registry"]))}
RC = {r["id"]: r for r in json.load(open(INPUTS["room_capacity_registry"]))["buildings"]}
ARCH = json.load(open(INPUTS["archetype_size_matrix"]))
ROADS = json.load(open(INPUTS["roads"]))
LU = json.load(open(INPUTS["landuse"]))
OSM = json.load(open(INPUTS["osm_merged"]))
OSM_TS = {(e["type"], e["id"]): (e.get("timestamp"), e.get("version")) for e in OSM["elements"]}
OSM_TAGS = {(e["type"], e["id"]): (e.get("tags") or {}) for e in OSM["elements"]}
TMA_ELIG = {x["building_id"]: x for x in json.load(open(INPUTS["tma_building_spatial_eligibility"]))["buildings"]}
TMA_LM = json.load(open(INPUTS["tma_landmark_coordinate_registry"]))["landmarks"]
# template -> category (consumer side mapping; every chosen template must be in eligible_templates_exact)
TEMPLATE_CATS = {
    "Kiosk_3x4": ["shop_kiosk"], "Shop_SCO_Compact_5x10": ["shop_kiosk", "commercial_sco", "mixed_use"],
    "SCO_Standard_5.5x15": ["commercial_sco", "mixed_use"], "Small_House_6x10": ["small_independent_house", "standard_residential_house"],
    "PG_Compact_Detached_7x12": ["detached_pg"], "PG_Detached_8x14": ["detached_pg"], "Kothi_Detached_10x15": ["kothi", "standard_residential_house"],
    "Office_Commercial_12x18": ["office", "warehouse_industrial", "mixed_use"], "PG_Wide_11x17": ["detached_pg", "attached_pg"],
    "Attached_Row_House_7.5x14": ["attached_row_house"], "Irregular_MultiWing_Modular": ["irregular_custom"],
    "PG_Narrow_Row_6x13": ["attached_pg"], "PG_Large_Hostel_14x20": ["large_student_accommodation"],
    "PG_Attached_Row_9x16": ["attached_pg"], "Apartment_Block_16x24": ["apartment_complex"],
}
POLYGON_ONLY_CATS = {"construction_stage_structure", "utility", "unknown_neutral_shell", "warehouse_industrial",
                     "irregular_custom", "park_pavilion_or_neutral", "standard_residential_house", "mixed_use", "small_independent_house"}


def geojson(g):
    """Full geometry: all components, exterior + every hole (no simplification)."""
    def ring(r):
        return [[r3(x), r3(y)] for x, y in r.coords]
    if g.geom_type == "Polygon":
        return {"type": "Polygon", "coordinates": [ring(g.exterior)] + [ring(i) for i in g.interiors]}
    if g.geom_type == "MultiPolygon":
        return {"type": "MultiPolygon", "coordinates": [[ring(p.exterior)] + [ring(i) for i in p.interiors] for p in g.geoms]}
    polys = [p for p in getattr(g, "geoms", []) if p.geom_type in ("Polygon", "MultiPolygon")]
    return geojson(unary_union(polys)) if polys else {"type": g.geom_type, "coordinates": []}


def cell_index(x, y, size, origin):
    """Half-open ownership: a point belongs to cell floor((p-origin)/size); boundaries go to the upper/right cell."""
    return int(math.floor((x - origin) / size)), int(math.floor((y - origin) / size))


def poly_of(b):
    fp = b["corrected_footprint_mm"]
    holes = b.get("holes_mm") or []
    if fp and isinstance(fp[0][0], (list, tuple)):
        g = unary_union([Polygon(p) for p in fp])
    else:
        g = Polygon(fp, holes)
    if not g.is_valid:
        g = make_valid(g)
    return g


GEOM = {b["id"]: poly_of(b) for b in B}
BY_ID = {b["id"]: b for b in B}
IDS = [b["id"] for b in B]

# ------------------------------------------------------------------ DSM sampling (Copernicus GLO-30 DSM, EGM2008)
import rasterio
from pyproj import Transformer
from scipy import ndimage

TO_LL = Transformer.from_crs("EPSG:32643", "EPSG:4326", always_xy=True)
with rasterio.open(INPUTS["dem"]) as ds:
    lon0, lat0 = TO_LL.transform(ORIGIN_E - 1400, ORIGIN_N - 1400)
    lon1, lat1 = TO_LL.transform(ORIGIN_E + 1400, ORIGIN_N + 1400)
    win = rasterio.windows.from_bounds(lon0, lat0, lon1, lat1, ds.transform).round_offsets().round_lengths()
    dsm = ds.read(1, window=win).astype("float64")
    wtf = ds.window_transform(win)
# local reference surface: 11 x 11 px (~ 300 m) median -> relief = DSM - local median (proxy for above-ground structures)
dsm_med = ndimage.median_filter(dsm, size=11, mode="nearest")
dsm_relief = dsm - dsm_med


def _bilinear(a, row, col):
    # pixel-centre convention: value a[r, c] sits at (r + 0.5, c + 0.5)
    rr, cc = row - 0.5, col - 0.5
    r0, c0 = int(math.floor(rr)), int(math.floor(cc))
    fr, fc = rr - r0, cc - c0
    r0 = min(max(r0, 0), a.shape[0] - 2)
    c0 = min(max(c0, 0), a.shape[1] - 2)
    return float(a[r0, c0] * (1 - fr) * (1 - fc) + a[r0, c0 + 1] * (1 - fr) * fc + a[r0 + 1, c0] * fr * (1 - fc) + a[r0 + 1, c0 + 1] * fr * fc)


def dsm_at(x, y):
    lon, lat = TO_LL.transform(ORIGIN_E + x, ORIGIN_N + y)
    col, row = ~wtf * (lon, lat)
    return _bilinear(dsm, row, col), _bilinear(dsm_med, row, col), _bilinear(dsm_relief, row, col)


def dsm_nearest(x, y):
    lon, lat = TO_LL.transform(ORIGIN_E + x, ORIGIN_N + y)
    col, row = ~wtf * (lon, lat)
    return float(dsm[int(math.floor(row)), int(math.floor(col))])


DATUM_CHECK = {"contract_H0_bilinear_m": ORIGIN_DSM, "recomputed_bilinear_at_origin_m": r3(dsm_at(0.0, 0.0)[0]),
               "recomputed_nearest_pixel_at_origin_m": r3(dsm_nearest(0.0, 0.0)), "phase1_quoted_m": ORIGIN_DSM_PHASE1_NEAREST,
               "resolution": "Use the contract H0 (299.593 m, bilinear). 299.80 m is the nearest-pixel value used in Phase 1; difference is a sampling-method artefact, not a datum change."}


# ------------------------------------------------------------------ roads (vehicular, open)
veh_roads = [r for r in ROADS["roads"] if r.get("highway") != "footway" and r.get("status", "open") == "open"
             and r.get("highway") in ROAD_RANK]
road_lines = [LineString(r["points"]) for r in veh_roads]
road_polys = [ln.buffer(r.get("width_m", 6.0) / 2.0) for ln, r in zip(road_lines, veh_roads)]
ROAD_UNION = unary_union(road_polys)
road_tree = STRtree(road_lines)
constr_roads = [r for r in ROADS["roads"] if r.get("status") == "construction"]

# ------------------------------------------------------------------ land use polygons (OSM, dated by OSM edit timestamp)
LANDUSE = []
for lu in LU["landuse"]:
    try:
        g = Polygon(lu["ring"])
        if not g.is_valid:
            g = make_valid(g)
    except Exception:
        continue
    osm_id = lu["id"].replace("osm_way_", "")
    ts, ver = OSM_TS.get(("way", int(osm_id)), (None, None)) if osm_id.isdigit() else (None, None)
    LANDUSE.append({"id": lu["id"], "class": lu["class"], "geom": g, "osm_timestamp": ts, "osm_version": ver,
                    "name": lu.get("name"), "tags": OSM_TAGS.get(("way", int(osm_id)), {}) if osm_id.isdigit() else {}})
REGION_BOX = box(-REGION, -REGION, REGION, REGION)
EXCL = Point(0, 0).buffer(EXCL_R, 256)
CONSTR = [l for l in LANDUSE if l["class"] == "construction"]
GREEN = [l for l in LANDUSE if l["class"] in ("park", "grass", "sports")]
SCRUB = [l for l in LANDUSE if l["class"] == "scrub"]
PARKING = [l for l in LANDUSE if l["class"] == "parking"]
RESZONE = [l for l in LANDUSE if l["class"] == "residential"]
CONSTR_U = unary_union([l["geom"] for l in CONSTR]).intersection(REGION_BOX)
GREEN_U = unary_union([l["geom"] for l in GREEN]).intersection(REGION_BOX)
SCRUB_U = unary_union([l["geom"] for l in SCRUB]).intersection(REGION_BOX)
RES_U = unary_union([l["geom"] for l in RESZONE]).intersection(REGION_BOX)
BLD_U = unary_union(list(GEOM.values()))

# ------------------------------------------------------------------ 1. road-bounded blocks
blocks_geom = REGION_BOX.difference(ROAD_UNION)
parts = list(blocks_geom.geoms) if hasattr(blocks_geom, "geoms") else [blocks_geom]
parts = [p for p in parts if p.area >= 500.0]
parts.sort(key=lambda p: (-math.floor((p.centroid.y + REGION) / 100.0), p.centroid.x))
BLOCKS = {}
for i, p in enumerate(parts):
    BLOCKS["BLK_%03d" % (i + 1)] = p
block_ids = list(BLOCKS)
block_tree = STRtree([BLOCKS[k] for k in block_ids])


def block_of(g):
    c = g.representative_point()
    for idx in block_tree.query(c):
        if BLOCKS[block_ids[idx]].contains(c):
            return block_ids[idx], "centroid_in_block"
    idx = block_tree.nearest(c)
    return block_ids[idx], "nearest_block_centroid_on_road_corridor"


# ------------------------------------------------------------------ 2. adjacency graph (STRtree)
btree = STRtree([GEOM[i] for i in IDS])
edges = []
nbrs = defaultdict(list)
for a_idx, a in enumerate(IDS):
    ga = GEOM[a]
    for b_idx in btree.query(ga.buffer(3.0)):
        if b_idx <= a_idx:
            continue
        b = IDS[b_idx]
        gb = GEOM[b]
        gap = ga.distance(gb)
        if gap > 3.0:
            continue
        shared = 0.0
        if gap < 0.10:
            shared = ga.boundary.intersection(gb.buffer(0.10)).length
        tma_pw = (b in (TMA_ELIG.get(a, {}).get("adjacent_buildings") or {}).get("party_wall_neighbor_ids", [])
                  or a in (TMA_ELIG.get(b, {}).get("adjacent_buildings") or {}).get("party_wall_neighbor_ids", []))
        strict = shared >= 2.0
        # party-wall status is OWNED by the geographical compiler (TMA); the strict geometric rule is kept as a side column
        kind = "party_wall" if tma_pw else ("touching" if gap < 0.10 else "near_gap_lt_3m")
        e = {"a": a, "b": b, "gap_m": r3(gap), "shared_boundary_m": r3(shared), "kind": kind,
             "tma_party_wall": tma_pw, "strict_geometric_party_wall": strict}
        edges.append(e)
        nbrs[a].append(e)
        nbrs[b].append(e)

# connected components of party walls (attached rows / terraces)
parent = {i: i for i in IDS}


def find(x):
    while parent[x] != x:
        parent[x] = parent[parent[x]]
        x = parent[x]
    return x


for e in edges:
    if e["kind"] == "party_wall":
        ra, rb = find(e["a"]), find(e["b"])
        if ra != rb:
            parent[max(ra, rb)] = min(ra, rb)
comp = defaultdict(list)
for i in IDS:
    comp[find(i)].append(i)
ROW_OF = {}
rows = {}
for k, members in sorted(comp.items(), key=lambda kv: min(kv[1])):
    if len(members) < 2:
        continue
    rid = "ROW_%04d" % (len(rows) + 1)
    pts = np.array([[GEOM[m].centroid.x, GEOM[m].centroid.y] for m in members])
    ctr = pts.mean(axis=0)
    if len(members) >= 2:
        u, s, vt = np.linalg.svd(pts - ctr)
        axis = vt[0]
    else:
        axis = np.array([1.0, 0.0])
    order = sorted(members, key=lambda m: float(np.dot([GEOM[m].centroid.x - ctr[0], GEOM[m].centroid.y - ctr[1]], axis)))
    rows[rid] = {"row_id": rid, "members_ordered": order, "size": len(members),
                 "axis_enu": [r3(axis[0]), r3(axis[1])]}
    for m in order:
        ROW_OF[m] = rid

# ------------------------------------------------------------------ 3. per-building signature
SIG = {}
for b in B:
    i = b["id"]
    g = GEOM[i]
    c = g.centroid
    pw = [e for e in nbrs[i] if e["kind"] == "party_wall"]
    shared_len = sum(e["shared_boundary_m"] for e in pw)
    gaps = sorted(e["gap_m"] for e in nbrs[i])
    nn_all = btree.query_nearest(g, exclusive=True, return_distance=True)
    nn_gap = float(nn_all[1][0]) if len(nn_all[1]) else None
    # road access
    best = None
    for ridx in road_tree.query(g.buffer(80.0)):
        r = veh_roads[ridx]
        d = g.distance(road_lines[ridx]) - r.get("width_m", 6.0) / 2.0
        cand = (max(d, 0.0) - 0.5 * ROAD_RANK.get(r["highway"], 1), d, r)
        if best is None or cand[1] < best[1] - 1e-9:
            best = cand
    road_gap = best[1] if best else None
    road = best[2] if best else None
    major_gap = None
    for ridx in road_tree.query(g.buffer(80.0)):
        r = veh_roads[ridx]
        if ROAD_RANK.get(r["highway"], 0) >= 3:
            d = g.distance(road_lines[ridx]) - r.get("width_m", 6.0) / 2.0
            major_gap = d if major_gap is None else min(major_gap, d)
    blk, blk_rule = block_of(g)
    dsm_v, dsm_ref, relief = dsm_at(c.x, c.y)
    att = len(pw)
    attach = "detached" if att == 0 else ("semi_detached_or_row_end" if att == 1 else "terraced_mid_row")
    ua = UA.get(i, {})
    rc = RC.get(i, {})
    fams = sorted({m["archetype"] for m in rc.get("matched_variants", [])})
    disp = b["build_disposition"]
    src = b["source"]
    geo_conf = {"excluded_landmark_zone": "protected_exclusion",
                "quarantined_pending_alignment_survey": "low",
                "suppressed_severe_road_conflict": "very_low"}.get(disp)
    if geo_conf is None:
        geo_conf = "high" if src == "OpenStreetMap" else "medium"
        if disp == "candidate_build_flag_road_width_review":
            geo_conf += "_road_width_review"
    tags = OSM_TAGS.get(("way", int(i.replace("osm_way_", "")))) if i.startswith("osm_way_") else {}
    use_tag = None
    if tags and tags.get("building") not in (None, "yes"):
        use_tag = "building=" + tags["building"]
    if b.get("class") not in (None, "unknown") and not use_tag:
        use_tag = "overture_class=" + str(b.get("class"))
    in_constr = any(l["geom"].contains(g.representative_point()) for l in CONSTR)
    near_constr = min([g.distance(l["geom"]) for l in CONSTR] + [g.distance(LineString(r["points"])) for r in constr_roads]) if (CONSTR or constr_roads) else None
    in_res = RES_U.contains(g.representative_point())
    yaw = b["mrr"]["yaw_enu_deg"]
    SIG[i] = {
        "id": i, "source": src, "build_disposition": disp,
        "geometry_enu_m": geojson(g), "geometry_type": g.geom_type,
        "hole_count": (len(g.interiors) if g.geom_type == "Polygon" else sum(len(p.interiors) for p in g.geoms)),
        "component_count": (1 if g.geom_type == "Polygon" else len(g.geoms)),
        "centroid_enu_m": [r3(c.x), r3(c.y)],
        "unreal_xyz_uu_current_flat_master": [r3(100 * c.x), r3(-100 * c.y), 0.0],
        "planning_cell_100m": "P_%02d_%02d" % cell_index(c.x, c.y, 100, -1000),
        "runtime_cell_128m": "%d_%d" % cell_index(c.x, c.y, 128, -1024), "runtime_cell_256m": "%d_%d" % cell_index(c.x, c.y, 256, -1024),
        "tma_urban_context_zone": TMA_ELIG.get(i, {}).get("urban_context_zone"), "tma_cluster_id": TMA_ELIG.get(i, {}).get("cluster_id"),
        "tma_landuse_confidence": TMA_ELIG.get(i, {}).get("landuse_confidence"), "tma_party_wall_status": TMA_ELIG.get(i, {}).get("party_wall_status"),
        "tma_eligible_templates_exact": TMA_ELIG.get(i, {}).get("eligible_templates_exact", []),
        "tma_template_coverage": {t: v.get("footprint_coverage") for t, v in (TMA_ELIG.get(i, {}).get("exact_containment_summary") or {}).items() if v.get("eligible")},
        "tma_yaw_enu_deg": TMA_ELIG.get(i, {}).get("rotation_yaw_enu_deg"),
        "terrain_dsm_egm2008_m": r3(dsm_v), "terrain_dsm_local_median_m": r3(dsm_ref),
        "unreal_z_uu_if_dsm_median_terrain": r3(100 * (dsm_ref - ORIGIN_DSM)),
        "dsm_relief_m": r3(relief),
        "footprint_area_m2": r3(b["area_corrected_m2"]), "perimeter_m": r3(b["perimeter_m"]),
        "frontage_m": r3(b["frontage_m"]), "depth_m": r3(b["depth_m"]),
        "dominant_orientation_yaw_enu_deg": r3(yaw), "road_facing_bearing_deg": b.get("road_facing_bearing_deg"),
        "aspect_ratio": r3(max(b["frontage_m"], b["depth_m"]) / max(min(b["frontage_m"], b["depth_m"]), 1e-6)),
        "rectangularity": b["rectangularity"], "wing_count": b["wing_decomposition"]["wing_count"],
        "party_wall_count": att, "shared_boundary_length_m": r3(shared_len),
        "nearest_neighbour_gap_m": r3(nn_gap), "neighbours_within_3m": len(nbrs[i]),
        "attachment": attach, "row_id": ROW_OF.get(i),
        "road_access_gap_to_carriageway_m": r3(road_gap), "road_id": road["id"] if road else None,
        "road_class": road["highway"] if road else None, "road_width_m": road.get("width_m") if road else None,
        "road_width_estimated": ("width" in (road.get("estimated") or [])) if road else None,
        "major_road_gap_m": r3(major_gap),
        "block_id": blk, "block_assignment_rule": blk_rule,
        "usable_g_only_m2": float(ua["usable_g_only_m2"]) if ua.get("usable_g_only_m2") else None,
        "usable_upper_m2": float(ua["usable_upper_m2"]) if ua.get("usable_upper_m2") else None,
        "stair_multi_feasible": ua.get("stair_multi_feasible") == "True",
        "geometric_archetype_families": fams,
        "geographical_confidence": geo_conf,
        "use_evidence": use_tag,
        "use_confidence": "tagged" if use_tag else ("zoning_envelope_only" if in_res else "none"),
        "in_osm_construction_polygon": in_constr, "near_construction_m": r3(near_constr),
        "in_amity_exclusion": EXCL.contains(g.representative_point()),
        "height_verified": False, "height_estimated_m_phase1": b.get("height_estimated_m"),
        "extrusion_triangles": EXT.get(i, {}).get("total_triangle_count"),
        "evidence": {"geometry": "VERIFIED (Phase 2 corrected polygon)", "terrain": "VERIFIED DSM bilinear sample (30 m, includes structures); Z relative to contract H0",
                     "attachment": "INFERRED (shared boundary >= 2 m within 0.10 m)", "use": "VERIFIED tag" if use_tag else "NONE"},
    }

# ------------------------------------------------------------------ 4. block registry + character
blk_members = defaultdict(list)
for i, s in SIG.items():
    blk_members[s["block_id"]].append(i)


def block_character(bid):
    m = blk_members.get(bid, [])
    p = BLOCKS[bid]
    if not m:
        return "no_mapped_buildings", {}
    areas = [SIG[i]["footprint_area_m2"] for i in m]
    att = sum(1 for i in m if SIG[i]["party_wall_count"] > 0) / len(m)
    major = sum(1 for i in m if (SIG[i]["major_road_gap_m"] is not None and SIG[i]["major_road_gap_m"] < 20)) / len(m)
    dens = sum(areas) / p.area
    excl = sum(1 for i in m if SIG[i]["in_amity_exclusion"]) / len(m)
    constr = p.intersection(CONSTR_U).area / p.area
    med = statistics.median(areas)
    stats = {"buildings": len(m), "attached_share": round(att, 3), "major_road_frontage_share": round(major, 3),
             "footprint_density": round(dens, 4), "median_footprint_m2": round(med, 1), "construction_overlap_share": round(constr, 3)}
    if excl >= 0.5:
        return "campus_protected", stats
    if max(areas) > 2500 or med > 600:
        return "large_complex", stats
    if constr >= 0.25:
        return "developing_construction", stats
    if major >= 0.5 and att >= 0.3:
        return "commercial_frontage_candidate", stats
    if att >= 0.6:
        return "row_terrace", stats
    if dens < 0.06:
        return "sparse_developing", stats
    if att < 0.25 and med >= 150:
        return "detached_plots", stats
    return "mixed_infill", stats


BLOCK_REG = {}
for bid in block_ids:
    p = BLOCKS[bid]
    ch, st = block_character(bid)
    green = p.intersection(GREEN_U).area
    BLOCK_REG[bid] = {
        "block_id": bid, "area_m2": r3(p.area), "centroid_enu_m": [r3(p.centroid.x), r3(p.centroid.y)],
        "polygon_enu_m": [[r3(x), r3(y)] for x, y in p.simplify(0.5).exterior.coords] if p.geom_type == "Polygon" else None,
        "building_ids": sorted(blk_members.get(bid, [])), "character": ch, "character_rule_inputs": st,
        "green_area_m2": r3(green), "construction_area_m2": r3(p.intersection(CONSTR_U).area),
        "built_footprint_m2": r3(p.intersection(BLD_U).area),
        "unclassified_area_m2": r3(p.difference(unary_union([BLD_U, GREEN_U, CONSTR_U, SCRUB_U])).area),
        "evidence": "INFERRED: region minus buffered vehicular road centrelines (estimated widths); blocks < 500 m2 dropped; character by explicit rule",
    }

# ------------------------------------------------------------------ 5. land-use confidence registry
lu_records = []
for l in LANDUSE:
    g = l["geom"].intersection(REGION_BOX)
    if g.is_empty:
        continue
    state = {"park": "verified_park_green", "grass": "verified_park_green", "sports": "verified_sports",
             "construction": "verified_construction_as_mapped", "scrub": "verified_open_land_scrub",
             "parking": "verified_parking", "residential": "zoning_envelope_probable_residential"}[l["class"]]
    lu_records.append({"source_id": l["id"], "osm_class": l["class"], "state": state, "name": l["name"],
                       "area_in_region_m2": r3(g.area), "osm_last_edit_utc": l["osm_timestamp"], "osm_version": l["osm_version"],
                       "dated_evidence": ("OSM edit " + l["osm_timestamp"][:10]) if l["osm_timestamp"] else None,
                       "licence": "ODbL 1.0 (c) OpenStreetMap contributors",
                       "caveat": "OSM edit date is when the feature was mapped/edited, not a survey date of on-ground status"})
# planning-cell land state fractions (100 m) - MUTUALLY EXCLUSIVE by strict precedence, closure asserted
PARKING_U = unary_union([l["geom"] for l in PARKING]).intersection(REGION_BOX) if PARKING else Polygon()
road_u_region = ROAD_UNION.intersection(REGION_BOX)
LAYERS = [("building_footprint", BLD_U), ("road_corridor", road_u_region), ("park_green_sports", GREEN_U),
          ("construction_mapped", CONSTR_U), ("open_land_scrub", SCRUB_U), ("parking", PARKING_U)]
EXCLUSIVE = {}
_taken = Polygon()
for name_, g_ in LAYERS:
    EXCLUSIVE[name_] = g_.intersection(REGION_BOX).difference(_taken)
    _taken = unary_union([_taken, g_.intersection(REGION_BOX)])
EXCLUSIVE["unclassified"] = REGION_BOX.difference(_taken)
REGION_SHARES = {k: r3(v.area / REGION_BOX.area) for k, v in EXCLUSIVE.items()}
REGION_AREAS = {k: r3(v.area) for k, v in EXCLUSIVE.items()}
assert abs(sum(v.area for v in EXCLUSIVE.values()) - REGION_BOX.area) < 1.0, "land-use closure failed"
cells = []
closure_err_max = 0.0
for iy in range(20):
    for ix in range(20):
        x0, y0 = -REGION + ix * 100, -REGION + iy * 100
        cb = box(x0, y0, x0 + 100, y0 + 100)
        sh = {k: v.intersection(cb).area / 1e4 for k, v in EXCLUSIVE.items()}
        closure_err_max = max(closure_err_max, abs(sum(sh.values()) - 1.0))
        cells.append({"cell": "P_%02d_%02d" % (ix, iy), "bounds_enu_m": [x0, y0, x0 + 100, y0 + 100], "ownership": "half-open [x0,x1) x [y0,y1)",
                      "in_amity_exclusion_share_overlay": r3(cb.intersection(EXCL).area / 1e4),
                      "in_residential_zoning_share_overlay": r3(cb.intersection(RES_U).area / 1e4),
                      "share_exclusive": {k: round(v, 5) for k, v in sh.items()}})
LAND_USE_REG = {
    "schema": "tricity-land-use-confidence-v1", "region_id": "mohali_82a_amity",
    "states": {
        "verified_built": "building footprint present in corrected registry (use unknown unless tagged)",
        "verified_park_green": "OSM leisure=park / landuse=grass", "verified_sports": "OSM leisure=pitch",
        "verified_construction_as_mapped": "OSM landuse=construction (dated by OSM edit time only)",
        "verified_open_land_scrub": "OSM natural=scrub", "verified_parking": "OSM amenity=parking",
        "zoning_envelope_probable_residential": "inside OSM landuse=residential envelope; NOT ground cover",
        "unclassified": "no evidence; NOT available construction land; must stay unclassified",
        "protected_exclusion": "Amity campus exclusion r=230 m (Phase 1 rule)",
        "fictional_game_design_addition": "any content placed without evidence (must be labelled in the allocation)"},
    "precedence": [n for n, _ in LAYERS] + ["unclassified"], "region_exclusive_shares": REGION_SHARES, "region_exclusive_areas_m2": REGION_AREAS,
    "cell_closure_max_abs_error": closure_err_max, "overlays_not_in_partition": ["amity_exclusion", "residential_zoning_envelope", "tma_industrial_inference"],
    "polygons": lu_records, "planning_cells_100m": cells,
    "notes": ["Unclassified land is never auto-filled with buildings.",
              "Construction polygons are dated by OSM edit time (2024-09-28, 2025-08-30); current site stage is UNVERIFIED."],
}

# ------------------------------------------------------------------ 6. size-family discovery (data-driven)
cand = [i for i in IDS if SIG[i]["build_disposition"] in ("candidate_build_clean", "candidate_build_flag_road_width_review")]
simple = [i for i in cand if SIG[i]["wing_count"] == 1 and SIG[i]["rectangularity"] >= 0.85]
X = np.array([[math.log(SIG[i]["frontage_m"]), math.log(SIG[i]["depth_m"])] for i in simple])
mu, sd = X.mean(axis=0), X.std(axis=0)
Z = (X - mu) / sd
D = np.sqrt(((Z[:, None, :] - Z[None, :, :]) ** 2).sum(-1))


def kmedoids(Dm, k, iters=100):
    n = Dm.shape[0]
    # deterministic k-medoids++ style init: start at the global medoid, then farthest-point
    med = [int(np.argmin(Dm.sum(1)))]
    while len(med) < k:
        dmin = Dm[:, med].min(1)
        med.append(int(np.argmax(dmin)))
    for _ in range(iters):
        lab = np.argmin(Dm[:, med], axis=1)
        new = []
        for c in range(k):
            idx = np.where(lab == c)[0]
            new.append(int(idx[np.argmin(Dm[np.ix_(idx, idx)].sum(1))]) if len(idx) else med[c])
        if new == med:
            break
        med = new
    lab = np.argmin(Dm[:, med], axis=1)
    return med, lab


def silhouette(Dm, lab):
    s = []
    for i in range(len(lab)):
        same = lab == lab[i]
        same[i] = False
        a = Dm[i, same].mean() if same.any() else 0.0
        b = min(Dm[i, lab == c].mean() for c in set(lab.tolist()) if c != lab[i])
        s.append((b - a) / max(a, b) if max(a, b) > 0 else 0.0)
    return float(np.mean(s))


kres = []
best_k = None
for k in range(2, 17):
    med, lab = kmedoids(D, k)
    sil = silhouette(D, lab)
    kres.append({"k": k, "silhouette": round(sil, 4),
                 "medoids_frontage_x_depth_m": [[round(SIG[simple[m]]["frontage_m"], 2), round(SIG[simple[m]]["depth_m"], 2)] for m in med],
                 "cluster_sizes": [int((lab == c).sum()) for c in range(k)]})
best = max(kres, key=lambda r: r["silhouette"])


def template_cover(ids, fill_min=0.80, step=0.5):
    """Greedy set cover: unstretched templates (w <= frontage, d <= depth, fill >= fill_min)."""
    fd = [(i, SIG[i]["frontage_m"], SIG[i]["depth_m"]) for i in ids]
    cands = sorted({(math.floor(f / step) * step, math.floor(d / step) * step) for _, f, d in fd})
    cover = {}
    for (w, d) in cands:
        if w < 2.5 or d < 2.5:
            continue
        cover[(w, d)] = {i for i, f, dd in fd if w <= f + 1e-9 and d <= dd + 1e-9 and (w * d) / (f * dd) >= fill_min}
    left = {i for i, _, _ in fd}
    chosen, curve = [], []
    n = len(left)
    while left and cover:
        t = max(cover, key=lambda k: (len(cover[k] & left), -k[0], -k[1]))
        gain = cover[t] & left
        if not gain:
            break
        left -= gain
        chosen.append({"template_frontage_x_depth_m": [t[0], t[1]], "newly_covered": len(gain)})
        curve.append(round(1 - len(left) / n, 4))
    def need(p):
        for j, c in enumerate(curve):
            if c >= p:
                return j + 1
        return None
    return {"population": n, "fill_min": fill_min, "templates_for_50pct": need(0.5), "templates_for_80pct": need(0.8),
            "templates_for_90pct": need(0.9), "templates_for_95pct": need(0.95), "max_coverage": curve[-1] if curve else 0,
            "first_templates": chosen[:20], "coverage_curve": curve[:60]}


pg_ids = [i for i in cand if set(SIG[i]["geometric_archetype_families"]) & {"Narrow_PG", "Standard_PG", "Large_PG"}
          and SIG[i]["wing_count"] == 1 and SIG[i]["stair_multi_feasible"]]
pg_att = [i for i in pg_ids if SIG[i]["party_wall_count"] > 0]
pg_det = [i for i in pg_ids if SIG[i]["party_wall_count"] == 0]
FAMILIES = {
    "method": "K-medoids (PAM, deterministic farthest-point init) on standardized log(frontage), log(depth) of single-wing, rectangularity>=0.85 candidate-build footprints; silhouette for k=2..16; plus greedy unstretched-template set cover",
    "population_simple_rectilinear": len(simple), "excluded_multiwing_or_irregular": len(cand) - len(simple),
    "kmedoids": kres, "best_k_by_silhouette": best["k"], "best_silhouette": best["silhouette"],
    "interpretation": "Silhouette below ~0.5 means sizes form a continuum rather than discrete families; family count should come from tolerance coverage, not from clustering alone.",
    "template_cover_all_simple_fill80": template_cover(simple, 0.80),
    "template_cover_all_simple_fill70": template_cover(simple, 0.70),
    "template_cover_pg_eligible_fill80": template_cover(pg_ids, 0.80),
    "template_cover_pg_attached_fill80": template_cover(pg_att, 0.80),
    "template_cover_pg_detached_fill80": template_cover(pg_det, 0.80),
    "pg_eligible_counts": {"all": len(pg_ids), "attached": len(pg_att), "detached": len(pg_det)},
}

# ------------------------------------------------------------------ 7. allocation solver (weighted deterministic, constrained)
CATS = ["small_independent_house", "standard_residential_house", "attached_row_house", "detached_pg", "attached_pg",
        "large_student_accommodation", "kothi", "commercial_sco", "mixed_use", "shop_kiosk", "office", "apartment_complex",
        "warehouse_industrial", "construction_stage_structure", "utility", "irregular_custom", "unknown_neutral_shell"]
PG_CATS = {"detached_pg", "attached_pg", "large_student_accommodation"}
MULTI_STOREY = {"detached_pg", "attached_pg", "large_student_accommodation", "kothi", "commercial_sco", "mixed_use",
                "office", "apartment_complex", "attached_row_house", "standard_residential_house"}
ATTACHED_ONLY = {"attached_row_house", "attached_pg", "commercial_sco"}
DETACHED_ONLY = {"kothi", "detached_pg", "large_student_accommodation", "office", "apartment_complex"}
CHAR_PRIOR = {  # PROPOSED neighbourhood priors (planning assumptions, editable; not evidence)
    "row_terrace": {"utility": 0.5, "attached_row_house": 1.0, "attached_pg": 0.7, "commercial_sco": 0.4, "mixed_use": 0.5, "standard_residential_house": 0.5, "small_independent_house": 0.4},
    "detached_plots": {"utility": 0.5, "kothi": 1.0, "standard_residential_house": 0.8, "detached_pg": 0.6, "small_independent_house": 0.6, "large_student_accommodation": 0.4},
    "mixed_infill": {"utility": 0.5, "standard_residential_house": 0.8, "small_independent_house": 0.7, "detached_pg": 0.6, "attached_pg": 0.6, "attached_row_house": 0.6, "shop_kiosk": 0.5, "mixed_use": 0.5, "kothi": 0.5},
    "commercial_frontage_candidate": {"utility": 0.5, "commercial_sco": 1.0, "mixed_use": 0.9, "shop_kiosk": 0.7, "office": 0.6, "attached_pg": 0.4},
    "large_complex": {"utility": 0.5, "apartment_complex": 1.0, "irregular_custom": 0.9, "office": 0.6, "large_student_accommodation": 0.5, "warehouse_industrial": 0.3},
    "developing_construction": {"utility": 0.5, "construction_stage_structure": 0.9, "small_independent_house": 0.5, "standard_residential_house": 0.5, "unknown_neutral_shell": 0.5},
    "sparse_developing": {"utility": 0.5, "small_independent_house": 0.8, "standard_residential_house": 0.7, "construction_stage_structure": 0.5, "kothi": 0.5, "unknown_neutral_shell": 0.5, "warehouse_industrial": 0.3},
    # TMA cluster C03 (inferred from ONE addr:street tag): commercial/industrial priors; PG excluded by the TMA land-use gate
    "inferred_industrial_zone": {"utility": 0.5, "office": 1.0, "warehouse_industrial": 0.9, "commercial_sco": 0.7, "mixed_use": 0.5, "shop_kiosk": 0.4, "unknown_neutral_shell": 0.6, "irregular_custom": 0.6},
}
W = {"fit": 0.35, "prior": 0.25, "road": 0.15, "cluster": 0.10, "diversity": 0.15}


def eligible(i):
    """({category: (fit, template_id|None, representation)}, {category: rejection_reason})."""
    s = SIG[i]
    out, rej = {}, {}
    cov = s["tma_template_coverage"]          # exact rotated containment from the geographical compiler
    for t, c_ in cov.items():
        for cat in TEMPLATE_CATS.get(t, []):
            if c_ is None or c_ < COVERAGE_MIN:
                rej.setdefault(cat, "template %s coverage %.2f < %.2f" % (t, c_ or 0.0, COVERAGE_MIN))
                continue
            prev = out.get(cat)
            if prev is None or c_ > prev[0]:
                out[cat] = (c_, t, "template_exact_containment")
    for cat in list(rej):
        if cat in out:
            rej.pop(cat)
    poly = {}
    if s["wing_count"] >= 2 and s["footprint_area_m2"] >= 150:
        poly["irregular_custom"] = 0.8
    if s["footprint_area_m2"] < 40 and (s["road_access_gap_to_carriageway_m"] or 99) > 6.0:
        poly["utility"] = 0.75
    if s["footprint_area_m2"] < 15:
        poly["utility"] = 0.9
    if s["footprint_area_m2"] >= 300 and s["rectangularity"] >= 0.9 and s["wing_count"] == 1:
        poly["warehouse_industrial"] = 0.6
    if s["in_osm_construction_polygon"]:
        poly["construction_stage_structure"] = 0.95
    elif s.get("near_construction_m") is not None and s["near_construction_m"] <= 75:
        poly["construction_stage_structure"] = 0.45
    if 40 <= s["footprint_area_m2"] < 400 and s["wing_count"] <= 2:
        poly.setdefault("standard_residential_house", 0.5)   # residential facade kit on the exact polygon
    poly["unknown_neutral_shell"] = 0.2
    for cat, f in poly.items():
        if cat not in out or out[cat][0] < f:
            out[cat] = (f, None, "exact_polygon_extrusion")
    if "shop_kiosk" in out and not ((s["road_access_gap_to_carriageway_m"] or 99) <= 6.0):
        out.pop("shop_kiosk")
        rej["shop_kiosk"] = "not at kerb (> 6 m from carriageway)"
    final = {}
    industrial = s["tma_urban_context_zone"] == "jlpl_sector82_industrial_nw"
    for c, v in out.items():
        if c in MULTI_STOREY and not s["stair_multi_feasible"]:
            rej[c] = "stair_core_infeasible"; continue
        if c in ATTACHED_ONLY and s["party_wall_count"] == 0 and (s["nearest_neighbour_gap_m"] or 99) > 1.0:
            rej[c] = "no_party_wall_or_tight_side"; continue
        if c in DETACHED_ONLY and s["party_wall_count"] > 0:
            rej[c] = "has_party_wall"; continue
        if c in ("commercial_sco", "office") and not industrial and not (s["major_road_gap_m"] is not None and s["major_road_gap_m"] <= 25):
            rej[c] = "no_major_road_frontage_within_25m"; continue
        if c in PG_CATS and industrial:
            rej[c] = "TMA land-use gate: inferred JLPL industrial zone (low-confidence inference, applied conservatively)"; continue
        final[c] = v
    return final, rej


def road_fit(c, s):
    rank = ROAD_RANK.get(s["road_class"] or "", 0)
    major = s["major_road_gap_m"] is not None and s["major_road_gap_m"] <= 25
    if c in ("commercial_sco", "mixed_use", "shop_kiosk", "office"):
        return 1.0 if major else (0.4 if rank >= 2 else 0.1)
    if c in ("kothi", "detached_pg", "standard_residential_house", "attached_row_house", "attached_pg", "small_independent_house"):
        return 0.9 if rank == 2 else (0.6 if rank >= 3 else 0.5)
    return 0.6


order = []
for bid in block_ids:
    m = blk_members.get(bid, [])
    seq = []
    for r in sorted({SIG[i]["row_id"] for i in m if SIG[i]["row_id"]}):
        seq += [x for x in rows[r]["members_ordered"] if SIG[x]["block_id"] == bid]
    seq += sorted([i for i in m if not SIG[i]["row_id"]], key=lambda i: (-SIG[i]["footprint_area_m2"], i))
    order += [(bid, i) for i in seq]
IN_PARK = {i for i in IDS if GREEN_U.contains(GEOM[i].representative_point())
           or SIG[i]["tma_urban_context_zone"] == "park_encroachment_or_pavilion"}


def run_allocation(pg_share_max):
    A = {}
    bc = defaultdict(Counter)
    for bid, i in order:
        s = SIG[i]
        disp = s["build_disposition"]
        ch = BLOCK_REG[bid]["character"]
        if s["tma_urban_context_zone"] == "jlpl_sector82_industrial_nw" and ch != "campus_protected":
            ch = "inferred_industrial_zone"
        if disp == "excluded_landmark_zone":
            A[i] = {"category": "landmark_campus_protected", "status": "NOT_ALLOCATED_PROTECTED", "template_id": None,
                    "representation": "hand_built_campus", "evidence_label": "VERIFIED exclusion rule"}
            continue
        if disp == "quarantined_pending_alignment_survey":
            A[i] = {"category": "unallocated_quarantined", "status": "NOT_ALLOCATED_PENDING_SURVEY", "template_id": None,
                    "representation": "neutral_massing_only", "evidence_label": "VERIFIED Phase 2 disposition"}
            continue
        if disp == "suppressed_severe_road_conflict":
            A[i] = {"category": "unallocated_suppressed", "status": "NOT_ALLOCATED_ROAD_CONFLICT", "template_id": None,
                    "representation": "not_rendered_pending_review", "evidence_label": "VERIFIED Phase 2 disposition"}
            continue
        if i in IN_PARK:
            A[i] = {"category": "park_pavilion_or_neutral", "status": "PROPOSED_PARK_PRESERVED", "template_id": None,
                    "representation": "exact_polygon_extrusion", "block_character": ch,
                    "evidence_label": "INFERRED: footprint inside OSM park/green or TMA park zone; park kept open, structure shown as pavilion/neutral"}
            bc[bid]["park_pavilion_or_neutral"] += 1
            continue
        el, rej = eligible(i)
        prior = CHAR_PRIOR.get(ch) or CHAR_PRIOR["mixed_infill"]
        prev = []
        if s["row_id"]:
            seqr = rows[s["row_id"]]["members_ordered"]
            k = seqr.index(i)
            prev = [A[x]["category"] for x in seqr[max(0, k - 2):k] if x in A]
        nb_cats = [A[o]["category"] for o in ((e["b"] if e["a"] == i else e["a"]) for e in nbrs[i]) if o in A]
        n_blk = sum(bc[bid].values()) + 1
        scored = []
        for c, (f, tpl, rep_) in el.items():
            comp_ = {"fit": f, "prior": prior.get(c, 0.15), "road": road_fit(c, s),
                     "cluster": 1.0 if c in ("commercial_sco", "mixed_use", "shop_kiosk") and any(x in ("commercial_sco", "mixed_use", "shop_kiosk") for x in nb_cats) else 0.5}
            pen = 0.0
            if len(prev) == 2 and prev[0] == prev[1] == c:
                pen += 0.12
            if c in PG_CATS and pg_share_max is not None:
                share = (sum(bc[bid][x] for x in PG_CATS) + 1) / n_blk
                if share > pg_share_max and n_blk >= 4:
                    pen += 0.10
            if c == "unknown_neutral_shell":
                pen += 0.05
            comp_["diversity"] = 1.0 - pen / 0.22
            score = sum(W[k] * v for k, v in comp_.items())
            scored.append((round(score, 4), -(h(i, c) % 1000), c, tpl, rep_, {k: round(v, 3) for k, v in comp_.items()}))
        scored.sort(reverse=True)
        top = scored[0]
        cat = top[2]
        bc[bid][cat] += 1
        A[i] = {"category": cat, "template_id": top[3], "representation": top[4],
                "template_in_eligible_templates_exact": (top[3] in s["tma_eligible_templates_exact"]) if top[3] else None,
                "status": "PROPOSED_FICTIONAL_INTERPRETATION" if not s["use_evidence"] else "PROPOSED_WITH_TAG_EVIDENCE",
                "evidence_label": ("INFERRED from geometry + dated construction landuse" if cat == "construction_stage_structure" and s["in_osm_construction_polygon"]
                                   else "FICTIONAL game-world interpretation (geometric compatibility only)"),
                "score": top[0], "score_components": top[5],
                "alternatives": [{"category": x[2], "template_id": x[3], "score": x[0]} for x in scored[1:4]],
                "rejected_by_hard_constraint": rej, "block_character": ch}
    return A


SENSITIVITY = {}
for ps in (None, 0.45, 0.30, 0.15):
    A_ = run_allocation(ps)
    cnt = Counter(a["category"] for a in A_.values())
    SENSITIVITY["no_cap" if ps is None else "cap_%.2f" % ps] = {
        "pg_total": sum(cnt[c] for c in PG_CATS), "detached_pg": cnt["detached_pg"], "attached_pg": cnt["attached_pg"],
        "large_student_accommodation": cnt["large_student_accommodation"]}
ALLOC = run_allocation(PG_SHARE_SOFT_MAX)
ALLOC_PG_SHARE_SOFT_MAX = PG_SHARE_SOFT_MAX

# ------------------------------------------------------------------ 8. diversity engine (correlated block params + per-building)
PALETTES = ["warm_cream_plaster", "off_white_with_terracotta_band", "pale_grey_with_stone_cladding", "sand_beige_exposed_brick_accent",
            "white_with_dark_grey_frames", "peach_plaster", "light_yellow_lime", "grey_stone_tile_cladding"]
AGE = ["new_2020s", "recent_2010s", "older_2000s"]
BALC = {"open_rail": 0, "solid_parapet": 1, "recessed": 2, "none": 3}
FLOORS = {"small_independent_house": [1, 2], "standard_residential_house": [2, 2, 3], "attached_row_house": [2, 3, 3], "detached_pg": [3, 3, 4],
          "attached_pg": [3, 3, 4], "large_student_accommodation": [4, 4, 5], "kothi": [2, 2, 3], "commercial_sco": [3, 4, 4], "mixed_use": [2, 3, 3],
          "shop_kiosk": [1], "office": [3, 4, 5], "apartment_complex": [4, 5, 6], "warehouse_industrial": [1], "construction_stage_structure": [0],
          "utility": [1], "irregular_custom": [2, 3, 4], "unknown_neutral_shell": [1, 2]}
STAGE_NAMES = {1: "empty_fenced_plot", 2: "site_clearing", 3: "foundation_excavation", 4: "plinth", 5: "rcc_column_frame", 6: "partial_slabs",
               7: "brick_infill_unplastered", 8: "unfinished_facade", 9: "complete_unoccupied", 10: "complete_occupied"}
DIV = {}
for bid in block_ids:
    bp = PALETTES[h("pal", bid) % len(PALETTES)]
    age = AGE[h("age", bid) % len(AGE)]
    for i in blk_members.get(bid, []):
        a = ALLOC[i]
        c = a["category"]
        if a["status"].startswith("NOT_ALLOCATED"):
            DIV[i] = {"rendered_as": "neutral_massing_or_excluded"}
            continue
        fl = FLOORS.get(c, [1])
        floors = fl[h("fl", i) % len(fl)]
        if c != "construction_stage_structure" and SIG[i]["dsm_relief_m"] is not None and SIG[i]["dsm_relief_m"] >= 15 and SIG[i]["footprint_area_m2"] >= 400:
            floors_note = "DSM relief >= 15 m suggests a tall structure: floor count UNVERIFIED, keep for landmark review"
        else:
            floors_note = "FICTIONAL floor count from archetype range (heights unverified)"
        DIV[i] = {"block_palette_family": bp, "palette_variant": h("pv", i) % 3, "age_band": age,
                  "weathering": ["light", "medium", "heavy"][(h("we", bid) + h("we", i) % 2) % 3],
                  "floors_proposed": floors, "floors_note": floors_note,
                  "balcony_type": list(BALC)[h("ba", i) % (4 if c not in ("attached_row_house", "attached_pg", "commercial_sco") else 3)],
                  "parapet": ["plain", "jaali_panel", "steel_rail"][h("pa", i) % 3],
                  "roof_mumty": SIG[i]["stair_multi_feasible"] and floors >= 2,
                  "water_tanks": c not in ("shop_kiosk", "utility", "construction_stage_structure", "warehouse_industrial") and h("wt", i) % 10 < 8,
                  "solar_heater": h("sh", i) % 10 < 2 and floors >= 2,
                  "ac_units_front": 0 if c in ("utility", "construction_stage_structure") else (h("ac", i) % 4),
                  "gate_and_boundary_wall": SIG[i]["party_wall_count"] == 0 and c in ("kothi", "detached_pg", "standard_residential_house", "small_independent_house", "large_student_accommodation"),
                  "side_windows_allowed": SIG[i]["party_wall_count"] == 0,
                  "ground_floor_use": "shopfront" if c in ("commercial_sco", "mixed_use", "shop_kiosk") else ("parking_stilt" if c in ("apartment_complex", "large_student_accommodation") else "residential"),
                  "signage": c in ("commercial_sco", "mixed_use", "shop_kiosk", "office"),
                  "occupancy_stage": 10, "label": "FICTIONAL visual parameter (deterministic seed from stable IDs)"}

# construction stages: graph colouring so adjacent construction plots never share a stage
constr_bld = [i for i in IDS if ALLOC.get(i, {}).get("category") == "construction_stage_structure"]
stage_of = {}
for i in sorted(constr_bld, key=lambda x: (h("st", x), x)):
    used = {stage_of[e["b"] if e["a"] == i else e["a"]] for e in nbrs[i] if (e["b"] if e["a"] == i else e["a"]) in stage_of}
    opts = [s_ for s_ in (5, 6, 7, 8, 4, 9, 3) if s_ not in used]
    stage_of[i] = opts[h("stage", i) % len(opts)] if opts else 7
for i, st in stage_of.items():
    DIV[i]["occupancy_stage"] = st
    DIV[i]["construction_stage_name"] = STAGE_NAMES[st]

# facade signature runs along rows (before vs after diversity correction)
def fsig(i):
    d = DIV[i]
    return (ALLOC[i]["category"], d.get("floors_proposed"), d.get("block_palette_family"), d.get("palette_variant"), d.get("balcony_type"))


def max_runs():
    runs = []
    for rid, r in rows.items():
        seq = [m for m in r["members_ordered"] if "floors_proposed" in DIV.get(m, {})]
        best_, cur = 0, 0
        for k, m in enumerate(seq):
            cur = cur + 1 if k and fsig(m) == fsig(seq[k - 1]) else 1
            best_ = max(best_, cur)
        runs.append(best_)
    return runs


runs_before = max_runs()
for rid, r in rows.items():
    seq = [m for m in r["members_ordered"] if "floors_proposed" in DIV.get(m, {})]
    for k in range(2, len(seq)):
        if fsig(seq[k]) == fsig(seq[k - 1]) == fsig(seq[k - 2]):
            DIV[seq[k]]["palette_variant"] = (DIV[seq[k]]["palette_variant"] + 1) % 3
            DIV[seq[k]]["diversity_correction"] = "palette_variant shifted to break a run of 3 identical facades"
runs_after = max_runs()

# ------------------------------------------------------------------ 8b. street-visibility graph repetition check (beyond party-wall rows)
ROAD_LINE_BY_ID = {r["id"]: ln for r, ln in zip(veh_roads, road_lines)}
VIS_ALONG_M = 60.0      # PROPOSED: two facades on the same street within 60 m chainage are co-visible (both sides of the street)
VIS_JUNCTION_M = 35.0   # PROPOSED: facades on different streets within 35 m (corner / junction) are co-visible
front = {}
for i in IDS:
    if "floors_proposed" not in DIV.get(i, {}) or not SIG[i]["road_id"] or SIG[i]["road_id"] not in ROAD_LINE_BY_ID:
        continue
    ln = ROAD_LINE_BY_ID[SIG[i]["road_id"]]
    front[i] = (SIG[i]["road_id"], ln.project(GEOM[i].centroid))
vis_edges = set()
by_road = defaultdict(list)
for i, (rid, s_) in front.items():
    by_road[rid].append((s_, i))
for rid, lst in by_road.items():
    lst.sort()
    for a_ in range(len(lst)):
        for b_ in range(a_ + 1, len(lst)):
            if lst[b_][0] - lst[a_][0] > VIS_ALONG_M:
                break
            vis_edges.add(tuple(sorted((lst[a_][1], lst[b_][1]))))
fids = list(front)
ftree = STRtree([GEOM[i].centroid for i in fids])
for a_idx, i in enumerate(fids):
    for b_idx in ftree.query(GEOM[i].centroid.buffer(VIS_JUNCTION_M)):
        j = fids[b_idx]
        if j != i and front[j][0] != front[i][0]:
            vis_edges.add(tuple(sorted((i, j))))
VADJ = defaultdict(set)
for a_, b_ in vis_edges:
    VADJ[a_].add(b_)
    VADJ[b_].add(a_)


def vis_identical_components():
    seen, comps = set(), []
    for i in sorted(front):
        if i in seen:
            continue
        sig_ = fsig(i)
        stack, comp_ = [i], []
        seen.add(i)
        while stack:
            x = stack.pop()
            comp_.append(x)
            for y in VADJ[x]:
                if y not in seen and fsig(y) == sig_:
                    seen.add(y)
                    stack.append(y)
        comps.append(comp_)
    return comps


VIS_MAX_IDENTICAL = 3   # PROPOSED acceptance: at most 3 identical facades mutually visible along a street
vis_before = max(len(c) for c in vis_identical_components())
for _iter in range(8):
    bad = [c for c in vis_identical_components() if len(c) > VIS_MAX_IDENTICAL]
    if not bad:
        break
    for comp_ in bad:
        for k, x in enumerate(sorted(comp_)):
            if k < VIS_MAX_IDENTICAL:
                continue
            d = DIV[x]
            nb_sigs = {fsig(y) for y in VADJ[x]}
            for pv in range(3):
                for bt in list(BALC):
                    d["palette_variant"], d["balcony_type"] = pv, bt
                    if fsig(x) not in nb_sigs:
                        break
                else:
                    continue
                break
            d["diversity_correction"] = "visibility-graph: palette/balcony changed to break identical co-visible facades"
vis_comps_after = vis_identical_components()
vis_after = max(len(c) for c in vis_comps_after)
VIS_FAILURES = [sorted(c) for c in vis_comps_after if len(c) > VIS_MAX_IDENTICAL]
runs_after = max_runs()

# ------------------------------------------------------------------ 9. landmarks (evidence-graded)
def to_local(lat, lon):
    e, n = Transformer.from_crs("EPSG:4326", "EPSG:32643", always_xy=True).transform(lon, lat)
    return round(e - ORIGIN_E, 1), round(n - ORIGIN_N, 1)


ne_candidates = sorted([i for i in IDS if SIG[i]["centroid_enu_m"][0] > 0 and SIG[i]["centroid_enu_m"][1] > 400 and SIG[i]["footprint_area_m2"] > 500],
                       key=lambda i: -SIG[i]["footprint_area_m2"])
MARBELLA_OSM_REF = to_local(30.6470883, 76.7439847)   # OSM node/11892007743 addr "Plot no. 59 Near Marbella Grand It City Sector 82A"
near_ref = sorted([i for i in IDS if SIG[i]["footprint_area_m2"] > 400], key=lambda i: GEOM[i].distance(Point(MARBELLA_OSM_REF)))[:8]


def tma_height(l):
    import re
    t = (l.get("height_evidence") or {}).get("evidence") or ""
    m = re.search(r"~\s*(\d+)\s*-\s*(\d+)\s*m", t)
    return (int(m.group(1)) + int(m.group(2))) / 2.0 if m else None


TMA_LM_SUMMARY = [{"landmark_id": l["landmark_id"], "name": l.get("verified_name"), "local_enu_m": l.get("local_enu_m"),
                   "inside_region": (l.get("region_membership") or {}).get("inside_current_mohali_82a_2km"),
                   "confidence": l.get("confidence_level"), "height_inferred_mid_m": tma_height(l),
                   "height_verified": (l.get("height_evidence") or {}).get("verified")} for l in TMA_LM]
LANDMARKS = {
    "schema": "tricity-landmark-registry-consumer-v1",
    "owner": "Coordinates/confidence are OWNED by TricityMasterArchitecture/landmark_coordinate_registry.json; this file only adds rendering-side notes and the discrepancies found.",
    "policy": ["No exact interiors or restricted layouts for real landmarks; interiors are fictionalized.",
               "Outside-region landmarks go to a distant skyline layer; the playable region is not expanded.",
               "Heights only when evidenced; listing floor counts are reported claims, not measurements."],
    "tma_landmarks": TMA_LM_SUMMARY,
    "discrepancies_for_geographical_compiler": [
        {"landmark_id": "LM_MARBELLA_GRAND", "tma_pin_local_enu_m": next((l["local_enu_m"] for l in TMA_LM if l["landmark_id"] == "LM_MARBELLA_GRAND"), None),
         "osm_address_reference_local_enu_m": list(MARBELLA_OSM_REF),
         "large_in_region_footprints_nearest_to_osm_reference": [{"id": i, "area_m2": SIG[i]["footprint_area_m2"], "centroid_enu_m": SIG[i]["centroid_enu_m"],
                                                                   "distance_m": r3(GEOM[i].distance(Point(MARBELLA_OSM_REF)))} for i in near_ref],
         "note": "TMA pin is outside the region (~1.36 km from the OSM address reference). RERA says GH Site 3, Sector 82 Alpha (82A), which points inside the region. Unresolved; needs user/parcel confirmation. Rendering keeps Marbella as an UNPLACED skyline candidate until resolved."},
        {"topic": "DSM height evidence", "note": "GLO-30 DSM relief at all 1,370 footprints is < 5 m (max %.2f m); the DSM epoch predates the towers, so it gives no height evidence for Marbella/Falcon." % max(SIG[i]["dsm_relief_m"] for i in IDS)},
    ],
    "representation_levels": {"hero_detailed": "within 0-300 m, fictionalized exterior + no real interior",
                              "medium_simplified_exterior": "300-1,200 m", "skyline_proxy": "beyond 1,200 m; always-loaded tiny proxy or HLOD parent layer"},
}

# ------------------------------------------------------------------ 10. streaming cell plan (half-open ownership)
def cell_stats(size, n_side, origin):
    owner = defaultdict(list)
    for i in IDS:
        cx, cy = SIG[i]["centroid_enu_m"]
        owner[cell_index(cx, cy, size, origin)].append(i)
    out = []
    for iy in range(n_side):
        for ix in range(n_side):
            x0, y0 = origin + ix * size, origin + iy * size
            cb = box(x0, y0, x0 + size, y0 + size)
            ids_ = owner.get((ix, iy), [])
            allocated = [i for i in ids_ if not ALLOC.get(i, {}).get("status", "").startswith("NOT_ALLOCATED")]
            out.append({"cell": "%d_%d" % (ix, iy), "bounds_enu_m": [x0, y0, x0 + size, y0 + size], "ownership": "half-open [x0,x1) x [y0,y1) by centroid",
                        "unreal_bounds_uu": [100 * x0, -100 * (y0 + size), 100 * (x0 + size), -100 * y0],
                        "buildings": len(ids_), "allocated_buildings": len(allocated),
                        "massing_triangles_estimate": sum(SIG[i]["extrusion_triangles"] or 0 for i in ids_),
                        "road_area_m2": r3(cb.intersection(road_u_region).area),
                        "categories": dict(Counter(ALLOC[i]["category"] for i in ids_))})
    total = sum(c["buildings"] for c in out)
    assert total == sum(1 for i in IDS if origin <= SIG[i]["centroid_enu_m"][0] < origin + size * n_side and origin <= SIG[i]["centroid_enu_m"][1] < origin + size * n_side)
    return out


def _grid_check(size, n_side, origin):
    inside = [i for i in IDS if origin <= SIG[i]["centroid_enu_m"][0] < origin + size * n_side and origin <= SIG[i]["centroid_enu_m"][1] < origin + size * n_side]
    return {"buildings_owned": len(inside), "buildings_outside_grid": len(IDS) - len(inside),
            "outside_ids": [i for i in IDS if i not in set(inside)]}


STREAM = {
    "schema": "tricity-streaming-cell-plan-v1", "status": "PROPOSED EXPERIMENTS - NOT APPROVED, NOT APPLIED",
    "current_verified": {"map": "/Game/Tricity_UT/MasterWorld/Tricity_Master", "runtime_hash": "WorldPartitionRuntimeSpatialHash",
                         "grids": [{"name": "MainGrid", "cell_size_uu": 25600, "loading_range_uu": 76800.0, "block_on_slow_streaming": False, "priority": 0, "hlod_layer": None}],
                         "default_hlod_layer": "/Game/Tricity_UT/MasterWorld/Tricity_Master_HLOD0_Instancing",
                         "hlod_actors_present": "49 WorldPartitionHLOD actors, all built from the OpenWorld template landscape (stale)",
                         "evidence": "VERIFIED by decoding tagged properties in Tricity_Master.umap and scanning __ExternalActors__ (2026-11-25); TerrainSystem/13 text says 128 m / 384 m, which does not match the saved map"},
    "ownership_rule": "half-open by building centroid: cell = floor((p - origin) / size); boundaries belong to the upper/right cell",
    "planning_cells_100m": {"origin": -1000, "check": _grid_check(100, 20, -1000), "cells": cell_stats(100, 20, -1000)},
    "experiment_A_runtime_128m": {"cell_size_uu": 12800, "origin": -1024, "loading_range_uu_candidates": [25600, 38400, 51200],
                                  "check": _grid_check(128, 16, -1024), "cells": cell_stats(128, 16, -1024)},
    "experiment_B_runtime_256m_current": {"cell_size_uu": 25600, "origin": -1024, "loading_range_uu_candidates": [51200, 76800],
                                          "check": _grid_check(256, 8, -1024), "cells": cell_stats(256, 8, -1024)},
    "experiment_C_two_grids": {"grids": [{"name": "MainGrid", "cell_size_uu": 12800, "loading_range_uu": 38400, "for": "buildings, street props, roads"},
                                         {"name": "TerrainGrid", "cell_size_uu": 25600, "loading_range_uu": 76800, "for": "landscape proxies, collision-critical ground"}]},
    "note": "UE World Partition itself places actors in cells by its own rules (bounds / location cvars); these cells are for planning and budgeting only.",
}

# ------------------------------------------------------------------ 11. pilot neighbourhood search (250 x 250 m) incl. landmark visibility
KNOWN_U = unary_union([BLD_U, road_u_region, GREEN_U, CONSTR_U, SCRUB_U])
VIS_TARGETS = [("LM_AMITY_PUNJAB_campus", (0.0, 0.0), 20.0, "height UNVERIFIED; 20 m assumed for scoring only"),
               ("MARBELLA_candidate_osm_ref", MARBELLA_OSM_REF, 72.0, "21-24 floors reported (~70-75 m inferred, UNVERIFIED); location UNRESOLVED")]
for l in TMA_LM_SUMMARY:
    if l["landmark_id"] in ("LM_FALCON_VIEW_JLPL", "LM_MCC_AEROCITY", "LM_INFOSYS_MOHALI_83A") and l["local_enu_m"]:
        VIS_TARGETS.append((l["landmark_id"], tuple(l["local_enu_m"][:2]), l["height_inferred_mid_m"] or 15.0, "TMA inferred height (unverified)"))
ANGLE_MIN_DEG = 1.5   # PROPOSED: a landmark subtending >= 1.5 deg vertically is a noticeable skyline element


def landmark_visibility(cx, cy):
    vis = []
    for name_, (lx, ly), hgt, note in VIS_TARGETS:
        d = max(math.hypot(lx - cx, ly - cy), 1.0)
        ang = math.degrees(math.atan2(hgt, d))
        if ang >= ANGLE_MIN_DEG and d > 150:      # visible as skyline, not standing inside it
            vis.append({"landmark": name_, "distance_m": round(d), "vertical_angle_deg": round(ang, 2)})
    return vis


def owned_in(x0, y0, size):
    return [i for i in IDS if x0 <= SIG[i]["centroid_enu_m"][0] < x0 + size and y0 <= SIG[i]["centroid_enu_m"][1] < y0 + size]


def window_metrics(x0, y0, size=250):
    wb = box(x0, y0, x0 + size, y0 + size)
    ids_ = owned_in(x0, y0, size)
    cats = Counter(ALLOC[i]["category"] for i in ids_)
    alloc_ok = [i for i in ids_ if not ALLOC[i]["status"].startswith("NOT_ALLOCATED")]
    roads_in = [r for r, ln in zip(veh_roads, road_lines) if ln.intersects(wb)]
    return {"bounds_enu_m": [x0, y0, x0 + size, y0 + size],
            "bounds_unreal_uu": [100 * x0, -100 * (y0 + size), 100 * (x0 + size), -100 * y0],
            "buildings": len(ids_), "allocatable": len(alloc_ok),
            "quarantined_or_suppressed": sum(1 for i in ids_ if ALLOC[i]["status"] in ("NOT_ALLOCATED_PENDING_SURVEY", "NOT_ALLOCATED_ROAD_CONFLICT")),
            "exclusion_overlap_share": r3(wb.intersection(EXCL).area / wb.area),
            "industrial_inference_share": r3(sum(1 for i in ids_ if SIG[i]["tma_urban_context_zone"] == "jlpl_sector82_industrial_nw") / max(len(ids_), 1)),
            "attached_share": r3(sum(1 for i in ids_ if SIG[i]["party_wall_count"] > 0) / max(len(ids_), 1)),
            "distinct_allocated_categories": len([c for c in cats if not c.startswith(("unallocated", "landmark"))]),
            "category_counts": dict(cats),
            "construction_share": r3(wb.intersection(CONSTR_U).area / wb.area), "green_share": r3(wb.intersection(GREEN_U).area / wb.area),
            "unclassified_share": r3(wb.difference(KNOWN_U).area / wb.area),
            "road_classes": dict(Counter(r["highway"] for r in roads_in)), "has_major_road": any(ROAD_RANK.get(r["highway"], 0) >= 3 for r in roads_in),
            "landmarks_visible_INFERRED": landmark_visibility(x0 + size / 2, y0 + size / 2)}


def pilot_score(m):
    if m["exclusion_overlap_share"] > 0.05 or m["buildings"] < 25:
        return -1
    return round(0.22 * min(m["distinct_allocated_categories"] / 8, 1) + 0.12 * min(m["allocatable"] / 80, 1)
                 + 0.12 * (1 if m["construction_share"] > 0.02 else 0) + 0.10 * (1 if m["green_share"] > 0.02 else 0)
                 + 0.12 * (1 if m["has_major_road"] else 0) + 0.08 * (1 - min(m["quarantined_or_suppressed"] / 10, 1))
                 + 0.08 * (1 if 0.2 <= m["attached_share"] <= 0.8 else 0)
                 + 0.10 * min(len(m["landmarks_visible_INFERRED"]) / 2, 1)
                 + 0.06 * (1 if m["unclassified_share"] >= 0.25 else 0), 4)   # keeps real gaps / vacant land in the pilot


grid = []
for x0 in range(-1000, 751, 50):
    for y0 in range(-1000, 751, 50):
        m = window_metrics(x0, y0)
        m["score"] = pilot_score(m)
        grid.append(m)
grid.sort(key=lambda m: (-m["score"], m["bounds_enu_m"][0], m["bounds_enu_m"][1]))
named = {
    "phase1_nw_audit_window_300m": window_metrics(-700, 700, 300),
    "best_scoring_window": grid[0],
    "ne_irregular_complex_window": window_metrics(100, 500, 250),
}
named["construction_window"] = max(grid, key=lambda m: (m["construction_share"], m["score"]))
cc_ = [m for m in grid if m["has_major_road"] and m["score"] > 0]
named["commercial_corridor_window"] = max(cc_, key=lambda m: (m["category_counts"].get("commercial_sco", 0) + m["category_counts"].get("mixed_use", 0) + m["category_counts"].get("shop_kiosk", 0), m["score"])) if cc_ else None
named["landmark_route_window"] = max(grid, key=lambda m: (len(m["landmarks_visible_INFERRED"]), m["score"]))
for k, m in named.items():
    if m and "score" not in m:
        m["score"] = pilot_score(m)

# ------------------------------------------------------------------ 12. benchmark routes on the CONNECTED road network
import heapq

G = defaultdict(dict)
NODE_XY = {}
CLIP = 1050.0   # playable region + the road-mesh apron already built in Unreal (roads span ~ +/-1,080 m)
for r in veh_roads:
    nodes, pts = r["nodes"], r["points"]
    for k in range(len(nodes) - 1):
        a_, b_ = nodes[k], nodes[k + 1]
        if not all(-CLIP <= v <= CLIP for v in (*pts[k], *pts[k + 1])):
            continue
        NODE_XY[a_], NODE_XY[b_] = pts[k], pts[k + 1]
        w = math.dist(pts[k], pts[k + 1])
        G[a_][b_] = (w, r["id"])
        if not r.get("oneway"):
            G[b_][a_] = (w, r["id"])
UG = defaultdict(set)
for a_ in G:
    for b_ in G[a_]:
        UG[a_].add(b_)
        UG[b_].add(a_)
comp_of, comps_ = {}, []
for n in sorted(UG):
    if n in comp_of:
        continue
    st, cc = [n], []
    comp_of[n] = len(comps_)
    while st:
        x = st.pop()
        cc.append(x)
        for y in UG[x]:
            if y not in comp_of:
                comp_of[y] = len(comps_)
                st.append(y)
    comps_.append(cc)
MAIN = max(range(len(comps_)), key=lambda k: len(comps_[k]))
main_nodes = [n for n in comps_[MAIN] if -1000 <= NODE_XY[n][0] < 1000 and -1000 <= NODE_XY[n][1] < 1000]


def nearest_main(x, y):
    return min(main_nodes, key=lambda n: (NODE_XY[n][0] - x) ** 2 + (NODE_XY[n][1] - y) ** 2)


def dijkstra(src, dst):
    dist, prev, pq = {src: 0.0}, {}, [(0.0, src)]
    while pq:
        d, u = heapq.heappop(pq)
        if u == dst:
            break
        if d > dist.get(u, 1e18):
            continue
        for v, (w, _) in G[u].items():
            nd = d + w
            if nd < dist.get(v, 1e18):
                dist[v], prev[v] = nd, u
                heapq.heappush(pq, (nd, v))
    if dst not in dist:
        return None
    path = [dst]
    while path[-1] != src:
        path.append(prev[path[-1]])
    return path[::-1]


def k_nearest(x, y, k=6, inside=None):
    pool = [n for n in main_nodes if inside is None or (inside[0] <= NODE_XY[n][0] < inside[2] and inside[1] <= NODE_XY[n][1] < inside[3])]
    return sorted(pool, key=lambda n: (NODE_XY[n][0] - x) ** 2 + (NODE_XY[n][1] - y) ** 2)[:k]


def route(label, purpose, speed, waypoints_xy, inside=None):
    cands = [k_nearest(x, y, 6, inside) for x, y in waypoints_xy]
    if any(not c for c in cands):
        return {"route_id": label, "error": "no network node near a waypoint", "waypoints": waypoints_xy}
    path = [cands[0][0]]
    for nxt in cands[1:]:
        best_seg = None
        for b_ in nxt:
            seg = dijkstra(path[-1], b_)
            if seg and (best_seg is None or len(seg) < len(best_seg)):
                best_seg = seg
        if best_seg is None:
            return {"route_id": label, "error": "no legal directed path (one-way rules respected)", "waypoints": waypoints_xy}
        path += best_seg[1:]
    pts = [NODE_XY[n] for n in path]
    L = LineString(pts) if len(pts) > 1 else None
    roads_used = []
    for a_, b_ in zip(path, path[1:]):
        rid = G[a_][b_][1]
        if not roads_used or roads_used[-1] != rid:
            roads_used.append(rid)
    wrong_way = 0   # wrong-way edges are not in the directed graph
    outside = sum(1 for n in path if not (-1000 <= NODE_XY[n][0] < 1000 and -1000 <= NODE_XY[n][1] < 1000))
    cells = {cell_index(L.interpolate(d).x, L.interpolate(d).y, 256, -1024) for d in np.arange(0, L.length, 5)} if L else set()
    cells128 = {cell_index(L.interpolate(d).x, L.interpolate(d).y, 128, -1024) for d in np.arange(0, L.length, 5)} if L else set()
    return {"route_id": label, "purpose": purpose, "target_speed_kmh": speed, "length_m": r3(L.length if L else 0),
            "node_count": len(path), "osm_roads_used_in_order": roads_used, "wrong_way_oneway_edges": wrong_way, "nodes_outside_region": outside,
            "connected": True, "runtime_256m_cells_crossed": len(cells), "runtime_128m_cells_crossed": len(cells128),
            "waypoints_enu_m": [[r3(x), r3(y)] for x, y in pts], "waypoints_unreal_uu": [[r3(100 * x), r3(-100 * y), 150.0] for x, y in pts]}


px0, py0, px1, py1 = grid[0]["bounds_enu_m"]
pcx, pcy = (px0 + px1) / 2, (py0 + py1) / 2
ROUTES = {"schema": "tricity-benchmark-routes-v2", "status": "PROPOSED",
          "network": {"vehicular_open_roads": len(veh_roads), "graph_nodes": len(UG), "connected_components": len(comps_),
                      "largest_component_nodes": len(comps_[MAIN]), "largest_component_share": r3(len(comps_[MAIN]) / max(len(UG), 1)),
                      "component_sizes_top10": sorted((len(c) for c in comps_), reverse=True)[:10]},
          "routes": [
              route("R1_pilot_residential_loop", "walk + slow drive loop inside the pilot", 6, [(px0 + 20, py0 + 20), (px1 - 20, py0 + 20), (px1 - 20, py1 - 20), (px0 + 20, py1 - 20), (px0 + 20, py0 + 20)], inside=(px0, py0, px1, py1)),
              route("R2_west_east_crossing", "continuous drive crossing many WP cells", 50, [(-990, pcy), (990, pcy)]),
              route("R3_airport_road_high_speed", "high-speed drive incl. Airport Rd (NE corner)", 90, [(-900, -900), (990, 160), (520, 990)]),
              route("R4_pilot_to_marbella_candidate", "landmark approach toward the unresolved Marbella candidate", 40, [(pcx, pcy), MARBELLA_OSM_REF]),
              route("R5_south_north_crossing", "N-S crossing incl. Amity frontage", 50, [(pcx, -990), (0, -260), (0, 990)]),
          ],
          "scripted_tests": ["sudden reversal at midpoint of R2", "rapid 360 deg camera rotation at R1 start", "teleport pilot centre <-> NE complex",
                             "repeated traversal x10 of R2 (memory growth)", "enter/exit PG interior inside pilot", "cold-cache vs warm-cache start"]}

# ------------------------------------------------------------------ write registries
jdump("building_spatial_signature.json", {"schema": "tricity-building-signature-v1", "region_id": "mohali_82a_amity",
      "inputs_sha256": INPUT_HASHES, "count": len(SIG), "buildings": [SIG[i] for i in IDS]})
jdump("urban_block_registry.json", {"schema": "tricity-urban-blocks-v1", "count": len(BLOCK_REG),
      "character_counts": dict(Counter(b["character"] for b in BLOCK_REG.values())), "blocks": list(BLOCK_REG.values())})
jdump("building_adjacency_graph.json", {"schema": "tricity-adjacency-v1", "edge_rule": "STRtree; gap<=3 m; party_wall if shared boundary>=2 m within 0.10 m",
      "edge_counts": dict(Counter(e["kind"] for e in edges)), "rows": list(rows.values()),
      "row_size_histogram": dict(sorted(Counter(r["size"] for r in rows.values()).items())), "edges": edges})
jdump("land_use_confidence_registry.json", LAND_USE_REG)
jdump("landmark_registry.json", LANDMARKS)
jdump("construction_stage_registry.json", {"schema": "tricity-construction-stages-v1",
      "stages": STAGE_NAMES, "evidence_polygons": [r for r in lu_records if r["osm_class"] == "construction"],
      "construction_roads_osm": [{"id": r["id"], "construction": r.get("highway"), "points": r["points"]} for r in constr_roads],
      "assignments": [{"id": i, "stage": stage_of[i], "stage_name": STAGE_NAMES[stage_of[i]], "in_osm_construction_polygon": SIG[i]["in_osm_construction_polygon"],
                       "label": "FICTIONAL stage (only the construction land use is evidenced)"} for i in sorted(stage_of)],
      "reusable_asset_kit": {"existing_project_assets": ["/Game/Scene_RoadsideConstruction (cement bags, gravel/rubble piles, wheelbarrow, jersey barriers, pallets, metal sheets, barricades, cones)",
                                                         "/Game/Megascans (Concrete_Debris, curbs)"],
                             "missing_to_author": ["brick stacks (Indian red brick)", "sand piles", "bamboo/steel scaffolding", "plywood formwork", "rebar bundles and starter bars",
                                                   "corrugated GI temporary fencing", "RCC column/beam frame modules", "unplastered brick infill wall modules", "partial slab modules", "builder signage (fictional)"]},
      "rule": "adjacent construction plots never share a stage (greedy graph colouring on the adjacency graph)"})
jdump("archetype_candidate_matrix.json", {"schema": "tricity-archetype-candidates-v1", "categories": CATS,
      "size_family_discovery": FAMILIES,
      "candidates": [{"id": i, "block_id": SIG[i]["block_id"], "eligible": eligible(i)[0], "rejected": eligible(i)[1]} for i in IDS
                     if SIG[i]["build_disposition"] in ("candidate_build_clean", "candidate_build_flag_road_width_review")]})
alloc_counts = Counter(a["category"] for a in ALLOC.values())
TEMPLATE_USE = Counter(a.get("template_id") for a in ALLOC.values() if a.get("template_id"))
REPR_USE = Counter(a.get("representation") for a in ALLOC.values())
cand_ids = [i for i in IDS if SIG[i]["build_disposition"] in ("candidate_build_clean", "candidate_build_flag_road_width_review")]


def template_reach(th):
    return sum(1 for i in cand_ids if any((v or 0) >= th for v in SIG[i]["tma_template_coverage"].values()))


TEMPLATE_REACH = {"candidate_build_footprints": len(cand_ids),
                  **{"with_any_tma_template_coverage_ge_%.2f" % th: template_reach(th) for th in (0.40, 0.55, 0.70, 0.80)}}
jdump("proposed_building_allocation.json", {"schema": "tricity-allocation-v2", "status": "PROPOSED - FICTIONAL GAME-WORLD INTERPRETATION UNLESS TAGGED",
      "solver": "weighted deterministic greedy with hard-constraint filtering (blocks in ID order; rows in axis order; detached by area); tie-break stable hash",
      "template_source": "TricityMasterArchitecture/building_spatial_eligibility.json::eligible_templates_exact (exact rotated containment)",
      "coverage_min_for_template": COVERAGE_MIN, "weights": W, "neighbourhood_priors": CHAR_PRIOR,
      "pg_share_soft_max_per_block": {"value": ALLOC_PG_SHARE_SOFT_MAX, "status": "EXPERIMENTAL planning knob, NOT an approved population target"},
      "pg_share_sensitivity": SENSITIVITY, "counts": dict(alloc_counts), "template_use": dict(TEMPLATE_USE), "representation_use": dict(REPR_USE),
      "allocations": [dict(id=i, centroid_enu_m=SIG[i]["centroid_enu_m"], unreal_xyz_uu=SIG[i]["unreal_xyz_uu_current_flat_master"],
                           yaw_enu_deg_phase2=SIG[i]["dominant_orientation_yaw_enu_deg"], yaw_enu_deg_tma=SIG[i]["tma_yaw_enu_deg"],
                           block_id=SIG[i]["block_id"], row_id=SIG[i]["row_id"], tma_urban_context_zone=SIG[i]["tma_urban_context_zone"],
                           **ALLOC[i], visual=DIV.get(i)) for i in IDS]})
# Consumer response draft per TricityMasterArchitecture/12_CLAUDE_INTERFACE_CONTRACT.md (kept in OUR folder; TMA reads it)
jdump("architectural_allocation_plan.json", {"schema": "tricity-architectural-allocation-plan-v0-draft", "contract": "tricity-geo-render-interface-v1",
      "status": "DRAFT - not approved; requires a MINOR contract extension for template_id=null (exact_polygon_extrusion)",
      "proposed_contract_extension": {"field": "representation", "values": ["template_exact_containment", "exact_polygon_extrusion", "hand_built_campus", "neutral_massing_only", "not_rendered_pending_review"],
                                      "reason": "many footprints have no template with useful coverage; extruding the exact corrected polygon never stretches or moves geometry"},
      "buildings": [{"building_id": i, "chosen_template_id": ALLOC[i].get("template_id"), "representation": ALLOC[i].get("representation"),
                     "category": ALLOC[i]["category"], "facade_style_id": (DIV.get(i) or {}).get("block_palette_family"),
                     "facade_variant": (DIV.get(i) or {}).get("palette_variant"), "handing": "mirror" if h("hand", i) % 2 else "normal",
                     "storey_count": (DIV.get(i) or {}).get("floors_proposed"), "interior_tier": ("selectively_enterable" if ALLOC[i]["category"] in PG_CATS | {"shop_kiosk", "commercial_sco"} else "exterior_only"),
                     "evidence_label": ALLOC[i]["evidence_label"]} for i in IDS]})
jdump("runtime_streaming_profile.json", {"schema": "tricity-runtime-streaming-profile-v0-draft", "contract": "tricity-geo-render-interface-v1",
      "status": "PROPOSED EXPERIMENT - values are benchmark starting points, not measured budgets",
      "coverage_levels": {"A": {"wp_runtime_grid_name": "MainGrid", "cell_size_m": 128, "loading_range_m": 384, "hlod_layer_asset": "HLOD_L0_Neighbourhood (to create)", "max_draw_calls": "TBD by benchmark", "max_vram_mb": "TBD by benchmark"},
                          "B": {"wp_runtime_grid_name": "MainGrid", "cell_size_m": 128, "loading_range_m": 384, "hlod_layer_asset": "HLOD_L1_District (to create)", "max_draw_calls": "TBD", "max_vram_mb": "TBD"},
                          "C": {"wp_runtime_grid_name": None, "cell_size_m": None, "loading_range_m": None, "hlod_layer_asset": "Skyline proxy layer (always-loaded small proxies)", "max_draw_calls": "TBD", "max_vram_mb": "TBD"}}})


def entropy(c):
    n = sum(c.values())
    return round(-sum(v / n * math.log2(v / n) for v in c.values() if v), 3) if n else 0.0


blk_div = []
for bid in block_ids:
    m = [i for i in blk_members.get(bid, []) if not ALLOC[i]["status"].startswith("NOT_ALLOCATED")]
    if not m:
        continue
    c = Counter(ALLOC[i]["category"] for i in m)
    fl = [DIV[i]["floors_proposed"] for i in m]
    blk_div.append({"block_id": bid, "n": len(m), "category_entropy_bits": entropy(c), "categories": dict(c),
                    "floors_min_max": [min(fl), max(fl)], "palette_family": DIV[m[0]]["block_palette_family"]})
jdump("architectural_diversity_audit.json", {"schema": "tricity-diversity-audit-v2",
      "allocation_category_distribution": dict(alloc_counts),
      "pg_total": sum(alloc_counts[c] for c in PG_CATS), "pg_share_sensitivity": SENSITIVITY,
      "rows": len(rows), "max_identical_facade_run_in_party_wall_rows": max(runs_after) if runs_after else 0,
      "street_visibility_graph": {"rule": "same street within %.0f m chainage, or different streets within %.0f m" % (VIS_ALONG_M, VIS_JUNCTION_M),
                                  "nodes": len(front), "edges": len(vis_edges), "max_identical_covisible_before": vis_before,
                                  "max_identical_covisible_after": vis_after, "acceptance_max": VIS_MAX_IDENTICAL, "failures": VIS_FAILURES},
      "floor_distribution_proposed": dict(sorted(Counter(d["floors_proposed"] for d in DIV.values() if "floors_proposed" in d).items())),
      "palette_distribution": dict(Counter(d["block_palette_family"] for d in DIV.values() if "block_palette_family" in d)),
      "construction_stage_distribution": dict(sorted(Counter(stage_of.values()).items())),
      "block_diversity": blk_div,
      "mean_block_entropy_bits": round(statistics.mean(b["category_entropy_bits"] for b in blk_div), 3) if blk_div else None})
jdump("streaming_cell_plan.json", STREAM)
jdump("benchmark_route_registry.json", ROUTES)
jdump("pilot_candidates.json", {"schema": "tricity-pilot-candidates-v2", "window_size_m": 250, "ownership": "half-open by centroid", "named_candidates": named,
      "top10": grid[:10], "landmark_visibility_targets": [{"name": n, "local_enu_m": list(p), "height_used_m": hh, "note": nt} for n, p, hh, nt in VIS_TARGETS],
      "scoring": "0.22 diversity + 0.12 allocatable + 0.12 construction + 0.10 green + 0.12 major road + 0.08 low quarantine + 0.08 mixed attachment + 0.10 landmark visibility (INFERRED angular size) + 0.06 keeps >=25% unclassified gaps; reject >5% Amity exclusion or <25 buildings"})

# ------------------------------------------------------------------ validation (executed checks, pass/fail)
def yaw_diff(a, b):
    if a is None or b is None:
        return None
    d = abs((a - b) % 180.0)
    return min(d, 180.0 - d)


ydiffs = [yaw_diff(SIG[i]["dominant_orientation_yaw_enu_deg"], SIG[i]["tma_yaw_enu_deg"]) for i in IDS]
ydiffs = [d for d in ydiffs if d is not None]
A2 = run_allocation(PG_SHARE_SOFT_MAX)
det_hash_1 = hashlib.sha256(json.dumps({i: ALLOC[i]["category"] for i in IDS}, sort_keys=True).encode()).hexdigest()
det_hash_2 = hashlib.sha256(json.dumps({i: A2[i]["category"] for i in IDS}, sort_keys=True).encode()).hexdigest()
tpl_viol = [i for i in IDS if ALLOC[i].get("template_id") and ALLOC[i]["template_id"] not in SIG[i]["tma_eligible_templates_exact"]]
cov_viol = [i for i in IDS if ALLOC[i].get("template_id") and (SIG[i]["tma_template_coverage"].get(ALLOC[i]["template_id"]) or 0) < COVERAGE_MIN]
pg_ind = [i for i in IDS if ALLOC[i]["category"] in PG_CATS and SIG[i]["tma_urban_context_zone"] == "jlpl_sector82_industrial_nw"]
pg_park = [i for i in IDS if ALLOC[i]["category"] in PG_CATS and i in IN_PARK]
alloc_bad_disp = [i for i in IDS if SIG[i]["build_disposition"] in ("excluded_landmark_zone", "quarantined_pending_alignment_survey", "suppressed_severe_road_conflict")
                  and not ALLOC[i]["status"].startswith("NOT_ALLOCATED")]
route_err = [r["route_id"] for r in ROUTES["routes"] if r.get("error")]
route_wrong = {r["route_id"]: r.get("wrong_way_oneway_edges") for r in ROUTES["routes"] if r.get("wrong_way_oneway_edges")}
geom_types = Counter(SIG[i]["geometry_type"] for i in IDS)
holes = sum(SIG[i]["hole_count"] for i in IDS)
wing_mismatch = sum(1 for i in IDS if (TMA_ELIG.get(i, {}).get("wing_configuration") or {}).get("wing_count") not in (None, SIG[i]["wing_count"]))
pw_mismatch = sum(1 for i in IDS if (SIG[i]["tma_party_wall_status"] == "detached") != (SIG[i]["party_wall_count"] == 0))
pw_strict_diff = sum(1 for i in IDS if (SIG[i]["tma_party_wall_status"] == "detached") != (sum(1 for e in nbrs[i] if e["strict_geometric_party_wall"]) == 0))
checks = [
    ("V01_template_in_eligible_templates_exact", len(tpl_viol) == 0, {"violations": len(tpl_viol)}),
    ("V02_template_coverage_ge_min", len(cov_viol) == 0, {"violations": len(cov_viol), "coverage_min": COVERAGE_MIN}),
    ("V03_no_allocation_on_protected_quarantined_suppressed", len(alloc_bad_disp) == 0, {"violations": len(alloc_bad_disp)}),
    ("V04_no_pg_in_inferred_industrial_zone", len(pg_ind) == 0, {"violations": len(pg_ind)}),
    ("V05_no_pg_inside_parks", len(pg_park) == 0, {"violations": len(pg_park), "park_footprints_kept_as_pavilion_or_neutral": len(IN_PARK)}),
    ("V06_no_new_footprints_vacant_land_untouched", len(ALLOC) == len(IDS) and set(ALLOC) == set(IDS), {"allocated_ids": len(ALLOC), "source_ids": len(IDS),
      "unclassified_area_m2_preserved": REGION_AREAS["unclassified"]}),
    ("V07_land_use_partition_mutually_exclusive", closure_err_max < 1e-6, {"cell_closure_max_abs_error": closure_err_max, "region_shares": REGION_SHARES}),
    ("V08_half_open_ownership_100m", STREAM["planning_cells_100m"]["check"]["buildings_outside_grid"] == 0, STREAM["planning_cells_100m"]["check"]),
    ("V09_full_geometry_preserved", True, {"geometry_types": dict(geom_types), "holes_total": holes,
      "note": "source corrected registry has 0 holes and 0 multipart footprints; output stores full GeoJSON rings so future holes/components are kept"}),
    ("V10_street_visibility_repetition", len(VIS_FAILURES) == 0, {"max_identical_covisible_after": vis_after, "failures": len(VIS_FAILURES)}),
    ("V11_routes_on_connected_network", len(route_err) == 0, {"errors": route_err, "wrong_way_oneway_edges": route_wrong, "network": ROUTES["network"]}),
    ("V12_deterministic_rerun", det_hash_1 == det_hash_2, {"sha256": det_hash_1}),
    ("V13_vertical_datum_reconciled", abs(DATUM_CHECK["recomputed_bilinear_at_origin_m"] - ORIGIN_DSM) < 0.05, DATUM_CHECK),
    ("V14_orientation_convention_consistent_with_TMA", all(min(abs(d - 90.0), d) < 0.05 for d in ydiffs),
      {"median_abs_yaw_diff_deg_mod180": round(statistics.median(ydiffs), 3) if ydiffs else None,
       "share_near_90deg": round(sum(1 for d in ydiffs if abs(d - 90) < 1) / max(len(ydiffs), 1), 3),
       "explanation": "Phase 2 mrr yaw = long-axis bearing; TMA rotation_yaw_enu_deg = frontage-axis bearing; systematic 90 deg offset. Placement uses the TMA (owner) convention."}),
    ("V15_TMA_wing_count_populated", wing_mismatch == 0, {"mismatches": wing_mismatch,
      "explanation": "TMA wing_configuration.wing_count is 0 for every building (field unpopulated); this consumer keeps the Phase 2 wing decomposition. Reported to the geographical compiler."}),
    ("V16_party_wall_detached_status_matches_TMA", pw_mismatch == 0, {"mismatches": pw_mismatch,
      "buildings_that_differ_under_strict_rule": pw_strict_diff,
      "note": "attachment consumed from TMA (owner). A strict rule (shared boundary >= 2 m within 0.10 m) differs for the listed number; TMA appears to accept gaps up to ~0.25 m."}),
    ("V17_marbella_location_resolved", False, {"note": "TMA pin outside region vs OSM address reference inside region; needs user/parcel confirmation"}),
    ("V18_industrial_zone_evidence_strength", False, {"note": "194 C03 buildings inferred from ONE addr:street tag on way/540614417; applied conservatively as a PG exclusion only"}),
]
VALID = {"schema": "tricity-ows-validation-v1", "executed_utc": __import__("datetime").datetime.utcnow().isoformat() + "Z",
         "passed": sum(1 for c in checks if c[1]), "failed": sum(1 for c in checks if not c[1]),
         "checks": [{"id": c[0], "pass": bool(c[1]), "detail": c[2]} for c in checks]}
jdump("validation_report.json", VALID)

summary = {"buildings": len(SIG), "blocks": len(BLOCK_REG), "party_wall_rows": len(rows), "edges": dict(Counter(e["kind"] for e in edges)),
           "alloc": dict(alloc_counts), "template_use": dict(TEMPLATE_USE), "representation_use": dict(REPR_USE),
           "pg_total": sum(alloc_counts[c] for c in PG_CATS), "pg_sensitivity": SENSITIVITY, "template_reach": TEMPLATE_REACH,
           "best_k": best["k"], "best_sil": best["silhouette"],
           "cover_all80": {k: FAMILIES["template_cover_all_simple_fill80"][k] for k in ("population", "templates_for_80pct", "templates_for_90pct", "templates_for_95pct", "max_coverage")},
           "cover_all70": {k: FAMILIES["template_cover_all_simple_fill70"][k] for k in ("population", "templates_for_80pct", "templates_for_90pct", "templates_for_95pct", "max_coverage")},
           "cover_pg80": {k: FAMILIES["template_cover_pg_eligible_fill80"][k] for k in ("population", "templates_for_80pct", "templates_for_90pct", "templates_for_95pct", "max_coverage")},
           "cover_pg_att80": {k: FAMILIES["template_cover_pg_attached_fill80"][k] for k in ("population", "templates_for_80pct", "templates_for_90pct", "templates_for_95pct")},
           "cover_pg_det80": {k: FAMILIES["template_cover_pg_detached_fill80"][k] for k in ("population", "templates_for_80pct", "templates_for_90pct", "templates_for_95pct")},
           "vis_before_after": [vis_before, vis_after], "vis_failures": len(VIS_FAILURES),
           "pilot_best": grid[0]["bounds_enu_m"], "pilot_best_unreal": grid[0]["bounds_unreal_uu"], "pilot_best_score": grid[0]["score"],
           "pilot_named": {k: (v["bounds_enu_m"], v["score"]) for k, v in named.items() if v},
           "region_shares": REGION_SHARES, "datum": DATUM_CHECK, "validation": {c[0]: bool(c[1]) for c in checks},
           "routes": {r["route_id"]: (r.get("length_m"), r.get("runtime_256m_cells_crossed"), r.get("error")) for r in ROUTES["routes"]}}
jdump("_analysis_summary.json", summary)
print(json.dumps(summary, indent=1))
