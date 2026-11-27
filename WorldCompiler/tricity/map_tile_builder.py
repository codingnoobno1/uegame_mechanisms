"""Milestone C6 — Real WorldCompiler Offline Map Tile Pyramid & A* Cross-Tile Navigation Graph Builder.

Consumes REAL compiled geographical data (NEVER AI-generated map images):
  - `WorldData/Compiled_v2/mohali_82a_amity/` (`lanes_3d.json`, `building_foundations_all.json`)
  - `WorldData/Compiled/chandigarh_sukhna_stab/` (`lanes_3d.json`, `roads.json`, `waterbody_registry.json`)
  - `design/TricityPhase3B/corridor_coverage_registry.json` (OSM corridor arterials + 9 verified landmarks)

Outputs under `Content/Tricity_UT/UI/MapTiles/`:
  - `map_manifest.json` (zoom bounds, playable regions, tile index)
  - `tiles_z0/tile_0_0.png` (Regional Tricity 1024x1024 overview: Mohali, Chandigarh, Sukhna, Corridor, Playable Bounds)
  - `tiles_z1/tile_82a.png` & `tiles_z1/tile_sukhna.png` (Neighbourhood 1024x1024 tiles)
  - `tiles_z2/tile_82a_pilot.png` (Street-level 1024x1024 tile with buildings, entrances, roads)
  - `pois.json` & `playable_bounds.json`
  - `navigation_graph.json` (real A* road graph with one-way flags, vehicle vs walk costs, playable clipping)

Also executes built-in A* route self-tests (vehicle route, walk route, uncompiled-region rejection).
"""
import heapq
import json
import math
from datetime import datetime, timezone
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(r"D:\uegame\amityhorror")
WC = ROOT / "WorldCompiler"
V2_82A = WC / "WorldData" / "Compiled_v2" / "mohali_82a_amity"
SUKHNA = WC / "WorldData" / "Compiled" / "chandigarh_sukhna_stab"
CORR = WC / "design" / "TricityPhase3B" / "corridor_coverage_registry.json"
OUT = ROOT / "Content" / "Tricity_UT" / "UI" / "MapTiles"


def _font(sz: int):
    for p in (r"C:\Windows\Fonts\segoeuib.ttf", r"C:\Windows\Fonts\arialbd.ttf"):
        if Path(p).exists():
            return ImageFont.truetype(p, sz)
    return ImageFont.load_default()


def build_navigation_graph():
    """Build real A* graph from compiled OSM centerline roads.json (exact shared intersection nodes!)."""
    nodes = {}
    node_list = []
    edges = []

    def get_node(x: float, y: float, region: str) -> int:
        key = (region, round(x, 1), round(y, 1))
        if key not in nodes:
            nid = len(node_list)
            nodes[key] = nid
            node_list.append({"id": nid, "x": round(x, 2), "y": round(y, 2), "region": region, "playable": True})
        return nodes[key]

    sources = [
        ("mohali_82a_amity", WC / "WorldData" / "Compiled" / "mohali_82a_amity" / "roads.json"),
        ("chandigarh_sukhna_stab", SUKHNA / "roads.json"),
    ]
    for region, road_file in sources:
        if not road_file.exists():
            continue
        roads = json.loads(road_file.read_text(encoding="utf-8")).get("roads", [])
        for rd in roads:
            pts = rd.get("points") or rd.get("polyline") or []
            if len(pts) < 2:
                continue
            rc = str(rd.get("road_class") or rd.get("highway") or "residential").lower()
            is_foot = rc in ("footway", "path", "pedestrian", "cycleway", "steps")
            oneway = bool(rd.get("oneway", False))
            speed_mps = 16.5 if rc in ("trunk", "primary") else (12.0 if rc in ("secondary", "tertiary") else 8.0)
            for k in range(len(pts) - 1):
                p0, p1 = pts[k], pts[k + 1]
                dist = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
                if dist < 0.25:
                    continue
                u = get_node(p0[0], p0[1], region)
                v = get_node(p1[0], p1[1], region)
                if u == v:
                    continue
                edges.append({
                    "u": u, "v": v, "dist_m": round(dist, 2),
                    "veh_ok": not is_foot, "walk_ok": True,
                    "oneway_veh": oneway, "speed_mps": speed_mps,
                    "region": region, "playable": True,
                })
                if not oneway:
                    edges.append({
                        "u": v, "v": u, "dist_m": round(dist, 2),
                        "veh_ok": not is_foot, "walk_ok": True,
                        "oneway_veh": False, "speed_mps": speed_mps,
                        "region": region, "playable": True,
                    })
                else:
                    edges.append({
                        "u": v, "v": u, "dist_m": round(dist, 2),
                        "veh_ok": False, "walk_ok": True,
                        "oneway_veh": True, "speed_mps": 1.4,
                        "region": region, "playable": True,
                    })
    return node_list, edges


def astar_route(nodes, edges, start_xy, goal_xy, mode="vehicle", playable_boxes=None):
    """Reference A* router matching UTricityNavigationSubsystem (rejects uncompiled destinations!)."""
    if playable_boxes:
        def _in_playable(pt):
            return any(b["x_min"] <= pt[0] <= b["x_max"] and b["y_min"] <= pt[1] <= b["y_max"] for b in playable_boxes)
        if not _in_playable(start_xy) or not _in_playable(goal_xy):
            return {"status": "UNCOMPILED_OR_OUTSIDE_PLAYABLE", "distance_m": 0.0, "points": []}

    adj = {}
    for e in edges:
        if not e["playable"]:
            continue
        if mode == "vehicle" and not e["veh_ok"]:
            continue
        if mode == "walking" and not e["walk_ok"]:
            continue
        cost = e["dist_m"] / (e["speed_mps"] if mode == "vehicle" else 1.4)
        adj.setdefault(e["u"], []).append((e["v"], cost, e["dist_m"]))

    def _nearest(pt):
        best_i, best_d = None, 1e18
        for n in nodes:
            if n["id"] not in adj:
                continue
            d = math.hypot(n["x"] - pt[0], n["y"] - pt[1])
            if d < best_d:
                best_d, best_i = d, n["id"]
        return best_i, best_d

    s_id, s_d = _nearest(start_xy)
    g_id, g_d = _nearest(goal_xy)
    if s_id is None or g_id is None or s_d > 250.0 or g_d > 250.0:
        return {"status": "NO_NEARBY_ROAD", "distance_m": 0.0, "points": []}

    gx, gy = nodes[g_id]["x"], nodes[g_id]["y"]
    pq = [(0.0, 0.0, s_id)]
    best_g = {s_id: 0.0}
    parent = {}
    dist_map = {s_id: 0.0}
    max_spd = 16.5 if mode == "vehicle" else 1.4

    while pq:
        _, g_cost, u = heapq.heappop(pq)
        if u == g_id:
            path = []
            cur = u
            while cur in parent:
                path.append([nodes[cur]["x"], nodes[cur]["y"]])
                cur = parent[cur]
            path.append([nodes[s_id]["x"], nodes[s_id]["y"]])
            path.reverse()
            return {"status": "OK", "distance_m": round(dist_map[u], 2), "points": path}
        if g_cost > best_g.get(u, 1e18) + 1e-6:
            continue
        for v, step_cost, step_dist in adj.get(u, ()):
            ng = g_cost + step_cost
            if ng < best_g.get(v, 1e18):
                best_g[v] = ng
                dist_map[v] = dist_map[u] + step_dist
                parent[v] = u
                h = math.hypot(nodes[v]["x"] - gx, nodes[v]["y"] - gy) / max_spd
                heapq.heappush(pq, (ng + h, ng, v))
    return {"status": "DISCONNECTED_REGIONS", "distance_m": 0.0, "points": []}


def _render_tile(out_path: Path, bounds, lanes_files, blds_file, corr_data, playable_boxes, title: str, draw_blds: bool = True):
    W = H = 1024
    im = Image.new("RGB", (W, H), (14, 19, 27))
    dr = ImageDraw.Draw(im, "RGBA")
    x0, y0, x1, y1 = bounds

    def to_px(x, y):
        return (int((x - x0) / (x1 - x0) * W), int((y1 - y) / (y1 - y0) * H))

    # Subtle map grid
    for g in range(1, 8):
        p = int(g * W / 8)
        dr.line([(p, 0), (p, H)], fill=(26, 34, 46, 255), width=1)
        dr.line([(0, p), (W, p)], fill=(26, 34, 46, 255), width=1)

    # Highlight playable regions clearly vs unavailable/uncompiled Tricity zones
    for pb in playable_boxes:
        p_tl = to_px(pb["x_min"], pb["y_max"])
        p_br = to_px(pb["x_max"], pb["y_min"])
        dr.rectangle((p_tl[0], p_tl[1], p_br[0], p_br[1]), fill=(24, 42, 48, 120), outline=(56, 196, 178, 220), width=3)

    # Corridor arterial preview on regional zoom
    if corr_data:
        pts = corr_data.get("route_recalculation", {}).get("route_polyline_enu_m_sampled", [])
        if len(pts) >= 2:
            pxs = [to_px(p[0], p[1]) for p in pts]
            dr.line(pxs, fill=(242, 168, 56, 210), width=4)

    # Buildings (Overture/M1 footprints)
    if draw_blds and blds_file and blds_file.exists():
        blds = json.loads(blds_file.read_text(encoding="utf-8")).get("buildings", [])
        for b in blds:
            fp = b.get("footprint_enu_m", [])
            if len(fp) < 3:
                continue
            pts = [to_px(p[0], p[1]) for p in fp]
            if not any(0 <= px <= W and 0 <= py <= H for px, py in pts):
                continue
            col = (54, 72, 92, 225) if b.get("category") != "commercial" else (112, 86, 52, 225)
            dr.polygon(pts, fill=col, outline=(88, 110, 136, 220))

    # Compiled 3D Roads
    for lf in lanes_files:
        if not lf.exists():
            continue
        lanes = json.loads(lf.read_text(encoding="utf-8")).get("lanes", [])
        for ln in lanes:
            pts = ln.get("points", [])
            if len(pts) < 2:
                continue
            pxs = [to_px(p[0], p[1]) for p in pts]
            if not any(-40 <= px <= W + 40 and -40 <= py <= H + 40 for px, py in pxs):
                continue
            rc = str(ln.get("road_class", "residential")).lower()
            col = (242, 186, 88, 240) if rc in ("trunk", "primary", "secondary") else (168, 182, 198, 215)
            wd = 4 if rc in ("trunk", "primary", "secondary") else 2
            dr.line(pxs, fill=col, width=wd)

    # Landmarks
    if corr_data:
        for lm in corr_data.get("milestone14_landmarks", []):
            lx, ly = lm["local_enu_m"][0], lm["local_enu_m"][1]
            px, py = to_px(lx, ly)
            if 10 <= px <= W - 10 and 10 <= py <= H - 10:
                dr.ellipse((px - 6, py - 6, px + 6, py + 6), fill=(244, 96, 88, 255), outline=(255, 255, 255, 255), width=2)
                dr.text((px + 10, py - 8), lm["requested_name"], fill=(248, 250, 252, 255), font=_font(15))

    dr.rectangle((0, 0, W, 38), fill=(12, 16, 24, 220))
    dr.text((14, 9), title, fill=(242, 168, 56, 255), font=_font(18))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    im.save(out_path, compress_level=4)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    corr_data = json.loads(CORR.read_text(encoding="utf-8")) if CORR.exists() else {}
    playable_boxes = [
        {"region_id": "mohali_82a_amity", "display_name": "Mohali Sector 82A & Amity", "playable": True,
         "x_min": -1008.0, "y_min": -1008.0, "x_max": 1008.0, "y_max": 1008.0},
        {"region_id": "chandigarh_sukhna_stab", "display_name": "Chandigarh Sukhna Lake", "playable": True,
         "x_min": 5040.0, "y_min": 9072.0, "x_max": 10080.0, "y_max": 14112.0},
    ]

    # Render Z0 (Regional Tricity), Z1 (82A + Sukhna Neighbourhood), Z2 (Southern Pilot Street)
    _render_tile(OUT / "tiles_z0" / "tile_0_0.png", (-2500.0, -2000.0, 11000.0, 14500.0),
                 [V2_82A / "lanes_3d.json", SUKHNA / "lanes_3d.json"], None, corr_data, playable_boxes,
                 "TRICITY Z0 REGIONAL MAP — REAL OSM/DEM DATA (TEAL = PLAYABLE | AMBER = CORRIDOR)", draw_blds=False)
    _render_tile(OUT / "tiles_z1" / "tile_82a.png", (-1008.0, -1008.0, 1008.0, 1008.0),
                 [V2_82A / "lanes_3d.json"], V2_82A / "building_foundations_all.json", corr_data, playable_boxes,
                 "TRICITY Z1 NEIGHBOURHOOD — MOHALI SECTOR 82A (1,370 REAL FOOTPRINTS)")
    _render_tile(OUT / "tiles_z1" / "tile_sukhna.png", (5300.0, 9600.0, 9600.0, 13400.0),
                 [SUKHNA / "lanes_3d.json"], None, corr_data, playable_boxes,
                 "TRICITY Z1 NEIGHBOURHOOD — CHANDIGARH SUKHNA LAKE")
    _render_tile(OUT / "tiles_z2" / "tile_82a_pilot.png", (20.0, -580.0, 340.0, -260.0),
                 [V2_82A / "lanes_3d.json"], V2_82A / "building_foundations_all.json", corr_data, playable_boxes,
                 "TRICITY Z2 STREET ZOOM — SECTOR 82A SOUTHERN PILOT (PG / SHOPS / ROADS)")

    # Build real A* navigation graph
    nodes, edges = build_navigation_graph()
    # Self-test A* router across 3 required Milestone C6.2 scenarios!
    r_veh = astar_route(nodes, edges, (120.0, -490.0), (260.0, -340.0), mode="vehicle", playable_boxes=playable_boxes)
    r_walk = astar_route(nodes, edges, (120.0, -490.0), (260.0, -340.0), mode="walking", playable_boxes=playable_boxes)
    r_uncomp = astar_route(nodes, edges, (120.0, -490.0), (3500.0, 4500.0), mode="vehicle", playable_boxes=playable_boxes)
    r_disconn = astar_route(nodes, edges, (120.0, -490.0), (6500.0, 11200.0), mode="vehicle", playable_boxes=playable_boxes)

    assert r_veh["status"] == "OK" and r_veh["distance_m"] > 50.0, f"Vehicle route failed: {r_veh}"
    assert r_walk["status"] == "OK" and r_walk["distance_m"] > 50.0, f"Walk route failed: {r_walk}"
    assert r_uncomp["status"] == "UNCOMPILED_OR_OUTSIDE_PLAYABLE", f"Uncompiled guard failed: {r_uncomp}"
    assert r_disconn["status"] == "DISCONNECTED_REGIONS", f"Disconnected region test failed: {r_disconn}"

    (OUT / "playable_bounds.json").write_text(json.dumps({"playable_regions": playable_boxes}, indent=2), encoding="utf-8")
    pois = [
        {"id": lm["landmark_id"], "name": lm["requested_name"], "enu_m": lm["local_enu_m"][:2], "category": "Landmark",
         "playable": any(b["x_min"] <= lm["local_enu_m"][0] <= b["x_max"] and b["y_min"] <= lm["local_enu_m"][1] <= b["y_max"] for b in playable_boxes)}
        for lm in corr_data.get("milestone14_landmarks", [])
    ]
    (OUT / "pois.json").write_text(json.dumps({"pois": pois}, indent=2), encoding="utf-8")
    (OUT / "navigation_graph.json").write_text(json.dumps({
        "schema": "tricity-nav-graph-v1",
        "node_count": len(nodes),
        "edge_count": len(edges),
        "nodes": nodes,
        "edges": edges,
    }), encoding="utf-8")
    (OUT / "map_manifest.json").write_text(json.dumps({
        "schema": "tricity-map-manifest-v1",
        "generated_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "source_provenance": "REAL_WORLDCOMPILER_OSM_OVERTURE_DEM",
        "tiles": [
            {"zoom": 0, "id": "z0_regional", "file": "tiles_z0/tile_0_0.png", "bounds_enu_m": [-2500.0, -2000.0, 11000.0, 14500.0]},
            {"zoom": 1, "id": "z1_82a", "file": "tiles_z1/tile_82a.png", "bounds_enu_m": [-1008.0, -1008.0, 1008.0, 1008.0]},
            {"zoom": 1, "id": "z1_sukhna", "file": "tiles_z1/tile_sukhna.png", "bounds_enu_m": [5300.0, 9600.0, 9600.0, 13400.0]},
            {"zoom": 2, "id": "z2_82a_pilot", "file": "tiles_z2/tile_82a_pilot.png", "bounds_enu_m": [20.0, -580.0, 340.0, -260.0]},
        ],
        "nav_self_tests": {
            "vehicle_route_82a": {"status": r_veh["status"], "distance_m": r_veh["distance_m"], "waypoints": len(r_veh["points"])},
            "walking_route_82a": {"status": r_walk["status"], "distance_m": r_walk["distance_m"], "waypoints": len(r_walk["points"])},
            "uncompiled_terrain_rejected": r_uncomp["status"],
            "disconnected_82a_to_sukhna_detected": r_disconn["status"],
        },
    }, indent=2), encoding="utf-8")
    print(f"MAP_TILES_AND_NAV_OK: nodes={len(nodes)} edges={len(edges)} veh_m={r_veh['distance_m']} walk_m={r_walk['distance_m']}")


if __name__ == "__main__":
    main()
