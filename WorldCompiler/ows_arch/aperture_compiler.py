"""Aperture / interior-exterior compatibility contracts (Phase 4A, data only - no Unreal).

The contract is read from the SAME code that builds the meshes, so it matches the geometry exactly:
  * Phase 3A buildings: arch_kit.Building(rec).openings(edge, floor, lod) + interior record (partitions, slabs, stair)
  * PG_001 archetype:    pg_001.walls() openings table + pg_001.ROOMS + LEVELS
Output: design/EvolvableOpenWorld/registry/aperture_contracts/<id>.json + contracts_report.json
Schema: design/EvolvableOpenWorld/contracts/aperture_contract_schema.json
"""
import hashlib
import json
import math
import os
import sys

from shapely.geometry import LineString, Point, Polygon
from shapely.ops import polygonize, unary_union

HERE = os.path.dirname(os.path.abspath(__file__))
WC = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(WC, "pg_factory"))
import arch_kit  # noqa: E402

P3A = os.path.join(WC, "design", "OpenWorldStreaming", "phase3a")
CV2 = os.path.join(WC, "WorldData", "Compiled_v2", "sector82a_pilot_south", "pilot_building_elevations.json")
OUT = os.path.join(WC, "design", "EvolvableOpenWorld", "registry", "aperture_contracts")
os.makedirs(OUT, exist_ok=True)
KIND = {"window": "window", "vent": "ventilator", "door": "door", "balcony_door": "balcony_door", "shutter": "entrance_shutter",
        "W": "window", "V": "ventilator", "D": "door", "DM": "entrance", "DB": "balcony_door", "DP": "door", "DS": "door", "O": "opening"}
R = lambda v, n=3: round(float(v), n)  # noqa: E731


def envelope_hash(c):
    """Compatibility key: usable boundary per floor + floor elevations + aperture geometry (not materials/furniture)."""
    key = {"floors": [[f["index"], R(f["z_floor_m"]), R(f["ftf_m"])] for f in c["floors"]],
           "usable": [[f["index"], [[R(x, 2), R(y, 2)] for x, y in f["usable_boundary"]]] for f in c["floors"]],
           "apertures": sorted([a["kind"], a["floor_index"], a["wall_index"], R(a["u_m"], 2), R(a["width_m"], 2), R(a["sill_m"], 2), R(a["height_m"], 2)]
                               for a in c["apertures"]),
           "vertical": [[v["kind"], v["from_floor"], v["to_floor"]] for v in c["vertical_links"]]}
    return hashlib.sha256(json.dumps(key, sort_keys=True).encode()).hexdigest()


def _extend(seg, d=0.65):
    # 0.65 m each way closes internal doorway gaps up to 1.3 m between partition pieces (doors are interior-owned)
    (x0, y0), (x1, y1) = seg
    L = math.hypot(x1 - x0, y1 - y0) or 1.0
    ux, uy = (x1 - x0) / L, (y1 - y0) / L
    return ((x0 - ux * d, y0 - uy * d), (x1 + ux * d, y1 + uy * d))


def rooms_from(boundary, segments, min_area=1.0, cell=0.05):
    """Rooms = connected free space of the floor after drawing partitions (door gaps bridged by _extend).
    Raster flood fill at 5 cm: robust to the short gaps, T-junctions and near-misses that defeat line noding."""
    if not segments:
        return [(boundary, boundary.area)]
    import numpy as np
    from scipy import ndimage
    import shapely
    x0, y0, x1, y1 = boundary.bounds
    nx, ny = int((x1 - x0) / cell) + 2, int((y1 - y0) / cell) + 2
    xs = x0 + (np.arange(nx) + 0.5) * cell
    ys = y0 + (np.arange(ny) + 0.5) * cell
    X, Y = np.meshgrid(xs, ys)
    free = shapely.contains_xy(boundary, X, Y)
    walls = unary_union([LineString(_extend(s)) for s in segments]).buffer(0.06, cap_style=2)
    free &= ~shapely.contains_xy(walls, X, Y)
    lab, n = ndimage.label(free)
    faces = []
    for i in range(1, n + 1):
        m = lab == i
        area = m.sum() * cell * cell
        if area < min_area:
            continue
        pts = [Polygon([(xs[c] - cell / 2, ys[r] - cell / 2), (xs[c] + cell / 2, ys[r] - cell / 2), (xs[c] + cell / 2, ys[r] + cell / 2), (xs[c] - cell / 2, ys[r] + cell / 2)])
               for r, c in zip(*np.nonzero(m))]
        # tiny outward/inward buffer merges cells that touch only within floating-point tolerance
        poly = unary_union([p.buffer(cell * 0.02, join_style=2) for p in pts]).buffer(-cell * 0.02, join_style=2).simplify(cell * 0.75, preserve_topology=True)
        if poly.geom_type != "Polygon":
            poly = max(poly.geoms, key=lambda g: g.area)
        faces.append((poly, area))     # area from the cell count (exact to the raster)
    faces.sort(key=lambda pa: (-round(pa[0].centroid.y, 1), round(pa[0].centroid.x, 1)))
    return faces


def validate(c):
    issues = []
    by_wall = {}
    for a in c["apertures"]:
        if a["u_m"] < 0.1 or a["u_m"] + a["width_m"] > a["wall_length_m"] - 0.1 + 1e-6:
            issues.append("%s outside its wall" % a["aperture_id"])
        fl = next(f for f in c["floors"] if f["index"] == a["floor_index"])
        if a["sill_m"] < -1e-6 or a["sill_m"] + a["height_m"] > fl["ftf_m"] + 1e-6:
            issues.append("%s outside floor height" % a["aperture_id"])
        by_wall.setdefault((a["wall_id"], a["floor_index"]), []).append(a)
    for k, arr in by_wall.items():
        arr.sort(key=lambda a: a["u_m"])
        for p, q in zip(arr, arr[1:]):
            if q["u_m"] < p["u_m"] + p["width_m"] - 1e-6:
                issues.append("overlap %s / %s" % (p["aperture_id"], q["aperture_id"]))
    if c["enterable"] != "exterior_only" and not c["entries"]:
        issues.append("enterable but no entry")
    for f in c["floors"]:
        if Polygon(f["usable_boundary"]).area < 4.0:
            issues.append("floor %d usable area < 4 m2" % f["index"])
    return issues


# ------------------------------------------------------------------------------------- Phase 3A buildings
def pilot_contract(rec, fnd):
    b = arch_kit.Building(rec)
    c0 = rec["centroid_enu"]
    loop = Polygon(b.loop)
    usable = loop.buffer(-arch_kit.WALL_T, join_style=2)
    I = rec.get("interior") or {}
    nfl = I.get("floors_enterable", 0)
    top = b.floors if b.enterable == "fully_enterable" else min(1, b.floors)
    floors, room_polys = [], {}
    for f in range(b.floors):
        segs = I.get("partitions", []) if (f < min(nfl, top)) else []
        faces = rooms_from(usable, [((x0, y0), (x1, y1)) for x0, y0, x1, y1 in segs]) if f < nfl else []
        room_polys[f] = [p for p, _ in faces]
        floors.append({"index": f, "z_floor_m": b.zf(f), "ftf_m": b.fh(f), "enterable": f < min(nfl, top),
                       "usable_boundary": [[R(x), R(y)] for x, y in usable.exterior.coords[:-1]], "usable_area_m2": R(usable.area, 2),
                       "rooms": [{"room_id": "%s/F%02d/R%02d" % (rec["id"], f, i + 1), "area_m2": R(a, 2),
                                  "polygon": [[R(x), R(y)] for x, y in p.exterior.coords[:-1]]} for i, (p, a) in enumerate(faces)]})
    aps, entries = [], []
    for k, (A, B, L, u, n) in enumerate(b.frames):
        if L < 1e-3:
            continue
        for f in range(b.floors):
            for i, (s0, s1, z0, z1, kind) in enumerate(b.openings(k, f, 0)):
                mid = ((A[0] + u[0] * (s0 + s1) / 2), (A[1] + u[1] * (s0 + s1) / 2))
                inner = Point(mid[0] - n[0] * 0.5, mid[1] - n[1] * 0.5)
                room = next((r["room_id"] for r, p in zip(floors[f]["rooms"], room_polys.get(f, [])) if p.contains(inner)), None)
                if room is None and room_polys.get(f):   # probe landed on a partition line: nearest room within 1 m
                    d, rid = min((p.distance(inner), r["room_id"]) for r, p in zip(floors[f]["rooms"], room_polys[f]))
                    room = rid if d < 1.0 else None
                aid = "%s/A%d%02d%02d" % (rec["id"], f, k, i)
                aps.append({"aperture_id": aid, "kind": KIND[kind], "floor_index": f, "room_id": room, "wall_id": "E%02d" % k, "wall_index": k,
                            "wall_length_m": R(L), "u_m": R(s0), "width_m": R(s1 - s0), "sill_m": R(z0 - b.zf(f)), "height_m": R(z1 - z0),
                            "center_local_m": [R(mid[0]), R(mid[1]), R((z0 + z1) / 2)], "normal": [R(n[0], 4), R(n[1], 4)],
                            "wall_role": "front" if b.edges[k].get("front") else ("party" if b.edges[k].get("party") else "side_or_rear"),
                            "visibility_policy": "real_opening" if (f < min(nfl, top) and b.enterable != "exterior_only") else "baked_far_lod_atlas",
                            "interior_dependency": f < min(nfl, top) and b.enterable != "exterior_only",
                            "light_state_key": "%s/F%02d" % (rec["id"], f) if kind in ("window", "balcony_door") else None})
                if f == 0 and kind in ("door", "shutter") and b.edges[k].get("front"):
                    yaw_in = math.degrees(math.atan2(-n[1], -n[0]))
                    entries.append({"id": "E%02d" % (len(entries) + 1), "aperture_id": aid,
                                    "entry_transform_local": [R(mid[0] - n[0] * 1.0), R(mid[1] - n[1] * 1.0), R(b.zf(0)), R(yaw_in, 1)],
                                    "exit_transform_local": [R(mid[0] + n[0] * 1.5), R(mid[1] + n[1] * 1.5), 0.0, R(yaw_in + 180.0, 1)]})
    vlinks = []
    st = I.get("stair")
    if st and b.enterable == "fully_enterable":
        o, rv, wv = st["origin"], st["run_vec"], st["width_vec"]
        poly = [o, [o[0] + rv[0], o[1] + rv[1]], [o[0] + rv[0] + wv[0], o[1] + rv[1] + wv[1]], [o[0] + wv[0], o[1] + wv[1]]]
        for f in range(b.floors - 1):
            vlinks.append({"kind": "stair", "from_floor": f, "to_floor": f + 1, "footprint_local": [[R(x), R(y)] for x, y in poly]})
        if st.get("to_roof"):
            vlinks.append({"kind": "roof_access", "from_floor": b.floors - 1, "to_floor": "roof", "footprint_local": [[R(x), R(y)] for x, y in poly]})
    c = {
        "schema": "tricity-aperture-contract-v1", "building_id": rec["id"], "kind": "placed_building", "version": 1,
        "source_generator": "ows_arch/arch_kit.py Building.openings + pilot_prepared interior", "evidence": "FICTIONAL interior layout; exterior from exact footprint",
        "category": rec["category"], "enterable": b.enterable,
        "local_origin": {"frame": "building centroid, ENU axes (x east, y north), z = plinth bottom",
                         "centroid_enu_m": [R(c0[0]), R(c0[1])], "unreal_cm": rec.get("unreal_location_cm"),
                         "ground_floor_finish_local_z_m": b.zf(0),
                         "compiled_v2_z_floor_m": (fnd or {}).get("foundation", {}).get("z_floor_m"),
                         "compiled_v2_entrance": (fnd or {}).get("entrance_apron")},
        "exterior_dimensions": {"wall_loop_local": [[R(x), R(y)] for x, y in b.loop], "height_m": R(b.H), "floors": b.floors, "wall_thickness_m": arch_kit.WALL_T},
        "structural_wall_ownership": "exterior owns outer envelope + inner face of external walls (thickness WALL_T); interior owns partitions (PART_T), upper slabs, stairs",
        "floors": floors, "apertures": aps, "vertical_links": vlinks, "entries": entries,
        "collision_requirements": ["exterior hull + inner faces (exterior asset)", "partitions/stairs/furniture (interior level)", "no overlap at the inner wall face"],
        "navigation_requirements": ["walkable ground floor from every entry", "stairs connect floors listed in vertical_links"] if entries else [],
    }
    c["exterior_envelope_hash"] = envelope_hash(c)
    return c


# ------------------------------------------------------------------------------------- PG_001 archetype
def pg001_contract():
    import pg_001 as P
    lev_index = {"G": 0, "F1": 1, "F2": 2}
    ftf = P.FTF
    outward = {"front": (0.0, -1.0), "rear": (0.0, 1.0), "left": (-1.0, 0.0), "right": (1.0, 0.0)}
    E = P.E
    usable = [[E, E], [P.BW - E, E], [P.BW - E, P.BD - E], [E, P.BD - E]]
    floors = []
    for lev, f in lev_index.items():
        rset = P.ROOMS["G" if lev == "G" else "F"]
        floors.append({"index": f, "level": lev, "z_floor_m": P.LEVELS[lev], "ftf_m": ftf, "enterable": True, "usable_boundary": usable,
                       "usable_area_m2": R((P.BW - 2 * E) * (P.BD - 2 * E), 2),
                       "rooms": [{"room_id": "ARCH_PG_001/F%02d/R%02d" % (f, i + 1), "name": nm, "area_m2": R((r[2] - r[0]) * (r[3] - r[1]), 2),
                                  "rect": [R(v) for v in r]} for i, (nm, r) in enumerate(rset)]})
    aps, entries = [], []
    for wid, lev, (x0, y0, x1, y1), wkind, ops in P.walls():
        f = lev_index[lev]
        along_x = (x1 - x0) >= (y1 - y0)
        L = (x1 - x0) if along_x else (y1 - y0)
        start = x0 if along_x else y0
        n = outward.get(wid, (0.0, -1.0) if along_x else (-1.0, 0.0))
        for i, (s, w, sill, h, unit, extra) in enumerate(ops):
            u0 = s - start
            cx = s + w / 2 if along_x else (x0 + x1) / 2
            cy = (y0 + y1) / 2 if along_x else s + w / 2
            rooms = next(fl for fl in floors if fl["index"] == f)["rooms"]
            find = lambda q: next((r["room_id"] for r in rooms if r["rect"][0] <= q[0] <= r["rect"][2] and r["rect"][1] <= q[1] <= r["rect"][3]), None)  # noqa: E731
            if wkind == "ext":
                room, connects = find((cx - n[0] * 0.4, cy - n[1] * 0.4)), None
            else:   # internal opening: record the rooms on both sides (navigation needs the link)
                sides = [find((cx + n[0] * 0.35, cy + n[1] * 0.35)), find((cx - n[0] * 0.35, cy - n[1] * 0.35))]
                connects = [s for s in sides if s]
                room = connects[0] if connects else None
            aid = "ARCH_PG_001/A%d_%s_%02d" % (f, wid, i)
            aps.append({"aperture_id": aid, "kind": KIND[unit], "unit": unit, "floor_index": f, "room_id": room, "wall_id": wid, "wall_index": None,
                        "wall_role": "external" if wkind == "ext" else "internal", "wall_length_m": R(L), "u_m": R(u0), "width_m": R(w),
                        "sill_m": R(sill), "height_m": R(h), "center_local_m": [R(cx), R(cy), R(P.LEVELS[lev] + sill + h / 2)], "normal": list(n),
                        "extra": extra, "connects_rooms": connects, "visibility_policy": "real_opening", "interior_dependency": True,
                        "light_state_key": "ARCH_PG_001/F%02d" % f if unit in ("W", "DB") else None})
            if unit == "DM":
                entries.append({"id": "E01", "aperture_id": aid, "entry_transform_local": [R(cx), R(E + 1.0), P.LEVELS["G"], 90.0],
                                "exit_transform_local": [R(cx), -1.5, 0.0, -90.0]})
    c = {
        "schema": "tricity-aperture-contract-v1", "building_id": "ARCH_PG_001", "kind": "archetype",
        "note": "archetype contract (like a reusable definition): every placement of PG_001 inherits it; placements add their own transform",
        "version": 1, "source_generator": "pg_factory/pg_001.py walls() + ROOMS + LEVELS", "evidence": "FICTIONAL proposed game dimensions (design/PGFactory/03)",
        "category": "pg_detached", "enterable": "fully_enterable",
        "local_origin": {"frame": "building space: x 0..8 across the frontage, y 0..14 into the plot (front face y=0), z = ground", "plot_origin_m": list(P.BO)},
        "exterior_dimensions": {"footprint_m": [P.BW, P.BD], "wall_thickness_m": E, "partition_thickness_m": P.I, "floors": 3, "roof_level_m": P.LEVELS["T"]},
        "structural_wall_ownership": "exterior: 'ext' walls (front/rear/left/right); interior: 'int' walls (corridors, room dividers, bath walls)",
        "floors": floors, "apertures": aps,
        "vertical_links": [{"kind": "stair", "from_floor": 0, "to_floor": 1, "core_rect": list(P.CORE)}, {"kind": "stair", "from_floor": 1, "to_floor": 2, "core_rect": list(P.CORE)},
                           {"kind": "roof_access", "from_floor": 2, "to_floor": "roof", "core_rect": list(P.CORE)}],
        "entries": entries,
        "collision_requirements": ["ext walls in exterior shell", "int walls + furniture in interior level"],
        "navigation_requirements": ["main door DM to every room via corridors and stair core"],
    }
    c["exterior_envelope_hash"] = envelope_hash(c)
    return c


if __name__ == "__main__":
    pil = json.load(open(os.path.join(P3A, "pilot_prepared.json")))
    by = {r["id"]: r for r in pil["buildings"]}
    fnd = {b["building_id"]: b for b in json.load(open(CV2))["buildings"]} if os.path.exists(CV2) else {}
    report = {"contracts": []}
    todo = [(k, by[bid]) for k, bid in pil["enterable"].items()]
    ovdir = os.path.join(WC, "design", "EvolvableOpenWorld", "registry", "overrides")
    for label, rec in todo:
        ovp = os.path.join(ovdir, rec["id"] + ".json")
        if os.path.exists(ovp):          # same override data the mesh builder applies (doc 21)
            rec = dict(rec, **json.load(open(ovp, encoding="utf-8-sig")).get("fields", {}))
        c = pilot_contract(rec, fnd.get(rec["id"]))
        report["contracts"].append((label, c))
    report["contracts"].append(("pg_001_archetype", pg001_contract()))
    summary = []
    for label, c in report["contracts"]:
        issues = validate(c)
        c["validation"] = {"issues": issues, "pass": not issues}
        fn = os.path.join(OUT, "%s.json" % c["building_id"].replace("/", "_"))
        if os.path.exists(fn):   # contract versioning: a changed envelope hash is a contract-breaking change -> version + 1
            prev = json.load(open(fn, encoding="utf-8"))
            if prev.get("exterior_envelope_hash") == c["exterior_envelope_hash"]:
                c["version"] = prev.get("version", 1)
                c["history"] = prev.get("history", [])
            else:
                c["version"] = prev.get("version", 1) + 1
                c["history"] = prev.get("history", []) + [{"version": prev.get("version", 1), "exterior_envelope_hash": prev.get("exterior_envelope_hash")}]
                arch = os.path.join(OUT, "history")
                os.makedirs(arch, exist_ok=True)
                json.dump(prev, open(os.path.join(arch, "%s.v%d.json" % (c["building_id"].replace("/", "_"), prev.get("version", 1))), "w", encoding="utf-8"), indent=1)
        json.dump(c, open(fn, "w", encoding="utf-8"), indent=1)
        kinds = {}
        for a in c["apertures"]:
            kinds[a["kind"]] = kinds.get(a["kind"], 0) + 1
        rooms = sum(len(f["rooms"]) for f in c["floors"])
        summary.append({"label": label, "building_id": c["building_id"], "floors": len(c["floors"]), "rooms": rooms, "apertures": len(c["apertures"]),
                        "by_kind": kinds, "entries": len(c["entries"]), "vertical_links": len(c["vertical_links"]),
                        "envelope_hash": c["exterior_envelope_hash"][:16], "issues": issues})
        print("%-18s %-44s floors=%d rooms=%d apertures=%d entries=%d issues=%d %s" % (label, c["building_id"], len(c["floors"]), rooms, len(c["apertures"]),
                                                                                       len(c["entries"]), len(issues), kinds))
        for i in issues[:6]:
            print("    !", i)
    json.dump({"generated_by": "ows_arch/aperture_compiler.py", "summary": summary}, open(os.path.join(OUT, "contracts_report.json"), "w"), indent=1)
