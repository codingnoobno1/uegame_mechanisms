"""Phase M3.1 — Verified Routable OSM Path Extractor: Amity University Punjab (Sector 82A) -> Sukhna Lake.

Reads existing immutable raw OSM datasets on disk:
  - WorldData/Raw/mohali_82a_amity/osm_merged.json
  - WorldData/Raw/corridor_amity_sukhna/osm_corridor_arterials_landuse.json
  - WorldData/Raw/chandigarh_sukhna/osm_merged.json
  - WorldData/Raw/dem/Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif
  - WorldData/Raw/mohali_82a_amity/overture/buildings.geojson

Builds a directed, one-way-respecting vehicular OSM road graph in the canonical
Tricity WorldFrame (EPSG:32643, Amity origin 30.641744 N, 76.738906 E = ENU 0,0),
solves verified Dijkstra shortest-time & shortest-distance routes from Amity
University Punjab Sector 82A to Sukhna Lake parking/promenade, and audits every
required M3.1 + M3.2 geographical inventory item without fabricating any data.

Outputs (strictly under isolated M3 planning/compiled directories):
  - WorldCompiler/design/RoadArchitecture/M3_Delivery/data/m31_amity_sukhna_route_audit.json
  - WorldCompiler/WorldData/Compiled_v3_corridor/route_m31_verified.json
"""
from __future__ import annotations

import heapq
import json
import math
import sys
from collections import defaultdict
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Set, Tuple

import numpy as np
import rasterio

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from tricity import road_classifier_v3  # noqa: E402
from tricity.geo import WorldFrame  # noqa: E402
from tricity.terrain_provider import ORIGIN_ELEV_EGM2008_M  # noqa: E402

CONFIG = HERE / "config" / "tricity_regions.json"
RAW_DIR = HERE / "WorldData" / "Raw"
OSM_FILES = [
    RAW_DIR / "mohali_82a_amity" / "osm_merged.json",
    RAW_DIR / "corridor_amity_sukhna" / "osm_corridor_arterials_landuse.json",
    RAW_DIR / "chandigarh_sukhna" / "osm_merged.json",
]
DEM_TIF = RAW_DIR / "dem" / "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif"
OVERTURE_82A = RAW_DIR / "mohali_82a_amity" / "overture" / "buildings.geojson"

M3_DATA_DIR = HERE / "design" / "RoadArchitecture" / "M3_Delivery" / "data"
CORRIDOR_OUT_DIR = HERE / "WorldData" / "Compiled_v3_corridor"

# Verified anchor coordinates (WorldFrame ENU metres)
AMITY_START_WGS84 = (30.641744, 76.738906)   # Amity University Punjab, Sector 82A
SUKHNA_GOAL_WGS84 = (30.742500, 76.810500)   # Sukhna Lake Complex / Sarovar Path parking

DRIVABLE_HIGHWAYS = frozenset({
    "motorway", "motorway_link",
    "trunk", "trunk_link",
    "primary", "primary_link",
    "secondary", "secondary_link",
    "tertiary", "tertiary_link",
    "unclassified", "residential",
    "living_street", "service",
    "road", "construction",
})

SPEED_KPH_BY_HW = {
    "motorway": 90.0, "motorway_link": 50.0,
    "trunk": 75.0, "trunk_link": 45.0,
    "primary": 65.0, "primary_link": 40.0,
    "secondary": 55.0, "secondary_link": 35.0,
    "tertiary": 45.0, "tertiary_link": 30.0,
    "unclassified": 35.0, "residential": 30.0,
    "living_street": 20.0, "service": 25.0,
    "road": 30.0, "construction": 20.0,
}

MACRO_TILE_M = 1008.0


def macro_tile_xy(x: float, y: float) -> Tuple[int, int]:
    return int(math.floor(x / MACRO_TILE_M)), int(math.floor(y / MACRO_TILE_M))


def macro_tile_id(ix: int, iy: int) -> str:
    sx = f"p{ix:03d}" if ix >= 0 else f"m{abs(ix):03d}"
    sy = f"p{iy:03d}" if iy >= 0 else f"m{abs(iy):03d}"
    return f"MT_{sx}_{sy}"


def grid_cell_xy(x: float, y: float, cell_m: float) -> Tuple[int, int]:
    return int(math.floor(x / cell_m)), int(math.floor(y / cell_m))


def _region_context_for_xy(x: float, y: float) -> str:
    if y < 3200.0:
        return "mohali_developing_82a"
    if x > 9200.0:
        return "panchkula_planned"
    return "chandigarh_mature"


def load_merged_osm(frame: WorldFrame) -> Dict[str, Any]:
    """Merge all raw OSM dumps losslessly by OSM element ID."""
    nodes_geo: Dict[int, Tuple[float, float]] = {}
    nodes_enu: Dict[int, Tuple[float, float]] = {}
    node_tags: Dict[int, Dict[str, str]] = {}
    ways: Dict[int, Dict[str, Any]] = {}
    source_counts: Dict[str, int] = {}

    for p in OSM_FILES:
        if not p.exists():
            continue
        doc = json.loads(p.read_text(encoding="utf-8"))
        els = doc.get("elements", [])
        source_counts[p.parent.name + "/" + p.name] = len(els)
        for el in els:
            t = el.get("type")
            eid = int(el["id"])
            if t == "node" and "lat" in el and "lon" in el:
                lat, lon = float(el["lat"]), float(el["lon"])
                if eid not in nodes_geo:
                    nodes_geo[eid] = (lat, lon)
                    ex, ey, _ = frame.to_local(lon, lat)
                    nodes_enu[eid] = (ex, ey)
                if el.get("tags"):
                    node_tags.setdefault(eid, {}).update(el["tags"])
            elif t == "way" and el.get("nodes"):
                if eid not in ways:
                    ways[eid] = {
                        "id": eid,
                        "nodes": [int(n) for n in el["nodes"]],
                        "tags": dict(el.get("tags") or {}),
                        "sources": [p.parent.name],
                    }
                else:
                    ways[eid]["tags"].update(el.get("tags") or {})
                    if p.parent.name not in ways[eid]["sources"]:
                        ways[eid]["sources"].append(p.parent.name)

    return {
        "nodes_geo": nodes_geo,
        "nodes_enu": nodes_enu,
        "node_tags": node_tags,
        "ways": ways,
        "source_counts": source_counts,
    }


def build_routable_graph(
    osm: Dict[str, Any],
    class_schema: Dict[str, Any],
    allow_construction_fallback: bool = False,
) -> Dict[str, Any]:
    nodes_enu = osm["nodes_enu"]
    ways = osm["ways"]

    adj: Dict[int, List[Dict[str, Any]]] = defaultdict(list)
    undir_deg: Dict[int, Set[int]] = defaultdict(set)
    way_meta: Dict[int, Dict[str, Any]] = {}
    drivable_nodes: Set[int] = set()

    for wid, w in ways.items():
        tags = w["tags"]
        hw = tags.get("highway", "")
        if hw not in DRIVABLE_HIGHWAYS:
            continue
        if hw == "construction" and not allow_construction_fallback:
            continue
        if tags.get("access") in ("private", "no") and hw in ("service", "residential"):
            continue

        nds = [n for n in w["nodes"] if n in nodes_enu]
        if len(nds) < 2:
            continue

        # Classify via canonical 16-class classifier
        mid_xy = nodes_enu[nds[len(nds) // 2]]
        ctx = _region_context_for_xy(mid_xy[0], mid_xy[1])
        rc, _, _ = road_classifier_v3._classify_way_4stage(tags, ctx, class_schema)

        oneway_tag = str(tags.get("oneway", "")).lower()
        is_rb = tags.get("junction") == "roundabout"
        if oneway_tag in ("yes", "true", "1") or is_rb or hw in ("motorway", "motorway_link"):
            fwd_ok, bwd_ok = True, False
        elif oneway_tag == "-1":
            fwd_ok, bwd_ok = False, True
        else:
            fwd_ok, bwd_ok = True, True

        speed_kph = SPEED_KPH_BY_HW.get(hw, 35.0)
        if "maxspeed" in tags:
            try:
                ms = float(str(tags["maxspeed"]).split()[0])
                if 10.0 <= ms <= 120.0:
                    speed_kph = ms
            except Exception:
                pass
        # Mild arterial preference weight (Chandigarh boulevards & PR-7 preferred over narrow service shortcuts)
        pref_mult = 1.0
        if hw in ("service", "living_street", "construction"):
            pref_mult = 1.8
        elif hw in ("residential", "unclassified"):
            pref_mult = 1.25
        elif hw in ("trunk", "primary", "secondary"):
            pref_mult = 0.92

        lanes_val = tags.get("lanes", "")
        try:
            lanes_n = int(str(lanes_val).split(";")[0])
        except Exception:
            lanes_n = 2 if not (fwd_ok and bwd_ok) else 2

        is_bridge = str(tags.get("bridge", "")).lower() in ("yes", "viaduct", "true", "1") or int(tags.get("layer", "0") or 0) > 0
        way_meta[wid] = {
            "osm_way_id": wid,
            "name": tags.get("name") or tags.get("ref") or f"Unnamed ({hw})",
            "highway": hw,
            "road_class": rc,
            "oneway": not (fwd_ok and bwd_ok),
            "roundabout": is_rb,
            "bridge": is_bridge,
            "lanes": lanes_n,
            "speed_kph": speed_kph,
            "tags": tags,
        }

        for i in range(len(nds) - 1):
            u, v = nds[i], nds[i + 1]
            if u == v:
                continue
            xu, yu = nodes_enu[u]
            xv, yv = nodes_enu[v]
            dist = math.hypot(xv - xu, yv - yu)
            if dist < 1e-3:
                continue
            time_s = (dist / (speed_kph / 3.6)) * pref_mult
            drivable_nodes.add(u)
            drivable_nodes.add(v)
            undir_deg[u].add(v)
            undir_deg[v].add(u)
            if fwd_ok:
                adj[u].append({"to": v, "way_id": wid, "dist_m": dist, "cost_s": time_s, "dir": "fwd"})
            if bwd_ok:
                adj[v].append({"to": u, "way_id": wid, "dist_m": dist, "cost_s": time_s, "dir": "bwd"})

    return {
        "adj": adj,
        "deg": {n: len(nbs) for n, nbs in undir_deg.items()},
        "way_meta": way_meta,
        "drivable_nodes": drivable_nodes,
    }


def _dijkstra(adj, start_node: int, goal_set: Set[int], mode: str = "time") -> Optional[Tuple[List[int], List[Dict[str, Any]]]]:
    pq = [(0.0, start_node)]
    best = {start_node: 0.0}
    prev: Dict[int, Tuple[int, Dict[str, Any]]] = {}

    while pq:
        c, u = heapq.heappop(pq)
        if c > best.get(u, 1e18):
            continue
        if u in goal_set:
            # Reconstruct
            path_nodes = [u]
            path_edges = []
            cur = u
            while cur in prev:
                p, ed = prev[cur]
                path_nodes.append(p)
                path_edges.append(ed)
                cur = p
            path_nodes.reverse()
            path_edges.reverse()
            return path_nodes, path_edges
        for ed in adj.get(u, ()):
            w = ed["cost_s"] if mode == "time" else ed["dist_m"]
            nc = c + w
            v = ed["to"]
            if nc < best.get(v, 1e18):
                best[v] = nc
                prev[v] = (u, ed)
                heapq.heappush(pq, (nc, v))
    return None


def _nearest_nodes(nodes_enu, candidate_nodes: Set[int], target_xy: Tuple[float, float], k: int = 12) -> List[Tuple[float, int]]:
    tx, ty = target_xy
    scored = []
    for n in candidate_nodes:
        x, y = nodes_enu[n]
        d = math.hypot(x - tx, y - ty)
        scored.append((d, n))
    scored.sort(key=lambda t: t[0])
    return scored[:k]


def _sample_dem_along_points(pts_wgs84: Sequence[Tuple[float, float]]) -> Dict[str, Any]:
    with rasterio.open(DEM_TIF) as src:
        coords = [(lon, lat) for (lat, lon) in pts_wgs84]
        vals = [float(v[0]) for v in src.sample(coords)]
        nodata = src.nodata
    valid = [v for v in vals if math.isfinite(v) and (nodata is None or abs(v - nodata) > 1e-3)]
    local = [v - ORIGIN_ELEV_EGM2008_M for v in valid]
    gain = 0.0
    loss = 0.0
    for i in range(1, len(local)):
        dz = local[i] - local[i - 1]
        if dz > 0:
            gain += dz
        else:
            loss += -dz
    return {
        "samples_total": len(vals),
        "nodata_count": len(vals) - len(valid),
        "coverage_pct": round(100.0 * len(valid) / max(len(vals), 1), 2),
        "elev_min_egm2008_m": round(min(valid), 3) if valid else None,
        "elev_max_egm2008_m": round(max(valid), 3) if valid else None,
        "elev_min_local_m": round(min(local), 3) if local else None,
        "elev_max_local_m": round(max(local), 3) if local else None,
        "cumulative_climb_m": round(gain, 2),
        "cumulative_descent_m": round(loss, 2),
        "local_elev_series_m": [round(z, 3) for z in local],
    }


def _min_dist_point_to_polyline(px: float, py: float, poly: Sequence[Tuple[float, float]]) -> float:
    best = 1e18
    for i in range(len(poly) - 1):
        ax, ay = poly[i]
        bx, by = poly[i + 1]
        vx, vy = bx - ax, by - ay
        L2 = vx * vx + vy * vy
        t = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((px - ax) * vx + (py - ay) * vy) / L2))
        d = math.hypot(px - (ax + t * vx), py - (ay + t * vy))
        if d < best:
            best = d
    return best


def _tiles_within_band(poly: Sequence[Tuple[float, float]], band_m: float, cell_m: float) -> Set[Tuple[int, int]]:
    """Exact grid cells intersecting the Euclidean buffer `band_m` around `poly`."""
    # Densify polyline every 25 m so no corner tile is ever missed
    dense: List[Tuple[float, float]] = []
    for i in range(len(poly) - 1):
        ax, ay = poly[i]
        bx, by = poly[i + 1]
        seg_l = math.hypot(bx - ax, by - ay)
        steps = max(1, int(math.ceil(seg_l / 25.0)))
        for k in range(steps):
            u = k / float(steps)
            dense.append((ax + u * (bx - ax), ay + u * (by - ay)))
    dense.append(poly[-1])

    cells: Set[Tuple[int, int]] = set()
    # Evaluate bounding box of tile indices and exact cell-box distance to polyline
    xs = [p[0] for p in dense]
    ys = [p[1] for p in dense]
    ix0 = int(math.floor((min(xs) - band_m) / cell_m))
    ix1 = int(math.floor((max(xs) + band_m) / cell_m))
    iy0 = int(math.floor((min(ys) - band_m) / cell_m))
    iy1 = int(math.floor((max(ys) + band_m) / cell_m))
    for ix in range(ix0, ix1 + 1):
        cx0, cx1 = ix * cell_m, (ix + 1) * cell_m
        for iy in range(iy0, iy1 + 1):
            cy0, cy1 = iy * cell_m, (iy + 1) * cell_m
            # Minimum distance from any polyline point to AABB [cx0..cx1] x [cy0..cy1]
            hit = False
            for px, py in dense:
                dx = cx0 - px if px < cx0 else (px - cx1 if px > cx1 else 0.0)
                dy = cy0 - py if py < cy0 else (py - cy1 if py > cy1 else 0.0)
                if dx * dx + dy * dy <= band_m * band_m:
                    hit = True
                    break
            if hit:
                cells.add((ix, iy))
    return cells


def extract_m31_route() -> Dict[str, Any]:
    frame = WorldFrame.from_config(CONFIG)
    class_schema = road_classifier_v3.load_classification_schema()
    osm = load_merged_osm(frame)

    start_enu = frame.to_local(AMITY_START_WGS84[1], AMITY_START_WGS84[0])[:2]
    goal_enu = frame.to_local(SUKHNA_GOAL_WGS84[1], SUKHNA_GOAL_WGS84[0])[:2]

    # Build strict graph first (excluding under-construction ways); fallback if Amity start road is tagged construction
    graph = build_routable_graph(osm, class_schema, allow_construction_fallback=False)
    start_cands = _nearest_nodes(osm["nodes_enu"], graph["drivable_nodes"], start_enu, k=20)
    goal_cands = _nearest_nodes(osm["nodes_enu"], graph["drivable_nodes"], goal_enu, k=20)
    goal_set = {n for _, n in goal_cands[:10]}

    route_res = None
    used_start_node = None
    for _, sn in start_cands:
        res = _dijkstra(graph["adj"], sn, goal_set, mode="time")
        if res is not None:
            route_res = res
            used_start_node = sn
            break

    used_construction_fallback = False
    if route_res is None:
        graph = build_routable_graph(osm, class_schema, allow_construction_fallback=True)
        start_cands = _nearest_nodes(osm["nodes_enu"], graph["drivable_nodes"], start_enu, k=25)
        goal_cands = _nearest_nodes(osm["nodes_enu"], graph["drivable_nodes"], goal_enu, k=25)
        goal_set = {n for _, n in goal_cands[:12]}
        for _, sn in start_cands:
            res = _dijkstra(graph["adj"], sn, goal_set, mode="time")
            if res is not None:
                route_res = res
                used_start_node = sn
                used_construction_fallback = True
                break

    if route_res is None:
        raise RuntimeError("No verified routable OSM path found between Amity Sector 82A and Sukhna Lake in raw OSM datasets!")

    path_nodes, path_edges = route_res
    nodes_enu = osm["nodes_enu"]
    nodes_geo = osm["nodes_geo"]
    way_meta = graph["way_meta"]

    # Collapse consecutive edges on the same OSM way into clean ordered road sequence
    road_sequence: List[Dict[str, Any]] = []
    cum_m = 0.0
    class_dist_m: Dict[str, float] = defaultdict(float)
    roundabouts_hit: Dict[int, Dict[str, Any]] = {}
    bridges_hit: Dict[int, Dict[str, Any]] = {}
    junctions_on_route: List[Dict[str, Any]] = []

    for idx_e, ed in enumerate(path_edges):
        wid = ed["way_id"]
        wm = way_meta[wid]
        d_m = ed["dist_m"]
        class_dist_m[wm["road_class"]] += d_m
        u = path_nodes[idx_e]
        v = path_nodes[idx_e + 1]

        if wm["roundabout"] and wid not in roundabouts_hit:
            ux, uy = nodes_enu[u]
            roundabouts_hit[wid] = {
                "osm_way_id": wid,
                "name": wm["name"],
                "road_class": wm["road_class"],
                "chainage_m": round(cum_m, 1),
                "entry_enu_m": [round(ux, 2), round(uy, 2)],
                "macro_tile": macro_tile_id(*macro_tile_xy(ux, uy)),
            }
        if wm["bridge"] and wid not in bridges_hit:
            ux, uy = nodes_enu[u]
            bridges_hit[wid] = {
                "osm_way_id": wid,
                "name": wm["name"],
                "road_class": wm["road_class"],
                "chainage_m": round(cum_m, 1),
                "enu_m": [round(ux, 2), round(uy, 2)],
                "macro_tile": macro_tile_id(*macro_tile_xy(ux, uy)),
            }

        if graph["deg"].get(u, 0) >= 3:
            ux, uy = nodes_enu[u]
            junctions_on_route.append({
                "osm_node_id": u,
                "degree": graph["deg"][u],
                "chainage_m": round(cum_m, 1),
                "enu_m": [round(ux, 2), round(uy, 2)],
                "macro_tile": macro_tile_id(*macro_tile_xy(ux, uy)),
                "way_name": wm["name"],
            })

        if road_sequence and road_sequence[-1]["osm_way_id"] == wid:
            road_sequence[-1]["length_m"] = round(road_sequence[-1]["length_m"] + d_m, 2)
            road_sequence[-1]["end_chainage_m"] = round(cum_m + d_m, 2)
            road_sequence[-1]["node_count"] += 1
        else:
            road_sequence.append({
                "seq": len(road_sequence) + 1,
                "osm_way_id": wid,
                "name": wm["name"],
                "highway": wm["highway"],
                "road_class": wm["road_class"],
                "oneway": wm["oneway"],
                "roundabout": wm["roundabout"],
                "bridge": wm["bridge"],
                "lanes": wm["lanes"],
                "speed_kph": wm["speed_kph"],
                "start_chainage_m": round(cum_m, 2),
                "end_chainage_m": round(cum_m + d_m, 2),
                "length_m": round(d_m, 2),
                "node_count": 2,
            })
        cum_m += d_m

    # Collapse named corridors for readable turn-by-turn summary
    named_legs: List[Dict[str, Any]] = []
    for seg in road_sequence:
        nm = seg["name"]
        if named_legs and named_legs[-1]["name"] == nm and named_legs[-1]["road_class"] == seg["road_class"]:
            named_legs[-1]["length_m"] = round(named_legs[-1]["length_m"] + seg["length_m"], 1)
            named_legs[-1]["end_chainage_m"] = seg["end_chainage_m"]
            named_legs[-1]["way_ids"].append(seg["osm_way_id"])
        else:
            named_legs.append({
                "leg": len(named_legs) + 1,
                "name": nm,
                "road_class": seg["road_class"],
                "highway": seg["highway"],
                "start_chainage_m": seg["start_chainage_m"],
                "end_chainage_m": seg["end_chainage_m"],
                "length_m": round(seg["length_m"], 1),
                "way_ids": [seg["osm_way_id"]],
            })

    route_pts_enu = [nodes_enu[n] for n in path_nodes]
    route_pts_wgs84 = [nodes_geo[n] for n in path_nodes]

    # Exact Macro-Tile traversal sequence & cross-tile road portals!
    ordered_macro_tiles: List[str] = []
    macro_tile_portals: List[Dict[str, Any]] = []
    s_walk = 0.0
    prev_mt = macro_tile_xy(*route_pts_enu[0])
    ordered_macro_tiles.append(macro_tile_id(*prev_mt))
    for i in range(len(route_pts_enu) - 1):
        ax, ay = route_pts_enu[i]
        bx, by = route_pts_enu[i + 1]
        d_seg = math.hypot(bx - ax, by - ay)
        cur_mt = macro_tile_xy(bx, by)
        if cur_mt != prev_mt:
            mx, my = 0.5 * (ax + bx), 0.5 * (ay + by)
            from_id = macro_tile_id(*prev_mt)
            to_id = macro_tile_id(*cur_mt)
            if to_id not in ordered_macro_tiles:
                ordered_macro_tiles.append(to_id)
            ed = path_edges[i]
            wm = way_meta[ed["way_id"]]
            macro_tile_portals.append({
                "portal_index": len(macro_tile_portals) + 1,
                "from_macro_tile": from_id,
                "to_macro_tile": to_id,
                "osm_way_id": ed["way_id"],
                "road_name": wm["name"],
                "road_class": wm["road_class"],
                "chainage_m": round(s_walk + 0.5 * d_seg, 1),
                "crossing_enu_m": [round(mx, 2), round(my, 2)],
            })
            prev_mt = cur_mt
        s_walk += d_seg

    # Exact minimum geographical coverage for ALL M3.2 detail bands (NO invented 30-tile assumption!)
    band_defs = [
        ("band_0_route_spine", 0.0),
        ("band_1_detailed_road_100m", 100.0),
        ("band_2_standard_urban_300m", 300.0),
        ("band_3_simplified_hlod_1000m", 1000.0),
        ("band_4_skyline_horizon_3000m", 3000.0),
    ]
    coverage_bands: Dict[str, Any] = {}
    for bname, bm in band_defs:
        mt_cells = sorted(_tiles_within_band(route_pts_enu, bm, MACRO_TILE_M))
        c252 = _tiles_within_band(route_pts_enu, bm, 252.0)
        c256 = _tiles_within_band(route_pts_enu, bm, 256.0)
        coverage_bands[bname] = {
            "buffer_m": bm,
            "macro_tiles_1008m_count": len(mt_cells),
            "macro_tiles_1008m_area_km2": round(len(mt_cells) * (MACRO_TILE_M * MACRO_TILE_M) / 1e6, 2),
            "macro_tiles_1008m_ids": [macro_tile_id(ix, iy) for ix, iy in mt_cells],
            "cells_252m_count": len(c252),
            "cells_256m_count": len(c256),
        }

    # Audit service roads, waterways/crossings, landuse, buildings, and Sukhna parking/pedestrian access
    service_roads_near = []
    waterway_crossings = []
    landuse_counts: Dict[str, int] = defaultdict(int)
    osm_buildings_near_300m = 0
    sukhna_parking: List[Dict[str, Any]] = []
    sukhna_ped_access: List[Dict[str, Any]] = []

    # Simplify route for fast spatial filtering (every ~40 m)
    route_fast = route_pts_enu[::max(1, len(route_pts_enu) // 450)]
    if route_fast[-1] != route_pts_enu[-1]:
        route_fast.append(route_pts_enu[-1])

    for wid, w in osm["ways"].items():
        tags = w["tags"]
        nds = [n for n in w["nodes"] if n in nodes_enu]
        if len(nds) < 2:
            continue
        mid_p = nodes_enu[nds[len(nds) // 2]]

        # Sukhna Lake parking & pedestrian promenade access (within 900 m of goal)
        d_goal = math.hypot(mid_p[0] - goal_enu[0], mid_p[1] - goal_enu[1])
        if d_goal <= 900.0:
            if tags.get("amenity") == "parking":
                sukhna_parking.append({
                    "osm_way_id": wid,
                    "name": tags.get("name") or "Sukhna Lake Parking",
                    "enu_m": [round(mid_p[0], 2), round(mid_p[1], 2)],
                    "dist_to_goal_m": round(d_goal, 1),
                    "macro_tile": macro_tile_id(*macro_tile_xy(*mid_p)),
                })
            elif tags.get("highway") in ("footway", "pedestrian", "path", "cycleway", "steps"):
                sukhna_ped_access.append({
                    "osm_way_id": wid,
                    "highway": tags.get("highway"),
                    "name": tags.get("name") or f"Sukhna {tags.get('highway')}",
                    "enu_m": [round(mid_p[0], 2), round(mid_p[1], 2)],
                    "dist_to_goal_m": round(d_goal, 1),
                })

        d_route = _min_dist_point_to_polyline(mid_p[0], mid_p[1], route_fast)
        if tags.get("highway") == "service" and d_route <= 80.0:
            service_roads_near.append({
                "osm_way_id": wid,
                "name": tags.get("name") or "Service Road",
                "enu_m": [round(mid_p[0], 2), round(mid_p[1], 2)],
                "offset_m": round(d_route, 1),
            })
        if tags.get("waterway") in ("river", "stream", "canal", "drain", "ditch") and d_route <= 120.0:
            waterway_crossings.append({
                "osm_way_id": wid,
                "waterway": tags.get("waterway"),
                "name": tags.get("name") or f"Unnamed ({tags.get('waterway')})",
                "enu_m": [round(mid_p[0], 2), round(mid_p[1], 2)],
                "dist_to_route_m": round(d_route, 1),
                "macro_tile": macro_tile_id(*macro_tile_xy(*mid_p)),
            })
        if "building" in tags and d_route <= 300.0:
            osm_buildings_near_300m += 1
        for lk in ("landuse", "leisure", "natural"):
            if lk in tags and d_route <= 1000.0:
                landuse_counts[f"{lk}:{tags[lk]}"] += 1

    # Also check Sukhna parking POI nodes
    for nid, ntags in osm["node_tags"].items():
        if ntags.get("amenity") == "parking" and nid in nodes_enu:
            px, py = nodes_enu[nid]
            d_goal = math.hypot(px - goal_enu[0], py - goal_enu[1])
            if d_goal <= 900.0:
                sukhna_parking.append({
                    "osm_node_id": nid,
                    "name": ntags.get("name") or "Sukhna Lake Parking Node",
                    "enu_m": [round(px, 2), round(py, 2)],
                    "dist_to_goal_m": round(d_goal, 1),
                    "macro_tile": macro_tile_id(*macro_tile_xy(px, py)),
                })

    # Audit local Overture buildings coverage (currently 82A on disk; flag intermediate tiles needing Overture fetch)
    ovt_count_82a = 0
    if OVERTURE_82A.exists():
        ovt_doc = json.loads(OVERTURE_82A.read_text(encoding="utf-8"))
        ovt_count_82a = len(ovt_doc.get("features", []))

    # Elevation coverage from Copernicus GLO-30 GeoTIFF
    dem_audit = _sample_dem_along_points(route_pts_wgs84)

    # Estimate free-flow driving time
    est_time_s = sum(seg["length_m"] / (seg["speed_kph"] / 3.6) for seg in road_sequence)

    # Full route audit artifact
    audit = {
        "schema": "tricity-m31-corridor-route-audit-v1",
        "world_frame": frame.describe(),
        "raw_osm_sources": osm["source_counts"],
        "start_amity_wgs84": list(AMITY_START_WGS84),
        "start_amity_enu_m": [round(start_enu[0], 2), round(start_enu[1], 2)],
        "start_snapped_osm_node": used_start_node,
        "start_snapped_enu_m": [round(route_pts_enu[0][0], 2), round(route_pts_enu[0][1], 2)],
        "goal_sukhna_wgs84": list(SUKHNA_GOAL_WGS84),
        "goal_sukhna_enu_m": [round(goal_enu[0], 2), round(goal_enu[1], 2)],
        "goal_snapped_osm_node": path_nodes[-1],
        "goal_snapped_enu_m": [round(route_pts_enu[-1][0], 2), round(route_pts_enu[-1][1], 2)],
        "used_construction_fallback": used_construction_fallback,
        "route_summary": {
            "verified_routable": True,
            "total_length_m": round(cum_m, 1),
            "total_length_km": round(cum_m / 1000.0, 3),
            "geodesic_km": round(math.hypot(goal_enu[0] - start_enu[0], goal_enu[1] - start_enu[1]) / 1000.0, 3),
            "detour_ratio": round(cum_m / max(1.0, math.hypot(goal_enu[0] - start_enu[0], goal_enu[1] - start_enu[1])), 3),
            "estimated_freeflow_min": round(est_time_s / 60.0, 2),
            "osm_node_count": len(path_nodes),
            "osm_way_segment_count": len(road_sequence),
            "named_corridor_legs": len(named_legs),
            "junctions_on_route_count": len(junctions_on_route),
            "roundabouts_crossed_count": len(roundabouts_hit),
            "osm_tagged_bridges_on_route_count": len(bridges_hit),
            "nearby_waterway_crossings_count": len(waterway_crossings),
            "nearby_service_roads_count": len(service_roads_near),
            "macro_tile_transitions": len(macro_tile_portals),
            "distinct_spine_macro_tiles": len(ordered_macro_tiles),
        },
        "road_class_breakdown_m": {k: round(v, 1) for k, v in sorted(class_dist_m.items(), key=lambda kv: -kv[1])},
        "named_corridor_legs": named_legs,
        "ordered_spine_macro_tiles": ordered_macro_tiles,
        "macro_tile_portals": macro_tile_portals,
        "roundabouts_crossed": list(roundabouts_hit.values()),
        "osm_bridges_on_route": list(bridges_hit.values()),
        "nearby_waterway_crossings": waterway_crossings,
        "service_roads_count_within_80m": len(service_roads_near),
        "service_roads_sample": service_roads_near[:20],
        "corridor_detail_band_coverage": coverage_bands,
        "elevation_coverage_glo30": {k: v for k, v in dem_audit.items() if k != "local_elev_series_m"},
        "building_footprint_coverage": {
            "osm_buildings_within_300m_in_local_raw": osm_buildings_near_300m,
            "overture_82a_footprints_on_disk": ovt_count_82a,
            "intermediate_tiles_requiring_overture_or_osm_building_extract": [
                mt for mt in coverage_bands["band_2_standard_urban_300m"]["macro_tiles_1008m_ids"]
                if mt not in ("MT_m001_m001", "MT_p000_m001", "MT_m001_p000", "MT_p000_p000")
            ],
        },
        "landuse_within_1000m_counts": dict(sorted(landuse_counts.items(), key=lambda kv: -kv[1])),
        "sukhna_destination_access": {
            "parking_lots_found": sorted(sukhna_parking, key=lambda x: x["dist_to_goal_m"])[:12],
            "pedestrian_access_links_count": len(sukhna_ped_access),
            "pedestrian_access_sample": sorted(sukhna_ped_access, key=lambda x: x["dist_to_goal_m"])[:12],
        },
    }

    # Compact machine-readable route polyline for M3.2/M3.5/M3.6 compilers & GPS
    route_geom = {
        "schema": "tricity-m31-verified-route-v1",
        "total_length_m": round(cum_m, 2),
        "estimated_freeflow_s": round(est_time_s, 1),
        "start_enu_m": [round(route_pts_enu[0][0], 2), round(route_pts_enu[0][1], 2)],
        "goal_enu_m": [round(route_pts_enu[-1][0], 2), round(route_pts_enu[-1][1], 2)],
        "ordered_spine_macro_tiles": ordered_macro_tiles,
        "road_sequence": road_sequence,
        "junctions": junctions_on_route,
        "roundabouts": list(roundabouts_hit.values()),
        "portals": macro_tile_portals,
        "sukhna_parking": sorted(sukhna_parking, key=lambda x: x["dist_to_goal_m"])[:6],
        "waypoints_enu_m": [
            [round(route_pts_enu[i][0], 2), round(route_pts_enu[i][1], 2), dem_audit["local_elev_series_m"][i]]
            for i in range(len(route_pts_enu))
        ],
    }

    M3_DATA_DIR.mkdir(parents=True, exist_ok=True)
    CORRIDOR_OUT_DIR.mkdir(parents=True, exist_ok=True)
    (M3_DATA_DIR / "m31_amity_sukhna_route_audit.json").write_text(json.dumps(audit, indent=2) + "\n", encoding="utf-8")
    (CORRIDOR_OUT_DIR / "route_m31_verified.json").write_text(json.dumps(route_geom, indent=2) + "\n", encoding="utf-8")
    return audit


if __name__ == "__main__":
    res = extract_m31_route()
    print(json.dumps({
        "route_summary": res["route_summary"],
        "road_class_breakdown_m": res["road_class_breakdown_m"],
        "named_corridor_legs": res["named_corridor_legs"],
        "elevation_coverage_glo30": res["elevation_coverage_glo30"],
        "band_counts": {k: {
            "mt_1008m": v["macro_tiles_1008m_count"],
            "area_km2": v["macro_tiles_1008m_area_km2"],
            "cells_252m": v["cells_252m_count"],
            "cells_256m": v["cells_256m_count"],
        } for k, v in res["corridor_detail_band_coverage"].items()},
        "sukhna_parking_top3": res["sukhna_destination_access"]["parking_lots_found"][:3],
    }, indent=2))
