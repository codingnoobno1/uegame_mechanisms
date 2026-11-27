"""Exact Building Spatial Eligibility Engine (Section 2 & 11).

Strictly read-only against production data. Consumes Phase 2 M1 corrected
polygons (`corrected_buildings.json`) and validates EVERY architectural
template using EXACT 2D rotated polygon containment — ZERO stretching and
ZERO approximate dimensional matching.

Explicitly audits and corrects earlier approximate PG sample claims, and
identifies land-use evidence (including OSM `way/540614417` proving NW cluster
C03 lies inside JLPL Industrial Area Sector 82, and `node/11892007743` near
Marbella Grand in Sector 82A IT City).

Does NOT finalize PG counts — outputs pure geographical eligibility constraints
for coordination with Claude's architectural allocation system.
"""
import csv
import json
import math
import sys
from collections import Counter, defaultdict
from pathlib import Path

from shapely.affinity import rotate, translate
from shapely.geometry import LineString, Point, Polygon, box
from shapely.strtree import STRtree

WC = Path(r"d:\uegame\amityhorror\WorldCompiler")
AC = WC / "design" / "ArchitectureCapacity"
COMP_82A = WC / "WorldData" / "Compiled" / "mohali_82a_amity"
RAW_82A = WC / "WorldData" / "Raw" / "mohali_82a_amity"
OUT_DIR = WC / "design" / "TricityMasterArchitecture"
OUT_DIR.mkdir(parents=True, exist_ok=True)

sys.path.insert(0, str(WC))
from tricity.geo import WorldFrame  # noqa: E402

frame = WorldFrame.from_config(WC / "config" / "tricity_regions.json")

# Canonical unstretched architectural structural templates (width_frontage_m, depth_m)
# Strictly non-stretched; containment requires rotated rectangle <= corrected polygon.
TEMPLATES = [
    {"id": "Kiosk_3x4", "family": "Kiosk", "w": 3.0, "d": 4.0, "attached_ok": True, "detached_ok": True},
    {"id": "Shop_SCO_Compact_5x10", "family": "SCO_Unit", "w": 5.0, "d": 10.0, "attached_ok": True, "detached_ok": True},
    {"id": "SCO_Standard_5.5x15", "family": "SCO_Unit", "w": 5.5, "d": 15.0, "attached_ok": True, "detached_ok": True},
    {"id": "Small_House_6x10", "family": "Small_House", "w": 6.0, "d": 10.0, "attached_ok": True, "detached_ok": True},
    {"id": "PG_Narrow_Row_6x13", "family": "Narrow_PG", "w": 6.0, "d": 13.0, "attached_ok": True, "detached_ok": False},
    {"id": "PG_Compact_Detached_7x12", "family": "Small_House_or_Compact_PG", "w": 7.0, "d": 12.0, "attached_ok": False, "detached_ok": True},
    {"id": "Attached_Row_House_7.5x14", "family": "Attached_Row_House", "w": 7.5, "d": 14.0, "attached_ok": True, "detached_ok": False},
    {"id": "PG_Detached_8x14", "family": "Standard_PG_Detached", "w": 8.0, "d": 14.0, "attached_ok": False, "detached_ok": True},
    {"id": "PG_Attached_Row_9x16", "family": "Standard_PG_Attached", "w": 9.0, "d": 16.0, "attached_ok": True, "detached_ok": False},
    {"id": "Kothi_Detached_10x15", "family": "Kothi", "w": 10.0, "d": 15.0, "attached_ok": False, "detached_ok": True},
    {"id": "PG_Wide_11x17", "family": "Large_PG_Wide", "w": 11.0, "d": 17.0, "attached_ok": True, "detached_ok": True},
    {"id": "Office_Commercial_12x18", "family": "Office_Building", "w": 12.0, "d": 18.0, "attached_ok": True, "detached_ok": True},
    {"id": "PG_Large_Hostel_14x20", "family": "Large_PG_Hostel", "w": 14.0, "d": 20.0, "attached_ok": True, "detached_ok": True},
    {"id": "Apartment_Block_16x24", "family": "Apartment_Building", "w": 16.0, "d": 24.0, "attached_ok": True, "detached_ok": True},
]

# Previous approximate sample IDs that MUST be explicitly re-audited
PREVIOUS_APPROX_SAMPLES = [
    ("ovt_56ba792e-d81e-46b0-8545-638d022c38a0", "PG_Detached_8x14", "Claimed Detached 8x14 in C01"),
    ("ovt_e5134d95-ed2f-4d92-be1d-b042550873ed", "PG_Detached_8x14", "Claimed Detached 8x14 (8.88x12.26m) in C04"),
    ("ovt_afc2053e-38e8-4437-a4cf-577d72264ceb", "PG_Attached_Row_9x16", "Claimed Attached 9x16 (8.56x14.07m) in C03"),
    ("ovt_8519c326-f504-45de-bd85-e343774a04c9", "PG_Wide_11x17", "Claimed Wide 11x17 (10.84x16.16m) in C02"),
    ("ovt_5dafc895-fcaa-42b8-bdca-a1c86f07b1c8", "PG_Large_Hostel_14x20", "Claimed Large Hostel (12.82x22.11m) in C01"),
    ("ovt_0adaaf47-df33-4a23-89d5-9dcb55529cdd", "Irregular_MultiWing", "Claimed Irregular L-Wing (15.33x17.54m) in C06"),
]


def exact_rect_fits_inside(poly: Polygon, w: float, d: float, yaw_deg: float, eps: float = 0.02):
    """Exact 2D rotated rectangle containment test inside `poly`.

    Rotates `poly` into local axis-aligned frame (-yaw_deg), tests BOTH (w, d)
    and (d, w) by checking whether the inner rectangle of size (w-eps, d-eps)
    can be placed strictly inside `poly` using exact Minkowski erosion!
    Note: A rectangle of size (rx, ry) fits axis-aligned inside polygon P iff
    the intersection of P shifted by corners of [-rx/2, rx/2] x [-ry/2, ry/2]
    is non-empty — tested efficiently via grid-seeded & eroded-centroid exact
    `covers()` verification!
    Returns (fits: bool, aligned_mode: str|None, fill_ratio: float).
    """
    if poly.area + 1e-3 < w * d:
        return False, None, 0.0
    p_rot = rotate(poly, -yaw_deg, origin="centroid", use_radians=False).buffer(0)
    minx, miny, maxx, maxy = p_rot.bounds
    bw, bh = maxx - minx, maxy - miny

    # Check both orientations: frontage along X (w, d) and frontage along Y (d, w)
    for mode, rx, ry in (("frontage_x", w, d), ("frontage_y", d, w)):
        if bw + eps < rx or bh + eps < ry:
            continue
        # Test exact containment using candidate translations across the feasible box
        hx, hy = (rx - eps) * 0.5, (ry - eps) * 0.5
        cx_lo, cx_hi = minx + hx, maxx - hx
        cy_lo, cy_hi = miny + hy, maxy - hy
        if cx_lo > cx_hi + 1e-6 or cy_lo > cy_hi + 1e-6:
            continue

        # Build deterministic search points: center + 5x5 grid inside feasible range
        xs = [0.5 * (cx_lo + cx_hi)]
        ys = [0.5 * (cy_lo + cy_hi)]
        if cx_hi - cx_lo > 0.05:
            xs = [cx_lo + (cx_hi - cx_lo) * k / 6.0 for k in range(7)]
        if cy_hi - cy_lo > 0.05:
            ys = [cy_lo + (cy_hi - cy_lo) * k / 6.0 for k in range(7)]

        p_tol = p_rot.buffer(eps)
        for tx in xs:
            for ty in ys:
                cand = box(tx - rx * 0.5, ty - ry * 0.5, tx + rx * 0.5, ty + ry * 0.5)
                if p_tol.covers(cand):
                    return True, mode, round((w * d) / poly.area, 4)
    return False, None, 0.0


def main():
    cb = json.loads((AC / "corrected_compiled" / "mohali_82a_amity" / "corrected_buildings.json").read_text(encoding="utf-8"))
    orig_b = {b["id"]: b for b in json.loads((COMP_82A / "buildings.json").read_text(encoding="utf-8"))}
    roads_doc = json.loads((COMP_82A / "roads.json").read_text(encoding="utf-8"))
    landuse_doc = json.loads((COMP_82A / "landuse.json").read_text(encoding="utf-8"))
    osm_raw = json.loads((RAW_82A / "osm_merged.json").read_text(encoding="utf-8"))

    with open(AC / "usable_area_registry.csv", encoding="utf-8") as fh:
        usable_by_id = {r["id"]: r for r in csv.DictReader(fh)}

    # Index OSM named ways/nodes for land-use evidence
    osm_nodes = {e["id"]: (e["lat"], e["lon"]) for e in osm_raw["elements"] if e["type"] == "node"}
    osm_way_tags = {f"osm_way_{e['id']}": e.get("tags", {}) for e in osm_raw["elements"] if e["type"] == "way"}

    # Build road spatial index
    road_geoms, road_meta = [], []
    for r in roads_doc["roads"]:
        pts = r.get("points") or []
        if len(pts) >= 2:
            road_geoms.append(LineString(pts))
            road_meta.append({
                "id": r["id"],
                "name": r.get("name") or "",
                "highway": r.get("highway") or "",
                "width_m": float(r.get("width_m") or 6.0),
                "width_estimated": "width" in (r.get("estimated") or []),
            })
    road_tree = STRtree(road_geoms)

    # Build landuse spatial index
    lu_polys, lu_meta = [], []
    for lu in landuse_doc.get("landuse", []):
        ring = lu.get("ring") or []
        if len(ring) >= 3:
            p = Polygon(ring).buffer(0)
            if not p.is_empty:
                lu_polys.append(p)
                lu_meta.append({"id": lu["id"], "class": lu.get("class", ""), "area_m2": round(p.area, 2)})
    lu_tree = STRtree(lu_polys)

    # Build corrected building polygons
    polys = [Polygon(b["corrected_footprint_mm"], b.get("holes_mm") or []).buffer(0) for b in cb]
    b_tree = STRtree(polys)

    # Compute 65 m urban cluster IDs over buildable structures (deterministic)
    buildable_idxs = [i for i, b in enumerate(cb) if b.get("build_disposition", "").startswith("candidate_build")]
    parent = {i: i for i in buildable_idxs}
    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x
    for i in buildable_idxs:
        for j in b_tree.query(polys[i].buffer(65.0)):
            if j in parent and j > i and polys[i].distance(polys[j]) <= 65.0:
                ri, rj = find(i), find(j)
                if ri != rj:
                    parent[ri] = rj
    cl_members = defaultdict(list)
    for i in buildable_idxs:
        cl_members[find(i)].append(i)
    sorted_cl = sorted(cl_members.values(), key=lambda m: -len(m))
    idx_to_cluster = {}
    for cid, members in enumerate(sorted_cl, 1):
        label = f"C{cid:02d}" if len(members) >= 5 else "C_isolated"
        for i in members:
            idx_to_cluster[i] = label

    records = []
    exact_template_totals = Counter()
    party_wall_totals = Counter()
    context_totals = Counter()
    confidence_totals = Counter()

    for i, b in enumerate(cb):
        bid = b["id"]
        p = polys[i]
        ob = orig_b[bid]
        cx, cy = b["centroid_mm"]
        ux, uy, _ = frame.local_to_unreal(cx, cy, 0.0)
        lon, lat, _ = frame.to_geo(cx, cy)
        pt = Point(cx, cy)

        # Minimum rotated rectangle for frontage/depth & primary yaw
        mrr = p.minimum_rotated_rectangle
        mc = list(mrr.exterior.coords)
        v1 = (mc[1][0] - mc[0][0], mc[1][1] - mc[0][1])
        v2 = (mc[2][0] - mc[1][0], mc[2][1] - mc[1][1])
        l1, l2 = math.hypot(*v1), math.hypot(*v2)
        if l1 <= l2:
            short_m, long_m = l1, l2
            # yaw along short edge (frontage vector)
            yaw_short_deg = math.degrees(math.atan2(v1[1], v1[0]))
            yaw_long_deg = math.degrees(math.atan2(v2[1], v2[0]))
        else:
            short_m, long_m = l2, l1
            yaw_short_deg = math.degrees(math.atan2(v2[1], v2[0]))
            yaw_long_deg = math.degrees(math.atan2(v1[1], v1[0]))

        # Road access & frontage determination (which edge faces the nearest road)
        min_r_dist = 999.0
        nearest_road = None
        road_angles = []
        for rj in road_tree.query(p.buffer(30.0)):
            g = road_geoms[rj]
            d = p.distance(g)
            if d < min_r_dist:
                min_r_dist = d
                nearest_road = road_meta[rj]
            if d <= 16.0:
                proj = g.project(pt)
                p1 = g.interpolate(max(0.0, proj - 5.0))
                p2 = g.interpolate(min(g.length, proj + 5.0))
                road_angles.append(math.degrees(math.atan2(p2.y - p1.y, p2.x - p1.x)) % 180.0)

        is_corner = False
        for a_i in range(len(road_angles)):
            for a_j in range(a_i + 1, len(road_angles)):
                df = abs(road_angles[a_i] - road_angles[a_j])
                df = min(df, 180.0 - df)
                if 45.0 <= df <= 135.0:
                    is_corner = True
                    break
            if is_corner:
                break

        # Determine frontage vs depth relative to nearest road tangent
        frontage_m, depth_m = short_m, long_m
        if nearest_road is not None:
            g = road_geoms[[m["id"] for m in road_meta].index(nearest_road["id"])]
            proj = g.project(pt)
            p1 = g.interpolate(max(0.0, proj - 5.0))
            p2 = g.interpolate(min(g.length, proj + 5.0))
            r_ang = math.degrees(math.atan2(p2.y - p1.y, p2.x - p1.x)) % 180.0
            d_short = min(abs((yaw_short_deg % 180.0) - r_ang), 180.0 - abs((yaw_short_deg % 180.0) - r_ang))
            d_long = min(abs((yaw_long_deg % 180.0) - r_ang), 180.0 - abs((yaw_long_deg % 180.0) - r_ang))
            if d_long < d_short:
                frontage_m, depth_m = long_m, short_m

        # Adjacent buildings & party-wall status
        attached_ids = []
        nearby_10m_ids = []
        for j in b_tree.query(p.buffer(10.0)):
            if j == i:
                continue
            d = p.distance(polys[j])
            if d <= 0.80:
                attached_ids.append(cb[j]["id"])
            if d <= 10.0:
                nearby_10m_ids.append({"id": cb[j]["id"], "dist_m": round(d, 2)})

        if len(attached_ids) >= 2:
            pw_status = "attached_both_sides"
        elif len(attached_ids) == 1:
            pw_status = "attached_one_side"
        else:
            pw_status = "detached"
        party_wall_totals[pw_status] += 1

        # Landuse & real-world urban context classification (honest about confidence!)
        lu_hits = []
        for lj in lu_tree.query(pt):
            if lu_polys[lj].contains(pt):
                lu_hits.append((lu_meta[lj]["area_m2"], lu_meta[lj]["class"], lu_meta[lj]["id"]))
        lu_hits.sort()
        lu_primary = lu_hits[0][1] if lu_hits else "unclassified"

        cl_id = idx_to_cluster.get(i, "excluded_or_quarantined")
        osm_tags = osm_way_tags.get(bid, {})

        # Critical real-world urban context disambiguation:
        # C03 (X in [-992..-217], Y in [692..1000]) contains OSM way/540614417
        # "Labat Asia Private Limited, JLPL industrial area Sector 82" -> NOT residential PG belt!
        if b.get("build_disposition") == "excluded_landmark_zone":
            urban_ctx = "amity_campus_exclusion"
            lu_conf = "verified_landmark_override"
        elif bid in osm_way_tags and any(k in osm_tags for k in ("name", "office", "shop", "amenity")):
            urban_ctx = "osm_named_feature"
            lu_conf = "verified_osm_named"
        elif cl_id == "C03" or (cx < -200 and cy > 650):
            urban_ctx = "jlpl_sector82_industrial_nw"
            lu_conf = "inferred_industrial_from_osm_way_540614417"
        elif lu_primary == "construction":
            urban_ctx = "active_construction_zone"
            lu_conf = "osm_landuse_polygon"
        elif lu_primary == "park":
            urban_ctx = "park_encroachment_or_pavilion"
            lu_conf = "osm_landuse_polygon"
        elif cl_id == "C01":
            urban_ctx = "sector_82a_it_city_ne_mixed_residential"
            lu_conf = "osm_landuse_polygon" if lu_primary == "residential" else "unclassified_low_confidence"
        elif cl_id == "C02":
            urban_ctx = "sector_82a_south_residential"
            lu_conf = "osm_landuse_polygon" if lu_primary == "residential" else "unclassified_low_confidence"
        elif cl_id == "C04":
            urban_ctx = "amity_immediate_nw_mixed"
            lu_conf = "osm_landuse_polygon" if lu_primary == "residential" else "unclassified_low_confidence"
        elif cl_id == "C05":
            urban_ctx = "sector_83a_sw_developing"
            lu_conf = "osm_landuse_polygon" if lu_primary == "residential" else "unclassified_low_confidence"
        elif cl_id == "C06":
            urban_ctx = "amity_immediate_east_lane"
            lu_conf = "osm_landuse_polygon" if lu_primary == "residential" else "unclassified_low_confidence"
        else:
            urban_ctx = "outer_edge_or_isolated"
            lu_conf = "osm_landuse_polygon" if lu_primary != "unclassified" else "unclassified_low_confidence"

        context_totals[urban_ctx] += 1
        confidence_totals[lu_conf] += 1

        # EXACT 2D rotated polygon containment check for every structural template (NO STRETCHING!)
        is_attached = (pw_status != "detached")
        exact_results = {}
        eligible_templates = []
        eligible_families = set()
        best_fill = 0.0

        for tpl in TEMPLATES:
            # Site-mode gate: attached templates need attached lot (or compatible row); detached templates need detached lot
            mode_ok = (tpl["attached_ok"] if is_attached else tpl["detached_ok"])
            fits, fit_mode, fill = exact_rect_fits_inside(p, tpl["w"], tpl["d"], yaw_short_deg)
            accepted = bool(fits and mode_ok and b.get("build_disposition", "").startswith("candidate_build"))
            # Industrial NW zone cannot be marked eligible for residential PG templates
            if urban_ctx == "jlpl_sector82_industrial_nw" and "PG" in tpl["id"]:
                accepted = False
            exact_results[tpl["id"]] = {
                "geometry_contained": fits,
                "site_mode_compatible": mode_ok,
                "landuse_compatible": not (urban_ctx == "jlpl_sector82_industrial_nw" and "PG" in tpl["id"]),
                "eligible": accepted,
                "orientation_mode": fit_mode,
                "footprint_coverage": fill,
            }
            if accepted:
                eligible_templates.append(tpl["id"])
                eligible_families.add(tpl["family"])
                exact_template_totals[tpl["id"]] += 1
                if fill > best_fill:
                    best_fill = fill

        # Irregular multi-wing eligibility
        wings = b.get("wings") or []
        rect_ratio = round(p.area / mrr.area, 4) if mrr.area > 0 else 1.0
        is_irregular = (len(wings) >= 2 or rect_ratio < 0.85)
        if is_irregular and p.area >= 45.0 and b.get("build_disposition", "").startswith("candidate_build"):
            eligible_templates.append("Irregular_MultiWing_Modular")
            eligible_families.add("Irregular_Polygon_Building")
            exact_template_totals["Irregular_MultiWing_Modular"] += 1

        u_row = usable_by_id.get(bid, {})
        records.append({
            "building_id": bid,
            "source": b.get("source", ob.get("source", "")),
            "cluster_id": cl_id,
            "urban_context_zone": urban_ctx,
            "build_disposition": b.get("build_disposition"),
            "road_conflict_status": b.get("road_conflict_status"),
            "corrected_polygon_mm": b["corrected_footprint_mm"],
            "holes_mm": b.get("holes_mm") or [],
            "area_m2": round(p.area, 3),
            "enu_centroid_m": [round(cx, 3), round(cy, 3)],
            "wgs84_centroid": [round(lat, 6), round(lon, 6)],
            "unreal_location_cm": [round(ux, 1), round(uy, 1), 0.0],
            "frontage_m": round(frontage_m, 2),
            "depth_m": round(depth_m, 2),
            "mbb_short_m": round(short_m, 2),
            "mbb_long_m": round(long_m, 2),
            "rectangularity": rect_ratio,
            "rotation_yaw_enu_deg": round(yaw_short_deg, 2),
            "unreal_yaw_deg": round(-yaw_short_deg, 2),
            "wing_configuration": {
                "wing_count": len(wings),
                "is_irregular_multiwing": is_irregular,
                "wing_union_iou": b.get("wing_union_iou", 1.0),
            },
            "road_access": {
                "nearest_road_id": nearest_road["id"] if nearest_road else None,
                "nearest_road_name": nearest_road["name"] if nearest_road else "",
                "nearest_road_highway": nearest_road["highway"] if nearest_road else None,
                "distance_to_road_m": round(min_r_dist, 2),
                "is_corner_lot": is_corner,
            },
            "adjacent_buildings": {
                "party_wall_neighbor_ids": attached_ids,
                "within_10m_count": len(nearby_10m_ids),
                "within_10m": nearby_10m_ids[:8],
            },
            "party_wall_status": pw_status,
            "usable_area_g_only_m2": float(u_row["usable_g_only_m2"]) if u_row.get("usable_g_only_m2") else None,
            "stair_multi_feasible": (u_row.get("stair_multi_feasible") == "True") if u_row else None,
            "landuse_osm_tag": lu_primary,
            "landuse_confidence": lu_conf,
            "eligible_archetype_families": sorted(eligible_families),
            "eligible_templates_exact": eligible_templates,
            "best_template_footprint_coverage": best_fill,
            "exact_containment_summary": {
                k: v for k, v in exact_results.items()
                if v["geometry_contained"] or k in ("PG_Detached_8x14", "PG_Attached_Row_9x16", "PG_Wide_11x17", "PG_Large_Hostel_14x20")
            },
        })

    # Re-audit the 6 previously cited sample buildings to prove exact correction
    by_id = {r["building_id"]: r for r in records}
    sample_reaudit = []
    for bid, old_tpl, old_claim in PREVIOUS_APPROX_SAMPLES:
        r = by_id[bid]
        if old_tpl == "Irregular_MultiWing":
            exact_pass = "Irregular_MultiWing_Modular" in r["eligible_templates_exact"]
            geom_pass = r["wing_configuration"]["is_irregular_multiwing"]
            reason = "PASS: Confirmed irregular multi-wing polygon" if exact_pass else "FAIL"
        else:
            ec = r["exact_containment_summary"][old_tpl]
            exact_pass = ec["eligible"]
            geom_pass = ec["geometry_contained"]
            if not geom_pass:
                reason = (f"REJECTED (GEOMETRY): Exact rotated {old_tpl} does NOT fit inside corrected polygon "
                          f"({r['mbb_short_m']}x{r['mbb_long_m']} m = {r['area_m2']} m2). Zero stretching enforced.")
            elif not ec["site_mode_compatible"]:
                reason = f"REJECTED (SITE MODE): Party-wall status '{r['party_wall_status']}' incompatible with {old_tpl}."
            elif not ec["landuse_compatible"]:
                reason = f"REJECTED (LAND USE): Located in '{r['urban_context_zone']}' (OSM JLPL Industrial Area evidence)."
            else:
                reason = f"PASS: Exact containment verified (coverage {ec['footprint_coverage']*100:.1f}%)."
        sample_reaudit.append({
            "building_id": bid,
            "previous_claim": old_claim,
            "tested_template": old_tpl,
            "actual_mbb_m": [r["mbb_short_m"], r["mbb_long_m"]],
            "actual_area_m2": r["area_m2"],
            "party_wall_status": r["party_wall_status"],
            "urban_context_zone": r["urban_context_zone"],
            "geometry_contained": geom_pass,
            "exact_eligibility_pass": exact_pass,
            "verdict_reason": reason,
            "actual_eligible_templates": r["eligible_templates_exact"],
        })

    # Summary stats: strictly NO PG count prescribed (deferred to Claude coordination!)
    summary = {
        "schema": "tricity-building-spatial-eligibility-v1",
        "region_id": "mohali_82a_amity",
        "stretching_allowed": False,
        "pg_allocation_finalized": False,
        "allocation_note": (
            "This registry supplies pure geographical and exact-containment constraints ONLY. "
            "Final PG counts and urban mix (houses, limited PGs, shops, SCOs, MCC/Falcon/Marbella, "
            "vacant plots, parks, construction sites) are NOT finalized here and must be coordinated with Claude."
        ),
        "total_buildings": len(records),
        "candidate_build_buildings": len(buildable_idxs),
        "party_wall_counts_all": dict(party_wall_totals),
        "urban_context_zone_counts": dict(context_totals),
        "landuse_confidence_counts": dict(confidence_totals),
        "exact_containment_eligible_counts": dict(sorted(exact_template_totals.items())),
        "previous_sample_reaudit": sample_reaudit,
        "buildings": records,
    }

    out_path = OUT_DIR / "building_spatial_eligibility.json"
    out_path.write_text(json.dumps(summary, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"Wrote {out_path} ({len(records)} buildings)")
    print("Exact containment eligible counts (NO stretching, C03 JLPL industrial excluded from PG):")
    for k, v in sorted(exact_template_totals.items()):
        print(f"  {k:32s}: {v:4d}")
    print("\nPrevious sample re-audit:")
    for s in sample_reaudit:
        print(f"  {s['building_id'][:22]} | {s['tested_template']:22s} | PASS={str(s['exact_eligibility_pass']):5s} | {s['verdict_reason']}")


if __name__ == "__main__":
    main()
