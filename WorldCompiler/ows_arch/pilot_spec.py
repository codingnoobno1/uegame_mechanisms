"""Phase 3A offline specification for the approved southern pilot + construction satellite + context massing.

Reads (read-only): OpenWorldStreaming registries (allocation, signatures), TricityMasterArchitecture eligibility
(exact polygons, party walls), compiled roads / landuse, construction stage registry.
Writes: WorldCompiler/design/OpenWorldStreaming/phase3a/{pilot_spec.json, construction_spec.json, context_spec.json,
        spec_validation.json}

Geometry rule: the corrected footprint is the building ENVELOPE. Walls on facade edges are inset so that sunshades,
balconies and projections stay inside the footprint; party-wall edges sit exactly on the footprint line.
Nothing is moved, rotated or stretched. Coordinates: ENU metres; UE local = (x, -y) relative to the centroid.
"""
import hashlib
import json
import math
import os
from collections import Counter

from shapely.geometry import Polygon, Point, LineString, box
from shapely.ops import unary_union, nearest_points
from shapely.strtree import STRtree

HERE = os.path.dirname(os.path.abspath(__file__))
WC = os.path.dirname(HERE)
OWS = os.path.join(WC, "design", "OpenWorldStreaming")
REG = os.path.join(OWS, "registries")
OUT = os.path.join(OWS, "phase3a")
TMA = os.path.join(WC, "design", "TricityMasterArchitecture")
COMP = os.path.join(WC, "WorldData", "Compiled", "mohali_82a_amity")
os.makedirs(OUT, exist_ok=True)

PILOT = (50.0, -550.0, 300.0, -300.0)          # APPROVED (user, Phase 3A)
CONSTRUCTION = (-1000.0, -600.0, -750.0, -350.0)  # APPROVED satellite window
H0 = 299.593


def h(*a):
    return int(hashlib.sha256("|".join(map(str, a)).encode()).hexdigest()[:8], 16)


def r3(v):
    return round(float(v), 3)


ALLOC = {a["id"]: a for a in json.load(open(os.path.join(REG, "proposed_building_allocation.json")))["allocations"]}
SIG = {s["id"]: s for s in json.load(open(os.path.join(REG, "building_spatial_signature.json")))["buildings"]}
ELIG = {e["building_id"]: e for e in json.load(open(os.path.join(TMA, "building_spatial_eligibility.json")))["buildings"]}
STAGES = {a["id"]: a for a in json.load(open(os.path.join(REG, "construction_stage_registry.json")))["assignments"]}
ROADS = json.load(open(os.path.join(COMP, "roads.json")))["roads"]
LU = json.load(open(os.path.join(COMP, "landuse.json")))["landuse"]

POLY = {i: Polygon(ELIG[i]["corrected_polygon_mm"]) for i in ELIG}
IDS = list(POLY)
ptree = STRtree([POLY[i] for i in IDS])
veh = [r for r in ROADS if r.get("highway") != "footway" and r.get("status", "open") == "open"]
road_lines = [LineString(r["points"]) for r in veh]
road_polys = [ln.buffer(r.get("width_m", 6.0) / 2.0) for ln, r in zip(road_lines, veh)]
ROAD_U = unary_union(road_polys)
rtree = STRtree(road_lines)


def inside(c, win):
    return win[0] <= c[0] < win[2] and win[1] <= c[1] < win[3]


def orient_ccw(coords):
    p = Polygon(coords)
    if not p.exterior.is_ccw:
        coords = coords[::-1]
    return coords


def clean_ring(poly):
    s = poly.simplify(0.05, preserve_topology=True)
    pts = list(s.exterior.coords)[:-1]
    return orient_ccw(pts) if len(pts) >= 3 else orient_ccw(list(poly.exterior.coords)[:-1])


def neighbours(i, dist=0.5):
    g = POLY[i]
    return [IDS[k] for k in ptree.query(g.buffer(dist)) if IDS[k] != i and POLY[IDS[k]].distance(g) <= dist]


def edge_frame(a, b):
    ux, uy = b[0] - a[0], b[1] - a[1]
    L = math.hypot(ux, uy)
    ux, uy = ux / L, uy / L
    return L, (ux, uy), (uy, -ux)          # outward normal for a CCW ring is (uy, -ux)


def offset_ring(ring, d):
    """Inset each edge i by d[i] (inward), mitre consecutive offset lines."""
    n = len(ring)
    lines = []
    for i in range(n):
        a, b = ring[i], ring[(i + 1) % n]
        L, u, nrm = edge_frame(a, b)
        off = (-nrm[0] * d[i], -nrm[1] * d[i])
        lines.append(((a[0] + off[0], a[1] + off[1]), u))
    out = []
    for i in range(n):
        (p1, u1), (p2, u2) = lines[i - 1], lines[i]
        den = u1[0] * u2[1] - u1[1] * u2[0]
        if abs(den) < math.sin(math.radians(4)):
            out.append(p2)                      # near-collinear: use the offset start point
            continue
        t = ((p2[0] - p1[0]) * u2[1] - (p2[1] - p1[1]) * u2[0]) / den
        out.append((p1[0] + u1[0] * t, p1[1] + u1[1] * t))
    return out


def inset_loop(ring, inset):
    """Robust variable inset: subtract an inward single-sided strip per facade edge from the footprint (CCW ring:
    interior on the left). Each resulting wall edge is mapped back to the source edge it is parallel to."""
    poly = Polygon(ring)
    strips = []
    for k in range(len(ring)):
        d = inset[k]
        if d <= 0:
            continue
        a, b = ring[k], ring[(k + 1) % len(ring)]
        strips.append(LineString([a, b]).buffer(d, single_sided=True, cap_style=2, join_style=2))
    g = poly.difference(unary_union(strips)) if strips else poly
    if g.geom_type == "MultiPolygon":
        g = max(g.geoms, key=lambda q: q.area)
    if g.is_empty or g.geom_type != "Polygon":
        return list(ring), list(range(len(ring)))
    gs = g.simplify(0.02, preserve_topology=True)
    if gs.is_valid and Polygon(list(gs.exterior.coords)).is_valid:
        g = gs
    w = orient_ccw(list(g.exterior.coords)[:-1])
    if not Polygon(w).is_valid:
        return list(ring), list(range(len(ring)))
    src = []
    for k in range(len(w)):
        a, b = w[k], w[(k + 1) % len(w)]
        L, u, _ = edge_frame(a, b)
        mid = Point((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        best = None
        for e in range(len(ring)):
            ea, eb = ring[e], ring[(e + 1) % len(ring)]
            Le, ue, _ = edge_frame(ea, eb)
            if ue[0] * u[0] + ue[1] * u[1] < 0.97:
                continue
            d = LineString([ea, eb]).distance(mid)
            if abs(d - inset[e]) < 0.08 and (best is None or d < best[0]):
                best = (d, e)
        src.append(best[1] if best else None)
    return w, src


def classify_edges(i, ring, poly):
    tma_pw = (ELIG[i].get("adjacent_buildings") or {}).get("party_wall_neighbor_ids") or []
    nb = sorted(set(neighbours(i, 0.3)) | set(tma_pw))
    nb_u = unary_union([POLY[j] for j in nb]).buffer(0.4) if nb else None
    # front = non-party edge whose outward normal best faces the nearest carriageway
    near_road = None
    for k in rtree.query(poly.buffer(120)):
        d = poly.distance(road_lines[k]) - veh[k].get("width_m", 6) / 2
        if near_road is None or d < near_road[0]:
            near_road = (d, k)
    edges = []
    for e in range(len(ring)):
        a, b = ring[e], ring[(e + 1) % len(ring)]
        L, u, nrm = edge_frame(a, b)
        samples = [(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t) for t in (0.1, 0.3, 0.5, 0.7, 0.9)]
        party_frac = 0.0
        if nb_u is not None:
            ov = LineString([a, b]).intersection(nb_u).length
            party_frac = 1.0 if (ov >= 0.5 * L or ov >= 3.0) else 0.0
        face = 0.0
        if near_road:
            ln = road_lines[near_road[1]]
            mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
            q = nearest_points(Point(mid), ln)[1]
            vx, vy = q.x - mid[0], q.y - mid[1]
            vl = math.hypot(vx, vy) or 1
            face = (vx * nrm[0] + vy * nrm[1]) / vl
        edges.append({"L": L, "party": party_frac >= 0.6, "face": face})
    cand = [k for k, e in enumerate(edges) if not e["party"] and e["L"] >= 2.0]
    # road-facing x usable length (a short recessed stub must not become the front facade)
    front = max(cand, key=lambda k: (edges[k]["L"] >= 3.0, max(edges[k]["face"], 0.0) * min(edges[k]["L"], 9.0), edges[k]["L"])) if cand else None
    return edges, front, (near_road[0] if near_road else None), (veh[near_road[1]]["id"] if near_road else None)


def stair_core(inner, yaw_deg, w=2.4, d=4.2, rear_dir=None):
    """Place a w x d rectangle (aligned to yaw) fully inside 'inner'; prefer the rear half."""
    c = inner.centroid
    ca, sa = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    best = None
    minx, miny, maxx, maxy = inner.bounds
    step = 0.5
    x = minx
    while x <= maxx:
        y = miny
        while y <= maxy:
            pts = [(x + ca * dx - sa * dy, y + sa * dx + ca * dy) for dx, dy in ((-w / 2, -d / 2), (w / 2, -d / 2), (w / 2, d / 2), (-w / 2, d / 2))]
            r = Polygon(pts)
            if inner.buffer(1e-6).contains(r):
                score = 0.0
                if rear_dir:
                    score = (x - c.x) * rear_dir[0] + (y - c.y) * rear_dir[1]
                if best is None or score > best[0]:
                    best = (score, x, y, pts)
            y += step
        x += step
    return None if best is None else {"center_enu": [r3(best[1]), r3(best[2])], "w": w, "d": d, "yaw_enu_deg": r3(yaw_deg),
                                      "corners_enu": [[r3(p[0]), r3(p[1])] for p in best[3]]}


def build_record(i, detail):
    a, s, e = ALLOC[i], SIG[i], ELIG[i]
    poly = POLY[i]
    ring = clean_ring(poly)
    cx, cy = poly.centroid.x, poly.centroid.y
    edges, front, road_gap, road_id = classify_edges(i, ring, poly)
    cat = a["category"]
    vis = a.get("visual") or {}
    floors = max(1, int(vis.get("floors_proposed") or 1)) if cat not in ("construction_stage_structure",) else 0
    attached = any(x["party"] for x in edges)
    minside = min(s["frontage_m"], s["depth_m"])
    balcony_front = detail == "production" and floors >= 2 and front is not None and cat not in ("utility", "shop_kiosk", "warehouse_industrial", "park_pavilion_or_neutral") \
        and minside >= 7.0
    inset = []
    for k, x in enumerate(edges):
        if x["party"] or detail != "production" or minside < 4.0:
            inset.append(0.0)
        elif k == front and balcony_front:
            inset.append(1.05 if not attached else 1.2)      # attached: recessed balcony (Phase 2 rule: zero projection)
        else:
            inset.append(0.3 if x["L"] >= 2.5 else 0.0)
    wall, wall_src = inset_loop(ring, inset)
    wall = [(r3(x), r3(y)) for x, y in wall]          # validate exactly what is written to JSON
    ring = [(r3(x), r3(y)) for x, y in ring]
    wp = Polygon(wall)
    ok = wp.is_valid and wp.area > 0.45 * poly.area and poly.buffer(0.01).contains(wp)
    if not ok:
        inset = [0.0] * len(ring)
        wall, wall_src = list(ring), list(range(len(ring)))
        wp = Polygon(wall)
    # blind intervals per wall edge: stretches within 1 m of another structure get no openings (party / near-party)
    near = [POLY[j] for j in neighbours(i, 1.6)]
    near_u = unary_union(near) if near else None
    wall_edges = []
    for k in range(len(wall)):
        A, B = wall[k], wall[(k + 1) % len(wall)]
        L, u, _ = edge_frame(A, B)
        src = wall_src[k]
        d = inset[src] if src is not None else 0.3
        ivs = []
        if near_u is not None:
            g = LineString([A, B]).intersection(near_u.buffer(1.0 + d))
            for piece in (getattr(g, "geoms", None) or ([g] if not g.is_empty else [])):
                if piece.geom_type != "LineString":
                    continue
                us = sorted(((c[0] - A[0]) * u[0] + (c[1] - A[1]) * u[1]) for c in piece.coords)
                ivs.append([r3(max(0.0, us[0])), r3(min(L, us[-1]))])
        ivs.sort()
        merged = []
        for iv in ivs:
            if merged and iv[0] <= merged[-1][1] + 0.2:
                merged[-1][1] = max(merged[-1][1], iv[1])
            else:
                merged.append(list(iv))
        blind_len = sum(b - a for a, b in merged)
        wall_edges.append({"len_m": r3(L), "src": src, "front": src == front and src is not None,
                           "party": blind_len >= 0.6 * L, "blind": merged})
    attached = any(w["party"] or sum(b - a for a, b in w["blind"]) >= 3.0 for w in wall_edges)
    yaw = e.get("rotation_yaw_enu_deg") or 0.0
    rear = None
    if front is not None:
        _, _, nrm = edge_frame(ring[front], ring[(front + 1) % len(ring)])
        rear = (-nrm[0], -nrm[1])
    core = None
    if floors >= 2 and s["stair_multi_feasible"]:
        core = stair_core(wp.buffer(-0.2), yaw, 2.4, 4.2, rear) or stair_core(wp.buffer(-0.2), yaw + 90, 2.4, 4.2, rear) or \
            stair_core(wp.buffer(-0.15), yaw, 1.9, 3.2, rear) or stair_core(wp.buffer(-0.15), yaw + 90, 1.9, 3.2, rear)
    if floors >= 2 and core is None:
        floors_note = "no stair core fits inside the inset wall loop -> reduced to 1 floor"
        floors = 1
    else:
        floors_note = vis.get("floors_note")
    tpl = a.get("template_id")
    cov = (e.get("exact_containment_summary") or {}).get(tpl, {}).get("footprint_coverage") if tpl else None
    remainder = {"template_id": tpl, "template_coverage": cov, "footprint_area_m2": r3(poly.area),
                 "template_area_m2": r3(poly.area * cov) if cov else None,
                 "remainder_area_m2": r3(poly.area * (1 - cov)) if cov else None,
                 "handling": ("parametric bays fill the full exact polygon; the template's room programme is the core, the remainder area is built as "
                              "additional bays of the same building (no stretching, no gap)") if tpl else "exact-polygon parametric building (no template)"}
    # boundary wall (FICTIONAL) for detached residential plots with a usable front gap; validated against roads/buildings
    bwall = None
    if detail == "production" and not attached and front is not None and road_gap is not None and road_gap >= 3.5 and \
            cat in ("kothi", "standard_residential_house", "small_independent_house", "detached_pg", "large_student_accommodation"):
        A, B = ring[front], ring[(front + 1) % len(ring)]
        L, u, nrm = edge_frame(A, B)
        off = min(road_gap - 1.8, 6.0)
        p0 = (A[0] + nrm[0] * off - u[0] * 0.5, A[1] + nrm[1] * off - u[1] * 0.5)
        p1 = (B[0] + nrm[0] * off + u[0] * 0.5, B[1] + nrm[1] * off + u[1] * 0.5)
        ln = LineString([p0, p1]).buffer(0.15, cap_style=2)
        others = [POLY[j] for j in neighbours(i, 12.0)]
        if not ln.intersects(ROAD_U) and not any(ln.intersects(o) for o in others):
            bwall = {"p0_enu": [r3(p0[0]), r3(p0[1])], "p1_enu": [r3(p1[0]), r3(p1[1])], "height_m": 1.35, "gate_width_m": 3.6,
                     "side_returns": True, "label": "FICTIONAL front boundary wall (no cadastral data)"}
    return {
        "id": i, "category": cat, "detail": detail, "template_remainder": remainder,
        "centroid_enu": [r3(cx), r3(cy)], "unreal_location_cm": [r3(cx * 100), r3(-cy * 100), 0.0],
        "z_note": "flat datum Z_local = 0 (same as current Tricity_Master); re-ground on TMA stabilized terrain later (H0 = %.3f m)" % H0,
        "footprint_enu": [[r3(x), r3(y)] for x, y in ring], "footprint_area_m2": r3(poly.area),
        "wall_loop_enu": [[r3(x), r3(y)] for x, y in wall], "edge_inset_m": [r3(v) for v in inset],
        "wall_edge_source": wall_src,
        "wall_edges": wall_edges,
        "edges": [{"len_m": r3(x["L"]), "party": x["party"], "front": k == front} for k, x in enumerate(edges)],
        "front_edge": front, "attached": attached, "road_gap_m": r3(road_gap) if road_gap is not None else None, "road_id": road_id,
        "floors": floors, "floors_note": floors_note, "stair_core": core, "balcony_front": balcony_front,
        "palette_family": vis.get("block_palette_family"), "palette_variant": vis.get("palette_variant"), "age_band": vis.get("age_band"),
        "weathering": vis.get("weathering"), "balcony_type": vis.get("balcony_type"), "parapet": vis.get("parapet"),
        "water_tanks": vis.get("water_tanks"), "solar_heater": vis.get("solar_heater"), "ac_units_front": vis.get("ac_units_front") or 0,
        "ground_floor_use": vis.get("ground_floor_use"), "signage": vis.get("signage"), "boundary_wall": bwall,
        "seed": h(i), "enterable": "exterior_only", "evidence_label": a.get("evidence_label"),
    }


# ------------------------------------------------------------------ pilot
pilot_ids = sorted(i for i in IDS if inside(SIG[i]["centroid_enu_m"], PILOT))
recs = []
for i in pilot_ids:
    cat = ALLOC[i]["category"]
    detail = "neutral_massing" if cat in ("unallocated_quarantined", "unallocated_suppressed") else "production"
    recs.append(build_record(i, detail))
by = {r["id"]: r for r in recs}
# enterable selection (deterministic, documented)
pg = sorted([r for r in recs if r["category"] == "attached_pg" and r["stair_core"] and r["floors"] >= 3 and r["front_edge"] is not None
             and any(w["party"] for w in r["wall_edges"])],
            key=lambda r: (abs(r["footprint_area_m2"] - 150), r["id"]))
house = sorted([r for r in recs if r["category"] == "standard_residential_house" and r["stair_core"] and r["floors"] >= 2 and not r["attached"]
                and r["front_edge"] is not None and 90 <= r["footprint_area_m2"] <= 220], key=lambda r: (abs(r["footprint_area_m2"] - 140), r["id"]))
REF_STREET = "osm_way_799125182"    # Phase 3A quality-reference street (user: finish one street first)
shop = sorted([r for r in recs if r["category"] == "shop_kiosk" and r["front_edge"] is not None],
              key=lambda r: (r["road_id"] != REF_STREET, -r["footprint_area_m2"], r["id"]))
sel = {}
if pg:
    pg[0]["enterable"] = "fully_enterable"; sel["attached_pg"] = pg[0]["id"]
if house:
    house[0]["enterable"] = "fully_enterable"; sel["residential_house"] = house[0]["id"]
if shop:
    shop[0]["enterable"] = "selectively_enterable_ground_floor"; sel["shop"] = shop[0]["id"]

# representative LOD-chain set (one per requested type, from the pilot)
def pick(cat, extra=lambda r: True):
    c = sorted([r for r in recs if r["category"] == cat and extra(r)], key=lambda r: (-r["floors"], r["id"]))
    return c[0]["id"] if c else None


REPRESENTATIVE = {"residential_house": sel.get("residential_house"), "attached_pg": sel.get("attached_pg"),
                  "kothi": pick("kothi"), "shop": sel.get("shop"), "utility": pick("utility"), "irregular_polygon": pick("irregular_custom")}

# ------------------------------------------------------------------ construction satellite
con_ids = sorted(i for i in IDS if inside(SIG[i]["centroid_enu_m"], CONSTRUCTION))
con = []
for i in con_ids:
    a = ALLOC[i]
    r = build_record(i, "production" if a["category"] not in ("unallocated_quarantined", "unallocated_suppressed") else "neutral_massing")
    st = STAGES.get(i)
    r["construction_stage"] = st["stage"] if st else None
    r["construction_stage_name"] = st["stage_name"] if st else None
    r["construction_evidence"] = ("OSM landuse=construction polygon (dated by OSM edit; stage itself FICTIONAL)" if SIG[i]["in_osm_construction_polygon"]
                                  else ("within 75 m of evidenced construction (stage FICTIONAL)" if st else "no construction evidence: rendered as context"))
    con.append(r)
con_polys = []
for l in LU:
    if l["class"] == "construction":
        g = Polygon(l["ring"]).intersection(box(*CONSTRUCTION))
        if not g.is_empty:
            for gg in (g.geoms if hasattr(g, "geoms") else [g]):
                if gg.geom_type == "Polygon" and gg.area > 20:
                    # fence only along edges that do not touch a road corridor
                    ring = list(gg.exterior.coords)
                    segs = []
                    for k in range(len(ring) - 1):
                        seg = LineString([ring[k], ring[k + 1]])
                        if seg.length > 1.0 and not seg.buffer(0.5).intersects(ROAD_U):
                            segs.append([[r3(ring[k][0]), r3(ring[k][1])], [r3(ring[k + 1][0]), r3(ring[k + 1][1])]])
                    # prop scatter points: inside the polygon, outside buildings and roads (deterministic grid)
                    pts = []
                    minx, miny, maxx, maxy = gg.bounds
                    blds = unary_union([POLY[i] for i in con_ids]).buffer(1.5)
                    xx = minx + 3
                    while xx < maxx:
                        yy = miny + 3
                        while yy < maxy:
                            p = Point(xx, yy)
                            if gg.contains(p) and not blds.contains(p) and not ROAD_U.buffer(1.0).contains(p) and h(l["id"], round(xx), round(yy)) % 5 == 0:
                                pts.append([r3(xx), r3(yy), h("prop", l["id"], round(xx), round(yy)) % 1000])
                            yy += 6
                        xx += 6
                    con_polys.append({"source_id": l["id"], "area_m2": r3(gg.area), "fence_segments_enu": segs, "prop_points_enu": pts,
                                      "osm_last_edit": None})

# ------------------------------------------------------------------ context massing (everything else; NON-production)
excluded = set(pilot_ids) | set(con_ids)     # one active representation per stable ID: construction meshes replace context massing
ctx = []
for i in IDS:
    d = SIG[i]["build_disposition"]
    if i in excluded or d in ("excluded_landmark_zone", "suppressed_severe_road_conflict", "quarantined_pending_alignment_survey"):
        continue
    c = SIG[i]["centroid_enu_m"]
    ctx.append({"id": i, "cell256": "%d_%d" % (math.floor((c[0] + 1024) / 256), math.floor((c[1] + 1024) / 256)),
                "ring_enu": [[r3(x), r3(y)] for x, y in clean_ring(POLY[i])], "height_m": SIG[i]["height_estimated_m_phase1"] or 3.2})

# ------------------------------------------------------------------ validation
val = {"pilot_buildings": len(recs), "expected": 63, "categories": dict(Counter(r["category"] for r in recs)),
       "neutral_massing": [r["id"] for r in recs if r["detail"] == "neutral_massing"],
       "attached_pg": [r["id"] for r in recs if r["category"] == "attached_pg"],
       "large_hostel": [r["id"] for r in recs if r["category"] == "large_student_accommodation"],
       "enterable": sel, "representative_lod_set": REPRESENTATIVE,
       "wall_loop_inside_footprint": all(Polygon(r["footprint_enu"]).buffer(0.02).contains(Polygon(r["wall_loop_enu"])) for r in recs),
       "fallback_no_inset": [r["id"] for r in recs if r["detail"] == "production" and max(r["edge_inset_m"]) == 0],
       "floors_reduced_no_core": [r["id"] for r in recs if r["floors_note"] and "reduced" in str(r["floors_note"])],
       "boundary_walls": sum(1 for r in recs if r["boundary_wall"]),
       "construction_buildings": len(con), "construction_stage_counts": dict(Counter(r["construction_stage"] for r in con)),
       "construction_polygons": len(con_polys), "context_buildings": len(ctx)}
json.dump({"schema": "tricity-ows-phase3a-pilot-v1", "window_enu": PILOT, "reference_street": REF_STREET, "approved": "user Phase 3A approval 2026-11-25",
           "buildings": recs, "enterable": sel, "representative_lod_set": REPRESENTATIVE}, open(os.path.join(OUT, "pilot_spec.json"), "w"), indent=1)
json.dump({"schema": "tricity-ows-phase3a-construction-v1", "window_enu": CONSTRUCTION, "buildings": con, "construction_sites": con_polys},
          open(os.path.join(OUT, "construction_spec.json"), "w"), indent=1)
json.dump({"schema": "tricity-ows-phase3a-context-v1", "label": "NON-PRODUCTION context massing (Phase 1 estimated heights)", "buildings": ctx},
          open(os.path.join(OUT, "context_spec.json"), "w"))
json.dump(val, open(os.path.join(OUT, "spec_validation.json"), "w"), indent=1)
print(json.dumps(val, indent=1))
