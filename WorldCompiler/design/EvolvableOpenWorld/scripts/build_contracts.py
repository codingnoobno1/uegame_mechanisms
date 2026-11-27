"""Phase 4A planning: build the proposed machine-readable contracts and data-derived registries (read-only inputs).

Inputs (never modified): TricityMasterArchitecture registries (Antigravity), Compiled_v2 handoff, Phase 2.5 allocation,
Phase 3A pilot/construction specs and validation report. Output: ../contracts/*.json (PROPOSED, not runtime data).
Run: WorldCompiler/.venv/Scripts/python.exe build_contracts.py
"""
import hashlib
import json
import math
import os
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
EOW = os.path.dirname(HERE)
WC = os.path.dirname(os.path.dirname(EOW))
OUT = os.path.join(EOW, "contracts")
os.makedirs(OUT, exist_ok=True)
TMA = os.path.join(WC, "design", "TricityMasterArchitecture")
OWS = os.path.join(WC, "design", "OpenWorldStreaming")
P3A = os.path.join(OWS, "phase3a")
CV2 = os.path.join(WC, "WorldData", "Compiled_v2")

J = lambda p: json.load(open(p, encoding="utf-8"))  # noqa: E731
STATUS = "PROPOSED_PHASE4A_PLANNING_NOT_RUNTIME"


def dump(name, obj):
    obj = {"schema_status": STATUS, **obj} if isinstance(obj, dict) else obj
    with open(os.path.join(OUT, name), "w", encoding="utf-8") as f:
        json.dump(obj, f, indent=1, ensure_ascii=False)
    print("wrote", name, os.path.getsize(os.path.join(OUT, name)) // 1024, "KB")


def mt_id(x, y):
    ix, iy = math.floor(x / 1008.0), math.floor(y / 1008.0)
    f = lambda v: ("p%03d" % v) if v >= 0 else ("m%03d" % -v)  # noqa: E731
    return "MT_%s_%s" % (f(ix), f(iy))


def sha(p):
    return hashlib.sha256(open(p, "rb").read()).hexdigest() if os.path.exists(p) else None


# ------------------------------------------------------------------ inputs
tiles = J(os.path.join(TMA, "global_tile_registry.json"))
regions = J(os.path.join(TMA, "region_registry.json"))["regions"]
lms = J(os.path.join(TMA, "landmark_coordinate_registry.json"))["landmarks"]
elig = {b["building_id"]: b for b in J(os.path.join(TMA, "building_spatial_eligibility.json"))["buildings"]}
alloc = {b["id"]: b for b in J(os.path.join(OWS, "registries", "proposed_building_allocation.json"))["allocations"]}
found = {b["building_id"]: b for b in J(os.path.join(CV2, "mohali_82a_amity", "building_foundations_all.json"))["buildings"]}
pilot = J(os.path.join(P3A, "pilot_prepared.json"))
con = J(os.path.join(P3A, "construction_prepared.json"))
pil_ids = {r["id"]: r for r in pilot["buildings"]}
con_ids = {r["id"]: r for r in con["buildings"]}
rep6 = set(pilot["representative_lod_set"].values())
enter = {v: k for k, v in pilot["enterable"].items()}
val_p = os.path.join(WC, "..", "Saved", "TricityCaptures", "OWS_Phase3A", "batches", "validate_report.json")
validated = set()
if os.path.exists(val_p):
    for v in J(val_p).get("validated", []):
        if v.get("pass"):
            validated.add(v["id"])
# durable record: every asset promoted through validate-after-reload carries validate_run_id in the manifest
man_p = os.path.join(os.path.dirname(val_p), "manifest.json")
if os.path.exists(man_p):
    for m in J(man_p).get("assets", {}).values():
        if m.get("validate_run_id"):
            validated.add(m["id"])

# ------------------------------------------------------------------ building class + quality
CLASS_BY_CATEGORY = {
    "pg_attached": "B3", "pg_detached": "B3", "hostel": "B3", "residential_house": "B3", "standard_residential_house": "B3",
    "kothi": "B1", "independent_floor": "B1", "apartment": "B1", "mixed_use": "B4", "commercial_sco": "B4", "shop": "B2",
    "commercial": "B4", "office": "B4", "industrial": "B1", "warehouse": "B1", "utility": "B0", "shed": "B0", "kiosk": "B0",
    "institutional": "B4", "religious": "B8", "pavilion": "B8", "construction": "B7",
}


def classify(bid, cat, area, zone, disp):
    if bid in con_ids or zone == "active_construction_zone":
        return "B7", "construction stage geometry (Phase 3A construction satellite or OSM construction zone)"
    if disp == "excluded_landmark_zone":
        return "B5", "inside a verified landmark zone (Amity campus): landmark-owned, hand-built assets preserved"
    if zone == "park_encroachment_or_pavilion":
        return "B8", "park/pavilion context"
    if area is not None and area < 25:
        return "B0", "footprint < 25 m2: small/open structure, direct geometry"
    c = CLASS_BY_CATEGORY.get(cat)
    if c:
        return c, "allocation category '%s'" % cat
    return "B1", "default background architecture (category '%s')" % cat


registry, class_counts, q_counts = [], Counter(), Counter()
for bid, e in elig.items():
    a, fd = alloc.get(bid, {}), found.get(bid, {})
    x, y = e["enu_centroid_m"]
    cat = a.get("category") or fd.get("category") or "unknown"
    cls, why = classify(bid, cat, e.get("area_m2"), e["urban_context_zone"], e["build_disposition"])
    if bid in pil_ids or bid in con_ids:
        rep = "phase3a_pilot_parametric_lod0_3" if bid in pil_ids else "phase3a_construction_stage_lod0_3"
        ext_q = 3 if bid in validated else 2
        int_q = 2 if bid in enter else 0
        gp_q = 1 if bid in enter else 0
        short_ = bid.replace("ovt_", "").split("-")[0]
        if bid in enter and os.path.exists(os.path.join(WC, "..", "Content", "Tricity_UT", "OWS_Phase3A", "Interiors", "L_INT_%s.umap" % short_)):
            ext_q = 4     # playable: validated shell + separate interior level + walk-in test PASS (2026-11-26, verify_20261126_0359_extract)
    else:
        rep, ext_q, int_q, gp_q = ("context_massing_or_none", 0, 0, 0)
    amity_manual = e["build_disposition"] == "excluded_landmark_zone"
    if amity_manual:
        rep = "amity_hand_built_assets_preserved"
    rec = {
        "building_id": bid, "source": e["source"], "wgs84": e["wgs84_centroid"], "enu_m": [round(x, 3), round(y, 3)],
        "unreal_cm": e["unreal_location_cm"], "unreal_yaw_deg": e.get("unreal_yaw_deg"), "region": "mohali_82a_amity",
        "sector": "82A" if True else None, "macro_tile": mt_id(x, y), "urban_context_zone": e["urban_context_zone"],
        "footprint_area_m2": e.get("area_m2"), "frontage_m": e.get("frontage_m"), "depth_m": e.get("depth_m"),
        "z_floor_m": (fd.get("foundation") or {}).get("z_floor_m"),
        "category_proposed": cat, "category_evidence": a.get("evidence_label", "FICTIONAL game-world interpretation"),
        "use_confidence": e["landuse_confidence"], "height_confidence": "UNKNOWN_no_surveyed_heights",
        "building_class": cls, "class_reason": why, "build_disposition": e["build_disposition"],
        "current_representation": rep, "representative_lod_set": bid in rep6, "enterable_pilot": enter.get(bid),
        "quality": ({"exterior": "Q_manual_unaudited", "interior": "Q_manual_unaudited", "gameplay": "Q_manual_unaudited"} if amity_manual
                    else {"exterior": "Q%d" % ext_q, "interior": "Q%d" % int_q, "gameplay": "Q%d" % gp_q}),
        "architectural_owner": "claude_architecture" if e["build_disposition"] != "excluded_landmark_zone" else "user_manual_amity_assets",
        "landmark_significance": "landmark_zone" if e["build_disposition"] == "excluded_landmark_zone" else "local",
        "upgrade_eligible": e["build_disposition"] in ("candidate_build_clean", "candidate_build_flag_road_width_review"),
        "upgrade_blockers": [] if e["build_disposition"] == "candidate_build_clean" else [e["build_disposition"]],
    }
    registry.append(rec)
    class_counts[cls] += 1
    q_counts[rec["quality"]["exterior"]] += 1

landmark_entries = []
for l in lms:
    e = l.get("local_enu_m") or [0, 0, 0]
    landmark_entries.append({
        "landmark_id": l["landmark_id"], "name": l.get("verified_name"), "city": l.get("city"), "enu_m": e,
        "unreal_cm": (l.get("unreal_transform_cm") or {}).get("location"), "macro_tile": mt_id(e[0], e[1]),
        "confidence": l.get("confidence_level") or l.get("confidence"), "status": (l.get("construction_status_evidence") or {}).get("status"),
        "building_class": "B5", "quality": {"exterior": "Q0", "interior": "Q0", "gameplay": "Q0"},
        "interior_policy": "FICTIONAL interiors only; never presented as surveyed",
    })

dump("building_quality_registry.json", {
    "description": "Per-building identity, coordinates, class (B0-B8) and independent development maturity (Q0-Q7). Q is maturity, not render LOD.",
    "quality_scale": {"Q0": "geographic placeholder", "Q1": "basic silhouette", "Q2": "believable exterior", "Q3": "textured detailed exterior (LOD chain validated)",
                      "Q4": "playable building/environment", "Q5": "furnished polished", "Q6": "population+gameplay", "Q7": "mission/landmark quality"},
    "inputs_sha256": {"building_spatial_eligibility.json": sha(os.path.join(TMA, "building_spatial_eligibility.json")),
                      "building_foundations_all.json": sha(os.path.join(CV2, "mohali_82a_amity", "building_foundations_all.json"))},
    "counts": {"buildings": len(registry), "by_class": dict(class_counts), "by_exterior_quality": dict(q_counts), "landmarks": len(landmark_entries)},
    "buildings": registry, "landmarks": landmark_entries,
})

# ------------------------------------------------------------------ terrain proxy registry (R0-R3 per macro tile)
reg_status = {r["region_id"]: r["status"] for r in regions}
tp = []
for t in tiles["tiles"]:
    z0, z1 = t["elevation_local_range_m"]
    relief = z1 - z0
    terrain_class = "foothill" if z1 > 100 else ("plain_relief" if relief > 20 else "plain")
    owner = t["owner_region"]
    playable = owner in ("mohali_82a_amity", "chandigarh_sukhna")
    tp.append({
        "macro_tile": t["tile_id"], "regional_tile": t["regional_tile_id"], "owner_region": owner, "region_status": reg_status.get(owner, "unassigned"),
        "enu_bounds_m": t["local_enu_bounds_m"], "elevation_local_m": [z0, z1], "terrain_class": terrain_class,
        "dem": t["dem_source"], "dem_confidence": t.get("data_confidence"), "elevation_is_interpolated_glo30": True,
        "representations": {
            "R0_backdrop": "member of the global skyline/terrain ring (always resident)" if terrain_class == "foothill" else "covered by regional ring only",
            "R1_regional_proxy": "simplified static mesh from GLO-30 at 63 m spacing, 1 per regional tile (2,016 m)",
            "R2_R3": "landscape streaming proxies / HLOD of the playable landscape" if playable else "none until the tile is compiled",
            "playable_terrain": "landscape (Compiled_v2)" if playable else "not compiled",
        },
        "seam_rule": t["boundary_ownership_rules"]["terrain_shared_edge"],
    })
dump("terrain_proxy_registry.json", {
    "description": "Proposed terrain representation per 1,008 m macro tile; R0 ring beyond the lattice listed separately. Elevations are Copernicus GLO-30 DSM, not survey.",
    "lattice": tiles["lattice"], "tiles": tp,
    "beyond_lattice_R0_ring": {
        "purpose": "Shivalik foothills / Morni hills skyline north and east of Chandigarh-Panchkula, outside the 360-tile lattice",
        "proposed_extent_enu_m": [-20000, -15000, 45000, 45000], "proposed_sample_spacing_m": 250,
        "dem_tiles_required": ["N30_E076 (on disk)", "N30_E077 (NOT on disk: Morni hills east of 77E)", "N31_E076/N31_E077 (only if ridgelines beyond 31N are visible; UNVERIFIED)"],
        "status": "UNVERIFIED_INPUT_MISSING",
    },
})

# ------------------------------------------------------------------ skyline registry
sky = []
for l in landmark_entries:
    e = l["enu_m"]
    d = math.hypot(e[0], e[1])
    sky.append({"id": l["landmark_id"], "name": l["name"], "enu_m": e, "kind": "landmark", "confidence": l["confidence"],
                "visibility_class": "V3_regional" if l["landmark_id"] in ("LM_MARBELLA_GRAND", "LM_BESTECH_SQUARE", "LM_ELANTE_MALL", "LM_CHD_INTL_AIRPORT", "LM_PCA_STADIUM", "LM_MANSA_DEVI", "LM_SUKHNA_LAKE") else "V2_district",
                "height_m": None, "height_source": "UNKNOWN (no surveyed heights; RERA/EC filings cited in landmark registry where available)",
                "distance_from_amity_m": round(d, 1), "representation": "R1 skyline proxy only if V3; otherwise R2 district HLOD", "geometry_status": "not built"})
dump("skyline_registry.json", {
    "description": "Skyline significance per landmark/tall building. Visibility classes: V0 none beyond 300 m, V1 neighbourhood <=1.5 km, V2 district <=5 km, V3 regional <=15 km, V4 global backdrop.",
    "selection_rule": "V3+ needs: height >= 45 m OR footprint >= 10,000 m2 OR verified landmark; V2: height >= 20 m or cluster >= 5 towers; kiosks/houses never above V1",
    "duplication_rule": "skyline proxies are separate low-poly assets ONLY for V3/V4 items beyond the HLOD range; never copies of exterior meshes",
    "entries": sky, "mountain_entries": [{"id": "SKY_SHIVALIK_RIDGE", "kind": "terrain_silhouette", "source": "beyond_lattice_R0_ring", "visibility_class": "V4_global"}],
})

# ------------------------------------------------------------------ schemas (proposed)
dump("world_hierarchy_schema.json", {
    "levels": [
        {"level": "World", "id_format": "tricity", "owner": "shared"},
        {"level": "Region", "id_format": "region_id (region_registry.json)", "owner": "antigravity_geography"},
        {"level": "Sector", "id_format": "<city>_<sector> e.g. mohali_82a", "owner": "antigravity_geography", "optional": True},
        {"level": "MacroTile", "id_format": "MT_<p|m>###_<p|m>### (1,008 m, half-open)", "owner": "antigravity_geography"},
        {"level": "Neighbourhood", "id_format": "NB_<macro_tile>_<nn> (urban block cluster, from urban_block_registry)", "owner": "claude_architecture", "optional": True},
        {"level": "Street", "id_format": "osm_way_<id> (road segment, midpoint rule)", "owner": "antigravity_infrastructure", "optional": True},
        {"level": "Plot", "id_format": "PLOT_<building_id> (derived, 1:1 with buildings until cadastral data)", "owner": "claude_architecture", "optional": True},
        {"level": "Building", "id_format": "WorldCompiler stable ID (osm_way_*/ovt_*/LM_*)", "owner": "claude_architecture"},
        {"level": "Exterior", "id_format": "<building_id>/EXT", "owner": "claude_architecture"},
        {"level": "Interior", "id_format": "<building_id>/INT", "owner": "claude_architecture", "optional": True},
        {"level": "Floor", "id_format": "<building_id>/F<nn> (G=00)", "owner": "claude_architecture", "optional": True},
        {"level": "Room", "id_format": "<building_id>/F<nn>/R<nn>", "owner": "claude_architecture", "optional": True},
        {"level": "InteractiveEntity", "id_format": "<parent>/E<type>_<nn> (door, light, shutter, container)", "owner": "antigravity_gameplay", "optional": True},
    ],
    "rules": ["IDs never reuse mesh/actor names", "child ID = parent ID + suffix; children may not exist for B0/B1", "non-urban regions skip Neighbourhood..Building",
              "ownership of a building = macro tile containing its centroid (half-open) - unchanged from TMA contract"],
})
dump("geographic_ownership_schema.json", {
    "partitions": {
        "geographic": {"unit": "MacroTile 1,008 m / RegionalTile 2,016 m", "authority": "global_tile_registry.json", "rule": "centroid half-open, keep whole"},
        "development_ownership": {"unit": "component (BuildingExterior, BuildingInterior, RoadSegment, TerrainComponent 252 m, HLODCluster, MissionLayer)", "authority": "version registry + owner field"},
        "runtime_streaming": {"unit": "WP runtime cell (grid-specific, 64-256 m) + dynamic interior levels", "authority": "per-map WP settings", "independent_of_geographic": True},
        "rendering": {"unit": "LOD chain per mesh, HLOD layer cluster (64/128/256 m), skyline ring", "authority": "HLOD layer assets"},
        "distribution": {"unit": "release chunk (Primary Asset Label chunk id per region x content kind)", "authority": "release manifest"},
    },
    "owner_values": ["antigravity_geography", "antigravity_infrastructure", "antigravity_rendering", "antigravity_gameplay", "claude_architecture", "user_manual", "shared"],
    "field_spec": {"owner": "one of owner_values", "co_owners": "list, require coordinated change", "locked_manual": "bool: generators must not overwrite"},
})
dump("world_representation_schema.json", {
    "representations": {
        "R0": {"name": "global backdrop", "content": ["mountain silhouettes", "regional skyline cards", "forest canopy silhouettes"], "residency": "always (client only)", "collision": False, "parent": None},
        "R1": {"name": "regional proxy", "content": ["2 km terrain proxy meshes", "tower silhouettes", "urban cluster blocks"], "residency": "beyond district range", "collision": False, "parent": "R0"},
        "R2": {"name": "district proxy", "content": ["HLOD layer L2 (256 m clusters)", "major roads"], "residency": "1.5-5 km", "collision": False, "parent": "R1"},
        "R3": {"name": "neighbourhood", "content": ["HLOD L1 (64-128 m clusters)", "local roads", "park proxies"], "residency": "0.5-1.5 km", "collision": False, "parent": "R2"},
        "R4": {"name": "individual exterior", "content": ["building LOD0-3", "facades", "gates"], "residency": "WP visual grid", "collision": "simple exterior hulls when in collision grid", "parent": "R3"},
        "R5": {"name": "nearby gameplay geometry", "content": ["complex collision", "walkable surfaces", "entrances", "interactables"], "residency": "collision grid + player/vehicle sources", "collision": True, "parent": "R4"},
        "R6": {"name": "active interior", "content": ["rooms", "furniture", "doors", "lights", "residents", "audio"], "residency": "dynamic level per building/floor on demand", "collision": True, "parent": "R5"},
        "R7": {"name": "mission/cinematic", "content": ["mission props", "special lighting", "unique detail"], "residency": "mission data layer / mission level", "collision": "mission-defined", "parent": "R6 or R4"},
    },
    "parent_child": "each representation entry stores parent_id + covers[] (child IDs it stands in for); a parent is hidden only when ALL children are ready (no holes)",
    "not_every_building_has_all": {"B0": ["R3", "R4", "R5"], "B1": ["R2", "R3", "R4", "R5"], "B3": ["R2", "R3", "R4", "R5", "R6"], "B5": ["R1", "R2", "R3", "R4", "R5", "R6", "R7"]},
})
dump("building_definition_schema.json", {
    "BuildingDefinition": {
        "building_id": "stable WorldCompiler ID", "class": "B0..B8", "geographic_placement": {"enu_m": "x,y", "z_floor_m": "from Compiled_v2 foundation", "yaw_deg": "float", "macro_tile": "MT_*"},
        "components": {
            "ExteriorShell": "ref exterior_asset (versioned)", "ExteriorLODChain": "inside ExteriorShell asset (LOD0-3)", "DistantProxy": "HLOD membership (generated) or skyline proxy (V3+)",
            "InteriorDefinition": "ref interior_asset (optional)", "CollisionDefinition": "exterior collision version + interior collision version",
            "NavigationDefinition": "nav version (optional)", "ApertureContract": "ref aperture_contract (required if interior exists)",
            "MaterialProfile": "palette family/variant (data only)", "LightingProfile": "window-light schedule id (data only)",
            "GameplayDefinition": "doors/interactables/ownership ids (optional)", "PopulationProfile": "id (optional)", "MissionExtensions": "list of mission layer ids",
            "VersionManifest": "world_asset_version entry"},
        "physical_assets": "only ExteriorShell, InteriorRepresentation, mission layers and skyline proxies are assets; the rest is data in the registry",
    }})
dump("exterior_asset_schema.json", {
    "ExteriorAsset": {"asset_path": "/Game/Tricity_UT/Architecture/Exteriors/<class>/SM_EXT_<short_id>", "version": "semver", "lods": "4 (LOD2-3 single FacadeFar section)",
                      "owns": ["envelope outer + inner face of external walls", "roof, parapet, mumty", "balconies, chajjas", "window/door FRAMES at aperture positions", "exterior lights", "gates/boundary wall (separate mesh, same version)"],
                      "does_not_own": ["partitions", "interior floors except ground slab", "stairs", "furniture", "interior lights"],
                      "aperture_contract_version": "int (must equal interior's)", "collision": "simple hull + complex for R5", "hlod_inputs": "LOD3 + atlas material"}})
dump("interior_asset_schema.json", {
    "InteriorAsset": {"level_path": "/Game/Tricity_UT/Architecture/Interiors/<class>/<short_id>/L_INT_<short_id>_v<n>", "granularity": "building | floor | room (class-dependent)",
                      "origin": "building local origin (same as exterior)", "owns": ["partitions", "upper slabs + stairs", "door leaves", "furniture (HISM refs to shared kit)", "interior lights", "interior audio volumes", "nav modifiers"],
                      "requires": {"aperture_contract_version": "int", "exterior_envelope_hash": "hash of usable boundary + floor elevations"},
                      "load_policy": "ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr at the building transform (existing ATricityBuildingInterior)"}})
dump("aperture_contract_schema.json", {
    "ApertureContract": {"building_id": "id", "version": "int", "local_origin": "building origin, +X along front edge, +Y into plot",
                         "floors": [{"index": "int", "z_floor_m": "float", "ftf_m": "float"}],
                         "usable_boundary": "inner wall-loop polygon per floor",
                         "apertures": [{"aperture_id": "<building_id>/A<floor><nn>", "kind": "window|door|balcony_door|entrance|ventilator|opening", "floor_index": "int", "room_id": "optional",
                                        "wall_index": "int", "u_m": "offset along wall", "sill_m": "float", "width_m": "float", "height_m": "float", "normal": "outward",
                                        "material_unit": "kit unit id", "visibility_policy": "real_opening|baked|parallax|blank", "interior_dependency": "bool", "light_state_key": "optional"}],
                         "vertical_links": [{"kind": "stair|lift|roof_access", "from_floor": "int", "to_floor": "int", "footprint": "polygon"}],
                         "entries": [{"id": "E<nn>", "transform": "x,y,z,yaw", "exit_transform": "x,y,z,yaw"}]},
    "source": "pg_factory openings table and arch_prepare interior_layout already hold this data (no new survey)"})
dump("architecture_compatibility_schema.json", {
    "rules": [
        {"change": "furniture/props/lights inside interior", "breaks_contract": False, "requires": ["interior version bump"]},
        {"change": "facade materials/colour", "breaks_contract": False, "requires": ["exterior version bump", "HLOD/atlas rebake if colour in HLOD"]},
        {"change": "facade decoration not touching apertures", "breaks_contract": False, "requires": ["exterior bump", "HLOD cluster rebuild"]},
        {"change": "aperture moved/resized/added", "breaks_contract": True, "requires": ["contract version bump", "exterior + interior rebuild", "collision", "nav", "HLOD"]},
        {"change": "floor height/structural dimension", "breaks_contract": True, "requires": ["coordinated exterior+interior", "foundation check", "save migration"]},
        {"change": "entrance moved", "breaks_contract": True, "requires": ["coordinated", "nav", "server/network version bump", "save recovery transforms"]},
        {"change": "stair/lift position", "breaks_contract": True, "requires": ["interior", "contract", "nav"]},
    ],
    "check": "interior.requires.aperture_contract_version == exterior.aperture_contract_version AND envelope_hash matches; else block release"})
dump("runtime_residency_policy.json", {
    "content_kinds": {
        "global_backdrop": {"rep": "R0", "residency": "always", "server": False},
        "regional_proxy": {"rep": "R1", "residency": "always beyond district ring (client)", "server": False},
        "terrain_visual": {"rep": "landscape + streaming proxies", "grid": "TerrainGrid 252-504 m cells", "loading_range_m": "1,500-2,000 (via landscape proxies/HLOD beyond)"},
        "terrain_collision": {"grid": "CollisionGrid 128 m", "loading_range_m": 384, "server": True, "rule": "player/vehicle never enters a cell whose collision is not Activated"},
        "roads": {"grid": "same as terrain visual; collision with CollisionGrid", "server": True},
        "exterior_buildings": {"grid": "MainGrid 128 m / 384 m (benchmark vs 256/768)", "beyond": "HLOD L1/L2"},
        "interiors": {"mechanism": "dynamic level per building/floor", "load_m": 45, "unload_m": 60, "prefetch": "door approach / mission target", "server": "only if occupied or mission"},
        "vegetation": {"grid": "FoliageGrid 64-128 m", "beyond": "canopy HLOD / R1 silhouettes"},
        "audio": {"mechanism": "region ambience always; point sources follow exterior grid"},
        "npcs_traffic": {"mechanism": "population manager budget, spawn only in Activated cells"},
        "mission": {"mechanism": "runtime Data Layer per mission (Loaded -> Activated)"},
    },
    "streaming_sources": [{"id": "player", "shape": "sphere", "priority": "high"},
                          {"id": "vehicle_lookahead", "shape": "sphere offset along velocity, offset_m = speed_mps * 4 s, radius scales with speed", "target_grids": ["MainGrid", "CollisionGrid", "TerrainGrid"]},
                          {"id": "mission_target", "shape": "sphere at destination", "target_grids": ["MainGrid", "CollisionGrid"], "when": "mission active"}],
    "fallbacks": ["if collision not ready ahead: speed governor (vehicle) / blocking volume at cell edge (walking)", "if interior not ready: door stays closed (no entry)", "if HLOD missing: keep last representation"],
    "UNVERIFIED": "grid sizes and ranges are proposals pending the Phase 3A WP benchmark (never run)"})
dump("world_asset_version_schema.json", {
    "VersionEntry": {"component_id": "<building_id>/EXT etc.", "kind": "terrain|road|exterior|interior|floor|room|furniture_pkg|material_pkg|collision|nav|hlod|mission|population",
                     "version": "major.minor (major = contract-breaking)", "content_hash": "sha256 of generator inputs + generator code", "asset_paths": ["..."],
                     "depends_on": [{"component_id": "...", "min_version": "x.y"}], "owner": "owner value", "locked_manual": "bool", "released_in": "release id or null",
                     "previous": "version", "rollback_asset_hashes": {"path": "sha256"}},
    "example": {"building_id": "ovt_749b7532-0bc9-4dd2-90f8-f2857340efa7", "exterior": "1.0", "interior": "1.0", "aperture_contract": 1, "collision": "1.0", "navigation": None, "material": "1.0", "gameplay": None},
    "existing_seed": "Phase 3A manifest.json already stores spec hash + file sha per asset; the version registry extends it"})
dump("change_dependency_graph.json", {
    "nodes": ["material_instance", "facade_atlas", "exterior_geometry", "exterior_lod_chain", "aperture_contract", "interior_level", "interior_lighting", "furniture_pkg",
              "collision_exterior", "collision_interior", "navigation", "hlod_cluster", "skyline_proxy", "road_geometry", "road_collision", "foundation", "terrain_component",
              "vehicle_routes", "save_schema", "network_version", "release_chunk"],
    "edges": [
        ["furniture_pkg", "interior_level"], ["interior_level", "interior_lighting", "if lights moved"], ["interior_level", "navigation", "if blocking furniture"],
        ["interior_level", "release_chunk"], ["exterior_geometry", "exterior_lod_chain"], ["exterior_lod_chain", "hlod_cluster"], ["hlod_cluster", "skyline_proxy", "if V3+"],
        ["exterior_lod_chain", "release_chunk"], ["aperture_contract", "exterior_geometry"], ["aperture_contract", "interior_level"], ["aperture_contract", "collision_exterior"],
        ["aperture_contract", "navigation"], ["aperture_contract", "hlod_cluster"], ["road_geometry", "road_collision"], ["road_geometry", "foundation"], ["road_geometry", "navigation"],
        ["road_geometry", "terrain_component"], ["road_geometry", "vehicle_routes"], ["material_instance", "facade_atlas", "if colour baked"], ["facade_atlas", "hlod_cluster"],
        ["collision_exterior", "network_version", "if gameplay collision"], ["interior_level", "save_schema", "if rooms removed/renamed"]],
    "examples": {"A_furniture": ["furniture_pkg", "interior_level", "(interior_lighting)", "(navigation)", "release_chunk"],
                 "B_facade": ["exterior_geometry", "exterior_lod_chain", "hlod_cluster", "(skyline_proxy)", "release_chunk"],
                 "C_window_move": ["aperture_contract", "exterior_geometry", "interior_level", "collision_exterior", "navigation", "hlod_cluster"],
                 "D_road_elevation": ["road_geometry", "road_collision", "foundation", "navigation", "terrain_component", "vehicle_routes"],
                 "E_material_colour": ["material_instance", "(facade_atlas)", "(hlod_cluster)"]},
    "dirty_registry_record": ["changed_asset", "change_type", "prev_version", "new_version", "affected", "rebuild_scope", "validation_required", "cooked_packages", "rollback"]})
dump("patch_impact_schema.json", {
    "PatchImpact": {"release_id": "R<yyyy.mm.dd>", "base_release_id": "previous", "changed_components": ["component_id@version"], "cooked_packages_changed": ["package path"],
                    "chunks_touched": ["chunk id"], "estimated_bytes": "int", "network_compatible": "bool", "save_migration": "none|auto|recovery", "server_update_required": "bool"},
    "chunking": {"rule": "chunk = region x content kind (exteriors, interiors, hlod, terrain, shared) - NOT one per building", "shared_kit_chunk": "furniture/material kits in a shared chunk"},
    "tools_in_5_3": ["UAT BuildCookRun -createreleaseversion / -basedonreleaseversion / -generatepatch", "PrimaryAssetLabel ChunkId", "IoStore", "BuildPatchTool.exe (installed)"]})
dump("daily_improvement_registry.json", {
    "unit_types": ["building_exterior", "building_interior", "room", "street", "park", "construction_site", "commercial_complex", "terrain_tile", "forest_section", "landmark", "mission", "performance"],
    "entry_fields": ["unit_id", "type", "target_ids", "track (A coverage | B architecture | C gameplay)", "quality_before", "quality_after", "dependencies_touched",
                     "validation", "perf_delta", "patch_scope_estimate", "date", "owner"],
    "entries": [], "metrics": ["units_completed", "area_improved_m2", "buildings_improved", "interiors_improved", "street_length_m", "q_level_histogram", "patch_bytes"]})

# ------------------------------------------------------------------ migration matrix
mig = [
    {"component": "1,370 corrected footprints (TMA eligibility)", "count": 1370, "decision": "reuse_unchanged", "why": "geographic truth; IDs stable"},
    {"component": "Compiled_v2 foundations/entrances (interface 1.2.0)", "decision": "reuse_unchanged", "why": "checksums verified; z_floor feeds placement"},
    {"component": "Phase 2.5 proposed allocation (categories/templates)", "decision": "metadata_extension", "why": "becomes category_proposed + class in registry; stays FICTIONAL"},
    {"component": "Phase 3A pilot exteriors (63) LOD0-3 single mesh", "count": 63, "decision": "metadata_extension + package_separation (later)", "why": "exterior-only buildings already match B1/B3 exterior; move path only when a building is upgraded (redirectors)"},
    {"component": "Phase 3A enterable buildings (3): interior partitions/slabs/stairs inside LOD0", "count": 3, "decision": "interior_extraction", "why": "LOD0 carries Interior/Floor/Stair sections -> split into exterior shell + interior level; geometry code already separates them"},
    {"component": "Facade atlas + M_OWS_FacadeFar_v2", "decision": "reuse_unchanged", "why": "shared far material; becomes Rendering/FacadeAtlases"},
    {"component": "Construction satellite (43)", "count": 43, "decision": "reuse_unchanged (B7)", "why": "stage geometry, exterior-only"},
    {"component": "Context massing cells (155)", "decision": "complete_replacement (by HLOD/R3)", "why": "non-production stand-ins"},
    {"component": "PG_001 kit + shell + interior level (TricityBuildingInterior)", "decision": "reuse_unchanged + metadata_extension", "why": "already exterior/interior split with dynamic interior level; add aperture contract from openings table"},
    {"component": "PG room capacity solver (4 rooms/floor, ~12 m2)", "decision": "selective_rebuild (data)", "why": "reduce beds per room for clearance/camera; data change only"},
    {"component": "Sukhna maps (Stab/Realism, non-WP)", "decision": "reuse_unchanged (isolated hero)", "why": "Antigravity-owned; later WP conversion is theirs"},
    {"component": "Tricity_Master (WP 256/768, 49 template HLODs)", "decision": "do_not_touch", "why": "production; Antigravity-owned"},
    {"component": "User's hand-built Amity assets", "decision": "reuse_unchanged (locked_manual)", "why": "user work; landmark-owned B5"},
]
dump("existing_asset_migration_matrix.json", {"decisions_legend": ["reuse_unchanged", "metadata_extension", "package_separation", "material_modification", "partial_geometry_separation",
                                                                    "interior_extraction", "selective_rebuild", "complete_replacement", "do_not_touch"], "matrix": mig})
print("classes", dict(class_counts), "ext Q", dict(q_counts))
