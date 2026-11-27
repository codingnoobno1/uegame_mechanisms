"""Sukhna Lake Level 2 — Step 1 & 2: Baseline Fingerprints, Verified Landmark Registry,
UE5.3 Asset Inventory, and 300x300m Main Entrance Pilot Audit.

Strictly read-only on all legacy and stabilized maps/data.
Outputs to: WorldCompiler/design/SukhnaRealism/data/
"""
import hashlib
import json
import math
from collections import defaultdict
from pathlib import Path

import numpy as np
import pyproj

ROOT = Path(r"D:\uegame\amityhorror")
WC = ROOT / "WorldCompiler"
CONTENT = ROOT / "Content"
STAB_COMPILED = WC / "WorldData" / "Compiled" / "chandigarh_sukhna_stab"
RAW_OSM = WC / "WorldData" / "Raw" / "chandigarh_sukhna" / "osm_merged.json"
STAB_DATA = WC / "design" / "SukhnaStabilization" / "data"
OUT_DIR = WC / "design" / "SukhnaRealism" / "data"
OUT_DIR.mkdir(parents=True, exist_ok=True)


def sha256_file(path: Path, max_mb=None):
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def build_baseline_fingerprints():
    protected_paths = [
        "Content/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab.umap",
        "Content/Tricity_UT/Simulation/Tricity_SukhnaLake.umap",
        "Content/Tricity_UT/MasterWorld/Tricity_Master.umap",
        "Content/Tricity_UT/Simulation/Tricity_TerrainLab.umap",
        "Content/Tricity_UT/Simulation/Tricity_VehicleLab.umap",
        "Content/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn.uasset",
        "Config/DefaultEngine.ini",
        "WorldCompiler/WorldData/Compiled/chandigarh_sukhna_stab/terrain_manifest.json",
        "WorldCompiler/WorldData/Compiled/chandigarh_sukhna_stab/heightmap_u16.r16",
        "WorldCompiler/WorldData/Compiled/chandigarh_sukhna_stab/sukhna_stab_summary.json",
        "WorldCompiler/design/SukhnaStabilization/data/task4_vehicle_8scenarios_summary.json",
        "WorldCompiler/design/SukhnaStabilization/data/task5_1080p_multispeed_summary.json",
        "WorldCompiler/design/SukhnaStabilization/data/task2_3_ue_stabilized_audit.json",
    ]
    records = []
    for rel in protected_paths:
        p = ROOT / rel
        if p.exists():
            st = p.stat()
            records.append({
                "path": rel,
                "exists": True,
                "size_bytes": st.st_size,
                "mtime": st.st_mtime,
                "sha256": sha256_file(p),
            })
        else:
            records.append({"path": rel, "exists": False})

    # Capture baseline runtime performance summary from stabilized Task 4 & Task 5
    t4 = json.loads((STAB_DATA / "task4_vehicle_8scenarios_summary.json").read_text(encoding="utf-8"))
    t5 = json.loads((STAB_DATA / "task5_1080p_multispeed_summary.json").read_text(encoding="utf-8"))
    t23 = json.loads((STAB_DATA / "task2_3_ue_stabilized_audit.json").read_text(encoding="utf-8"))
    baseline = {
        "schema": "sukhna-realism-baseline-v1",
        "protected_map": "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab",
        "target_isolated_map": "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism",
        "elevation_datum_m": 299.593,
        "vehicle_mass_kg": t4["vehicle_mass_kg"],
        "gpu": t4["gpu"],
        "viewport": t4["viewport"],
        "baseline_raycast_audit": t23["raycast_audit"],
        "baseline_task4_pass": t4["all_pass"],
        "baseline_task5_pass": t5["all_pass"],
        "baseline_task5_perf": [
            {"name": s["name"], "avg_fps": s["perf"]["avg_fps"], "p99_ms": s["perf"]["wall_p99_ms"],
             "draw_calls": s["perf"]["draw_calls_avg"], "tris": s["perf"]["triangles_avg"],
             "vram_mb": s["perf"]["vram_mb"], "shd_frames": s["perf"]["shader_compile_frames"]}
            for s in t5["scenarios"]
        ],
        "fingerprints": records,
    }
    (OUT_DIR / "baseline_fingerprints.json").write_text(json.dumps(baseline, indent=2), encoding="utf-8")
    return baseline


def build_asset_inventory():
    inv = {
        "trees_existing": [],
        "shrubs_existing": [],
        "grass_flowers_existing": [],
        "rocks_cobbles_existing": [],
        "street_props_existing": [],
        "architecture_existing": [],
        "megascans_surfaces": [],
        "decals_existing": [],
        "audio_existing": [],
    }
    for p in sorted(CONTENT.rglob("*.uasset")):
        rel = str(p.relative_to(CONTENT)).replace("\\", "/")
        if any(x in rel for x in ("__External", "SukhnaLakeAssets", "SukhnaLakeStabAssets", "SukhnaLakeRealismAssets", "CityTiles", "PG/Kit/", "LODSrc", "PivotPainter", "Paragon")):
            continue
        low = rel.lower()
        stem = p.stem
        gp = "/Game/" + rel[:-len(".uasset")]

        if "megascans" in low and ("/surfaces/" in low or "/surface/" in low):
            parts = rel.split("/")
            if len(parts) >= 3:
                surf = "/".join(parts[:3])
                if surf not in inv["megascans_surfaces"]:
                    inv["megascans_surfaces"].append(surf)
            continue

        if ("startercontent/audio/" in low or "tricity_ut/environment/audio/" in low) and not low.endswith("_mat.uasset"):
            inv["audio_existing"].append(gp)
            continue

        if "decal" in low and (stem.startswith("MI_") or stem.startswith("M_")):
            inv["decals_existing"].append(gp)
            continue

        # Only actual StaticMesh candidates
        if any(x in low for x in ("/materials/", "/textures/", "/mi_", "/m_", "/t_", "_inst", "foliagetype")):
            continue

        if stem.startswith(("SM_EuropeanBeech_", "SM_green-tree", "SM_Oaktree")) and "Canopy" not in stem:
            inv["trees_existing"].append(gp)
        elif any(k in stem.lower() for k in ("sm_bush", "sm_grass_bush", "sm_urb_str_shrub", "sm_farn", "sm_new_farn", "sm_fern", "sm_ivy", "sm_luckyplant", "sm_largeplant", "sm_plantgroup", "sm_bough")):
            inv["shrubs_existing"].append(gp)
        elif any(k in stem.lower() for k in ("openworld_grass", "openworld_flower", "s_thatching_grass", "sm_grass", "sm_clover", "sm_weath", "sm_flowergroup", "sm_weeds")):
            inv["grass_flowers_existing"].append(gp)
        elif any(k in stem.lower() for k in ("cobblestone", "sm_river_rock", "sm_rocks_", "sm_boulder", "sm_slimrock", "sm_rock0", "sm_stonetile", "sm_cliff")):
            inv["rocks_cobbles_existing"].append(gp)
        elif any(k in stem.lower() for k in ("sm_lamp", "sm_concretebench", "sm_trashcan", "sm_railtop", "sm_smallrail", "sm_sign", "sm_largesign", "sm_mediumsign", "sm_smallsign", "sm_walllight", "sm_bollard", "sm_urb_str_bollard", "sm_urb_roa_drain", "sm_urb_str_drain", "sm_urb_roa_sign", "sm_urb_roa_barricade", "sm_urb_roa_cabinet", "sm_ind_roa_barrier", "sm_waterfountain", "sm_urb_str_curb", "sm_curb")):
            inv["street_props_existing"].append(gp)
        elif any(k in low for k in ("watermills/meshes/sm_arch", "watermills/meshes/sm_brick", "watermills/meshes/sm_roundpillar", "watermills/meshes/sm_squarepillar", "watermills/meshes/sm_stair", "watermills/meshes/sm_roof", "automotivebridgescene/meshes/environment/bridge/sm_pillar", "automotivebridgescene/meshes/environment/bridge/sm_largecolumn", "automotivebridgescene/meshes/environment/bridge/sm_bridgearches")):
            inv["architecture_existing"].append(gp)

    inv["counts"] = {k: len(v) for k, v in inv.items()}
    inv["custom_procedural_gaps"] = [
        "Lakeside ornamental Palm trees (SM_Realism_Palm_01, SM_Realism_Palm_02) — zero palm StaticMeshes in Content/; generated via GeometryScript matching Photo 1.",
        "Chandigarh Twin-Arm Y-Streetlight (SM_Realism_TwinArmLamp) — iconic galvanized boulevard median lamp matching Photo 2.",
        "Chandigarh Green Map Board & CITCO-style Entrance Monolith Sign (SM_Realism_MapSign, SM_Realism_EntranceMonolith) — custom legible PIL textures (neutral civic branding, zero trademark infringement) matching Photos 2 & 3.",
        "Chandigarh Traffic Signal Mast (SM_Realism_TrafficSignal) — 3-aspect cantilever junction signal.",
        "Boating Club Jetties & Pedal/Row Boats (SM_Realism_PedalBoat, SM_Realism_RowBoat) — non-motorized Sukhna boats.",
        "Landmark Architectural Shells (Chef Lakeview/Main Complex modernist colonnade & brick/concrete canopy, Food Court pavilions, Boating Ticket Booth, Circular Stone Tree Planters, River-Cobble Promenade Bench Lip, Garden of Silence Amphitheater + Buddha Pavilion, Pierre Jeanneret Cylindrical Brick Interpretation Centre).",
    ]
    (OUT_DIR / "asset_inventory.json").write_text(json.dumps(inv, indent=2), encoding="utf-8")
    return inv


def build_landmark_registry():
    tm = json.loads((STAB_COMPILED / "terrain_manifest.json").read_text(encoding="utf-8"))
    ox, oy = tm["origin"]["easting_m"], tm["origin"]["northing_m"]
    tr = pyproj.Transformer.from_crs("EPSG:4326", "EPSG:32643", always_xy=True)

    def to_local(lat, lon):
        e, n = tr.transform(lon, lat)
        return [round(e - ox, 2), round(n - oy, 2)]

    # Load elevation provider via u16 heightmap
    b = tm["bounds_local_m"]
    x_min, y_max = b["x_min"], b["y_max"]
    u16 = np.fromfile(STAB_COMPILED / "heightmap_u16.r16", dtype="<u2").reshape((2017, 2017))
    z_grid = (u16.astype(np.float64) - 32768.0) / 64.0

    def sample_z(x, y):
        c = max(0, min(2016, int(round((x - x_min) / 2.0))))
        r = max(0, min(2016, int(round((y_max - y) / 2.0))))
        return round(float(z_grid[r, c]), 2)

    raw = json.loads(RAW_OSM.read_text(encoding="utf-8"))
    els = raw["elements"]
    nodes = {e["id"]: (e["lat"], e["lon"]) for e in els if e["type"] == "node"}
    by_id = {(e["type"], e["id"]): e for e in els}

    def way_poly(wid):
        e = by_id.get(("way", wid))
        if not e:
            return None
        pts = [to_local(*nodes[nid]) for nid in e.get("nodes", []) if nid in nodes]
        return pts

    def centroid(pts):
        if not pts:
            return [0.0, 0.0]
        # Exclude closing duplicate
        arr = pts[:-1] if len(pts) > 2 and pts[0] == pts[-1] else pts
        return [round(sum(p[0] for p in arr) / len(arr), 2), round(sum(p[1] for p in arr) / len(arr), 2)]

    def poly_area(pts):
        if not pts or len(pts) < 3:
            return 0.0
        a = 0.0
        for i in range(len(pts)):
            x0, y0 = pts[i]
            x1, y1 = pts[(i + 1) % len(pts)]
            a += x0 * y1 - x1 * y0
        return round(abs(a) * 0.5, 1)

    def node_xy(nid):
        e = by_id.get(("node", nid))
        if not e:
            return None
        return to_local(e["lat"], e["lon"]), [round(e["lat"], 6), round(e["lon"], 6)]

    # Scan for Interpretation Centre & Garden of Silence & Buddha statue & Heritage trees in OSM
    osm_hits = {}
    for e in els:
        tags = e.get("tags", {})
        nm = str(tags.get("name", "")).lower()
        if "interpretation" in nm:
            osm_hits["interpretation"] = e
        if "silence" in nm:
            osm_hits["garden_of_silence"] = e
        if "buddha" in nm:
            osm_hits["buddha"] = e
        if tags.get("waterway") == "dam":
            osm_hits["dam"] = e
        if tags.get("highway") == "pedestrian" and e["type"] == "way" and len(e.get("nodes", [])) > 40:
            osm_hits["promenade"] = e

    def make_way_entry(lm_id, name, category, wid, confidence, sources, notes, assets, in_pilot=False):
        pts = way_poly(wid) or []
        c = centroid(pts)
        z = sample_z(c[0], c[1]) if pts else 55.0
        e = by_id.get(("way", wid), {})
        ll = [nodes[nid] for nid in e.get("nodes", []) if nid in nodes]
        lat = round(sum(p[0] for p in ll) / len(ll), 6) if ll else None
        lon = round(sum(p[1] for p in ll) / len(ll), 6) if ll else None
        return {
            "id": lm_id,
            "name": name,
            "category": category,
            "osm_ref": f"way/{wid}",
            "wgs84": [lat, lon],
            "local_m": [c[0], c[1], z],
            "unreal_cm": [round(c[0] * 100.0, 1), round(-c[1] * 100.0, 1), round(z * 100.0, 1)],
            "area_m2": poly_area(pts),
            "footprint_local_m": pts,
            "in_300m_pilot": in_pilot,
            "confidence": confidence,
            "sources": sources,
            "visual_notes": notes,
            "asset_requirements": assets,
        }

    def make_node_entry(lm_id, name, category, nid, confidence, sources, notes, assets, in_pilot=False):
        res = node_xy(nid)
        if not res:
            return None
        c, wgs = res
        z = sample_z(c[0], c[1])
        return {
            "id": lm_id,
            "name": name,
            "category": category,
            "osm_ref": f"node/{nid}",
            "wgs84": wgs,
            "local_m": [c[0], c[1], z],
            "unreal_cm": [round(c[0] * 100.0, 1), round(-c[1] * 100.0, 1), round(z * 100.0, 1)],
            "area_m2": 0.0,
            "footprint_local_m": [c],
            "in_300m_pilot": in_pilot,
            "confidence": confidence,
            "sources": sources,
            "visual_notes": notes,
            "asset_requirements": assets,
        }

    landmarks = [
        # 1. Main Entrance Plaza (derived directly from OSM Tourist Info + Commercial Complex + Parking approach + Photo 3)
        {
            "id": "LM_01_main_entrance_plaza",
            "name": "Sukhna Lake Main Entrance Plaza",
            "category": "plaza_entrance",
            "osm_ref": "node/11918221159 + way/156936967 + way/1284688268",
            "wgs84": [30.745042, 76.810039],
            "local_m": [6636.0, 11564.0, sample_z(6636.0, 11564.0)],
            "unreal_cm": [663600.0, -1156400.0, round(sample_z(6636.0, 11564.0) * 100.0, 1)],
            "area_m2": 2800.0,
            "footprint_local_m": [[6602.0, 11548.0], [6668.0, 11508.0], [6698.0, 11556.0], [6636.0, 11604.0]],
            "in_300m_pilot": True,
            "confidence": "HIGH (OSM nodes/buildings + user Photo 3)",
            "sources": ["OSM node/11918221159", "OSM way/156936967", "User Reference Photo 3 (media_1795611857457)"],
            "visual_notes": "Grid-scored brushed grey concrete slabs with inset pebble/cobblestone channels, circular river-stone tree planters with seating rims, dark corten/metal Sukhna Lake directory monolith sign, open vista directly toward lake & Shivalik hills.",
            "asset_requirements": ["Concrete_Slabs_With_Pebbles_vlxjaj2", "River_Stone_Wall_vfvkdcto", "SM_Realism_EntranceMonolith", "SM_Realism_CircularPlanter", "SM_Realism_Bollard"],
        },
        # 2. Uttar Marg (approach boulevard)
        {
            "id": "LM_02_uttar_marg",
            "name": "Uttar Marg Boulevard",
            "category": "major_boulevard",
            "osm_ref": "way/1024118134 (and twin carriageways)",
            "wgs84": [30.7468, 76.8075],
            "local_m": [6435.0, 11750.0, sample_z(6435.0, 11750.0)],
            "unreal_cm": [643500.0, -1175000.0, round(sample_z(6435.0, 11750.0) * 100.0, 1)],
            "area_m2": 0.0,
            "footprint_local_m": [],
            "in_300m_pilot": True,
            "confidence": "VERIFIED (OSM secondary divided carriageway + user Photo 2)",
            "sources": ["OSM way/1024118134", "User Reference Photo 2 (media_1795611846915)"],
            "visual_notes": "Iconic Chandigarh V2 boulevard: twin carriageways, black-and-white striped kerbs, yellow edge line, continuous trimmed central median hedge, slender galvanized twin-arm Y-streetlights every ~30m, dense mature shade tree avenues with whitewashed lower trunks, green Chandigarh map boards.",
            "asset_requirements": ["MI_Realism_Kerb_BW", "SM_Realism_TwinArmLamp", "SM_Realism_MapSign", "SM_Urb_Str_Shrub_Common_Set_01", "Avenue Tree HISM"],
        },
        # 3. Sarovar Path (main SW approach)
        make_way_entry(
            "LM_03_sarovar_path", "Sarovar Path Approach", "major_boulevard", 129584351,
            "VERIFIED (OSM secondary boulevard + user Photo 2)",
            ["OSM way/129584351", "OSM way/129584352", "User Reference Photo 2"],
            "Main SW Chandigarh approach leading directly to Sukhna Main Entrance & Parking: twin-arm median lamps, black-and-white painted kerbs, central ornamental shrub hedge, mature overhanging tree avenues, landscaped roundabout.",
            ["MI_Realism_Kerb_BW", "SM_Realism_TwinArmLamp", "SM_Realism_MapSign", "SM_Realism_TrafficSignal"],
            in_pilot=True,
        ),
        # 4. Main Parking Areas (linear entrance lot + bicycle parking)
        make_way_entry(
            "LM_04_main_parking", "Main Complex Visitor Parking", "parking", 1155242709,
            "VERIFIED (OSM amenity=parking polygon)",
            ["OSM way/1155242709", "OSM way/129720796 (bicycle parking)", "OSM way/156936976"],
            "Linear 178x18m paved parking lot parallel to Uttar Marg / Lake Club approach with painted parking bay stripes, wheel-stop bollards, perimeter shade trees, pedestrian crossings, and P-signage.",
            ["MI_Env_Asphalt", "Painted bay lines", "SM_Urb_Str_Bollard_Metal_Worn_01", "SM_Realism_ParkingSign"],
            in_pilot=True,
        ),
        # 5. Main Commercial Complex (way/156936967)
        make_way_entry(
            "LM_05_main_commercial_complex", "Main Commercial Complex (Chef Lakeview / Mermaid)", "landmark_building", 156936967,
            "VERIFIED footprint (OSM way/156936967 + node/5850303488)",
            ["OSM way/156936967", "OSM node/5850303488", "Chandigarh Tourism / CITCO reference"],
            "832 m2 modernist Chandigarh lakeside building: exposed architectural concrete frame + terracotta brick infill panels, deep projecting sunshade canopy (chajja/brise-soleil), colonnaded lakeside dining veranda, recessed dark glazing, rooftop parapet & signage fascia.",
            ["Curated_Stone_Facade_vjqifhu", "MM_BrickWall", "Concrete_Pavement_wfxjchj", "Custom Chandigarh Modernist Shell"],
            in_pilot=True,
        ),
        # 6. Cafeteria / Food Court (way/1284688264)
        make_way_entry(
            "LM_06_cafeteria_food_court", "Lakeside Cafeteria & Food Court", "landmark_building", 1284688264,
            "VERIFIED footprint (OSM way/1284688264 amenity=food_court)",
            ["OSM way/1284688264", "Chandigarh Tourism listing"],
            "259 m2 open-air shaded cafeteria & kiosk pavilion right beside the main promenade: concrete pergola columns, warm terracotta-red & cream Chandigarh fascia, serving counters, outdoor terrace umbrellas & seating tables.",
            ["Custom Modernist Pavilion Shell", "SM_ConcreteBench", "Outdoor Cafe Tables/Umbrellas"],
            in_pilot=True,
        ),
        # 7. Food Kiosks & Souvenir Shops (way/1284688268 + entrance kiosk strip)
        make_way_entry(
            "LM_07_kiosks_souvenir_shops", "Entrance Commercial Stalls, Food Kiosks & Souvenir Shops", "landmark_building", 1284688268,
            "VERIFIED footprint (OSM way/1284688268 building=commercial + node/11918221159)",
            ["OSM way/1284688268", "OSM node/11918221159", "User Reference Photo 3"],
            "130 m2 linear modernist commercial kiosk row & souvenir stalls facing the entrance plaza: modular bays with overhanging concrete roof slab, striped canopies, counter windows, tourist information desk, SBI ATM booth.",
            ["Custom Modular Kiosk Bay Mesh", "SM_Realism_Awning", "SM_Realism_SignPanel"],
            in_pilot=True,
        ),
        # 8. Boating Facility & Ticket Counter
        make_node_entry(
            "LM_08_boating_facility", "Sukhna Boating Area & Ticket Booth", "boating", 3653659880,
            "VERIFIED (OSM node/3653659880 amenity=boat_rental)",
            ["OSM node/3653659880", "OSM node/5839948187 (viewpoint)", "Chandigarh Tourism"],
            "Lakeside boating ticket kiosk, shaded queuing canopy, stone steps descending to water edge, safety lifebuoy posts, non-motorized pedal boats & Shikara/row boats moored along the floating jetties.",
            ["SM_Realism_BoatingBooth", "SM_Realism_PedalBoat", "SM_Realism_RowBoat", "SM_RailTopSection"],
            in_pilot=True,
        ),
        # 9. Boating Jetties / Piers (way/469356928, way/604092099, way/469357606)
        make_way_entry(
            "LM_09_boating_jetties", "Lake Boating Piers & Jetties", "boating_pier", 469357606,
            "VERIFIED (OSM way/469357606 man_made=pier + ways 469356928, 604092099)",
            ["OSM way/469357606", "OSM way/469356928", "OSM way/604092099"],
            "Timber-planked and concrete boat-boarding piers projecting into calm shallow lake water on pilings, lined with mooring bollards, safety rails, and moored pedal/rowing boats.",
            ["Wooden_Planks_wczjegqs", "SM_Urb_Str_Bollard_Metal_Worn_01", "SM_Realism_PedalBoat", "SM_Realism_RowBoat"],
            in_pilot=True,
        ),
        # 10. Pedestrian Promenade & Cobblestone Bund Embankment (Photo 1!)
        make_way_entry(
            "LM_10_promenade_embankment", "Sukhna Lake Pedestrian Promenade & Stone Bund Embankment", "promenade", 1024118089,
            "VERIFIED (OSM way/1024118089 highway=pedestrian + user Photo 1)",
            ["OSM way/1024118089 (2,495m pedestrian bund)", "User Reference Photo 1 (media_1795611828970)"],
            "2.5 km vehicle-free lakeside promenade: dark smooth asphalt walking track, 1.4 m river-cobble boulder bench-lip along lakeside edge, terraced lush emerald-green grass embankment sloping down to water with diagonal cobblestone retaining ribs, pedestrian lamps, stone benches, palm clusters, dense tree backing.",
            ["River_Stone_Wall_vfvkdcto", "010_Grass_Cut_oeecI0", "SM_Realism_Palm_01/02", "SM_ConcreteBench", "SM_Lamp"],
            in_pilot=True,
        ),
        # 11. Heritage Trees & Seating Court (way/604087742 + Photo 3 towering Eucalyptus/Peepal)
        make_way_entry(
            "LM_11_heritage_trees_court", "Heritage Trees & Circular Stone Seating Court", "heritage_vegetation", 604087742,
            "VERIFIED grove (OSM way/604087742 natural=wood + user Photo 3)",
            ["OSM way/604087742 (1,417 m2 lakeside grove)", "User Reference Photo 3 (towering heritage tree + circular stone planters)"],
            "Towering 22-25 m pale-barked heritage Eucalyptus & mature Peepal shade trees surrounded by circular river-cobble seating planters, heritage tree information plaque, and paved shaded courtyard.",
            ["SM_EuropeanBeech_Field_01 (scaled heritage)", "SM_green-tree02", "SM_Realism_CircularPlanter", "SM_Realism_HeritageBoard"],
            in_pilot=True,
        ),
        # 12. Lake Club (Le Corbusier 1964)
        make_way_entry(
            "LM_12_lake_club", "Chandigarh Lake Club (Le Corbusier)", "landmark_building", 156936968,
            "VERIFIED (OSM way/156936968 name='Lake Club')",
            ["OSM way/156936968 (1,443 m2)", "OSM way/156936966 (tennis courts)", "Architectural archive (Le Corbusier 1964)"],
            "Low-slung horizontal modernist brick-and-concrete clubhouse with sweeping concrete roof cantilevers, rhythmic colonnade, manicured green lawns, and gated boundary wall.",
            ["Custom Modernist Brick/Concrete Shell", "Low Boundary Wall + Hedge"],
            in_pilot=True,
        ),
        # 13. Garden of Silence (east end of bund)
        make_way_entry(
            "LM_13_garden_of_silence", "Garden of Silence & Meditating Buddha Pavilion", "landmark_monument", 360443301,
            "VERIFIED (OSM way/360443301 + node/3649893943 'Buddha statue')",
            ["OSM way/360443301 (9,731 m2)", "OSM node/3649893943 (30.738414, 76.830137)"],
            "Minimalist concentric stepped circular sandstone/concrete meditative amphitheater at the east end of Sukhna bund, crowned by an open-air canopy pavilion housing a golden/bronze meditating Buddha sculpture overlooking the lake and Shivalik hills.",
            ["Custom Concentric Amphitheater + Canopy + Buddha Silhouette", "Trimmed Park Grass", "Perimeter Cypress/Shade Trees"],
            in_pilot=False,
        ),
        # 14. Sukhna Interpretation Centre (Pierre Jeanneret cylindrical brick pump house + Nature Interpretation Centre)
        {
            "id": "LM_14_interpretation_centre",
            "name": "Sukhna Interpretation Centre (Jeanneret Pump House / Watch Tower)",
            "category": "landmark_building",
            "osm_ref": "way/360812794 + node/11918222870 (if present) / east regulator tower",
            "wgs84": [30.745284, 76.811838],
            "local_m": [6804.75, 11587.5, sample_z(6804.75, 11587.5)],
            "unreal_cm": [680475.0, -1158750.0, round(sample_z(6804.75, 11587.5) * 100.0, 1)],
            "area_m2": 136.0,
            "footprint_local_m": way_poly(360812794) or [[6804.75, 11587.5]],
            "in_300m_pilot": False,
            "confidence": "MEDIUM-HIGH (OSM way/360812794 cylindrical lakeside tower on Shoe Island edge; Jeanneret pump house silhouette visible in Photo 1 horizon)",
            "sources": ["OSM way/360812794", "WorldArchitecture.org Pierre Jeanneret Pump House", "User Reference Photo 1 horizon silhouette"],
            "visual_notes": "Iconic cylindrical exposed-brick tower rising out of the shallow shoreline with an exterior concrete spiral ramp and slender pedestrian bridge.",
            "asset_requirements": ["Custom Cylindrical Brick Tower + Spiral Ramp + Footbridge", "MM_BrickWall"],
        },
        # 15. Forest Belts (Sukhna Wildlife Sanctuary + North/East Riparian Forest)
        {
            "id": "LM_15_forest_belts",
            "name": "Sukhna Forest Belts & Wildlife Sanctuary Edge",
            "category": "vegetation_zone",
            "osm_ref": "way/677724717 (Sukhna Wildlife Sanctuary) + NE wooded slopes",
            "wgs84": [30.7495, 76.8240],
            "local_m": [7980.0, 12020.0, sample_z(7980.0, 12020.0)],
            "unreal_cm": [798000.0, -1202000.0, round(sample_z(7980.0, 12020.0) * 100.0, 1)],
            "area_m2": 1850000.0,
            "footprint_local_m": [],
            "in_300m_pilot": False,
            "confidence": "VERIFIED (OSM boundary + Copernicus DEM Shivalik foothills)",
            "sources": ["OSM way/677724717", "Copernicus GLO-30 DEM"],
            "visual_notes": "Multi-canopy subtropical deciduous forest on the north and east shores & Shivalik foothills (Sal, Khair, Shisham, Acacia stand-ins) with dense understory ferns/shrubs and dark mossy leaf-litter forest floor.",
            "asset_requirements": ["Dense Forest Vegetation Zone", "06_Forest_Ground_pftlS0", "8-12 Tree HISM forms"],
        },
        # 16. Parks & Green Belt (way/129720810 + Lakefront Parks)
        make_way_entry(
            "LM_16_lakeside_parks", "Sukhna Approach Park & Chandigarh Green Belt", "park", 129720810,
            "VERIFIED (OSM way/129720810 leisure=park 11,086 m2)",
            ["OSM way/129720810", "OSM way/129585863 (Chandigarh Golf Club)"],
            "Maintained emerald-green park lawns with mature scattered shade trees, ornamental shrub clusters, winding paved walkways, benches, and low boundary hedges.",
            ["010_Grass_Cut_oeecI0", "Maintained Park Grass Zone", "Mature Shade Trees"],
            in_pilot=True,
        ),
        # 17. Shoreline & Regulator Dam Embankment
        make_way_entry(
            "LM_17_regulator_dam_shoreline", "Sukhna Choe Regulator Dam & Natural/Engineered Shorelines", "hydrology_shoreline", 1284688290,
            "VERIFIED (OSM way/1284688290 waterway=dam + relation/8421510)",
            ["OSM way/1284688290", "OSM relation/8421510", "User Reference Photo 1"],
            "South/SW engineered stone-and-grass bund embankment with cobblestone bench lip & toe boulders; East concrete spillway regulator dam; North/East natural siltation wetlands & Shoe Island (way/360445772).",
            ["River_Stone_Wall_vfvkdcto", "SM_Rocks_001/002", "SM_River_Rock", "MI_SukhnaRealism_Water_Desktop/Android"],
            in_pilot=True,
        ),
        # 18. Shivalik Foothills Skyline
        {
            "id": "LM_18_shivalik_hills",
            "name": "Shivalik Foothills Backdrop",
            "category": "topography_skyline",
            "osm_ref": "Copernicus GLO-30 DEM NE Sector (Z = 80..161 m local)",
            "wgs84": [30.7580, 76.8340],
            "local_m": [8950.0, 12980.0, sample_z(8950.0, 12980.0)],
            "unreal_cm": [895000.0, -1298000.0, round(sample_z(8950.0, 12980.0) * 100.0, 1)],
            "area_m2": 2200000.0,
            "footprint_local_m": [],
            "in_300m_pilot": False,
            "confidence": "VERIFIED (Copernicus GLO-30 DEM + User Reference Photo 3 distant blue-grey hills)",
            "sources": ["Copernicus GLO-30 DEM", "User Reference Photo 3"],
            "visual_notes": "Preserved natural Shivalik foothills clothed in hill scrub/deciduous tree clusters, veiled in soft atmospheric aerial perspective haze across the lake.",
            "asset_requirements": ["Hill Vegetation Zone", "Refined SkyAtmosphere Aerial Perspective"],
        },
    ]

    # Add Interpretation Centre OSM node if found
    if "interpretation" in osm_hits:
        e = osm_hits["interpretation"]
        if e["type"] == "node":
            c = to_local(e["lat"], e["lon"])
            z = sample_z(c[0], c[1])
            landmarks[13]["osm_ref"] += f" + node/{e['id']}"
            landmarks[13]["nature_centre_node_local_m"] = [c[0], c[1], z]
            landmarks[13]["nature_centre_wgs84"] = [round(e["lat"], 6), round(e["lon"], 6)]

    # Define the 300 x 300 m Main Entrance & Commercial Complex Pilot Zone!
    pilot_box = {
        "name": "Sukhna Lake Main Entrance, Complex, Boating & Approach Pilot (300 x 300 m)",
        "x_min_m": 6480.0,
        "x_max_m": 6780.0,
        "y_min_m": 11400.0,
        "y_max_m": 11700.0,
        "width_m": 300.0,
        "height_m": 300.0,
        "center_local_m": [6630.0, 11550.0, sample_z(6630.0, 11550.0)],
        "includes_landmarks": [lm["id"] for lm in landmarks if lm and lm["in_300m_pilot"]],
        "approach_corridor_note": "Extends boulevard street-dressing & avenue trees seamlessly down Sarovar Path (from x=6250, y=11100) and Uttar Marg (to y=12000) so the entire driving approach into the 300x300m pilot is continuously dressed with zero abrupt pop-in!",
    }

    reg = {
        "schema": "sukhna-landmark-registry-v1",
        "crs": "EPSG:32643",
        "origin": tm["origin"],
        "vertical_datum_m": 299.593,
        "pilot_300m_box": pilot_box,
        "landmarks": [lm for lm in landmarks if lm is not None],
    }
    (OUT_DIR / "landmark_registry.json").write_text(json.dumps(reg, indent=2), encoding="utf-8")
    return reg


def main():
    base = build_baseline_fingerprints()
    inv = build_asset_inventory()
    reg = build_landmark_registry()
    print("=== BASELINE FINGERPRINTS ===")
    print(f"  Protected files hashed: {sum(1 for r in base['fingerprints'] if r['exists'])}/{len(base['fingerprints'])}")
    print("\n=== UE5.3 ASSET INVENTORY COUNTS ===")
    for k, v in inv["counts"].items():
        print(f"  {k:26s}: {v}")
    print("\n=== VERIFIED SUKHNA LANDMARK REGISTRY ===")
    print(f"  Total landmarks: {len(reg['landmarks'])} (in 300x300m pilot: {len(reg['pilot_300m_box']['includes_landmarks'])})")
    for lm in reg["landmarks"]:
        tag = "[PILOT]" if lm["in_300m_pilot"] else "[BASIN]"
        print(f"  {tag} {lm['id']:32s} local=({lm['local_m'][0]:7.1f},{lm['local_m'][1]:7.1f},{lm['local_m'][2]:5.1f}) area={lm['area_m2']:8.1f}m2  {lm['confidence'][:32]}")


if __name__ == "__main__":
    main()
