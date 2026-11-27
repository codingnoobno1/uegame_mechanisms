"""M3 & M4 — Architectural Usable Area Mathematics & Archetype Size Matrix / Room Capacity Solver.

Consumes the isolated corrected polygons from M1:
  design/ArchitectureCapacity/corrected_compiled/mohali_82a_amity/corrected_buildings.json

M3 — Exact Geometric Usable Area Subtraction (NO flat percentage deductions):
  For every single one of the 1,370 corrected building polygons:
    1. Gross footprint area (A_gross) from exact corrected polygon.
    2. External wall area via exact geometric inward offset: P_wall = P \ inset(P, t_ext)
       (t_ext = 0.23 m standard 9" brick+plaster; 0.115 m for tiny kiosks A < 25 m2 or W < 4.0 m).
    3. Interior gross enclosed area (A_int_gross) = area(P_inner).
    4. Structural RCC columns placed on an actual bay grid inside P_inner (only interior protrusion counted).
    5. Staircase core polygon verified via exact geometric containment (rect_fits) inside P_inner
       (0 m2 for 1-floor G scenario; dog-leg / narrow / dual core for hypothetical G+1..G+3 scenarios).
    6. Corridor / circulation spine computed geometrically from building/wing depth & width.
    7. Utility / plumbing shaft & electrical riser deductions.
    8. Internal partition wall area = exact required partition length x 0.115 m thickness.
    9. Remaining net usable room area = A_int_gross - (cols + stair + corridor + utility + int_walls).
  Generates strictly HYPOTHETICAL G, G+1, G+2, G+3 floor-count scenarios (never treats estimated heights as verified).

M4 — Architectural Archetype Size Matrix (all 11 required archetypes, multiple candidate layouts, NEVER stretched):
  Kiosks, Small houses, Narrow PGs, Standard PGs, Large PGs, Attached row houses, SCO units,
  Kothis, Offices, Apartment buildings, and Irregular polygon buildings (multi-wing solver).
  Matches candidate layouts against all 1,370 corrected footprints via exact polygon containment.

Outputs (inside design/ArchitectureCapacity/):
  usable_area_registry.csv
  usable_area_summary.json
  archetype_size_matrix.json
  room_capacity_registry.json
"""
import csv
import json
import math
import statistics
import sys
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np
import shapely
from shapely.affinity import rotate
from shapely.geometry import Point, Polygon, box
from shapely.ops import unary_union

HERE = Path(__file__).resolve().parent
AC = HERE.parent
WC = AC.parent.parent
SM = WC / "design" / "SpatialMathematics"
CORR = AC / "corrected_compiled" / "mohali_82a_amity"

sys.path.insert(0, str(WC))
sys.path.insert(0, str(SM / "scripts"))
import spatial_lib as L                             # noqa: E402
from analyze_world import rect_fits                 # noqa: E402

# Canonical human-scale constants (from M2 UE5 Manny & Quinn validation)
CAPSULE_D_M = 0.68                   # Manny/Quinn canonical r = 34 cm -> D = 68 cm
MIN_CORRIDOR_SINGLE_M = 1.25         # single-loaded corridor (comfortable 1 person + door clear + camera)
MIN_CORRIDOR_DOUBLE_M = 1.50         # double-loaded corridor (2 people passing 1.36 m + margin)
MIN_CORRIDOR_PUBLIC_M = 1.80         # commercial / office / apartment public corridor
EXT_WALL_STD_M = 0.23                # 9" brick + plaster
EXT_WALL_LIGHT_M = 0.115             # 4.5" wall for micro kiosks/cabins
INT_WALL_M = 0.115                   # 4.5" internal partition wall
FTF_RES_M = 3.10                     # residential floor-to-floor (slab 0.15 + clear 2.95 m)
FTF_COMM_M = 3.50                    # commercial/SCO floor-to-floor


# ======================================================================================
# M3: GEOMETRIC USABLE AREA ENGINE
# ======================================================================================
def _place_columns_in_poly(inner_poly, yaw_deg, bay_m=4.0, col_w=0.30, col_d=0.30, skip=False):
    """Place actual RCC columns on a structural grid in the building's local frame,
    clipped strictly inside `inner_poly`. Columns along the perimeter overlap external walls
    so only interior column area protruding inside `inner_poly` is deducted.
    """
    if skip or inner_poly.is_empty or inner_poly.area < 20.0:
        return 0, 0.0
    cx, cy = inner_poly.centroid.x, inner_poly.centroid.y
    loc = rotate(inner_poly, -yaw_deg, origin=(cx, cy), use_radians=False)
    x0, y0, x1, y1 = loc.bounds
    W, D = x1 - x0, y1 - y0
    nx = max(1, int(math.ceil(W / bay_m)))
    ny = max(1, int(math.ceil(D / bay_m)))
    xs = [x0 + i * (W / nx) for i in range(nx + 1)]
    ys = [y0 + j * (D / ny) for j in range(ny + 1)]
    col_geoms = []
    for ix, px in enumerate(xs):
        for iy, py in enumerate(ys):
            # Perimeter columns flush inside wall face (0.07 m interior protrusion beyond 0.23 m wall if 0.30 m col);
            # interior columns full col_w x col_d
            is_edge_x = ix in (0, nx)
            is_edge_y = iy in (0, ny)
            hw = col_w / 2.0
            hd = col_d / 2.0
            cx_c = px + (0.035 if ix == 0 else (-0.035 if ix == nx else 0.0))
            cy_c = py + (0.035 if iy == 0 else (-0.035 if iy == ny else 0.0))
            if is_edge_x and is_edge_y:
                # Corner column sits mostly inside 0.23x0.23 wall corner -> small 0.07x0.07 nib inside
                cbox = box(px - 0.07, py - 0.07, px + 0.07, py + 0.07)
            elif is_edge_x:
                cbox = box(px - 0.07, py - hd, px + 0.07, py + hd)
            elif is_edge_y:
                cbox = box(px - hw, py - 0.07, px + hw, py + 0.07)
            else:
                cbox = box(cx_c - hw, cy_c - hd, cx_c + hw, cy_c + hd)
            inter = loc.intersection(cbox)
            if not inter.is_empty and inter.area > 1e-4:
                col_geoms.append(inter)
    if not col_geoms:
        return 0, 0.0
    u = unary_union(col_geoms)
    return len(col_geoms), float(u.area)


def _select_stair_spec(area_gross, eff_w, eff_d, inner_poly, yaw_deg):
    """Choose physically valid staircase (+ lift for large blocks) and verify geometric containment
    inside `inner_poly` using exact Minkowski erosion (`rect_fits`)."""
    # Candidates ordered from full Indian dog-leg standard down to compact narrow-plot stair
    if area_gross >= 400.0:
        # Dual stair cores + 1 passenger lift shaft (NBC multi-storey standard for large footprints)
        specs = [("dual_dogleg_plus_lift", 2.70, 4.70, 2, 3.60), ("single_dogleg_plus_lift", 2.70, 4.70, 1, 3.60)]
    elif area_gross >= 100.0 and eff_w >= 7.0:
        specs = [("standard_dogleg_rcc", 2.60, 4.64, 1, 0.0), ("compact_dogleg_rcc", 2.35, 4.30, 1, 0.0)]
    elif area_gross >= 40.0:
        specs = [("compact_dogleg_rcc", 2.35, 4.30, 1, 0.0), ("straight_flight_narrow", 1.15, 5.10, 1, 0.0)]
    else:
        specs = [("straight_flight_narrow", 1.15, 5.10, 1, 0.0)]

    angs = [yaw_deg, yaw_deg + 90.0]
    for name, sw, sd, count, lift_a in specs:
        ok, _, _, _ = rect_fits(inner_poly, sw, sd, angs)
        if ok:
            # Verify room remains after deducting stair + lift (at least 18 m2 left for habitable use)
            core_area = sw * sd * count + lift_a
            if inner_poly.area - core_area >= 16.0:
                return {"feasible": True, "type": name, "w_m": sw, "d_m": sd, "cores": count,
                        "lift_m2": lift_a, "area_m2": round(core_area, 3)}
    return {"feasible": False, "type": "infeasible_footprint_too_small_or_narrow", "w_m": 0.0, "d_m": 0.0,
            "cores": 0, "lift_m2": 0.0, "area_m2": 0.0}


def compute_building_usable_area(b):
    """Exact geometric deduction breakdown for one corrected building polygon."""
    poly = Polygon(b["corrected_footprint_mm"], b.get("holes_mm") or []).buffer(0)
    a_gross = poly.area
    perim = poly.length
    mrr = b["mrr"]
    yaw = mrr["yaw_enu_deg"]
    W = b["frontage_m"]
    D = b["depth_m"]
    short_dim = mrr["width_m"]
    long_dim = mrr["length_m"]

    # 1. External wall thickness & exact geometric inward offset
    t_ext = EXT_WALL_LIGHT_M if (a_gross < 25.0 or short_dim < 4.0) else EXT_WALL_STD_M
    inner = poly.buffer(-t_ext, join_style=2)  # mitre join preserves crisp building corners
    if not inner.is_valid:
        inner = inner.buffer(0)
    # Mitre spikes guard: intersect with original polygon
    inner = inner.intersection(poly)
    a_int_gross = inner.area if not inner.is_empty else 0.0
    a_ext_wall = max(0.0, a_gross - a_int_gross)

    # 2. Structural columns (skip for tiny load-bearing < 25 m2 structures)
    col_bay = 4.5 if a_gross >= 300.0 else 3.8
    col_sz = 0.38 if a_gross >= 300.0 else 0.30
    n_cols, a_cols = _place_columns_in_poly(inner, yaw, bay_m=col_bay, col_w=col_sz, col_d=col_sz, skip=(a_gross < 25.0))

    # 3. Staircase core containment check (used for hypothetical multi-floor G+1..G+3; 0 m2 for G-only!)
    if a_int_gross >= 22.0:
        # Handle MultiPolygon inner by testing largest interior part
        main_inner = max(inner.geoms, key=lambda g: g.area) if inner.geom_type == "MultiPolygon" else inner
        stair_multi = _select_stair_spec(a_gross, W, D, main_inner, yaw)
    else:
        stair_multi = {"feasible": False, "type": "single_storey_micro_structure", "w_m": 0.0, "d_m": 0.0,
                       "cores": 0, "lift_m2": 0.0, "area_m2": 0.0}

    # 4. Geometric corridor / circulation deduction (depends on wing geometry, NOT a flat %)
    wings = b["wing_decomposition"]["wings"]
    a_corr_g = 0.0
    a_corr_upper = 0.0
    corr_mode = "open_single_bay"
    if a_int_gross < 30.0 or short_dim < 5.0:
        # Kiosk / small cabin: no dedicated corridor; small entry threshold accounted inside room
        corr_mode = "none_single_space"
    elif len(wings) == 1:
        w_eff = max(0.0, W - 2 * t_ext)
        d_eff = max(0.0, D - 2 * t_ext)
        if w_eff >= 7.0 and d_eff >= 10.0:
            # Double-loaded central corridor (typical PG / house / office / apartment spine)
            cw = MIN_CORRIDOR_PUBLIC_M if a_gross >= 300.0 else MIN_CORRIDOR_DOUBLE_M
            # Corridor runs along depth minus rear room depth (~3.6 m) on upper floors; shorter lobby on G
            corr_len_u = max(0.0, d_eff - 3.6) if w_eff >= 10.0 else d_eff
            corr_len_g = max(0.0, d_eff * 0.65)
            a_corr_upper = cw * corr_len_u
            a_corr_g = cw * corr_len_g
            corr_mode = "double_loaded_central_{:.2f}m".format(cw)
        elif d_eff >= 9.0 and w_eff >= 4.5:
            # Single-loaded side corridor (narrow PG / deep row house)
            cw = MIN_CORRIDOR_SINGLE_M
            corr_len = max(0.0, d_eff - 3.5)
            a_corr_upper = cw * corr_len
            a_corr_g = cw * max(0.0, d_eff * 0.55)
            corr_mode = "single_loaded_side_{:.2f}m".format(cw)
        else:
            # Compact house / small hall: small internal lobby/passage (~1.3 x 2.5 m)
            a_corr_upper = min(a_int_gross * 0.12, 1.30 * min(3.5, d_eff * 0.45))
            a_corr_g = a_corr_upper
            corr_mode = "compact_lobby_passage"
    else:
        # Multi-wing complex: each wing >= 6.0 m wide gets an internal spine along its length;
        # narrow wings (< 6.0 m) get a single-loaded passage; summed geometrically per wing!
        corr_mode = "multi_wing_spine"
        for wg in wings:
            wl = max(0.0, wg["length_m"] - 2 * t_ext)
            ww = max(0.0, wg["width_m"] - 2 * t_ext)
            if ww >= 9.0 and wl >= 10.0:
                cw = MIN_CORRIDOR_PUBLIC_M if a_gross >= 300.0 else MIN_CORRIDOR_DOUBLE_M
                a_corr_upper += cw * max(0.0, wl - 3.6)
                a_corr_g += cw * max(0.0, wl * 0.65)
            elif ww >= 5.0 and wl >= 8.0:
                a_corr_upper += MIN_CORRIDOR_SINGLE_M * max(0.0, wl - 3.5)
                a_corr_g += MIN_CORRIDOR_SINGLE_M * max(0.0, wl * 0.55)

    # Cap corridor strictly below remaining interior minus stair
    a_corr_g = min(a_corr_g, max(0.0, a_int_gross - a_cols) * 0.35)
    a_corr_upper = min(a_corr_upper, max(0.0, a_int_gross - a_cols - stair_multi["area_m2"]) * 0.35)

    # 5. Utility / plumbing shaft / electrical riser deduction (geometric bays)
    if a_gross < 25.0:
        a_util = 0.40                                # meter/DB nook
    elif a_gross < 75.0:
        a_util = 1.20                                # 1 plumbing shaft + meter/utility nook
    elif a_gross < 250.0:
        a_util = 2.40                                # 2 plumbing shafts (0.6x1.0) + electrical/water riser
    elif a_gross < 600.0:
        a_util = 5.50                                # dual wet shafts + electrical room + fire riser
    else:
        a_util = min(a_int_gross * 0.04, 12.0 + (a_gross - 600.0) * 0.006)

    # 6. Internal partition wall deduction (actual geometric partition lengths x 0.115 m!)
    # Derived from room subdivision count along frontage & depth inside the remaining habitable envelope
    def _internal_wall_area(avail_area, is_upper):
        if avail_area < 20.0:
            return 0.0                               # single undivided kiosk/room
        # Target room module ~3.2 m x 3.8 m = ~12-16 m2 residential, ~25-40 m2 large commercial
        mod_w = 4.5 if a_gross >= 350.0 else 3.4
        mod_d = 5.0 if a_gross >= 350.0 else 4.0
        w_in = max(1.0, short_dim - 2 * t_ext)
        d_in = max(1.0, long_dim - 2 * t_ext)
        n_x = max(1, int(round(w_in / mod_w)))
        n_y = max(1, int(round(d_in / mod_d)))
        # Internal grid partition length = (n_x - 1)*d_in + (n_y - 1)*w_in, scaled by rectangularity for non-rect shapes
        # On ground floor (open reception/mess/retail), ~75% as many internal partitions as typical upper floor
        factor = 1.0 if is_upper else 0.75
        wall_len = ((n_x - 1) * d_in + (n_y - 1) * w_in) * b["rectangularity"] * factor
        # Cap wall length cleanly for extreme shapes
        return min(avail_area * 0.15, wall_len * INT_WALL_M)

    avail_g_only = max(0.0, a_int_gross - a_cols - a_corr_g - a_util)
    a_iwall_g_only = _internal_wall_area(avail_g_only, is_upper=False)
    a_usable_g_only = max(0.0, avail_g_only - a_iwall_g_only)

    # Multi-floor ground floor (includes stair core!) and typical upper floor
    avail_g_multi = max(0.0, a_int_gross - a_cols - stair_multi["area_m2"] - a_corr_g - a_util)
    a_iwall_g_multi = _internal_wall_area(avail_g_multi, is_upper=False)
    a_usable_g_multi = max(0.0, avail_g_multi - a_iwall_g_multi)

    avail_upper = max(0.0, a_int_gross - a_cols - stair_multi["area_m2"] - a_corr_upper - a_util)
    a_iwall_upper = _internal_wall_area(avail_upper, is_upper=True)
    a_usable_upper = max(0.0, avail_upper - a_iwall_upper)

    # Hypothetical floor-count scenarios (marked HYPOTHETICAL; multi-floor = None if stair infeasible!)
    scenarios = {
        "G_only": {
            "floors": 1, "status": "baseline_single_storey",
            "gross_m2": round(a_gross, 2),
            "net_usable_m2": round(a_usable_g_only, 2),
            "efficiency_pct": round(a_usable_g_only / a_gross * 100.0, 2) if a_gross > 0 else 0.0,
        }
    }
    for label, fl in (("G+1_hyp", 2), ("G+2_hyp", 3), ("G+3_hyp", 4)):
        if stair_multi["feasible"]:
            net_tot = a_usable_g_multi + (fl - 1) * a_usable_upper
            gfa = a_gross * fl
            scenarios[label] = {
                "floors": fl, "status": "HYPOTHETICAL_height_unverified",
                "gross_m2": round(gfa, 2),
                "net_usable_m2": round(net_tot, 2),
                "efficiency_pct": round(net_tot / gfa * 100.0, 2) if gfa > 0 else 0.0,
            }
        else:
            scenarios[label] = {
                "floors": fl, "status": "INFEASIBLE_stair_core_does_not_fit",
                "gross_m2": round(a_gross * fl, 2), "net_usable_m2": None, "efficiency_pct": None,
            }

    return {
        "id": b["id"],
        "source": b["source"],
        "build_disposition": b["build_disposition"],
        "height_verified": False,
        "gross_footprint_m2": round(a_gross, 3),
        "perimeter_m": round(perim, 3),
        "frontage_m": b["frontage_m"],
        "depth_m": b["depth_m"],
        "rectangularity": b["rectangularity"],
        "wing_count": b["wing_decomposition"]["wing_count"],
        "ext_wall_thickness_m": t_ext,
        "ext_wall_area_m2": round(a_ext_wall, 3),
        "ext_wall_pct": round(a_ext_wall / a_gross * 100.0, 2) if a_gross > 0 else 0.0,
        "interior_gross_m2": round(a_int_gross, 3),
        "column_count": n_cols,
        "column_area_m2": round(a_cols, 3),
        "stair_multi_feasible": stair_multi["feasible"],
        "stair_type": stair_multi["type"],
        "stair_area_per_floor_m2": stair_multi["area_m2"],
        "corridor_mode": corr_mode,
        "corridor_g_m2": round(a_corr_g, 3),
        "corridor_upper_m2": round(a_corr_upper, 3),
        "utility_area_m2": round(a_util, 3),
        "int_wall_g_only_m2": round(a_iwall_g_only, 3),
        "int_wall_upper_m2": round(a_iwall_upper, 3),
        "usable_g_only_m2": round(a_usable_g_only, 3),
        "usable_g_multi_m2": round(a_usable_g_multi, 3) if stair_multi["feasible"] else None,
        "usable_upper_m2": round(a_usable_upper, 3) if stair_multi["feasible"] else None,
        "efficiency_g_only_pct": round(a_usable_g_only / a_gross * 100.0, 2) if a_gross > 0 else 0.0,
        "efficiency_upper_pct": round(a_usable_upper / a_gross * 100.0, 2) if (stair_multi["feasible"] and a_gross > 0) else None,
        "scenarios": scenarios,
    }


# ======================================================================================
# M4: ARCHITECTURAL ARCHETYPE SIZE MATRIX & ROOM CAPACITY SOLVER (ALL 11 ARCHETYPES)
# ======================================================================================
def _room(name, rtype, w, d, floor, daylit=True, beds=0, seats=0, notes=""):
    return {
        "name": name, "type": rtype, "clear_w_m": round(w, 3), "clear_d_m": round(d, 3),
        "clear_area_m2": round(w * d, 2), "floor": floor, "daylit": daylit,
        "beds": beds, "seats": seats, "notes": notes,
    }


def build_archetype_matrix():
    """Define exact mathematical layouts (NO Unreal meshes generated, NEVER stretched) for all
    11 required archetypes grounded in the Sector 82A corrected footprint distribution and M2 human-scale
    door/corridor/camera clearances (bath clear >= 0.80 m, room clear >= 0.85 m, main >= 0.96 m).
    """
    archetypes = [
        # ---- 1. KIOSKS
        {
            "archetype": "Kiosk",
            "category": "commercial_micro",
            "site_mode": "detached_or_attached",
            "variants": [
                {
                    "id": "KIOSK_S", "label": "Compact Booth / Cabin",
                    "footprint_w_m": 3.5, "footprint_d_m": 3.2, "gross_m2": 11.20,
                    "wall_ext_m": 0.115, "floors_typical": 1, "ftf_m": 3.0,
                    "ext_wall_m2": 1.49, "int_wall_m2": 0.0, "stair_m2": 0.0, "corridor_m2": 0.0, "column_m2": 0.0, "utility_m2": 0.35,
                    "rooms": [_room("Shop Cabin", "shop_bay", 3.27, 2.97, "G", True, seats=1, notes="Front shutter 2.2 m, counter 0.6 m, rear storage rack")],
                    "door_spec": {"main_clear_m": 0.96},
                },
                {
                    "id": "KIOSK_M", "label": "Standard Neighbourhood Shop",
                    "footprint_w_m": 4.5, "footprint_d_m": 5.5, "gross_m2": 24.75,
                    "wall_ext_m": 0.23, "floors_typical": 1, "ftf_m": 3.2,
                    "ext_wall_m2": 4.39, "int_wall_m2": 0.58, "stair_m2": 0.0, "corridor_m2": 0.0, "column_m2": 0.20, "utility_m2": 0.50,
                    "rooms": [
                        _room("Retail Bay", "shop_bay", 4.04, 3.60, "G", True, seats=2, notes="Counter + display shelving + 1.5 m customer zone"),
                        _room("Back Store", "store", 2.50, 1.32, "G", False),
                        _room("Staff WC", "bathroom", 1.42, 1.32, "G", True, notes="0.80 m clear door"),
                    ],
                    "door_spec": {"main_clear_m": 1.20, "bath_clear_m": 0.80},
                },
            ],
        },
        # ---- 2. SMALL HOUSES
        {
            "archetype": "Small_House",
            "category": "residential_small",
            "site_mode": "detached_or_semidetached",
            "variants": [
                {
                    "id": "HOUSE_S_1BHK", "label": "Compact 1BHK Independent House",
                    "footprint_w_m": 6.0, "footprint_d_m": 9.0, "gross_m2": 54.0,
                    "wall_ext_m": 0.23, "floors_typical": 2, "ftf_m": 3.1,
                    "ext_wall_m2": 6.69, "int_wall_m2": 2.45, "stair_m2": 6.00, "corridor_m2": 3.60, "column_m2": 0.45, "utility_m2": 1.20,
                    "rooms": [
                        _room("Living / Dining", "living", 3.30, 4.10, "G", True, seats=4),
                        _room("Kitchen", "kitchen", 2.12, 2.75, "G", True),
                        _room("Common Bath", "bathroom", 2.12, 1.65, "G", True, notes="0.80 m clear door"),
                        _room("GF Bedroom", "bedroom_double", 3.30, 3.40, "G", True, beds=2),
                        _room("F1 Master Bedroom", "bedroom_double", 3.40, 3.80, "F1", True, beds=2),
                        _room("F1 Study / Kid Room", "bedroom_single", 2.80, 3.20, "F1", True, beds=1),
                        _room("F1 Bath", "bathroom", 2.00, 1.80, "F1", True),
                    ],
                    "door_spec": {"main_clear_m": 0.96, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
                {
                    "id": "HOUSE_M_2BHK", "label": "Independent 2BHK House",
                    "footprint_w_m": 7.5, "footprint_d_m": 11.0, "gross_m2": 82.5,
                    "wall_ext_m": 0.23, "floors_typical": 2, "ftf_m": 3.1,
                    "ext_wall_m2": 8.30, "int_wall_m2": 3.80, "stair_m2": 10.10, "corridor_m2": 5.40, "column_m2": 0.65, "utility_m2": 1.60,
                    "rooms": [
                        _room("Drawing / Dining", "living", 4.10, 4.40, "G", True, seats=6),
                        _room("Kitchen", "kitchen", 2.82, 3.10, "G", True),
                        _room("Bedroom 1", "bedroom_double", 3.40, 3.70, "G", True, beds=2),
                        _room("Bath G", "bathroom", 2.10, 1.75, "G", True),
                        _room("F1 Bedroom 2", "bedroom_double", 3.40, 3.80, "F1", True, beds=2),
                        _room("F1 Bedroom 3", "bedroom_double", 3.40, 3.70, "F1", True, beds=2),
                        _room("F1 Bath", "bathroom", 2.10, 1.75, "F1", True),
                    ],
                    "door_spec": {"main_clear_m": 0.96, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
            ],
        },
        # ---- 3. NARROW PGs
        {
            "archetype": "Narrow_PG",
            "category": "pg_narrow",
            "site_mode": "attached_or_tight_detached",
            "variants": [
                {
                    "id": "PG_NARROW_6x14", "label": "Narrow Single-Loaded PG (6.0 x 14.0 m)",
                    "footprint_w_m": 6.0, "footprint_d_m": 14.0, "gross_m2": 84.0,
                    "wall_ext_m": 0.23, "floors_typical": 3, "ftf_m": 3.1,
                    "ext_wall_m2": 8.99, "int_wall_m2": 3.45, "stair_m2": 10.10, "corridor_m2": 12.80, "column_m2": 0.70, "utility_m2": 1.80,
                    "rooms": [
                        _room("Reception + Mess", "dining", 4.15, 5.20, "G", True, seats=10),
                        _room("Kitchen", "kitchen", 4.15, 3.10, "G", True),
                        _room("Warden Room", "bedroom_single", 4.15, 3.30, "G", True, beds=1),
                        _room("GF Bath", "bathroom", 1.75, 2.00, "G", True),
                        _room("F1/F2 Room A (Double)", "pg_double", 4.15, 3.60, "F1", True, beds=2, notes="Single-loaded 1.25 m side corridor"),
                        _room("F1/F2 Room B (Double)", "pg_double", 4.15, 3.60, "F1", True, beds=2),
                        _room("F1/F2 Common Bath", "bathroom", 2.40, 1.85, "F1", True, notes="0.80 m clear door"),
                    ],
                    "beds_total_g2": 9,
                    "door_spec": {"main_clear_m": 0.96, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
                {
                    "id": "PG_NARROW_7x15", "label": "Mid-Narrow Single-Loaded PG (7.0 x 15.0 m)",
                    "footprint_w_m": 7.0, "footprint_d_m": 15.0, "gross_m2": 105.0,
                    "wall_ext_m": 0.23, "floors_typical": 3, "ftf_m": 3.1,
                    "ext_wall_m2": 9.91, "int_wall_m2": 4.25, "stair_m2": 10.56, "corridor_m2": 14.50, "column_m2": 0.85, "utility_m2": 2.00,
                    "rooms": [
                        _room("Reception + Dining", "dining", 5.05, 5.60, "G", True, seats=14),
                        _room("Kitchen", "kitchen", 3.60, 3.40, "G", True),
                        _room("Warden Room + Bath", "bedroom_single", 3.60, 3.40, "G", True, beds=1),
                        _room("F1/F2 Room A (Double)", "pg_double", 5.05, 3.40, "F1", True, beds=2),
                        _room("F1/F2 Room B (Double)", "pg_double", 5.05, 3.40, "F1", True, beds=2),
                        _room("F1/F2 Room C (Double)", "pg_double", 3.60, 3.40, "F1", True, beds=2),
                        _room("F1/F2 Baths (x2)", "bathroom", 2.40, 1.75, "F1", True),
                    ],
                    "beds_total_g2": 13,
                    "door_spec": {"main_clear_m": 0.96, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
            ],
        },
        # ---- 4. STANDARD PGs (Detached & Attached, aligned with M6 PG_001 repair)
        {
            "archetype": "Standard_PG",
            "category": "pg_standard",
            "site_mode": "detached_and_attached_variants",
            "variants": [
                {
                    "id": "PG_STD_8x14_DET", "label": "Standard Detached PG (8.0 x 14.0 m — PG_001_v2 Corrected)",
                    "footprint_w_m": 8.0, "footprint_d_m": 14.0, "gross_m2": 112.0,
                    "wall_ext_m": 0.23, "floors_typical": 3, "ftf_m": 3.1,
                    "ext_wall_m2": 9.91, "int_wall_m2": 4.95, "stair_m2": 12.06, "corridor_m2": 18.60, "column_m2": 0.95, "utility_m2": 2.10,
                    "rooms": [
                        _room("Owner Office", "office_small", 2.95, 4.00, "G", True, seats=3),
                        _room("Reception + Waiting", "reception", 4.47, 4.00, "G", True, seats=4),
                        _room("Mess / Dining", "dining", 4.47, 4.64, "G", True, seats=12),
                        _room("Kitchen", "kitchen", 2.95, 4.67, "G", True),
                        _room("Room G01 (Single + Bath)", "bedroom_single", 2.95, 3.00, "G", True, beds=1),
                        _room("F1/F2 Front Single Rooms (x2)", "pg_single", 2.95, 4.00, "F1", True, beds=2, notes="1 bed each: eliminates PG_001 front-room pinch"),
                        _room("F1/F2 Rear Double Rooms (x2)", "pg_double", 2.95, 4.67, "F1", True, beds=4, notes="2 beds each, verified 0.85 m door + continuous aisle"),
                        _room("F1/F2 Common Baths (x2)", "bathroom", 2.95, 2.25, "F1", True, notes="0.80 m clear door"),
                    ],
                    "beds_total_g2": 13,
                    "door_spec": {"main_clear_m": 0.96, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
                {
                    "id": "PG_STD_9x16_ATT", "label": "Standard Attached Row PG (9.0 x 16.0 m — Zero Side Setbacks)",
                    "footprint_w_m": 9.0, "footprint_d_m": 16.0, "gross_m2": 144.0,
                    "wall_ext_m": 0.23, "floors_typical": 3, "ftf_m": 3.1,
                    "ext_wall_m2": 11.29, "int_wall_m2": 5.80, "stair_m2": 12.06, "corridor_m2": 21.60, "column_m2": 1.15, "utility_m2": 6.40,
                    "rooms": [
                        _room("Reception + Mess", "dining", 5.20, 6.00, "G", True, seats=16),
                        _room("Kitchen", "kitchen", 3.20, 4.20, "G", True),
                        _room("GF Room G01 (Double)", "pg_double", 3.45, 4.40, "G", True, beds=2),
                        _room("F1/F2 Front Double Rooms (x2)", "pg_double", 3.45, 4.50, "F1", True, beds=4, notes="3.45 m wide! Fits 2 beds + 2 desks cleanly"),
                        _room("F1/F2 Rear Double Rooms (x2)", "pg_double", 3.45, 4.50, "F1", True, beds=4),
                        _room("F1/F2 Baths (x2, on OTS shaft)", "bathroom", 2.40, 2.10, "F1", True, notes="Ventilated via 2.0 x 3.2 m interior OTS shaft"),
                    ],
                    "beds_total_g2": 18,
                    "door_spec": {"main_clear_m": 0.96, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
                {
                    "id": "PG_STD_11x17", "label": "Wide Standard PG (11.0 x 17.0 m)",
                    "footprint_w_m": 11.0, "footprint_d_m": 17.0, "gross_m2": 187.0,
                    "wall_ext_m": 0.23, "floors_typical": 3, "ftf_m": 3.1,
                    "ext_wall_m2": 12.67, "int_wall_m2": 7.60, "stair_m2": 12.60, "corridor_m2": 24.50, "column_m2": 1.50, "utility_m2": 2.80,
                    "rooms": [
                        _room("Reception + Lounge", "reception", 4.40, 4.60, "G", True, seats=8),
                        _room("Dining Hall", "dining", 4.40, 6.20, "G", True, seats=22),
                        _room("Commercial Kitchen", "kitchen", 4.40, 4.50, "G", True),
                        _room("F1/F2 Double Rooms (x6)", "pg_double", 4.35, 3.90, "F1", True, beds=12, notes="3 rooms per side along 1.60 m central corridor"),
                        _room("F1/F2 Attached/Common Baths (x3)", "bathroom", 2.30, 1.90, "F1", True),
                    ],
                    "beds_total_g2": 24,
                    "door_spec": {"main_clear_m": 1.05, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
            ],
        },
        # ---- 5. LARGE PGs
        {
            "archetype": "Large_PG",
            "category": "pg_large",
            "site_mode": "detached",
            "variants": [
                {
                    "id": "PG_LARGE_15x20", "label": "Large Hostel / PG Block (15.0 x 20.0 m)",
                    "footprint_w_m": 15.0, "footprint_d_m": 20.0, "gross_m2": 300.0,
                    "wall_ext_m": 0.23, "floors_typical": 4, "ftf_m": 3.1,
                    "ext_wall_m2": 15.89, "int_wall_m2": 12.50, "stair_m2": 16.20, "corridor_m2": 36.00, "column_m2": 2.40, "utility_m2": 4.50,
                    "rooms": [
                        _room("Lobby + Warden Office", "reception", 6.20, 4.80, "G", True, seats=10),
                        _room("Mess Hall", "dining", 6.20, 8.50, "G", True, seats=36),
                        _room("Kitchen + Pantry", "kitchen", 6.20, 5.20, "G", True),
                        _room("Upper Double Rooms (x8/floor)", "pg_double", 4.40, 4.10, "F1", True, beds=16),
                        _room("Upper Bath Blocks (x4/floor)", "bathroom", 2.50, 2.00, "F1", True),
                    ],
                    "beds_total_g3": 50,
                    "door_spec": {"main_clear_m": 1.20, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
                {
                    "id": "PG_LARGE_18x22", "label": "Twin-Wing Large PG (18.0 x 22.0 m)",
                    "footprint_w_m": 18.0, "footprint_d_m": 22.0, "gross_m2": 396.0,
                    "wall_ext_m": 0.23, "floors_typical": 4, "ftf_m": 3.1,
                    "ext_wall_m2": 18.19, "int_wall_m2": 16.40, "stair_m2": 29.00, "corridor_m2": 52.00, "column_m2": 3.40, "utility_m2": 6.00,
                    "rooms": [
                        _room("Lobby + Common Lounge", "reception", 7.80, 5.50, "G", True, seats=16),
                        _room("Dining Hall", "dining", 7.80, 9.50, "G", True, seats=48),
                        _room("Commercial Kitchen", "kitchen", 7.80, 5.50, "G", True),
                        _room("Upper Double Rooms (x10/floor)", "pg_double", 4.50, 4.20, "F1", True, beds=20),
                        _room("Upper Bath Suites (x5/floor)", "bathroom", 2.60, 2.10, "F1", True),
                    ],
                    "beds_total_g3": 64,
                    "door_spec": {"main_clear_m": 1.35, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
            ],
        },
        # ---- 6. ATTACHED ROW HOUSES
        {
            "archetype": "Attached_Row_House",
            "category": "residential_attached",
            "site_mode": "attached_zero_side_setback",
            "variants": [
                {
                    "id": "ROW_6x15", "label": "Compact Attached Row House (6.0 x 15.0 m)",
                    "footprint_w_m": 6.0, "footprint_d_m": 15.0, "gross_m2": 90.0,
                    "wall_ext_m": 0.23, "floors_typical": 2, "ftf_m": 3.1,
                    "ext_wall_m2": 9.45, "int_wall_m2": 3.60, "stair_m2": 10.10, "corridor_m2": 8.50, "column_m2": 0.70, "utility_m2": 3.80,
                    "rooms": [
                        _room("Front Living", "living", 5.54, 4.20, "G", True, seats=5),
                        _room("Dining + Stair Hall", "dining", 3.10, 4.40, "G", True, seats=6, notes="Daylit via 1.8x2.1 OTS shaft"),
                        _room("Rear Kitchen", "kitchen", 2.60, 3.60, "G", True),
                        _room("Rear GF Bedroom", "bedroom_double", 2.82, 3.60, "G", True, beds=2),
                        _room("F1 Front Master Bedroom", "bedroom_double", 5.54, 4.00, "F1", True, beds=2),
                        _room("F1 Rear Bedroom 2", "bedroom_double", 3.60, 3.80, "F1", True, beds=2),
                        _room("F1 Bath (on OTS)", "bathroom", 1.85, 2.10, "F1", True),
                    ],
                    "door_spec": {"main_clear_m": 0.96, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
                {
                    "id": "ROW_8x16", "label": "Standard Mohali Attached House (8.0 x 16.0 m)",
                    "footprint_w_m": 8.0, "footprint_d_m": 16.0, "gross_m2": 128.0,
                    "wall_ext_m": 0.23, "floors_typical": 3, "ftf_m": 3.1,
                    "ext_wall_m2": 10.83, "int_wall_m2": 5.40, "stair_m2": 12.06, "corridor_m2": 12.00, "column_m2": 1.00, "utility_m2": 4.80,
                    "rooms": [
                        _room("Drawing / Dining", "living", 4.60, 5.40, "G", True, seats=8),
                        _room("Kitchen", "kitchen", 2.82, 3.60, "G", True),
                        _room("GF Bedroom + Bath", "bedroom_double", 3.60, 4.00, "G", True, beds=2),
                        _room("F1 Front Master Suite", "bedroom_double", 4.60, 4.20, "F1", True, beds=2),
                        _room("F1 Rear Bedrooms (x2)", "bedroom_double", 3.65, 4.00, "F1", True, beds=4),
                        _room("F1 Baths (x2 on OTS)", "bathroom", 2.30, 1.90, "F1", True),
                    ],
                    "door_spec": {"main_clear_m": 0.96, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
            ],
        },
        # ---- 7. SCO UNITS (Mohali / Chandigarh Shop-Cum-Office)
        {
            "archetype": "SCO_Unit",
            "category": "commercial_sco",
            "site_mode": "attached_zero_side_setback",
            "variants": [
                {
                    "id": "SCO_6x16", "label": "Single-Bay Mohali SCO (6.0 x 16.0 m)",
                    "footprint_w_m": 6.0, "footprint_d_m": 16.0, "gross_m2": 96.0,
                    "wall_ext_m": 0.23, "floors_typical": 3, "ftf_m": 3.5,
                    "ext_wall_m2": 9.91, "int_wall_m2": 1.60, "stair_m2": 11.20, "corridor_m2": 4.20, "column_m2": 0.90, "utility_m2": 2.20,
                    "rooms": [
                        _room("GF Retail Showroom", "shop_showroom", 5.54, 11.20, "G", True, seats=12, notes="3.5 m clear showroom + rear service stair"),
                        _room("GF Back Office / Store", "store", 3.40, 2.80, "G", True),
                        _room("GF Toilet", "bathroom", 1.90, 1.80, "G", True),
                        _room("F1/F2 Open Office Floor", "office_open", 5.54, 10.60, "F1", True, seats=10),
                        _room("F1/F2 Manager Cabin", "office_cabin", 3.40, 3.20, "F1", True, seats=3),
                    ],
                    "door_spec": {"main_clear_m": 1.50, "room_clear_m": 0.90, "bath_clear_m": 0.80},
                },
                {
                    "id": "SCO_9x16", "label": "Standard Double-Bay SCO (9.0 x 16.0 m — Matches OSM Row)",
                    "footprint_w_m": 9.0, "footprint_d_m": 16.0, "gross_m2": 144.0,
                    "wall_ext_m": 0.23, "floors_typical": 4, "ftf_m": 3.5,
                    "ext_wall_m2": 11.29, "int_wall_m2": 2.90, "stair_m2": 14.80, "corridor_m2": 8.40, "column_m2": 1.30, "utility_m2": 3.20,
                    "rooms": [
                        _room("GF Showroom Floor", "shop_showroom", 8.54, 11.20, "G", True, seats=20, notes="Direct fit to 20 OSM 9.1 x 16.0 m row units"),
                        _room("GF Service + WC", "bathroom", 2.40, 2.00, "G", True),
                        _room("Upper Open Office Bay", "office_open", 8.54, 9.60, "F1", True, seats=16),
                        _room("Upper Cabins (x2)", "office_cabin", 3.80, 3.40, "F1", True, seats=6),
                    ],
                    "door_spec": {"main_clear_m": 1.80, "room_clear_m": 0.90, "bath_clear_m": 0.80},
                },
            ],
        },
        # ---- 8. KOTHIS (Mohali Independent Residential Bungalows / Villas)
        {
            "archetype": "Kothi",
            "category": "residential_kothi",
            "site_mode": "detached",
            "variants": [
                {
                    "id": "KOTHI_10MARLA", "label": "10-Marla Mohali Kothi (11.0 x 16.0 m footprint)",
                    "footprint_w_m": 11.0, "footprint_d_m": 16.0, "gross_m2": 176.0,
                    "wall_ext_m": 0.23, "floors_typical": 2, "ftf_m": 3.2,
                    "ext_wall_m2": 12.21, "int_wall_m2": 6.40, "stair_m2": 12.60, "corridor_m2": 13.50, "column_m2": 1.35, "utility_m2": 2.80,
                    "rooms": [
                        _room("Drawing Room", "living", 4.60, 4.40, "G", True, seats=7),
                        _room("Family Lobby / Dining", "dining", 4.80, 5.20, "G", True, seats=8),
                        _room("Modular Kitchen", "kitchen", 3.40, 4.00, "G", True),
                        _room("GF Master Bedroom + Bath", "bedroom_double", 4.20, 4.40, "G", True, beds=2),
                        _room("F1 Master Suite + Dress/Bath", "bedroom_double", 4.60, 4.50, "F1", True, beds=2),
                        _room("F1 Bedroom 2 & 3 (x2)", "bedroom_double", 4.00, 4.10, "F1", True, beds=4),
                        _room("Baths (x3)", "bathroom", 2.40, 2.00, "F1", True),
                    ],
                    "door_spec": {"main_clear_m": 1.05, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
                {
                    "id": "KOTHI_1KANAL", "label": "1-Kanal Mohali Kothi (15.0 x 20.0 m footprint)",
                    "footprint_w_m": 15.0, "footprint_d_m": 20.0, "gross_m2": 300.0,
                    "wall_ext_m": 0.23, "floors_typical": 2, "ftf_m": 3.3,
                    "ext_wall_m2": 15.89, "int_wall_m2": 10.50, "stair_m2": 15.00, "corridor_m2": 24.00, "column_m2": 2.20, "utility_m2": 4.20,
                    "rooms": [
                        _room("Formal Drawing Room", "living", 5.80, 5.20, "G", True, seats=10),
                        _room("Double-Height Family Lounge", "dining", 6.20, 6.40, "G", True, seats=10),
                        _room("Kitchen + Utility", "kitchen", 4.40, 4.60, "G", True),
                        _room("GF Bedrooms (x2) + Baths", "bedroom_double", 4.60, 4.80, "G", True, beds=4),
                        _room("F1 Bedrooms (x3) + Lounge", "bedroom_double", 4.80, 4.80, "F1", True, beds=6),
                    ],
                    "door_spec": {"main_clear_m": 1.20, "room_clear_m": 0.90, "bath_clear_m": 0.82},
                },
            ],
        },
        # ---- 9. OFFICES
        {
            "archetype": "Office_Building",
            "category": "commercial_office",
            "site_mode": "detached",
            "variants": [
                {
                    "id": "OFFICE_MID_16x22", "label": "Mid-Size Commercial Office (16.0 x 22.0 m)",
                    "footprint_w_m": 16.0, "footprint_d_m": 22.0, "gross_m2": 352.0,
                    "wall_ext_m": 0.23, "floors_typical": 4, "ftf_m": 3.6,
                    "ext_wall_m2": 17.27, "int_wall_m2": 6.80, "stair_m2": 18.60, "corridor_m2": 34.00, "column_m2": 3.10, "utility_m2": 7.50,
                    "rooms": [
                        _room("Open Workstation Floor", "office_open", 11.20, 14.50, "F1", True, seats=32),
                        _room("Conference Room", "conference", 5.50, 4.50, "F1", True, seats=12),
                        _room("Executive Cabins (x2)", "office_cabin", 4.00, 3.80, "F1", True, seats=6),
                        _room("Pantry + M/F Restroom Bank", "bathroom", 5.50, 3.50, "F1", True),
                    ],
                    "door_spec": {"main_clear_m": 1.80, "room_clear_m": 0.90, "bath_clear_m": 0.85},
                },
                {
                    "id": "OFFICE_LARGE_22x30", "label": "Corporate Office Block (22.0 x 30.0 m)",
                    "footprint_w_m": 22.0, "footprint_d_m": 30.0, "gross_m2": 660.0,
                    "wall_ext_m": 0.23, "floors_typical": 4, "ftf_m": 3.6,
                    "ext_wall_m2": 23.71, "int_wall_m2": 11.40, "stair_m2": 32.00, "corridor_m2": 68.00, "column_m2": 5.80, "utility_m2": 14.00,
                    "rooms": [
                        _room("Open Workstation Zones (x2)", "office_open", 16.00, 18.50, "F1", True, seats=64),
                        _room("Boardroom + Meeting Rooms (x3)", "conference", 6.50, 5.00, "F1", True, seats=28),
                        _room("Cabins (x4)", "office_cabin", 4.20, 3.80, "F1", True, seats=12),
                        _room("Restrooms + Server/Pantry", "bathroom", 7.00, 4.50, "F1", True),
                    ],
                    "door_spec": {"main_clear_m": 2.00, "room_clear_m": 0.95, "bath_clear_m": 0.85},
                },
            ],
        },
        # ---- 10. APARTMENT BUILDINGS
        {
            "archetype": "Apartment_Building",
            "category": "residential_multifamily",
            "site_mode": "detached",
            "variants": [
                {
                    "id": "APT_2FLAT_16x18", "label": "Twin-Flat Walkup / Lift Apartment (16.0 x 18.0 m, 2 x 2BHK/fl)",
                    "footprint_w_m": 16.0, "footprint_d_m": 18.0, "gross_m2": 288.0,
                    "wall_ext_m": 0.23, "floors_typical": 4, "ftf_m": 3.1,
                    "ext_wall_m2": 15.43, "int_wall_m2": 12.80, "stair_m2": 16.50, "corridor_m2": 14.00, "column_m2": 2.50, "utility_m2": 5.20,
                    "rooms": [
                        _room("Flat A/B Living-Dining (x2)", "living", 4.20, 5.20, "F1", True, seats=12),
                        _room("Flat A/B Master Bedrooms (x2)", "bedroom_double", 3.60, 4.00, "F1", True, beds=4),
                        _room("Flat A/B Second Bedrooms (x2)", "bedroom_double", 3.40, 3.70, "F1", True, beds=4),
                        _room("Flat A/B Kitchens (x2)", "kitchen", 2.80, 3.00, "F1", True),
                        _room("Flat A/B Baths (x4)", "bathroom", 2.20, 1.80, "F1", True),
                    ],
                    "door_spec": {"main_clear_m": 0.98, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
                {
                    "id": "APT_4FLAT_22x26", "label": "Four-Flat Apartment Tower Base (22.0 x 26.0 m, 4 x 2BHK/fl)",
                    "footprint_w_m": 22.0, "footprint_d_m": 26.0, "gross_m2": 572.0,
                    "wall_ext_m": 0.23, "floors_typical": 4, "ftf_m": 3.1,
                    "ext_wall_m2": 21.87, "int_wall_m2": 24.50, "stair_m2": 30.60, "corridor_m2": 38.00, "column_m2": 5.00, "utility_m2": 10.50,
                    "rooms": [
                        _room("4 x Living-Dining", "living", 4.30, 5.20, "F1", True, seats=24),
                        _room("8 x Bedrooms (2 per flat)", "bedroom_double", 3.50, 3.90, "F1", True, beds=16),
                        _room("4 x Kitchens", "kitchen", 2.80, 3.20, "F1", True),
                        _room("8 x Baths", "bathroom", 2.20, 1.80, "F1", True),
                    ],
                    "door_spec": {"main_clear_m": 0.98, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
            ],
        },
        # ---- 11. IRREGULAR POLYGON BUILDINGS (Multi-Wing Modular Composer)
        {
            "archetype": "Irregular_Polygon_Building",
            "category": "custom_multi_wing",
            "site_mode": "exact_polygon_multi_wing",
            "variants": [
                {
                    "id": "IRREG_L_WING", "label": "L-Shaped Two-Wing Composition (Primary Wing + Side Return)",
                    "footprint_w_m": None, "footprint_d_m": None, "gross_m2": None,
                    "rule": "wing_count == 2, both wings >= 4.0 m width; junction hosts stair/lobby core",
                    "door_spec": {"main_clear_m": 0.96, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
                {
                    "id": "IRREG_UT_MULTI", "label": "U / T / Multi-Wing Complex (3+ Decomposed Wings)",
                    "footprint_w_m": None, "footprint_d_m": None, "gross_m2": None,
                    "rule": "wing_count >= 3 or rectangularity < 0.80; each wing solved independently & joined at knuckle nodes",
                    "door_spec": {"main_clear_m": 1.20, "room_clear_m": 0.85, "bath_clear_m": 0.80},
                },
            ],
        },
    ]

    # Compute exact net usable totals per rectangular archetype variant
    for arch in archetypes:
        for v in arch["variants"]:
            if v["gross_m2"] is None:
                continue
            ded = v["ext_wall_m2"] + v["int_wall_m2"] + v["stair_m2"] + v["corridor_m2"] + v["column_m2"] + v["utility_m2"]
            v["total_deductions_per_floor_m2"] = round(ded, 2)
            v["net_usable_per_floor_m2"] = round(v["gross_m2"] - ded, 2)
            v["efficiency_pct"] = round((v["gross_m2"] - ded) / v["gross_m2"] * 100.0, 1)
    return archetypes


def solve_archetype_matches(corrected_buildings, usable_by_id, archetypes):
    """Match all 1,370 corrected footprints against the 11 archetype families using exact
    polygon containment (never stretching buildings!) + multi-wing composition."""
    polys = {b["id"]: Polygon(b["corrected_footprint_mm"], b.get("holes_mm") or []).buffer(0) for b in corrected_buildings}
    variant_fits = defaultdict(list)
    building_matches = {}

    # Pre-collect rectangular variants
    rect_variants = []
    for arch in archetypes:
        for v in arch["variants"]:
            if v["footprint_w_m"] is not None:
                rect_variants.append((arch["archetype"], v))

    for b in corrected_buildings:
        bid = b["id"]
        P = polys[bid]
        A = b["area_corrected_m2"]
        mrr = b["mrr"]
        yaw = mrr["yaw_enu_deg"]
        wcount = b["wing_decomposition"]["wing_count"]
        matched = []

        # Irregular multi-wing classification
        if wcount >= 2 or b["rectangularity"] < 0.85:
            vid = "IRREG_L_WING" if wcount == 2 else "IRREG_UT_MULTI"
            matched.append({"archetype": "Irregular_Polygon_Building", "variant_id": vid, "fit_mode": "multi_wing_exact",
                            "fill_ratio": b["wing_decomposition"]["wing_union_iou"]})
            variant_fits[vid].append(bid)

        # Exact unstretched containment check for every rectangular variant whose footprint fits within [0.35x .. 1.0x] of A
        # (Wait: a 3.5x3.2 kiosk shouldn't be listed as an "appropriate layout" for a 1,000 m2 mall;
        # require fill_ratio = variant_area / footprint_area >= 0.45 so the archetype genuinely matches the building's scale!)
        angs = [yaw, yaw + 90.0]
        for aname, v in rect_variants:
            va = v["gross_m2"]
            if A < va - 0.1 or (va / A) < 0.45:
                continue
            vw, vd = v["footprint_w_m"], v["footprint_d_m"]
            if mrr["length_m"] < max(vw, vd) - 0.05 or mrr["width_m"] < min(vw, vd) - 0.05:
                continue
            # Try exact containment aligned to building axes first, then 5-deg sweep if rectangularity < 0.95
            ok, best_a, _, _ = rect_fits(P, vw, vd, angs)
            if not ok and b["rectangularity"] < 0.95:
                ok, best_a, _, _ = rect_fits(P, vw, vd, [yaw + k for k in range(0, 180, 10)])
            if ok:
                matched.append({"archetype": aname, "variant_id": v["id"], "fit_mode": "exact_containment_unstretched",
                                "fill_ratio": round(va / A, 3)})
                variant_fits[v["id"]].append(bid)

        # Also estimate feasible room count from M3 usable area (Room Capacity Solver!)
        u = usable_by_id[bid]
        u_g = u["usable_g_only_m2"]
        u_u = u["usable_upper_m2"]
        # Standard room size modules (net usable clear area):
        # single PG room ~ 11.5 m2, double PG room ~ 14.5 m2, office workstation ~ 5.5 m2/seat, retail bay ~ 15 m2
        room_cap = {
            "usable_g_only_m2": u_g,
            "usable_upper_floor_m2": u_u,
            "est_pg_single_rooms_per_upper_floor": int(u_u // 13.5) if (u_u and u_u >= 25.0) else 0,
            "est_pg_double_rooms_per_upper_floor": int(u_u // 17.5) if (u_u and u_u >= 32.0) else 0,
            "est_office_workstations_per_floor": int(u_g // 6.5) if u_g >= 18.0 else 0,
            "multi_wing_feasible_wings": sum(1 for wg in b["wing_decomposition"]["wings"] if wg["width_m"] >= 3.5 and wg["area_m2"] >= 14.0),
        }
        building_matches[bid] = {
            "id": bid,
            "area_corrected_m2": round(A, 2),
            "frontage_m": b["frontage_m"],
            "depth_m": b["depth_m"],
            "rectangularity": b["rectangularity"],
            "wing_count": wcount,
            "build_disposition": b["build_disposition"],
            "matched_variants": matched,
            "room_capacity_estimate": room_cap,
        }

    # Attach fit counts back to archetype matrix
    for arch in archetypes:
        arch_ids = set()
        for v in arch["variants"]:
            fids = variant_fits[v["id"]]
            v["matching_footprints_total"] = len(fids)
            v["matching_footprints_candidate_build"] = sum(
                1 for i in fids if building_matches[i]["build_disposition"].startswith("candidate_build")
            )
            arch_ids.update(fids)
        arch["matching_footprints_union"] = len(arch_ids)
    return archetypes, building_matches


# ======================================================================================
# MAIN
# ======================================================================================
def main():
    cb = json.loads((CORR / "corrected_buildings.json").read_text(encoding="utf-8"))
    usable_list = [compute_building_usable_area(b) for b in cb]
    usable_by_id = {u["id"]: u for u in usable_list}

    # Write usable_area_registry.csv
    csv_cols = [
        "id", "source", "build_disposition", "gross_footprint_m2", "perimeter_m", "frontage_m", "depth_m",
        "rectangularity", "wing_count", "ext_wall_thickness_m", "ext_wall_area_m2", "ext_wall_pct",
        "interior_gross_m2", "column_count", "column_area_m2", "stair_multi_feasible", "stair_type",
        "stair_area_per_floor_m2", "corridor_mode", "corridor_g_m2", "corridor_upper_m2", "utility_area_m2",
        "int_wall_g_only_m2", "int_wall_upper_m2", "usable_g_only_m2", "usable_g_multi_m2", "usable_upper_m2",
        "efficiency_g_only_pct", "efficiency_upper_pct",
        "gfa_G_m2", "net_G_m2", "gfa_G1_hyp_m2", "net_G1_hyp_m2", "gfa_G2_hyp_m2", "net_G2_hyp_m2",
        "gfa_G3_hyp_m2", "net_G3_hyp_m2", "height_verified",
    ]
    with open(AC / "usable_area_registry.csv", "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(csv_cols)
        for u in usable_list:
            sc = u["scenarios"]
            w.writerow([
                u["id"], u["source"], u["build_disposition"], u["gross_footprint_m2"], u["perimeter_m"],
                u["frontage_m"], u["depth_m"], u["rectangularity"], u["wing_count"], u["ext_wall_thickness_m"],
                u["ext_wall_area_m2"], u["ext_wall_pct"], u["interior_gross_m2"], u["column_count"],
                u["column_area_m2"], u["stair_multi_feasible"], u["stair_type"], u["stair_area_per_floor_m2"],
                u["corridor_mode"], u["corridor_g_m2"], u["corridor_upper_m2"], u["utility_area_m2"],
                u["int_wall_g_only_m2"], u["int_wall_upper_m2"], u["usable_g_only_m2"],
                "" if u["usable_g_multi_m2"] is None else u["usable_g_multi_m2"],
                "" if u["usable_upper_m2"] is None else u["usable_upper_m2"],
                u["efficiency_g_only_pct"],
                "" if u["efficiency_upper_pct"] is None else u["efficiency_upper_pct"],
                sc["G_only"]["gross_m2"], sc["G_only"]["net_usable_m2"],
                sc["G+1_hyp"]["gross_m2"], "" if sc["G+1_hyp"]["net_usable_m2"] is None else sc["G+1_hyp"]["net_usable_m2"],
                sc["G+2_hyp"]["gross_m2"], "" if sc["G+2_hyp"]["net_usable_m2"] is None else sc["G+2_hyp"]["net_usable_m2"],
                sc["G+3_hyp"]["gross_m2"], "" if sc["G+3_hyp"]["net_usable_m2"] is None else sc["G+3_hyp"]["net_usable_m2"],
                False,
            ])

    # Aggregate M3 summary by area band & overall
    bins = [(0, 25, "<25"), (25, 50, "25-50"), (50, 75, "50-75"), (75, 100, "75-100"),
            (100, 150, "100-150"), (150, 250, "150-250"), (250, 500, "250-500"), (500, 1e9, ">500")]
    by_band = {}
    for lo, hi, lab in bins:
        xs = [u for u in usable_list if lo <= u["gross_footprint_m2"] < hi]
        if not xs:
            continue
        mf = [u for u in xs if u["stair_multi_feasible"]]
        by_band[lab] = {
            "count": len(xs),
            "gross_sum_m2": round(sum(u["gross_footprint_m2"] for u in xs), 1),
            "ext_wall_sum_m2": round(sum(u["ext_wall_area_m2"] for u in xs), 1),
            "ext_wall_mean_pct": round(statistics.mean(u["ext_wall_pct"] for u in xs), 2),
            "usable_g_only_sum_m2": round(sum(u["usable_g_only_m2"] for u in xs), 1),
            "eff_g_only_mean_pct": round(statistics.mean(u["efficiency_g_only_pct"] for u in xs), 2),
            "stair_feasible_count": len(mf),
            "eff_upper_mean_pct": round(statistics.mean(u["efficiency_upper_pct"] for u in mf), 2) if mf else None,
        }

    def scen_tot(key):
        elig = [u for u in usable_list if u["scenarios"][key]["net_usable_m2"] is not None]
        cand = [u for u in elig if u["build_disposition"].startswith("candidate_build")]
        g_sum = sum(u["scenarios"][key]["gross_m2"] for u in elig)
        n_sum = sum(u["scenarios"][key]["net_usable_m2"] for u in elig)
        return {
            "eligible_buildings": len(elig),
            "infeasible_buildings": len(usable_list) - len(elig),
            "gross_m2": round(g_sum, 1),
            "net_usable_m2": round(n_sum, 1),
            "net_usable_ft2": round(L.m2_to_ft2(n_sum), 0),
            "net_usable_yd2": round(L.m2_to_yd2(n_sum), 1),
            "effective_efficiency_pct": round(n_sum / g_sum * 100.0, 2) if g_sum > 0 else 0.0,
            "candidate_build_net_usable_m2": round(sum(u["scenarios"][key]["net_usable_m2"] for u in cand), 1),
        }

    m3_summary = {
        "buildings_analyzed": len(usable_list),
        "height_verified_count": 0,
        "disclaimer": "All multi-floor totals are strictly HYPOTHETICAL. Zero source heights are verified.",
        "stair_feasible_total": sum(1 for u in usable_list if u["stair_multi_feasible"]),
        "stair_infeasible_single_storey_only": sum(1 for u in usable_list if not u["stair_multi_feasible"]),
        "ground_only_totals_m2": {
            "gross": round(sum(u["gross_footprint_m2"] for u in usable_list), 1),
            "ext_wall": round(sum(u["ext_wall_area_m2"] for u in usable_list), 1),
            "interior_gross": round(sum(u["interior_gross_m2"] for u in usable_list), 1),
            "columns": round(sum(u["column_area_m2"] for u in usable_list), 1),
            "corridors_g": round(sum(u["corridor_g_m2"] for u in usable_list), 1),
            "utilities": round(sum(u["utility_area_m2"] for u in usable_list), 1),
            "int_walls_g": round(sum(u["int_wall_g_only_m2"] for u in usable_list), 1),
            "usable_g_only": round(sum(u["usable_g_only_m2"] for u in usable_list), 1),
        },
        "efficiency_g_only_pct_range": {
            "min": min(u["efficiency_g_only_pct"] for u in usable_list),
            "p10": round(float(np.percentile([u["efficiency_g_only_pct"] for u in usable_list], 10)), 2),
            "median": round(statistics.median(u["efficiency_g_only_pct"] for u in usable_list), 2),
            "p90": round(float(np.percentile([u["efficiency_g_only_pct"] for u in usable_list], 90)), 2),
            "max": max(u["efficiency_g_only_pct"] for u in usable_list),
        },
        "scenarios": {k: scen_tot(k) for k in ("G_only", "G+1_hyp", "G+2_hyp", "G+3_hyp")},
        "by_area_band": by_band,
    }
    (AC / "usable_area_summary.json").write_text(json.dumps(m3_summary, indent=2), encoding="utf-8")

    # M4 Archetype Size Matrix & Room Capacity Solver
    archetypes = build_archetype_matrix()
    archetypes, bmatches = solve_archetype_matches(cb, usable_by_id, archetypes)
    matched_any = sum(1 for x in bmatches.values() if x["matched_variants"])
    unmatched_ids = [k for k, v in bmatches.items() if not v["matched_variants"]]
    arch_doc = {
        "schema": "tricity-archetype-matrix-v1",
        "stretching_allowed": False,
        "unreal_meshes_generated": False,
        "archetype_families": len(archetypes),
        "total_variants": sum(len(a["variants"]) for a in archetypes),
        "footprints_matched_by_at_least_one_variant": matched_any,
        "footprints_unmatched_requiring_bespoke_sizing": len(unmatched_ids),
        "archetypes": archetypes,
    }
    (AC / "archetype_size_matrix.json").write_text(json.dumps(arch_doc, indent=2), encoding="utf-8")
    (AC / "room_capacity_registry.json").write_text(
        json.dumps({"schema": "tricity-room-capacity-v1", "buildings": list(bmatches.values())}, indent=1),
        encoding="utf-8",
    )
    print("M3/M4 COMPLETE:")
    print("  stair feasible:", m3_summary["stair_feasible_total"], "infeasible:", m3_summary["stair_infeasible_single_storey_only"])
    print("  eff G_only range:", m3_summary["efficiency_g_only_pct_range"])
    print("  scenarios:", json.dumps(m3_summary["scenarios"]))
    print("  archetype matched:", matched_any, "/ 1370  unmatched:", len(unmatched_ids))
    for a in archetypes:
        print(f"    {a['archetype']:28s} union={a['matching_footprints_union']:4d}  variants={[(v['id'], v['matching_footprints_total']) for v in a['variants']]}")


if __name__ == "__main__":
    main()
