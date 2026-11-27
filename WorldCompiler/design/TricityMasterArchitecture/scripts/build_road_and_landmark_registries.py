"""Cross-Tile Road Connectivity Graph & Tricity Landmark Coordinate Registry Generator.

Generates:
  - road_boundary_connections.json (Sections 6 & 8)
  - landmark_coordinate_registry.json (Section 9)

Strictly READ-ONLY against all production project data.
"""
import json
import math
import sys
from collections import Counter, defaultdict
from pathlib import Path

import rasterio
from shapely.geometry import LineString, Point

WC = Path(r"d:\uegame\amityhorror\WorldCompiler")
OUT_DIR = WC / "design" / "TricityMasterArchitecture"
SCRATCH = Path(r"C:\Users\Tushar Yadav\.gemini\antigravity\brain\f312bda2-8333-408e-b3a4-e38278d0d231\scratch")
DEM_TIF = WC / "WorldData" / "Raw" / "dem" / "Copernicus_DSM_COG_10_N30_00_E076_00_DEM.tif"

sys.path.insert(0, str(WC))
from tricity.geo import WorldFrame  # noqa: E402
from tricity.terrain_provider import ORIGIN_ELEV_EGM2008_M  # noqa: E402

frame = WorldFrame.from_config(WC / "config" / "tricity_regions.json")
MACRO_TILE_M = 1008.0


def mt_index(x_m: float, y_m: float, size_m: float = MACRO_TILE_M):
    return math.floor(x_m / size_m), math.floor(y_m / size_m)


def mt_id(ix: int, iy: int, prefix: str = "MT") -> str:
    return f"{prefix}_{'p' if ix >= 0 else 'm'}{abs(ix):03d}_{'p' if iy >= 0 else 'm'}{abs(iy):03d}"


def sample_dem_egm2008(ds, inv_t, arr, lon: float, lat: float):
    c, r = inv_t * (lon, lat)
    ri, ci = int(round(r)), int(round(c))
    if 0 <= ri < arr.shape[0] and 0 <= ci < arr.shape[1]:
        return float(arr[ri, ci])
    return ORIGIN_ELEV_EGM2008_M


def analyze_region_road_crossings(region_id: str, roads_path: Path, lanes_path: Path, dem_ds, dem_inv, dem_arr):
    rdoc = json.loads(roads_path.read_text(encoding="utf-8"))
    ldoc = json.loads(lanes_path.read_text(encoding="utf-8")) if lanes_path.exists() else {"lanes": [], "connections": []}

    roads = rdoc.get("roads", [])
    segments = rdoc.get("segments", [])
    intersections = rdoc.get("intersections", [])
    road_by_id = {r["id"]: r for r in roads}

    # Build node coord map from roads
    node_xy = {}
    for r in roads:
        for nid, pt in zip(r.get("nodes", []), r.get("points", [])):
            node_xy[nid] = (float(pt[0]), float(pt[1]))

    # Verify global uniqueness & half-open midpoint tile ownership across BOTH 128m and 1008m grids
    seg_owners_1008 = {}
    seg_owners_128 = {}
    dup_ids = 0
    macro_crossings = []
    fine_128_crossings = 0
    roundabout_roads = [r for r in roads if r.get("roundabout")]
    bridge_roads = [r for r in roads if r.get("bridge") or int(r.get("layer", 0) or 0) != 0]

    for seg in segments:
        sid = seg["id"]
        if sid in seg_owners_1008:
            dup_ids += 1
        mx, my = float(seg["mid"][0]), float(seg["mid"][1])
        own_mt = mt_id(*mt_index(mx, my, MACRO_TILE_M))
        own_128 = mt_id(*mt_index(mx, my, 128.0), "T")
        seg_owners_1008[sid] = own_mt
        seg_owners_128[sid] = own_128

        na, nb = seg["a"], seg["b"]
        if na not in node_xy or nb not in node_xy:
            continue
        ax, ay = node_xy[na]
        bx, by = node_xy[nb]
        ta = mt_index(ax, ay, MACRO_TILE_M)
        tb = mt_index(bx, by, MACRO_TILE_M)
        if mt_index(ax, ay, 128.0) != mt_index(bx, by, 128.0):
            fine_128_crossings += 1

        if ta != tb:
            r = road_by_id.get(seg["road"], {})
            # Compute exact intersection with the vertical/horizontal 1,008 m boundary line
            cross_pts = []
            if ta[0] != tb[0]:
                bx_line = max(ta[0], tb[0]) * MACRO_TILE_M
                t_param = (bx_line - ax) / (bx - ax) if abs(bx - ax) > 1e-9 else 0.5
                t_param = max(0.0, min(1.0, t_param))
                cross_pts.append(("vertical_x", bx_line, ax + t_param * (bx - ax), ay + t_param * (by - ay)))
            if ta[1] != tb[1]:
                by_line = max(ta[1], tb[1]) * MACRO_TILE_M
                t_param = (by_line - ay) / (by - ay) if abs(by - ay) > 1e-9 else 0.5
                t_param = max(0.0, min(1.0, t_param))
                cross_pts.append(("horizontal_y", by_line, ax + t_param * (bx - ax), ay + t_param * (by - ay)))

            for axis_kind, line_val, cx, cy in cross_pts:
                lon, lat, _ = frame.to_geo(cx, cy)
                z_egm = sample_dem_egm2008(dem_ds, dem_inv, dem_arr, lon, lat)
                z_loc = round(z_egm - ORIGIN_ELEV_EGM2008_M, 3)
                macro_crossings.append({
                    "segment_id": sid,
                    "osm_way_id": seg["road"],
                    "node_a": na,
                    "node_b": nb,
                    "highway": r.get("highway"),
                    "name": r.get("name") or "",
                    "width_m": r.get("width_m"),
                    "width_estimated": "width" in (r.get("estimated") or []),
                    "lanes": r.get("lanes"),
                    "oneway": bool(r.get("oneway")),
                    "bridge": bool(r.get("bridge")),
                    "layer": int(r.get("layer", 0) or 0),
                    "roundabout": bool(r.get("roundabout")),
                    "boundary_axis": axis_kind,
                    "boundary_coord_m": line_val,
                    "crossing_enu_m": [round(cx, 3), round(cy, 3), z_loc],
                    "crossing_unreal_cm": [round(cx * 100.0, 1), round(-cy * 100.0, 1), round(z_loc * 100.0, 1)],
                    "tangent_yaw_enu_deg": round(float(seg.get("yaw_deg", 0.0)), 3),
                    "tile_a": mt_id(*ta),
                    "tile_b": mt_id(*tb),
                    "owner_tile_midpoint_rule": own_mt,
                })

    # Junction ownership summary (global OSM node_id -> half-open tile)
    junc_by_tile = Counter(mt_id(*mt_index(j["at"][0], j["at"][1], MACRO_TILE_M)) for j in intersections)

    # Identify regional perimeter exit portals (roads whose endpoints step outside current region)
    # Use bounding box of all intersection/segment midpoints as proxy or region config
    return {
        "region_id": region_id,
        "total_roads": len(roads),
        "total_segments": len(segments),
        "duplicate_segment_ids": dup_ids,
        "total_intersections": len(intersections),
        "total_lanes": len(ldoc.get("lanes", [])),
        "total_lane_connections": len(ldoc.get("connections", [])),
        "roundabout_ways": len(roundabout_roads),
        "bridge_or_layered_ways": len(bridge_roads),
        "fine_128m_tile_crossings": fine_128_crossings,
        "macro_1008m_tile_crossings_count": len(macro_crossings),
        "junction_counts_by_macro_tile": dict(sorted(junc_by_tile.items())),
        "macro_1008m_crossings": macro_crossings,
    }


def analyze_osrm_corridor(dem_ds, dem_inv, dem_arr):
    osrm_p = SCRATCH / "osrm_amity_to_sukhna.json"
    if not osrm_p.exists():
        return {"available": False}
    osrm = json.loads(osrm_p.read_text(encoding="utf-8"))
    routes_out = []
    for idx, rt in enumerate(osrm.get("routes", []), 1):
        coords = rt["geometry"]["coordinates"]  # [lon, lat]
        enu_pts = []
        ordered_tiles = []
        tile_portals = []
        prev_t = None
        for lon, lat in coords:
            x, y, _ = frame.to_local(lon, lat)
            z_loc = round(sample_dem_egm2008(dem_ds, dem_inv, dem_arr, lon, lat) - ORIGIN_ELEV_EGM2008_M, 2)
            enu_pts.append([round(x, 1), round(y, 1), z_loc])
            t = mt_id(*mt_index(x, y, MACRO_TILE_M))
            if not ordered_tiles or ordered_tiles[-1] != t:
                if prev_t is not None:
                    tile_portals.append({"from_tile": prev_t, "to_tile": t, "approx_enu_m": [round(x, 1), round(y, 1), z_loc]})
                ordered_tiles.append(t)
                prev_t = t

        road_names = []
        step_count = 0
        for leg in rt.get("legs", []):
            for st in leg.get("steps", []):
                step_count += 1
                nm = (st.get("name") or "").strip()
                if nm and (not road_names or road_names[-1] != nm):
                    road_names.append(nm)

        routes_out.append({
            "route_rank": idx,
            "road_network_distance_km": round(rt["distance"] / 1000.0, 2),
            "straight_line_distance_km": 13.43,
            "detour_factor": round((rt["distance"] / 1000.0) / 13.43, 3),
            "estimated_drive_time_min": round(rt["duration"] / 60.0, 1),
            "maneuver_steps": step_count,
            "named_arterial_sequence": road_names,
            "macro_tiles_traversed_count": len(ordered_tiles),
            "ordered_macro_tiles": ordered_tiles,
            "tile_transitions": tile_portals,
            "elevation_profile_min_max_local_m": [min(p[2] for p in enu_pts), max(p[2] for p in enu_pts)],
            "sampled_enu_polyline": enu_pts[::4] + [enu_pts[-1]],
        })
    return {
        "available": True,
        "source": "OSRM public OSM driving graph (read-only query, 2026-11-25)",
        "start_wgs84": [30.641744, 76.738906],
        "end_wgs84": [30.742500, 76.810500],
        "routes": routes_out,
    }


def build_landmark_registry(dem_ds, dem_inv, dem_arr):
    """Build verified, honest Tricity Landmark Registry (Section 9)."""
    def make_entry(
        lid, name, city, sector, lat, lon, source_ev, confidence,
        footprint_info, height_ev, status_ev, notes, osm_id=None, rera_id=None,
        alt_pin_note=None
    ):
        x, y, _ = frame.to_local(lon, lat)
        z_egm = round(sample_dem_egm2008(dem_ds, dem_inv, dem_arr, lon, lat), 3)
        z_loc = round(z_egm - ORIGIN_ELEV_EGM2008_M, 3)
        ux, uy, uz = frame.local_to_unreal(x, y, z_loc)
        ix, iy = mt_index(x, y, MACRO_TILE_M)
        rx, ry = math.floor(ix / 2), math.floor(iy / 2)
        in_82a = (-1000.0 <= x <= 1000.0 and -1000.0 <= y <= 1000.0)
        in_82a_snap = (-1008.0 <= x <= 1008.0 and -1008.0 <= y <= 1008.0)
        in_sukhna = (5700.0 <= x <= 9732.0 and 9600.0 <= y <= 13632.0)
        return {
            "landmark_id": lid,
            "verified_name": name,
            "city": city,
            "sector_or_area": sector,
            "wgs84_lat_lon": [round(lat, 6), round(lon, 6)],
            "local_enu_m": [round(x, 2), round(y, 2), z_loc],
            "elevation_egm2008_m": z_egm,
            "unreal_transform_cm": {
                "location": [round(ux, 1), round(uy, 1), round(uz, 1)],
                "rotation_deg": [0.0, 0.0, 0.0],
                "scale": [1.0, 1.0, 1.0],
            },
            "distance_from_amity_km": round(math.hypot(x, y) / 1000.0, 2),
            "tile_ownership": {
                "macro_tile_id": mt_id(ix, iy, "MT"),
                "macro_tile_index": [ix, iy],
                "regional_tile_id": mt_id(rx, ry, "RT"),
            },
            "region_membership": {
                "inside_current_mohali_82a_2km": in_82a,
                "inside_snapped_mohali_82a_2016m": in_82a_snap,
                "inside_current_chandigarh_sukhna": in_sukhna,
            },
            "osm_id": osm_id,
            "rera_id": rera_id,
            "footprint_and_boundary": footprint_info,
            "source_evidence": source_ev,
            "height_evidence": height_ev,
            "construction_status_evidence": status_ev,
            "confidence_level": confidence,
            "ambiguity_or_caveat": alt_pin_note,
            "notes_for_claude": notes,
        }

    landmarks = [
        # --- 1. Core user-requested developments ---
        make_entry(
            "LM_AMITY_PUNJAB", "Amity University Punjab", "mohali", "Sector 82A (IT City)",
            30.641744, 76.738906,
            "Official Amity compliance report PDF (30 38'30.28\"N, 76 44'20.06\"E); config/tricity_regions.json world_origin; config/landmark_overrides.json",
            "HIGH_OFFICIAL_COMPLIANCE_DOCUMENT",
            {"type": "circle_override_approx", "radius_m": 230.0, "published_campus_acres": 40.44, "osm_polygon_available": False},
            {"verified": False, "evidence": "Multi-storey academic blocks (existing hand-built Amity Horror campus assets); no OSM height tags"},
            {"status": "operational_expanding", "evidence": "Active university campus; existing hand-built Unreal assets at Z=0 plateau"},
            "World origin (0,0). Preserve hand-built Amity campus override plateau (r=230 m) at Z=0.0 m local.",
            osm_id=None,
        ),
        make_entry(
            "LM_MARBELLA_GRAND", "Marbella Grand (SRG Group — GHS Site No. 3)", "mohali", "Sector 82A (IT City / Airport Rd)",
            30.654900, 76.732900,
            "Punjab RERA PBRERA-SAS81-PR0391; Mapcarta Sector 82/IT City locality pin (30.6549, 76.7329); corroborating local OSM node/11892007743 ('Plot no. 59 Near Marbella Grand It City Sector 82A Mohali') at (30.647088, 76.743985, ENU +477.6/+599.9 m)",
            "MEDIUM_NEEDS_EXACT_PARCEL_PIN_SURVEY",
            {"type": "parcel_approximate", "published_area_acres": 11.13, "approx_area_m2": 45041, "osm_polygon_available": False},
            {"verified": False, "evidence": "RERA/developer filings: 8 to 10 high-rise towers, 21 to 24 floors (~70-75 m inferred height); NO verified lidar/survey height"},
            {"status": "advanced_construction_delayed_possession", "evidence": "Original RERA target Dec 2024; Punjab RERA delay orders; nearing completion/partial occupancy 2025-2026"},
            "Major Sector 82A skyline landmark! DO NOT place towers until exact parcel polygon is confirmed between local OSM proximity node (+478, +600 m inside 82A) and Mapcarta centroid (-575, +1460 m just north of 82A).",
            osm_id="nearby_ref:node/11892007743",
            rera_id="PBRERA-SAS81-PR0391",
            alt_pin_note="CRITICAL PIN UNCERTAINTY: Local OSM node/11892007743 cites 'Near Marbella Grand' at (30.647088, 76.743985) [INSIDE mohali_82a_amity, ENU (+478, +600)m], whereas Mapcarta lists (30.6549, 76.7329) [OUTSIDE 82A by 460 m north]. Exact GHS-3 GMADA site polygon must be verified on satellite/survey before skyline placement.",
        ),
        make_entry(
            "LM_MCC_AEROCITY", "Mohali Citi Centre (MCC 1–5 / Walk / Avenue — STJ Group)", "mohali", "GMADA Aerocity Blocks E & F (Airport Rd PR-7)",
            30.634256, 76.765075,
            "SEIAA Punjab Environmental Clearance filing for STJ Aerocity Block E/F commercial hub (30°38'03.32\"N, 76°45'54.27\"E); STJ/GMADA Aerocity Airport Road frontage records",
            "MEDIUM_EC_FILING_MULTI_PHASE_COMPLEX",
            {"type": "multi_block_commercial_strip", "osm_polygon_available": False, "phases": ["MCC 1", "MCC 2", "MCC 3", "MCC 4", "MCC 5", "MCC Walk", "MCC Avenue"]},
            {"verified": False, "evidence": "SCO commercial blocks + double-height showrooms (typically G+3 to G+4, ~14-18 m inferred); no verified OSM heights"},
            {"status": "operational_and_phased_construction", "evidence": "Earlier blocks operational along PR-7 Airport Road; expansion phases under SEIAA EC modifications"},
            "Major commercial SCO retail landmark ~2.64 km ESE of Amity along Airport Road (outside current 2x2 km 82A region, inside MT_p002_m001). Note: generic geocoders mistakenly place MCC at Sector 66/67 (30.6794, 76.7288) — verified Aerocity Block E/F sits at ~30.634 N, 76.765 E.",
            osm_id=None,
            alt_pin_note="Multi-phase commercial corridor spanning Aerocity Blocks E & F along PR-7; individual MCC 1-5 footprints are not yet tagged in OSM and require digitizing when extracting Aerocity tiles.",
        ),
        make_entry(
            "LM_FALCON_VIEW_JLPL", "JLPL Falcon View (Sector 66A — Janta Land Promoters)", "mohali", "Sector 66A (Airport Rd / JLPL Super Mega Park)",
            30.660000, 76.739100,
            "Punjab RERA PBRERA-SAS81-PM0003 (phases PM0002/PM0004); JLPL Super Mega Mixed Use Integrated Industrial Park (Sectors 66A, 82, 83) filings; approximate GPS pin (30.6600, 76.7391)",
            "MEDIUM_NEEDS_USER_AND_POLYGON_CONFIRMATION",
            {"type": "gated_highrise_parcel_approx", "published_area_acres": 28.5, "approx_area_m2": 115335, "osm_polygon_available": False},
            {"verified": False, "evidence": "Developer/RERA spec: 10 high-rise towers, Stilt + 15 floors (~48-52 m inferred height, Hafeez Contractor design); no OSM height tags"},
            {"status": "operational_populated_society", "evidence": "Delivered and inhabited multi-tower society with 17+ acres landscaped greens"},
            "Prominent high-rise skyline landmark ~2.02 km straight north of Amity along Airport Road (MT_p000_p002, immediately north of Sector 82A). Confirm with user whether 'Falcon' refers exclusively to JLPL Falcon View (Sector 66A) or also another local Sector 82A Falcon parcel.",
            osm_id=None,
            rera_id="PBRERA-SAS81-PM0003",
            alt_pin_note="USER CONFIRMATION NEEDED: Confirm intended Falcon development is JLPL Falcon View (Sector 66A, ~2.0 km N of Amity) and verify exact gate/tower polygon before building placement.",
        ),

        # --- 2. Verified local Sector 82A / IT City / Corridor landmarks ---
        make_entry(
            "LM_JLPL_IND_82", "JLPL Industrial Area Sector 82 (Labat Asia OSM Anchor)", "mohali", "Sector 82 / 82A NW Edge",
            30.649548, 76.733278,
            "Local cached OSM way/540614417 ('Labat Asia Private Limited', addr:street='JLPL industrial area Sector 82')",
            "HIGH_VERIFIED_OSM_POLYGON",
            {"type": "osm_way_polygon", "osm_nodes": 6, "osm_polygon_available": True},
            {"verified": False, "evidence": "OSM building=office; no height tag"},
            {"status": "operational", "evidence": "Active industrial/commercial office cluster inside mohali_82a_amity NW corner (Cluster C03)"},
            "CRITICAL LAND-USE EVIDENCE: Proves NW cluster C03 (183 buildings, X[-992..-217], Y[692..1000]) is JLPL Industrial Area Sector 82 (industrial/office plots), NOT a residential PG neighborhood.",
            osm_id="way/540614417",
        ),
        make_entry(
            "LM_INFOSYS_MOHALI_83A", "Infosys Campus Mohali (Sector 83 Alpha IT City)", "mohali", "Sector 83A (IT City)",
            30.636872, 76.731542,
            "Infosys Environmental Clearance filing Corner A (30°38'12.74\"N, 76°43'53.55\"E), Plots 1-3 Sector 83A IT City",
            "MEDIUM_HIGH_EC_CORNER_VERIFIED",
            {"type": "campus_corner_reference", "approx_lat_range": [30.632, 30.636], "approx_lon_range": [76.731, 76.734], "osm_polygon_available": False},
            {"verified": False, "evidence": "Modern corporate IT campus blocks; exact height unverified"},
            {"status": "operational_phased", "evidence": "Active IT City Mohali campus (distinct from Infosys Chandigarh IT Park OSM way/1155187155 at ENU +9879, +9638 m)"},
            "Sits in SW Sector 83A (MT_m001_m001), overlapping the SW edge of mohali_82a_amity (-699, -551 m).",
        ),
        make_entry(
            "LM_PLAKSHA_UNIV", "Plaksha University", "mohali", "Sector 83A / 101A (IT City)",
            30.631651, 76.726070,
            "Live OSM node/12752164667 & way/1319180691 (Plaksha University Tennis Court)",
            "HIGH_VERIFIED_OSM_NODE",
            {"type": "osm_node_and_partial_campus_ways", "published_campus_acres": 50.0, "osm_polygon_available": True},
            {"verified": False, "evidence": "Academic/hostel campus; no OSM height tag"},
            {"status": "operational", "evidence": "Active university campus ~1.66 km SW of Amity (MT_m002_m002, just outside current 2x2 km 82A box)"},
            "Key neighboring university south-west of Sector 82A.",
            osm_id="node/12752164667",
        ),
        make_entry(
            "LM_IISER_MOHALI", "IISER Mohali", "mohali", "Sector 81 (Knowledge City)",
            30.663127, 76.727016,
            "Live OSM way/760710072 (+ library way/761039330, guest house way/761039323 levels=8, lecture hall way/761039331 levels=2)",
            "HIGH_VERIFIED_OSM_POLYGON_WITH_PARTIAL_LEVELS",
            {"type": "osm_way_polygon", "osm_polygon_available": True},
            {"verified": True, "evidence": "Partial OSM building:levels verified: Guest House=8 levels, Lecture Hall=2 levels"},
            {"status": "operational", "evidence": "Established institutional campus along corridor (~2.63 km NNW of Amity)"},
            "Major Knowledge City institutional anchor on corridor toward Chandigarh.",
            osm_id="way/760710072",
        ),
        make_entry(
            "LM_ISB_MOHALI", "Indian School of Business (ISB) Mohali", "mohali", "Sector 81 (Knowledge City)",
            30.669872, 76.726792,
            "Live OSM way/620259748 (ISB Mohali Internal Road)",
            "HIGH_VERIFIED_OSM_ROAD_ANCHOR",
            {"type": "osm_internal_road_anchor", "osm_polygon_available": False},
            {"verified": False, "evidence": "Campus academic & residential blocks; no OSM height tag"},
            {"status": "operational", "evidence": "Established business school campus (~3.33 km NNW of Amity)"},
            "Adjacent north of IISER Mohali in Sector 81.",
            osm_id="way/620259748",
        ),
        make_entry(
            "LM_BESTECH_SQUARE", "Bestech Square & Bestech Business Tower", "mohali", "Sector 66",
            30.675883, 76.740344,
            "Live OSM way/732508129 (Bestech Business Tower, building:levels=9) & way/732508664 (Bestech Square)",
            "HIGH_VERIFIED_OSM_POLYGON_WITH_LEVELS",
            {"type": "osm_way_polygon", "osm_polygon_available": True},
            {"verified": True, "evidence": "OSM building:levels=9 on Bestech Business Tower"},
            {"status": "operational", "evidence": "Major Mohali Sector 66 mall & corporate tower along corridor (~3.79 km N of Amity)"},
            "Prominent skyline & retail anchor directly north of Sector 82A.",
            osm_id="way/732508129",
        ),
        make_entry(
            "LM_CP67_MALL", "CP67 Mall", "mohali", "Sector 67 (Airport Rd)",
            30.678105, 76.723102,
            "Live OSM way/1531386623 & node/13147982801",
            "HIGH_VERIFIED_OSM_POLYGON",
            {"type": "osm_way_polygon", "osm_polygon_available": True},
            {"verified": False, "evidence": "Multi-storey commercial mall + office tower; no OSM height tag"},
            {"status": "operational", "evidence": "Active landmark mall on Airport Rd Sector 67 (~4.31 km NNW of Amity)"},
            "Key commercial skyline anchor on western Airport Road approach.",
            osm_id="way/1531386623",
        ),
        make_entry(
            "LM_CHD_INTL_AIRPORT", "Shaheed Bhagat Singh (Chandigarh) International Airport", "mohali", "Jheurheri / Aerocity",
            30.668528, 76.786522,
            "Live OSM way/375252499 (Chandigarh Airport Terminal) & relation/12223608 (aerodrome)",
            "HIGH_VERIFIED_OSM_POLYGON",
            {"type": "osm_relation_and_terminal_way", "osm_polygon_available": True},
            {"verified": False, "evidence": "Low-rise wide-span terminal building + ATC tower"},
            {"status": "operational", "evidence": "Active international airport (~5.44 km ENE of Amity)"},
            "Major aviation/skyline exclusion & landmark zone east of Airport Road.",
            osm_id="way/375252499",
        ),
        make_entry(
            "LM_PCA_STADIUM", "PCA IS Bindra Cricket Stadium", "mohali", "Sector 64",
            30.690859, 76.737431,
            "Cached places_resolved.json OSM way/664455147",
            "HIGH_VERIFIED_OSM_POLYGON",
            {"type": "osm_way_polygon", "osm_polygon_available": True},
            {"verified": False, "evidence": "Open stadium bowl + floodlight towers"},
            {"status": "operational", "evidence": "Active international cricket stadium (~5.45 km N of Amity)"},
            "Iconic Mohali skyline landmark with tall floodlight masts.",
            osm_id="way/664455147",
        ),
        make_entry(
            "LM_ELANTE_MALL", "Nexus Elante Mall", "chandigarh", "Industrial Area Phase I",
            30.705328, 76.801145,
            "Live OSM way/544678737 & cached places_resolved.json",
            "HIGH_VERIFIED_OSM_POLYGON",
            {"type": "osm_way_polygon", "osm_polygon_available": True},
            {"verified": False, "evidence": "Large regional shopping mall + Hyatt Regency hotel + office complex"},
            {"status": "operational", "evidence": "Major Chandigarh commercial anchor directly along OSRM Route 1 (Purv Marg, ~9.23 km NE of Amity)"},
            "Primary mid-corridor landmark on the Purv Marg Amity->Sukhna highway route.",
            osm_id="way/544678737",
        ),
        make_entry(
            "LM_SECTOR_17_CHD", "Sector 17 Plaza (City Centre)", "chandigarh", "Sector 17",
            30.740065, 76.782589,
            "Cached places_resolved.json OSM relation/7893056",
            "HIGH_VERIFIED_OSM_BOUNDARY",
            {"type": "osm_admin_polygon", "osm_polygon_available": True},
            {"verified": False, "evidence": "Le Corbusier brutalist 4-storey commercial plaza"},
            {"status": "operational", "evidence": "Historic Chandigarh civic center (~11.68 km NNE of Amity, along OSRM Route 2)"},
            "Core Chandigarh urban center along OSRM Route 2 (Himalaya Marg -> Uttar Marg).",
            osm_id="relation/7893056",
        ),
        make_entry(
            "LM_ROCK_GARDEN", "Rock Garden of Chandigarh", "chandigarh", "Sector 1",
            30.753200, 76.806630,
            "Cached places_resolved.json",
            "HIGH_VERIFIED_OSM_ANCHOR",
            {"type": "cached_landmark_anchor", "osm_polygon_available": True},
            {"verified": False, "evidence": "Sculpture garden & terraced waterfalls"},
            {"status": "operational", "evidence": "Adjacent northwest of Sukhna Lake (~13.96 km NE of Amity); captured inside snapped 5x5 Sukhna tile block"},
            "Falls directly inside snapped chandigarh_sukhna macro-tile MT_p006_p012.",
        ),
        make_entry(
            "LM_SUKHNA_LAKE", "Sukhna Lake", "chandigarh", "Sector 1 / Lakefront",
            30.741978, 76.817675,
            "Verified OSM relation/8421510 (1.368 km2 open water, 4 islets, 2.49 km promenade way/1024118089); compiled in WorldData/Compiled/chandigarh_sukhna/",
            "HIGH_VERIFIED_OSM_AND_DEM_SYNTHETIC_BATHYMETRY",
            {"type": "osm_multipolygon_with_4_islets", "mapped_water_area_km2": 1.368, "osm_polygon_available": True},
            {"verified": True, "evidence": "Water surface verified 352.50 m EGM2008 (+52.91 m local); depth 2.4 m avg / 4.9 m max synthetic from published summary"},
            {"status": "operational_compiled_isolated_hero", "evidence": "Isolated UE5 map /Game/Tricity_UT/Simulation/Tricity_SukhnaLake built & drive-tested"},
            "Primary northern destination landmark (13.43 km geodesic / 17.38 km road distance from Amity).",
            osm_id="relation/8421510",
        ),
        make_entry(
            "LM_PKL_SECTOR_05", "Panchkula Sector 5 (City Centre)", "panchkula", "Sector 5",
            30.698510, 76.855330,
            "Cached places_resolved.json",
            "HIGH_VERIFIED_OSM_ANCHOR",
            {"type": "sector_center_anchor", "osm_polygon_available": False},
            {"verified": False, "evidence": "Low-to-mid-rise Haryana planned sector"},
            {"status": "operational", "evidence": "Panchkula urban hub (~12.81 km ENE of Amity)"},
            "Eastern Tricity expansion anchor (MT_p010_p006).",
        ),
        make_entry(
            "LM_MANSA_DEVI", "Mata Mansa Devi Temple", "panchkula", "Sector 4 / Mansa Devi Complex",
            30.723800, 76.860830,
            "Cached places_resolved.json",
            "HIGH_VERIFIED_OSM_ANCHOR",
            {"type": "landmark_anchor", "osm_polygon_available": False},
            {"verified": False, "evidence": "Temple complex in Shivalik foothills"},
            {"status": "operational", "evidence": "Major Panchkula cultural landmark (~14.81 km NE of Amity, MT_p011_p009)"},
            "Connects eastern Sukhna perimeter to Panchkula.",
        ),
    ]

    return {
        "schema": "tricity-landmark-registry-v1",
        "coordinate_system": frame.describe(),
        "vertical_origin_egm2008_m": ORIGIN_ELEV_EGM2008_M,
        "meshes_generated": False,
        "total_landmarks": len(landmarks),
        "confidence_breakdown": dict(Counter(l["confidence_level"] for l in landmarks)),
        "landmarks": landmarks,
    }


def main():
    with rasterio.open(DEM_TIF) as ds:
        dem_arr = ds.read(1)
        dem_inv = ~ds.transform

        r_82a = analyze_region_road_crossings(
            "mohali_82a_amity",
            WC / "WorldData" / "Compiled" / "mohali_82a_amity" / "roads.json",
            WC / "WorldData" / "Compiled" / "mohali_82a_amity" / "lanes.json",
            ds, dem_inv, dem_arr,
        )
        r_sukhna = analyze_region_road_crossings(
            "chandigarh_sukhna",
            WC / "WorldData" / "Compiled" / "chandigarh_sukhna" / "roads.json",
            WC / "WorldData" / "Compiled" / "chandigarh_sukhna" / "lanes_3d.json",
            ds, dem_inv, dem_arr,
        )
        corridor = analyze_osrm_corridor(ds, dem_inv, dem_arr)
        lm_reg = build_landmark_registry(ds, dem_inv, dem_arr)

    road_conn = {
        "schema": "tricity-road-boundary-connections-v1",
        "ownership_rules": {
            "segment_ownership": "Deterministic half-open midpoint rule: seg belongs to tile MT_{floor(mid_x/1008)}_{floor(mid_y/1008)}. Guarantees 0 duplicates and 0 gaps.",
            "junction_ownership": "Global OSM node ID owned by tile MT_{floor(node_x/1008)}_{floor(node_y/1008)}.",
            "roundabout_ownership": "Entire roundabout way/ring owned atomically by centroid tile of its OSM way/relation; entry/exit spokes connect via shared global OSM node IDs.",
            "bridge_and_underpass_rule": "Ways with bridge=yes or layer!=0 skip Pass 2A terrain grading beneath span; deck elevations pinned via cubic Hermite ramp over 24 m approach inside 128 m halo.",
            "elevation_and_tangent_continuity": "Both adjacent tiles solve longitudinal Z(s) over the full halo-buffered OSM edge between global junction nodes on the shared global DEM, yielding identical border Z and dz/ds.",
        },
        "compiled_region_analyses": {
            "mohali_82a_amity": r_82a,
            "chandigarh_sukhna": r_sukhna,
        },
        "amity_to_sukhna_corridor_routes": corridor,
    }

    (OUT_DIR / "road_boundary_connections.json").write_text(json.dumps(road_conn, indent=2), encoding="utf-8")
    (OUT_DIR / "landmark_coordinate_registry.json").write_text(json.dumps(lm_reg, indent=2), encoding="utf-8")
    print(f"Wrote road_boundary_connections.json:")
    print(f"  mohali_82a_amity: {r_82a['total_roads']} roads, {r_82a['total_segments']} segs (dups={r_82a['duplicate_segment_ids']}), {r_82a['macro_1008m_tile_crossings_count']} macro-tile crossings, {r_82a['fine_128m_tile_crossings']} 128m crossings")
    print(f"  chandigarh_sukhna: {r_sukhna['total_roads']} roads, {r_sukhna['total_segments']} segs (dups={r_sukhna['duplicate_segment_ids']}), {r_sukhna['macro_1008m_tile_crossings_count']} macro-tile crossings, {r_sukhna['fine_128m_tile_crossings']} 128m crossings")
    print(f"Wrote landmark_coordinate_registry.json ({lm_reg['total_landmarks']} landmarks)")
    print("  Confidence breakdown:", lm_reg["confidence_breakdown"])


if __name__ == "__main__":
    main()
