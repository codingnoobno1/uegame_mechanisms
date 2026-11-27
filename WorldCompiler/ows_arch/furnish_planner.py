"""Interior furniture package from an aperture contract (Phase 4A upgrade demo v2: interior-only improvement).

Rules (doc 11): corridor / stair hall / rooms < 6 m2 stay empty; bedrooms get 1 bed (one per room), 1 cupboard, 1 study table + chair,
all backed against walls; 0.9 m clear along the corridor side (doorway zone), 0.6 m clear in front of cupboard/table, nothing on the stair.
Coordinates: building-local ENU metres in the contract -> Unreal-local metres (X = x, Y = -y), z = floor finish (contract z_floor_m).
Mesh facing convention (PG_001 placements): yaw 0 = front faces -Y (UE); beds have their long axis along Y.
Output: design/EvolvableOpenWorld/registry/furniture/<building>_v<n>.json + plan PNG.
"""
import json
import math
import os
import sys

from shapely.affinity import rotate, translate
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import unary_union

HERE = os.path.dirname(os.path.abspath(__file__))
WC = os.path.dirname(HERE)
REG = os.path.join(WC, "design", "EvolvableOpenWorld", "registry")
ITEMS = {  # key: (mesh, fit, long_mode, width along wall m, depth m, front clearance m)
    "bed": ("/Game/FreeFurniturePack/Meshes/SM_Military_Bed_2", ["len", 1.95], "long_y", 2.0, 0.95, 0.9),
    "cupboard": ("/Game/FreeFurniturePack/Meshes/SM_Classic_Cupboard", ["h", 1.9], None, 1.0, 0.6, 0.6),
    "study_table": ("/Game/FreeFurniturePack/Meshes/SM_Old_Table", ["len", 1.0], None, 1.0, 0.6, 0.7),
}


def mrr_edges(poly):
    r = poly.minimum_rotated_rectangle
    pts = list(r.exterior.coords)[:4]
    c = r.centroid
    out = []
    for k in range(4):
        A, B = pts[k], pts[(k + 1) % 4]
        L = math.dist(A, B)
        u = ((B[0] - A[0]) / L, (B[1] - A[1]) / L)
        n = (-u[1], u[0])
        if (c.x - A[0]) * n[0] + (c.y - A[1]) * n[1] < 0:
            n = (-n[0], -n[1])          # inward normal
        out.append((A, u, n, L))
    return out


def item_rect(A, u, n, s, w, d, gap=0.06):
    cx = A[0] + u[0] * s + n[0] * (gap + d / 2)
    cy = A[1] + u[1] * s + n[1] * (gap + d / 2)
    ang = math.degrees(math.atan2(u[1], u[0]))
    rect = rotate(box(-w / 2, -d / 2, w / 2, d / 2), ang, origin=(0, 0))
    return translate(rect, cx, cy), (cx, cy)


def front_zone(A, u, n, s, w, d, clear, gap=0.06):
    cx = A[0] + u[0] * s + n[0] * (gap + d + clear / 2)
    cy = A[1] + u[1] * s + n[1] * (gap + d + clear / 2)
    ang = math.degrees(math.atan2(u[1], u[0]))
    return translate(rotate(box(-w / 2, -clear / 2, w / 2, clear / 2), ang, origin=(0, 0)), cx, cy)


def place(room, blocked, key, prefer_far_from):
    mesh, fit, long_mode, w, d, clear = ITEMS[key]
    best = None
    for A, u, n, L in mrr_edges(room):
        s = w / 2 + 0.05
        while s <= L - w / 2 - 0.05:
            rect, c = item_rect(A, u, n, s, w, d)
            fz = front_zone(A, u, n, s, w, d, clear)
            # room outlines come from a 5 cm raster (jagged on rotated buildings): allow <= 2 % of the footprint outside
            inside_ok = rect.difference(room).area <= 0.02 * rect.area and fz.difference(room.buffer(0.05)).area <= 0.05 * fz.area
            if inside_ok and not rect.intersects(blocked) and not fz.intersects(blocked):
                score = Point(c).distance(prefer_far_from)
                if best is None or score > best[0]:
                    best = (score, rect, fz, c, u, n)
            s += 0.2
    if not best:
        return None
    _, rect, fz, c, u, n = best
    uX, uY, nX, nY = u[0], -u[1], n[0], -n[1]          # ENU -> UE axes
    if long_mode == "long_y":
        yaw = math.degrees(math.atan2(uY, uX)) - 90.0   # long axis along the wall
    else:
        yaw = math.degrees(math.atan2(nY, nX)) + 90.0   # front (-Y at yaw 0) faces into the room
    return {"key": key, "mesh": mesh, "fit": fit, "long_mode": long_mode, "x_m": round(c[0], 3), "y_m": round(-c[1], 3), "yaw_deg": round(yaw, 1),
            "footprint_enu": [[round(x, 3), round(y, 3)] for x, y in rect.exterior.coords[:-1]]}, rect, fz


def furnish(contract):
    stairs = unary_union([Polygon(v["footprint_local"]) for v in contract["vertical_links"] if v.get("footprint_local")]) if contract["vertical_links"] else Polygon()
    items, rooms_out = [], []
    for f in contract["floors"]:
        if not f.get("enterable"):
            continue
        polys = [(r, Polygon(r["polygon"])) for r in f["rooms"]]
        def elong(p):
            r = p.minimum_rotated_rectangle
            e = [math.dist(a, b) for a, b in zip(list(r.exterior.coords)[:4], list(r.exterior.coords)[1:5])]
            return max(e) / max(min(e), 0.1)
        corridors = [p for r, p in polys if r["area_m2"] >= 6 and elong(p) >= 3.0]
        corridor = unary_union(corridors) if corridors else Polygon()
        for r, p in polys:
            role = "bedroom"
            if r["area_m2"] < 6.0:
                role = "small_or_bath_empty"
            elif p in corridors:
                role = "corridor_empty"
            elif not stairs.is_empty and p.intersection(stairs).area > 0.3 * p.area:
                role = "stair_hall_empty"
            rooms_out.append({"room_id": r["room_id"], "area_m2": r["area_m2"], "role": role})
            if role != "bedroom":
                continue
            # doorway side: the part of the room boundary touching the corridor, kept clear 0.9 m deep
            door_side = p.exterior.intersection(corridor.buffer(0.35)) if not corridor.is_empty else LineString()
            blocked = unary_union([door_side.buffer(0.9), stairs])
            far_from = door_side if not door_side.is_empty else p.centroid
            for key in ("bed", "cupboard", "study_table"):
                got = place(p, blocked, key, far_from)
                if not got:
                    rooms_out[-1].setdefault("skipped", []).append(key)
                    continue
                it, rect, fz = got
                it.update(room_id=r["room_id"], floor_index=f["index"], z_m=f["z_floor_m"])
                items.append(it)
                blocked = unary_union([blocked, rect, fz])
                if key == "study_table":   # chair in front of the table, facing it
                    cx, cy = rect.centroid.x, rect.centroid.y
                    yaw_t = it["yaw_deg"]
                    fx, fy = math.sin(math.radians(yaw_t)), -math.cos(math.radians(yaw_t))   # table front (UE)
                    items.append({"key": "study_chair", "mesh": "/Game/FreeFurniturePack/Meshes/SM_Old_Chair", "fit": ["h", 0.9], "long_mode": None,
                                  "x_m": round(cx + fx * 0.55, 3), "y_m": round(-cy + fy * 0.55, 3), "yaw_deg": round(yaw_t + 180.0, 1),
                                  "room_id": r["room_id"], "floor_index": f["index"], "z_m": f["z_floor_m"], "footprint_enu": None})
    return items, rooms_out


if __name__ == "__main__":
    bid = sys.argv[1] if len(sys.argv) > 1 else "ovt_749b7532-0bc9-4dd2-90f8-f2857340efa7"
    version = int(sys.argv[2]) if len(sys.argv) > 2 else 2
    c = json.load(open(os.path.join(REG, "aperture_contracts", bid + ".json"), encoding="utf-8"))
    items, rooms = furnish(c)
    os.makedirs(os.path.join(REG, "furniture"), exist_ok=True)
    pkg = {"schema": "tricity-furniture-package-v1", "building_id": bid, "package_version": version, "requires_aperture_contract": c["version"],
           "requires_envelope_hash": c["exterior_envelope_hash"], "evidence": "FICTIONAL furnishing for gameplay", "rules": __doc__.strip().splitlines()[2:4],
           "rooms": rooms, "items": items}
    out = os.path.join(REG, "furniture", "%s_v%d.json" % (bid, version))
    json.dump(pkg, open(out, "w", encoding="utf-8"), indent=1)
    by = {}
    for i in items:
        by[i["key"]] = by.get(i["key"], 0) + 1
    print("rooms:", {k: sum(1 for r in rooms if r["role"] == k) for k in set(r["role"] for r in rooms)}, "items:", by, "->", out)
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.patches import Polygon as MP
    fls = [f for f in c["floors"] if f.get("enterable")]
    fig, axes = plt.subplots(1, len(fls), figsize=(6 * len(fls), 6))
    for ax, f in zip(axes if len(fls) > 1 else [axes], fls):
        for r in f["rooms"]:
            role = next(x["role"] for x in rooms if x["room_id"] == r["room_id"])
            ax.add_patch(MP(r["polygon"], fc={"bedroom": "#fde0c5", "corridor_empty": "#d9f0d3", "stair_hall_empty": "#e5d8f0"}.get(role, "#eeeeee"), ec="#777", lw=0.6))
        for v in c["vertical_links"]:
            if v.get("footprint_local"):
                ax.add_patch(MP(v["footprint_local"], fill=False, ec="purple", lw=1.2, ls="--"))
        for i in items:
            if i["floor_index"] == f["index"] and i["footprint_enu"]:
                ax.add_patch(MP(i["footprint_enu"], fc={"bed": "#3182bd", "cupboard": "#8c6d31", "study_table": "#31a354"}[i["key"]], ec="k", lw=0.5))
        ax.set_aspect("equal"); ax.autoscale_view(); ax.set_title("floor %d" % f["index"])
    fig.suptitle("%s furniture package v%d (blue bed, brown cupboard, green study table; purple = stair)" % (bid[:16], version))
    fig.savefig(os.path.join(WC, "design", "EvolvableOpenWorld", "visualizations", "fig08_furniture_v%d_%s.png" % (version, bid[:12])), dpi=110, bbox_inches="tight")
