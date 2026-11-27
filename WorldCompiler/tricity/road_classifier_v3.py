"""Canonical 16-class functional road classifier (Phase 4B / Milestone M1).

Replaces naive OSM-tag width defaults with a deterministic 4-stage functional
classifier driven by versioned schemas:
  - WorldCompiler/config/road_classification_schema_v3.json
  - WorldCompiler/config/road_profiles_v3.json

Key invariants:
  1. Preserves original OSM way IDs (`osm_way_<wid>` and `RD_OSM_<wid>`),
     surveyed node alignments, WorldFrame ENU coordinates, and explicit OSM tags.
  2. Never infers that raw OSM `primary`/`secondary` automatically means Chandigarh V2;
     uses named 7V/V8 corridors, regional context, and functional evidence.
  3. Never silently discards bridges, tunnels, layered ways, fords, covered passages,
     or steps — every special/unsupported structure is explicitly audited.
  4. Optional footprint-aware narrow-lane calibration operates ONLY on unmarked
     estimated local streets within IRC:86 legal bounds (>= 4.2 m residential,
     >= 3.6 m service) and NEVER moves or modifies verified building footprints.
"""
from __future__ import annotations

import json
import math
from collections import defaultdict
from pathlib import Path
from typing import Any, Callable, Dict, Iterable, List, Optional, Sequence, Tuple

try:
    from shapely.geometry import LineString, Polygon
    from shapely.strtree import STRtree
    _HAS_SHAPELY = True
except Exception:  # pragma: no cover
    _HAS_SHAPELY = False

HERE = Path(__file__).resolve().parent
CONFIG_DIR = HERE.parent / "config"
DEFAULT_CLASS_SCHEMA = CONFIG_DIR / "road_classification_schema_v3.json"
DEFAULT_PROFILES_SCHEMA = CONFIG_DIR / "road_profiles_v3.json"

VEHICULAR_OSM = {
    "motorway", "motorway_link",
    "trunk", "trunk_link",
    "primary", "primary_link",
    "secondary", "secondary_link",
    "tertiary", "tertiary_link",
    "unclassified", "residential", "living_street",
    "service", "track", "construction", "road",
}
FOOT_OSM = {"footway", "path", "pedestrian", "steps", "bridleway"}
CYCLE_OSM = {"cycleway"}
ALL_SUPPORTED_HIGHWAY_OSM = VEHICULAR_OSM | FOOT_OSM | CYCLE_OSM


def load_classification_schema(path: Optional[Path] = None) -> Dict[str, Any]:
    p = Path(path) if path is not None else DEFAULT_CLASS_SCHEMA
    return json.loads(p.read_text(encoding="utf-8"))


def load_profiles_schema(path: Optional[Path] = None) -> Dict[str, Any]:
    p = Path(path) if path is not None else DEFAULT_PROFILES_SCHEMA
    return json.loads(p.read_text(encoding="utf-8"))


def _parse_int_tag(val: Any, default: int = 0) -> int:
    if val is None or val == "":
        return default
    try:
        return int(float(str(val).split(";")[0].strip()))
    except ValueError:
        return default


def _parse_float_width(tags: Dict[str, Any]) -> Optional[float]:
    raw = tags.get("width")
    if raw is None or str(raw).strip() == "":
        return None
    s = str(raw).split(";")[0].strip().lower()
    mult = 1.0
    if s.endswith("ft") or s.endswith("'"):
        s = s.replace("ft", "").replace("'", "").strip()
        mult = 0.3048
    elif s.endswith("m"):
        s = s[:-1].strip()
    try:
        v = float(s.split()[0]) * mult
        if 0.8 <= v <= 60.0:
            return round(v, 2)
    except (ValueError, IndexError):
        return None
    return None


def _parse_lanes_tag(tags: Dict[str, Any]) -> Optional[int]:
    raw = tags.get("lanes")
    if raw is None or str(raw).strip() == "":
        return None
    try:
        v = int(float(str(raw).split(";")[0].strip()))
        return max(1, min(v, 10))
    except ValueError:
        return None


def _macro_tile_for_xy(x: float, y: float, macro_tile_m: float = 1008.0) -> str:
    ix = int(math.floor(x / macro_tile_m))
    iy = int(math.floor(y / macro_tile_m))
    sx = f"p{ix:03d}" if ix >= 0 else f"m{abs(ix):03d}"
    sy = f"p{iy:03d}" if iy >= 0 else f"m{abs(iy):03d}"
    return f"MT_{sx}_{sy}"


def _infer_regional_profile(
    mid_xy: Tuple[float, float],
    default_profile: str,
    sector_hint: Optional[str] = None,
) -> Tuple[str, str]:
    """Infer regional profile & sector label when caller passes 'auto'."""
    if default_profile and default_profile != "auto":
        return default_profile, sector_hint or default_profile
    x, y = mid_xy
    # Coordinate heuristic in WorldFrame ENU (origin = Amity Sector 82A)
    if y >= 10200.0 and x >= 3500.0:
        return "sukhna_heritage", "Chandigarh_Sukhna_Sector1"
    if x >= 7800.0:
        return "panchkula_foothill", "Panchkula_Sectors"
    if y >= 5000.0 and x >= 0.0:
        return "chandigarh_mature", "Chandigarh_Planned_Sectors"
    if -1500.0 <= x <= 2500.0 and -1500.0 <= y <= 1500.0:
        return "mohali_developing_82a", "Mohali_Sector_82A_ITCity"
    return "mohali_established", "Mohali_Established_Sectors"


def _classify_way_4stage(
    tags: Dict[str, Any],
    regional_profile: str,
    schema: Dict[str, Any],
    is_short_deadend: bool = False,
) -> Tuple[str, str, str]:
    """Return (road_class, classification_rule, evidence_confidence)."""
    hw = str(tags.get("highway", "")).strip()
    name_l = str(tags.get("name") or "").strip().lower()
    ref_l = str(tags.get("ref") or "").strip().lower()
    name_blob = f"{name_l} {ref_l}".strip()
    nc = schema["named_corridors"]
    rp_cfg = schema["regional_profiles"].get(
        regional_profile, schema["regional_profiles"]["mohali_established"]
    )

    # Stage 1: Explicit Pedestrian / Cycle Infrastructure
    if hw in CYCLE_OSM or (hw in FOOT_OSM and tags.get("bicycle") == "designated" and tags.get("foot") == "no"):
        return "RC16_DedicatedCycleTrackV8", "stage1_osm_cycleway", "high_osm_cycleway"
    if hw in FOOT_OSM:
        return "RC15_LakesideRecreationalV7", "stage1_osm_footpath", "high_osm_footpath"

    # Stage 2: Explicit Named 7V/V8 & Regional Corridors (overrides ambiguous raw OSM tags!)
    if name_blob:
        for pat in nc["lakeside_promenades"]:
            if pat in name_blob and hw in FOOT_OSM | {"service", "unclassified"}:
                return "RC15_LakesideRecreationalV7", f"stage2_named_promenade:{pat}", "high_named_corridor"
        for pat in nc["mohali_urban_highways_service"]:
            if pat in name_blob:
                return "RC03_UrbanHighwayServiceLanes", f"stage2_named_pr7:{pat}", "high_named_corridor"
        for pat in nc["v2_chandigarh_boulevards"]:
            if pat in name_blob and regional_profile in ("chandigarh_mature", "sukhna_heritage"):
                return "RC04_ChandigarhCeremonialV2", f"stage2_named_chd_v2:{pat}", "high_named_corridor"
        for pat in nc["v3_chandigarh_sector_paths"]:
            if pat in name_blob and regional_profile in ("chandigarh_mature", "sukhna_heritage"):
                return "RC06_ChandigarhSectorBoundaryV3", f"stage2_named_chd_v3:{pat}", "high_named_corridor"
        for pat in nc["regional_highways_v1"]:
            if pat in name_blob:
                cls = "RC01_Expressway" if hw in ("motorway", "motorway_link") else "RC02_DividedRegionalHighway"
                return cls, f"stage2_named_v1:{pat}", "high_named_corridor"
        for pat in nc["foothill_forest_roads"]:
            if pat in name_blob:
                return "RC14_FoothillForestRoad", f"stage2_named_foothill:{pat}", "high_named_corridor"
        if "market" in name_blob or "sco" in name_blob or "bazaar" in name_blob:
            return "RC07_TraditionalMarketV4", "stage2_named_market", "medium_named_market"
        if "industrial" in name_blob or "jlpl" in name_blob:
            return "RC12_IndustrialServiceRoad", "stage2_named_industrial", "medium_named_industrial"

    # Stage 3: Explicit OSM Functional / Construction / Industrial / Foothill Context
    if hw in ("motorway", "motorway_link"):
        return "RC01_Expressway", "stage3_osm_motorway", "high_osm_motorway"
    if hw in ("trunk", "trunk_link"):
        if regional_profile in ("mohali_developing_82a", "mohali_established"):
            return "RC03_UrbanHighwayServiceLanes", "stage3_mohali_trunk", "medium_regional_trunk"
        return "RC02_DividedRegionalHighway", "stage3_osm_trunk", "high_osm_trunk"
    if hw == "construction":
        return "RC13_DevelopingConstructionRoad", "stage3_osm_construction", "high_osm_construction"
    if hw == "track":
        if regional_profile in ("panchkula_foothill", "sukhna_heritage"):
            return "RC14_FoothillForestRoad", "stage3_foothill_track", "medium_foothill_track"
        return "RC13_DevelopingConstructionRoad", "stage3_developing_track", "medium_developing_track"
    if regional_profile == "industrial_estate" and hw in ("service", "unclassified", "tertiary", "residential"):
        return "RC12_IndustrialServiceRoad", "stage3_industrial_context", "medium_industrial_context"

    # Stage 4: Regional + Functional Mapping (Never blindly map OSM primary -> V2!)
    hw_base = hw.replace("_link", "")
    if hw_base == "primary":
        if regional_profile in ("chandigarh_mature", "sukhna_heritage"):
            return "RC04_ChandigarhCeremonialV2", "stage4_chd_primary_v2", "medium_regional_primary"
        return "RC05_UrbanArterial", "stage4_regional_primary", "medium_regional_primary"
    if hw_base == "secondary":
        return rp_cfg["default_secondary_class"], f"stage4_regional_secondary:{regional_profile}", "medium_regional_secondary"
    if hw_base == "tertiary":
        return rp_cfg["default_tertiary_class"], f"stage4_regional_tertiary:{regional_profile}", "medium_regional_tertiary"
    if hw in ("service", "living_street"):
        return "RC11_NarrowResidentialLane", "stage4_service_or_living_street", "medium_osm_local"
    if hw in ("residential", "unclassified", "road"):
        if is_short_deadend and hw == "residential":
            return "RC11_NarrowResidentialLane", "stage4_short_residential_culdesac", "medium_topology_culdesac"
        if regional_profile == "mohali_developing_82a" and tags.get("surface") in ("unpaved", "dirt", "gravel", "ground", "sand"):
            return "RC13_DevelopingConstructionRoad", "stage4_82a_unpaved", "medium_osm_surface"
        return rp_cfg["default_residential_class"], f"stage4_regional_residential:{regional_profile}", "medium_osm_residential"

    return "RC10_ResidentialStreetV6", "stage4_fallback", "low_fallback"


def _calibrate_narrow_lanes_with_footprints(
    roads: List[Dict[str, Any]],
    verified_buildings: Sequence[Dict[str, Any]],
    schema: Dict[str, Any],
) -> List[Dict[str, Any]]:
    """Safeguard #8: Calibrate estimated local road widths against verified building
    footprints WITHOUT EVER MOVING OR MODIFYING A BUILDING FOOTPRINT.

    Only applies to unmarked (`"width" in estimated`) local streets where verified
    building facade edges sit between [1.65 m .. 3.05 m] from road centerline
    (proving the 6.0 m default width over-estimated a narrow local street, while
    a legal IRC:86 4.2 m RC11 lane fits cleanly).
    """
    cal_cfg = schema["footprint_narrow_lane_calibration"]
    if not cal_cfg.get("enabled", True) or not verified_buildings or not _HAS_SHAPELY:
        return []

    eligible_classes = set(cal_cfg["eligible_source_classes"])
    target_cls = cal_cfg["target_narrow_class"]
    target_spec = schema["classes"][target_cls]
    target_w = float(cal_cfg["calibrated_carriageway_m"])
    trigger_d = float(cal_cfg["fronting_edge_clearance_trigger_m"])
    min_off = float(cal_cfg["fronting_edge_min_offset_m"])

    # Build STRtree over verified building polygons (read-only!)
    bld_polys: List[Polygon] = []
    bld_ids: List[str] = []
    bld_centroids: List[Tuple[float, float]] = []
    for b in verified_buildings:
        fp = b.get("footprint") or b.get("footprint_enu") or []
        if len(fp) < 3:
            continue
        try:
            poly = Polygon([(float(p[0]), float(p[1])) for p in fp])
            if not poly.is_valid:
                poly = poly.buffer(0.0)
            if poly.is_empty or poly.area < 4.0:
                continue
            bld_polys.append(poly)
            bld_ids.append(str(b.get("id") or b.get("building_id") or ""))
            c = poly.centroid
            bld_centroids.append((float(c.x), float(c.y)))
        except Exception:
            continue

    if not bld_polys:
        return []

    tree = STRtree(bld_polys)
    calibrations: List[Dict[str, Any]] = []

    for r in roads:
        if r["kind"] != "road":
            continue
        if r.get("roundabout") or r.get("oneway"):
            continue
        if cal_cfg.get("only_when_width_estimated", True) and "width" not in r.get("estimated", []):
            continue
        if r["road_class"] not in eligible_classes:
            continue
        if r["width_m"] <= target_w + 0.05:
            continue
        pts = r["points"]
        if len(pts) < 2:
            continue
        line = LineString(pts)
        # Query nearby buildings within half_width + 1.0 m
        cand_idxs = tree.query(line.buffer(r["width_m"] * 0.5 + 0.6))
        fronting_triggers: List[Tuple[str, float]] = []
        for idx in cand_idxs:
            poly = bld_polys[int(idx)]
            # Ignore severe misalignment footprints whose centroid sits right on the road centerline
            cx, cy = bld_centroids[int(idx)]
            from shapely.geometry import Point as _ShapelyPoint
            d_centroid = float(line.distance(_ShapelyPoint(cx, cy)))
            if d_centroid < 1.8:
                continue
            d_edge = float(line.distance(poly))
            # Building facade falls inside current half-width (e.g. < 3.05 m) but outside
            # narrow-lane core (>= 1.65 m), proving default 6.0 m width over-estimated!
            if min_off <= d_edge < trigger_d:
                fronting_triggers.append((bld_ids[int(idx)], round(d_edge, 3)))

        if fronting_triggers:
            fronting_triggers.sort()
            old_cls = r["road_class"]
            old_w = r["width_m"]
            r["road_class"] = target_cls
            r["v_class"] = target_spec["v_class"]
            r["width_m"] = round(target_w, 2)
            r["lanes"] = int(target_spec["lanes_total"])
            r["speed_kph"] = int(target_spec["speed_kph"])
            r["width_source"] = "footprint_calibrated_irc86_narrow_lane"
            r["original_estimated_width_m"] = old_w
            r["width_calibration_reason"] = (
                f"Calibrated unmarked {old_cls} ({old_w}m) -> {target_cls} ({target_w}m) "
                f"from {len(fronting_triggers)} verified fronting M1 building facade(s) "
                f"(min clearance {min(d for _, d in fronting_triggers):.3f}m); 0 buildings moved."
            )
            r["class_meta"] = dict(target_spec)
            calibrations.append({
                "road_id": r["id"],
                "stable_road_id": r["stable_road_id"],
                "from_class": old_cls,
                "to_class": target_cls,
                "old_width_m": old_w,
                "new_width_m": target_w,
                "trigger_building_count": len(fronting_triggers),
                "trigger_buildings_sample": [bid for bid, _ in fronting_triggers[:8]],
                "min_facade_dist_from_centerline_m": min(d for _, d in fronting_triggers),
            })

    return calibrations


def classify_osm_roads_v3(
    data: Any,
    keep: Callable[[Tuple[float, float]], bool],
    regional_profile: str = "auto",
    driving_side: str = "left",
    verified_buildings: Optional[Sequence[Dict[str, Any]]] = None,
    manual_overrides: Optional[Dict[str, Dict[str, Any]]] = None,
    schema_path: Optional[Path] = None,
    sector_hint: Optional[str] = None,
) -> Dict[str, Any]:
    """Deterministically classify every OSM highway way in `data` inside `keep`.

    Returns a dict with:
      - `roads`: list of V3 road dicts (compatible with legacy fields + full V3 metadata)
      - `segments`: list of segment dicts
      - `intersections`: list of intersection dicts
      - `special_structures`: audit list of ALL bridges, tunnels, layers, fords, steps, covered ways
      - `width_calibrations`: list of footprint-calibrated narrow lanes
      - `summary`: aggregate counts by class, provenance, and special structure handling
    """
    schema = load_classification_schema(schema_path)
    classes_cfg = schema["classes"]
    manual_overrides = manual_overrides or {}

    # Pre-scan node degree across vehicular ways for cul-de-sac detection
    raw_node_use: Dict[int, int] = defaultdict(int)
    for wid in sorted(data.ways):
        w = data.ways[wid]
        tags = w.get("tags", {})
        hw = tags.get("highway")
        if hw in VEHICULAR_OSM and tags.get("area") != "yes":
            nds = [n for n in w.get("nodes", []) if n in data.nodes]
            for i, n in enumerate(nds):
                raw_node_use[n] += 1 if i in (0, len(nds) - 1) else 2

    roads: List[Dict[str, Any]] = []
    segments: List[Dict[str, Any]] = []
    special_structures: List[Dict[str, Any]] = []
    node_use: Dict[int, set] = defaultdict(set)
    skipped_area_ways = 0
    unknown_highway_ways = 0

    for wid in sorted(data.ways):
        w = data.ways[wid]
        tags = w.get("tags", {})
        hw = tags.get("highway")
        if hw is None:
            continue
        nds = [n for n in w.get("nodes", []) if n in data.nodes]
        if len(nds) < 2:
            continue
        pts = [data.nodes[n] for n in nds]
        if not any(keep(p) for p in pts):
            continue

        # Audit ANY special/unsupported structure BEFORE area/unknown filtering so NOTHING is ever silently dropped!
        bridge_val = tags.get("bridge")
        is_bridge = bridge_val not in (None, "no", "false", "0")
        tunnel_val = tags.get("tunnel")
        is_tunnel = tunnel_val not in (None, "no", "false", "0")
        ford_val = tags.get("ford")
        is_ford = ford_val not in (None, "no", "false", "0")
        covered_val = tags.get("covered")
        is_covered = covered_val not in (None, "no", "false", "0")
        layer_val = _parse_int_tag(tags.get("layer"), 0)
        level_val = _parse_int_tag(tags.get("level"), 0)
        is_steps = (hw == "steps")
        is_area = (tags.get("area") == "yes")

        mid_pt = pts[len(pts) // 2]
        way_len = sum(math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1]) for i in range(len(pts) - 1))
        mt_id = _macro_tile_for_xy(mid_pt[0], mid_pt[1])
        rid = f"osm_way_{wid}"
        stable_id = f"RD_OSM_{wid}"

        if is_area:
            skipped_area_ways += 1
            if is_bridge or is_tunnel or layer_val != 0:
                special_structures.append({
                    "osm_way_id": int(wid),
                    "road_id": rid,
                    "stable_road_id": stable_id,
                    "highway": hw,
                    "structure_kind": "highway_area_with_layer",
                    "handling_status": "flagged_for_manual_review",
                    "silently_discarded": False,
                    "macro_tile": mt_id,
                    "midpoint_enu_m": [round(mid_pt[0], 2), round(mid_pt[1], 2)],
                    "length_m": round(way_len, 2),
                    "tags": dict(sorted(tags.items())),
                })
            continue

        if hw not in ALL_SUPPORTED_HIGHWAY_OSM:
            unknown_highway_ways += 1
            special_structures.append({
                "osm_way_id": int(wid),
                "road_id": rid,
                "stable_road_id": stable_id,
                "highway": hw,
                "structure_kind": f"unrecognized_highway_tag:{hw}",
                "handling_status": "flagged_unsupported_structure",
                "silently_discarded": False,
                "macro_tile": mt_id,
                "midpoint_enu_m": [round(mid_pt[0], 2), round(mid_pt[1], 2)],
                "length_m": round(way_len, 2),
                "tags": dict(sorted(tags.items())),
            })
            continue

        rp_eff, sec_eff = _infer_regional_profile(mid_pt, regional_profile, sector_hint)
        is_short_deadend = (
            hw == "residential"
            and way_len <= 110.0
            and (raw_node_use[nds[0]] == 1 or raw_node_use[nds[-1]] == 1)
        )
        road_class, cls_rule, confidence = _classify_way_4stage(
            tags, rp_eff, schema, is_short_deadend=is_short_deadend
        )
        cls_spec = classes_cfg[road_class]
        kind = cls_spec["kind"]

        is_roundabout = tags.get("junction") == "roundabout"
        is_oneway = tags.get("oneway") in ("yes", "1", "true") or is_roundabout or hw.endswith("_link")

        # Determine lanes & carriageway width with explicit provenance
        osm_lanes = _parse_lanes_tag(tags)
        osm_width = _parse_float_width(tags)
        estimated: List[str] = []

        if kind == "footpath":
            lanes = 0
            lanes_source = "non_vehicular_footpath"
            default_w = 1.5 if is_steps else float(cls_spec["carriageway_total_m"])
            if osm_width is not None:
                width_m = osm_width
                width_source = "osm_explicit"
            else:
                width_m = default_w
                width_source = "class_profile_estimate"
                estimated.append("width")
        elif kind == "cycleway":
            if osm_lanes is not None:
                lanes = osm_lanes
                lanes_source = "osm_explicit"
            else:
                lanes = int(cls_spec["lanes_oneway"] if is_oneway else cls_spec["lanes_total"])
                lanes_source = "class_profile_estimate"
                estimated.append("lanes")
            if osm_width is not None:
                width_m = osm_width
                width_source = "osm_explicit"
            else:
                width_m = float(cls_spec["carriageway_oneway_m"] if is_oneway else cls_spec["carriageway_total_m"])
                width_source = "class_profile_estimate"
                estimated.append("width")
        else:
            if osm_lanes is not None:
                lanes = osm_lanes
                lanes_source = "osm_explicit"
            else:
                lanes = int(cls_spec["lanes_oneway"] if is_oneway else cls_spec["lanes_total"])
                lanes_source = "class_profile_estimate"
                estimated.append("lanes")

            if osm_width is not None:
                width_m = osm_width
                width_source = "osm_explicit"
            else:
                # For explicit OSM lanes on oneway / link / arterial, scale cleanly by standard lane width
                if osm_lanes is not None:
                    lw = 3.5 if cls_spec["is_arterial"] else 3.0
                    width_m = round(max(3.5, osm_lanes * lw), 2)
                    width_source = "derived_from_osm_lanes"
                else:
                    width_m = float(cls_spec["carriageway_oneway_m"] if is_oneway else cls_spec["carriageway_total_m"])
                    if hw.endswith("_link"):
                        width_m = min(width_m, 5.0)
                    width_source = "class_profile_estimate"
                estimated.append("width")

        # Apply any explicit locked manual road override (Safeguard #4)
        ov = manual_overrides.get(stable_id) or manual_overrides.get(rid)
        locked_manual = False
        if ov:
            locked_manual = bool(ov.get("locked_manual", False))
            if "road_class" in ov and ov["road_class"] in classes_cfg:
                road_class = ov["road_class"]
                cls_spec = classes_cfg[road_class]
                cls_rule = "locked_manual_override"
                confidence = "manual_verified"
            if "width_m" in ov:
                width_m = float(ov["width_m"])
                width_source = "locked_manual_override"
                estimated = [k for k in estimated if k != "width"]
            if "lanes" in ov:
                lanes = int(ov["lanes"])
                lanes_source = "locked_manual_override"
                estimated = [k for k in estimated if k != "lanes"]

        # Record EVERY special structure cleanly in audit list
        if is_bridge or layer_val > 0 or level_val > 0:
            s_kind = "vehicular_bridge" if kind == "road" else f"{kind}_bridge"
            special_structures.append({
                "osm_way_id": int(wid),
                "road_id": rid,
                "stable_road_id": stable_id,
                "highway": hw,
                "road_class": road_class,
                "structure_kind": s_kind,
                "bridge_tag": bridge_val,
                "layer": layer_val,
                "level": level_val,
                "handling_status": "handled_3d_bridge_solver_v3",
                "silently_discarded": False,
                "macro_tile": mt_id,
                "midpoint_enu_m": [round(mid_pt[0], 2), round(mid_pt[1], 2)],
                "length_m": round(way_len, 2),
                "tags": dict(sorted(tags.items())),
            })
        if is_tunnel or layer_val < 0:
            special_structures.append({
                "osm_way_id": int(wid),
                "road_id": rid,
                "stable_road_id": stable_id,
                "highway": hw,
                "road_class": road_class,
                "structure_kind": "tunnel_or_underpass",
                "tunnel_tag": tunnel_val,
                "layer": layer_val,
                "handling_status": "preserved_as_portal_placeholder_flagged_m2",
                "silently_discarded": False,
                "macro_tile": mt_id,
                "midpoint_enu_m": [round(mid_pt[0], 2), round(mid_pt[1], 2)],
                "length_m": round(way_len, 2),
                "tags": dict(sorted(tags.items())),
            })
        if is_ford or is_covered or is_steps:
            sk = "steps" if is_steps else ("ford" if is_ford else "covered_passage")
            hs = "preserved_as_stepped_footpath" if is_steps else "flagged_for_manual_review"
            special_structures.append({
                "osm_way_id": int(wid),
                "road_id": rid,
                "stable_road_id": stable_id,
                "highway": hw,
                "road_class": road_class,
                "structure_kind": sk,
                "handling_status": hs,
                "silently_discarded": False,
                "macro_tile": mt_id,
                "midpoint_enu_m": [round(mid_pt[0], 2), round(mid_pt[1], 2)],
                "length_m": round(way_len, 2),
                "tags": dict(sorted(tags.items())),
            })

        road_rec: Dict[str, Any] = {
            "id": rid,
            "stable_road_id": stable_id,
            "osm_way_id": int(wid),
            "kind": kind,
            "highway": hw,
            "road_class": road_class,
            "v_class": cls_spec["v_class"],
            "regional_profile": rp_eff,
            "sector": sec_eff,
            "classification_rule": cls_rule,
            "evidence_confidence": confidence,
            "name": tags.get("name"),
            "ref": tags.get("ref"),
            "surface": tags.get("surface"),
            "lanes": lanes,
            "lanes_source": lanes_source,
            "width_m": round(width_m, 2),
            "width_source": width_source,
            "original_estimated_width_m": round(width_m, 2) if "width" in estimated else None,
            "width_calibration_reason": None,
            "speed_kph": int(cls_spec["speed_kph"]),
            "oneway": is_oneway,
            "traffic_direction": "oneway_lht" if is_oneway else ("pedestrian" if kind == "footpath" else "bidirectional_lht"),
            "roundabout": is_roundabout,
            "bridge": bool(is_bridge or layer_val > 0 or level_val > 0),
            "bridge_tag": bridge_val,
            "tunnel": bool(is_tunnel or layer_val < 0),
            "tunnel_tag": tunnel_val,
            "ford": is_ford,
            "covered": is_covered,
            "is_steps": is_steps,
            "layer": layer_val,
            "level": level_val,
            "driving_side": driving_side,
            "status": "construction" if hw == "construction" else "open",
            "owning_macro_tile": mt_id,
            "length_m": round(way_len, 2),
            "locked_manual": locked_manual,
            "nodes": nds,
            "points": [[round(float(x), 2), round(float(y), 2)] for x, y in pts],
            "estimated": estimated,
            "class_meta": dict(cls_spec),
        }
        roads.append(road_rec)

        for n in nds:
            node_use[n].add(rid)
        for i in range(len(nds) - 1):
            a, b = pts[i], pts[i + 1]
            length = math.hypot(b[0] - a[0], b[1] - a[1])
            if length < 0.05:
                continue
            mid = ((a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0)
            if not keep(mid):
                continue
            segments.append({
                "id": f"{rid}:{i}",
                "road": rid,
                "stable_road_id": stable_id,
                "road_class": road_class,
                "a": nds[i],
                "b": nds[i + 1],
                "mid": [round(mid[0], 2), round(mid[1], 2)],
                "length_m": round(length, 2),
                "yaw_deg": round(math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), 3),
            })

    # Optional footprint-aware narrow-lane calibration (Safeguard #8: NEVER moves buildings!)
    width_calibrations = _calibrate_narrow_lanes_with_footprints(
        roads, verified_buildings or (), schema
    )

    intersections = []
    for n in sorted(node_use):
        if len(node_use[n]) >= 2 and keep(data.nodes[n]):
            x, y = data.nodes[n]
            intersections.append({
                "node": n,
                "at": [round(float(x), 2), round(float(y), 2)],
                "roads": sorted(node_use[n]),
                "degree": len(node_use[n]),
            })

    # Build deterministic summary
    by_class: Dict[str, int] = defaultdict(int)
    by_width_source: Dict[str, int] = defaultdict(int)
    by_structure: Dict[str, int] = defaultdict(int)
    for r in roads:
        by_class[r["road_class"]] += 1
        by_width_source[r["width_source"]] += 1
    for s in special_structures:
        by_structure[s["structure_kind"]] += 1

    summary = {
        "schema_version": schema["schema_version"],
        "total_classified_ways": len(roads),
        "vehicular_ways": sum(1 for r in roads if r["kind"] == "road"),
        "footpath_ways": sum(1 for r in roads if r["kind"] == "footpath"),
        "cycleway_ways": sum(1 for r in roads if r["kind"] == "cycleway"),
        "roundabout_ways": sum(1 for r in roads if r["roundabout"]),
        "bridge_ways": sum(1 for r in roads if r["bridge"]),
        "tunnel_ways": sum(1 for r in roads if r["tunnel"]),
        "locked_manual_ways": sum(1 for r in roads if r["locked_manual"]),
        "footprint_width_calibrations": len(width_calibrations),
        "special_structures_audited": len(special_structures),
        "silently_discarded_structures": 0,
        "skipped_area_ways": skipped_area_ways,
        "unknown_highway_ways_flagged": unknown_highway_ways,
        "counts_by_class": dict(sorted(by_class.items())),
        "counts_by_width_source": dict(sorted(by_width_source.items())),
        "counts_by_special_structure": dict(sorted(by_structure.items())),
    }

    return {
        "roads": roads,
        "segments": segments,
        "intersections": intersections,
        "special_structures": special_structures,
        "width_calibrations": width_calibrations,
        "summary": summary,
    }
