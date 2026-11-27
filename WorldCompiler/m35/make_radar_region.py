"""Radar (AmityMinimap) vector data for the M35 / FreeRoam corridor maps.
Writes WorldCompiler/WorldData/Compiled/corridor_82a_sukhna_radar/{roads.json, buildings.json} in the formats
AmityMinimap::LoadTricityVectorDataFromDisk reads: roads from corridor_nav_graph_v3.json edges (same graph as the GPS),
buildings from m35_buildings_obb.json (same oriented boxes as the built map)."""
import json, os
from collections import Counter
HERE = os.path.dirname(os.path.abspath(__file__))
WD = os.path.join(os.path.dirname(HERE), "WorldData")
g = json.load(open(os.path.join(WD, "Compiled_v3_corridor", "corridor_82a_sukhna", "corridor_nav_graph_v3.json"), encoding="utf-8-sig"))
nodes = {n["id"]: (n["x"], n["y"]) for n in g["nodes"]}
def highway(e):
    rc = e.get("road_class", "")
    if e.get("lanes", 2) >= 4 or "Arterial" in rc or "Sector" in rc or "Highway" in rc:
        return "primary"
    if e.get("lanes", 2) >= 3 or "Collector" in rc:
        return "tertiary"
    return "residential"
roads = []
for e in g["edges"]:
    a, b = nodes[e["u"]], nodes[e["v"]]
    roads.append({"id": "edge_%d" % e["edge_id"], "kind": "road", "highway": highway(e), "name": e.get("name"),
                  "width_m": round(min(22.0, 3.5 * max(1, e.get("lanes", 2))), 1), "points": [[round(a[0], 2), round(a[1], 2)], [round(b[0], 2), round(b[1], 2)]]})
obb = json.load(open(os.path.join(HERE, "m35_buildings_obb.json"), encoding="utf-8"))
blds = [{"id": r["id"], "class": r["cls"], "height_m": r["h"],
         "obb": {"cx": r["cx"], "cy": r["cy"], "length": r["w"], "width": r["d"], "yaw_deg": r["yaw_enu_deg"]}}
        for ch in obb["chunks"].values() for r in ch]
out = os.path.join(WD, "Compiled", "corridor_82a_sukhna_radar")
os.makedirs(out, exist_ok=True)
json.dump({"schema": "m35-radar-roads-v1", "roads": roads}, open(os.path.join(out, "roads.json"), "w"))
json.dump(blds, open(os.path.join(out, "buildings.json"), "w"))
print("roads", len(roads), Counter(r["highway"] for r in roads), "buildings", len(blds), "classes", Counter(e.get("road_class") for e in g["edges"]).most_common(6))
