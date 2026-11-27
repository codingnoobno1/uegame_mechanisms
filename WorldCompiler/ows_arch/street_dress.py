"""Reference-street dressing + one-representation-per-ID registry (offline, deterministic).

Dresses ONLY the Phase 3A reference street (pilot_prepared.json::reference_street) with existing 5.3-loadable assets:
STF broadleaf trees + bushes, PN_OpenWorldFoliage grass, PG kit electric poles / scooters / motorcycles.
Every item is collision-checked against all 1,370 corrected footprints and all carriageways. Uniform scale 1.0.
Writes phase3a/street_dressing.json and phase3a/representation_registry.json (+ validation).
"""
import hashlib
import json
import math
import os

from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import unary_union
from shapely.strtree import STRtree

HERE = os.path.dirname(os.path.abspath(__file__))
WC = os.path.dirname(HERE)
P3A = os.path.join(WC, "design", "OpenWorldStreaming", "phase3a")
TMA = os.path.join(WC, "design", "TricityMasterArchitecture")
ROADS = json.load(open(os.path.join(WC, "WorldData", "Compiled", "mohali_82a_amity", "roads.json")))["roads"]
P = json.load(open(os.path.join(P3A, "pilot_prepared.json")))
C = json.load(open(os.path.join(P3A, "construction_prepared.json")))
X = json.load(open(os.path.join(P3A, "context_prepared.json")))
ELIG = {e["building_id"]: e for e in json.load(open(os.path.join(TMA, "building_spatial_eligibility.json")))["buildings"]}

ASSETS = {
    "tree_a": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01",
    "tree_b": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree02/SM_green-tree02",
    "bush": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/Bush/SM_bush01",
    "grass_bush": "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GrassBush/SM_grass_bush01_lod00",
    "pole": "/Game/Tricity_UT/Buildings/PG/Kit/Utilities/SM_PG_ElectricPole",
    "scooter": "/Game/Tricity_UT/Buildings/PG/Kit/Vehicles/SM_PG_Scooter",
    "motorcycle": "/Game/Tricity_UT/Buildings/PG/Kit/Vehicles/SM_PG_Motorcycle",
}
GRASS = ["/Game/PN_OpenWorldFoliage/Meshes/openWorld_grass_01_01_01", "/Game/PN_OpenWorldFoliage/Meshes/openWorld_grass_01_02_02",
         "/Game/PN_OpenWorldFoliage/Meshes/openWorld_grass_01_03_03", "/Game/PN_OpenWorldFoliage/Meshes/openWorld_grass_01_01_04"]


def h(*a):
    return int(hashlib.sha256("|".join(map(str, a)).encode()).hexdigest()[:8], 16)


ALLP = {i: Polygon(e["corrected_polygon_mm"]) for i, e in ELIG.items()}
btree_ids = list(ALLP)
btree = STRtree([ALLP[i] for i in btree_ids])
veh = [r for r in ROADS if r.get("highway") != "footway" and r.get("status", "open") == "open"]
CARRIAGE = unary_union([LineString(r["points"]).buffer(r.get("width_m", 6.0) / 2.0) for r in veh])
ref = next(r for r in ROADS if r["id"] == P["reference_street"])
win = box(P["window_enu"][0] - 20, P["window_enu"][1] - 20, P["window_enu"][2] + 20, P["window_enu"][3] + 20)
line = LineString(ref["points"]).intersection(win)
if line.geom_type != "LineString":
    line = max(line.geoms, key=lambda g: g.length)
half = ref.get("width_m", 6.0) / 2.0
other = unary_union([LineString(r["points"]).buffer(r.get("width_m", 6.0) / 2.0 + 4.0) for r in veh if r["id"] != ref["id"]])
fronts = []       # driveway / entrance keep-outs from building front edges facing this street
for b in P["buildings"]:
    if b["road_id"] == ref["id"] and b.get("front_edge") is not None:
        ring = b["footprint_enu"]
        k = b["front_edge"]
        a, c = ring[k], ring[(k + 1) % len(ring)]
        fronts.append(Point((a[0] + c[0]) / 2, (a[1] + c[1]) / 2).buffer(3.0))
KEEP_OUT = unary_union(fronts) if fronts else Polygon()


def free(p, r):
    pt = Point(p)
    if CARRIAGE.distance(pt) < r + 0.3 or other.contains(pt) or KEEP_OUT.contains(pt):
        return False
    for k in btree.query(pt.buffer(r + 0.6)):
        if ALLP[btree_ids[k]].distance(pt) < r + 0.6:
            return False
    return True


def along(offset, step, start, jitter, key):
    out = []
    L = line.length
    s = start
    while s < L:
        ss = s + ((h(key, round(s)) % 100) / 100.0 - 0.5) * jitter
        p = line.interpolate(max(0, min(L, ss)))
        q = line.interpolate(min(L, max(0, ss) + 1.0))
        dx, dy = q.x - p.x, q.y - p.y
        n = math.hypot(dx, dy) or 1.0
        nx, ny = -dy / n, dx / n
        out.append(((p.x + nx * offset, p.y + ny * offset), math.degrees(math.atan2(dy, dx))))
        s += step
    return out


items = []
for side in (+1, -1):
    for (p, yaw) in along(side * (half + 1.6), 13.0, 6.0 if side > 0 else 12.5, 3.0, "tree%d" % side):
        if free(p, 1.0):
            items.append({"kind": "tree", "asset": ASSETS["tree_a" if h(p) % 2 else "tree_b"], "x": p[0], "y": p[1], "yaw": h(p) % 360,
                          "collision": True, "cull_m": [0, 0]})
for (p, yaw) in along(half + 0.9, 32.0, 8.0, 1.0, "pole"):
    if free(p, 0.3):
        items.append({"kind": "pole", "asset": ASSETS["pole"], "x": p[0], "y": p[1], "yaw": yaw, "collision": True, "cull_m": [0, 0]})
for b in P["buildings"]:
    if b["road_id"] != ref["id"] or b.get("front_edge") is None or (b["road_gap_m"] or 0) < 2.0:
        continue
    ring = b["footprint_enu"]
    k = b["front_edge"]
    a, c = ring[k], ring[(k + 1) % len(ring)]
    mx, my = (a[0] + c[0]) / 2, (a[1] + c[1]) / 2
    q = line.interpolate(line.project(Point(mx, my)))
    vx, vy = q.x - mx, q.y - my
    d = math.hypot(vx, vy) or 1.0
    ux, uy = (c[0] - a[0]), (c[1] - a[1])
    lu = math.hypot(ux, uy) or 1.0
    for j in range(1 + h(b["id"], "veh") % 2):
        p = (mx + vx / d * 1.0 + ux / lu * (3.6 + 1.0 * j), my + vy / d * 1.0 + uy / lu * (3.6 + 1.0 * j))
        if free(p, 0.4):
            items.append({"kind": "two_wheeler", "asset": ASSETS["scooter" if h(b["id"], j) % 3 else "motorcycle"], "x": p[0], "y": p[1],
                          "yaw": math.degrees(math.atan2(vy, vx)) + 90, "collision": True, "cull_m": [6000, 9000]})
    if b.get("boundary_wall"):
        for key in ("p0_enu", "p1_enu"):
            w = b["boundary_wall"][key]
            p = (w[0] + vx / d * 0.7, w[1] + vy / d * 0.7)
            if free(p, 0.5):
                items.append({"kind": "bush", "asset": ASSETS["bush"], "x": p[0], "y": p[1], "yaw": h(p) % 360, "collision": False, "cull_m": [6000, 9000]})
for side in (+1, -1):
    for (p, yaw) in along(side * (half + 0.9), 2.2, 1.0, 1.6, "grass%d" % side):
        if free(p, 0.15) and h("g", p) % 3:
            items.append({"kind": "grass", "asset": GRASS[h(p) % len(GRASS)], "x": p[0], "y": p[1], "yaw": h(p) % 360, "collision": False,
                          "cull_m": [4000, 6000]})
counts = {}
for it in items:
    counts[it["kind"]] = counts.get(it["kind"], 0) + 1
min_bld = min(min(ALLP[btree_ids[k]].distance(Point(it["x"], it["y"])) for k in btree.query(Point(it["x"], it["y"]).buffer(50))) for it in items)
on_road = sum(1 for it in items if CARRIAGE.contains(Point(it["x"], it["y"])))
json.dump({"schema": "tricity-ows-street-dressing-v1", "reference_street": ref["id"], "street_length_in_window_m": round(line.length, 1),
           "assets": ASSETS, "grass": GRASS, "items": items, "counts": counts,
           "validation": {"min_distance_to_any_footprint_m": round(min_bld, 3), "items_on_carriageway": on_road, "uniform_scale": 1.0},
           "label": "FICTIONAL street furniture / planting (no survey of real trees or poles)"},
          open(os.path.join(P3A, "street_dressing.json"), "w"), indent=1)

# ------------------------------------------------------------------ representation registry
pil = {b["id"]: ("pilot_neutral_massing" if b["detail"] == "neutral_massing" else "pilot_detailed_" + b.get("enterable", "exterior_only")) for b in P["buildings"]}
con = {b["id"]: ("construction_stage_%s" % b["construction_stage"]) if b.get("construction_stage") else "construction_window_exterior_only" for b in C["buildings"]}
ctx = {b["id"]: "context_massing_non_production" for b in X["buildings"]}
reg, dup = {}, []
for i, e in ELIG.items():
    maps = {}
    pm = [r for r in (pil.get(i), con.get(i), ctx.get(i)) if r]
    if len(pm) > 1:
        dup.append(i)
    maps["OWS_PilotSouth_Src"] = pm[0] if pm else ("not_rendered_" + e.get("build_disposition", "?"))
    maps["OWS_ConstructionSW"] = con.get(i, "absent")
    reg[i] = maps
json.dump({"schema": "tricity-ows-representation-registry-v1", "rule": "each stable ID has at most one active representation per map",
           "duplicates_in_pilot_map": dup, "counts": {m: dict(__import__("collections").Counter(v[m] for v in reg.values())) for m in ("OWS_PilotSouth_Src", "OWS_ConstructionSW")},
           "buildings": reg}, open(os.path.join(P3A, "representation_registry.json"), "w"), indent=1)
print(json.dumps({"dressing": counts, "street_m": round(line.length, 1), "min_bld_m": round(min_bld, 2), "on_road": on_road, "duplicate_ids": len(dup)}))
