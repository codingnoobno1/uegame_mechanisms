"""Build the greybox Tricity master world inside Unreal Editor (UE 5.3, Python 3.9).

Run headless (editor closed):
  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" ^
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/build_ue_world.py" -unattended -nosplash
or inside the editor:  Tools > Execute Python Script...

What it does (non-destructive: touches nothing outside /Game/Tricity_UT):
  1. Creates /Game/Tricity_UT/MasterWorld/Tricity_Master from the engine's
     World Partition 'OpenWorld' template (or opens it if it already exists).
  2. Creates greybox materials in /Game/Tricity_UT/Shared/Materials.
  3. Deletes ONLY actors it generated before (label prefix TRC_), then spawns
     roads, footpaths, buildings and open-space slabs from WorldData/Compiled.
     Buildings inside landmark exclusion zones (Amity campus) are skipped.
  4. Drops labelled markers for every resolved Tricity landmark (shared origin).
  5. Saves the map and all generated actor packages (One File Per Actor).
Environment: TRICITY_REGION (default mohali_82a_amity), TRICITY_NO_QUIT=1 to keep the editor open.
"""
import json
import math
import os
from pathlib import Path

import unreal

HERE = Path(__file__).resolve().parent
REGION = os.environ.get("TRICITY_REGION", "mohali_82a_amity")
ROAD_MODE = os.environ.get("TRICITY_ROAD_MODE", "mesh")     # "mesh" (roads v2) or "greybox" (v1 boxes, fallback)
COMPILED = HERE / "WorldData" / "Compiled" / REGION
PLACES = HERE / "WorldData" / "places_resolved.json"
MAP_PATH = "/Game/Tricity_UT/MasterWorld/Tricity_Master"
TEMPLATE = "/Engine/Maps/Templates/OpenWorld"
MAT_DIR = "/Game/Tricity_UT/Shared/Materials"
CUBE = "/Engine/BasicShapes/Cube.Cube"          # 100 uu cube, pivot at centre
PREFIX = "TRC_"
M = 100.0                                          # uu per metre

COLORS = {
    "Road": (0.035, 0.035, 0.04), "Footpath": (0.45, 0.43, 0.40), "Ground": (0.20, 0.24, 0.14),
    "Residential": (0.75, 0.62, 0.45), "PG": (0.85, 0.42, 0.12), "Commercial": (0.20, 0.40, 0.75),
    "Institutional": (0.50, 0.30, 0.65), "Industrial": (0.45, 0.45, 0.45), "Unknown": (0.70, 0.70, 0.68),
    "Minor": (0.55, 0.50, 0.42),
    "Park": (0.18, 0.45, 0.15), "OpenSpace": (0.40, 0.42, 0.25), "Construction": (0.55, 0.45, 0.30),
    "Water": (0.10, 0.25, 0.50), "Marker": (0.90, 0.05, 0.05),
}
BUILDING_MAT = {"residential": "Residential", "pg": "PG", "commercial": "Commercial",
                "institutional": "Institutional", "industrial": "Industrial", "unknown": "Unknown",
                "minor": "Minor"}
LANDUSE_MAT = {"park": "Park", "grass": "Park", "green": "Park", "sports": "OpenSpace", "scrub": "OpenSpace",
               "construction": "Construction", "water": "Water", "parking": "Footpath"}

log = unreal.log
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary


# ---------------------------------------------------------------- materials
def ensure_materials():
    master_path = MAT_DIR + "/M_TricityGreybox"
    if unreal.EditorAssetLibrary.does_asset_exist(master_path):
        master = unreal.load_asset(master_path)
    else:
        master = asset_tools.create_asset("M_TricityGreybox", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
        color = mel.create_material_expression(master, unreal.MaterialExpressionVectorParameter, -400, 0)
        color.set_editor_property("parameter_name", "Color")
        color.set_editor_property("default_value", unreal.LinearColor(0.7, 0.7, 0.7, 1))
        rough = mel.create_material_expression(master, unreal.MaterialExpressionScalarParameter, -400, 200)
        rough.set_editor_property("parameter_name", "Roughness")
        rough.set_editor_property("default_value", 0.85)
        mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mel.recompile_material(master)
        unreal.EditorAssetLibrary.save_loaded_asset(master)
    mats = {}
    for name, rgb in COLORS.items():
        path = "{}/MI_Greybox_{}".format(MAT_DIR, name)
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            mi = unreal.load_asset(path)
        else:
            mi = asset_tools.create_asset("MI_Greybox_" + name, MAT_DIR, unreal.MaterialInstanceConstant,
                                          unreal.MaterialInstanceConstantFactoryNew())
            mi.set_editor_property("parent", master)
        mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
        if name == "Road":
            mel.set_material_instance_scalar_parameter_value(mi, "Roughness", 0.95)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)
        mats[name] = mi
    return mats


# ---------------------------------------------------------------- roads v2
ROAD_MATS = {"asphalt": ("Asphalt", (0.028, 0.028, 0.032), 0.92), "marking": ("Marking", (0.85, 0.85, 0.82), 0.6),
             "kerb": ("Kerb", (0.62, 0.60, 0.56), 0.8), "pavement": ("Pavement", (0.38, 0.36, 0.33), 0.9),
             "footpath": ("Footpath", (0.45, 0.41, 0.35), 0.9)}
COLLIDES = {"asphalt", "kerb", "pavement", "footpath"}


def ensure_road_materials():
    """Two-sided master (winding-proof) + one instance per road layer."""
    master_path = MAT_DIR + "/M_TricityRoad"
    if unreal.EditorAssetLibrary.does_asset_exist(master_path):
        master = unreal.load_asset(master_path)
    else:
        master = asset_tools.create_asset("M_TricityRoad", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
        master.set_editor_property("two_sided", True)
        color = mel.create_material_expression(master, unreal.MaterialExpressionVectorParameter, -400, 0)
        color.set_editor_property("parameter_name", "Color")
        rough = mel.create_material_expression(master, unreal.MaterialExpressionScalarParameter, -400, 200)
        rough.set_editor_property("parameter_name", "Roughness")
        rough.set_editor_property("default_value", 0.9)
        mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mel.recompile_material(master)
        unreal.EditorAssetLibrary.save_loaded_asset(master)
    mats = {}
    for layer, (name, rgb, rough) in ROAD_MATS.items():
        path = "{}/MI_Road_{}".format(MAT_DIR, name)
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            mi = unreal.load_asset(path)
        else:
            mi = asset_tools.create_asset("MI_Road_" + name, MAT_DIR, unreal.MaterialInstanceConstant,
                                          unreal.MaterialInstanceConstantFactoryNew())
            mi.set_editor_property("parent", master)
        mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)
        mats[layer] = mi
    return mats


def _to_dynamic_mesh(m):
    """Compiled tile layer (local metres, ENU, CCW from above) -> DynamicMesh in Unreal cm.
    Negating Y (ENU -> Unreal's left-handed frame) turns CCW-from-above into Unreal's
    front-face order for an upward-facing surface, so the index order is kept as is.
    (Verified by trace: flipping it made every road face down and single-sided traces missed.)"""
    ox, oy = m["origin"]
    buf = unreal.GeometryScriptSimpleMeshBuffers()
    buf.vertices = [unreal.Vector(v[0] * M, -v[1] * M, v[2] * M) for v in m["v"]]
    buf.uv0 = [unreal.Vector2D((v[0] + ox) / 4.0, -(v[1] + oy) / 4.0) for v in m["v"]]   # world-aligned, 4 m repeat
    buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in m["t"]]
    mesh = unreal.DynamicMesh()
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, buf)
    return mesh


def _save_static_mesh(mesh, asset_path, collide):
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", True)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)            # mobile-friendly; road meshes are low-poly anyway
    opts.set_editor_property("enable_collision", collide)
    if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
        unreal.EditorAssetLibrary.delete_asset(asset_path)          # its actors were destroyed already
    res = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, asset_path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        raise RuntimeError("static mesh creation failed for " + asset_path)
    if collide:
        bs = sm.get_editor_property("body_setup")
        if bs is not None:
            # trace against the real triangles: continuous surface for vehicles, kerbs included.
            # Double-sided so vertical kerb faces block from both sides.
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            bs.set_editor_property("double_sided_geometry", True)
            # property edits don't rebuild cooked physics; this call does (verified by trace)
            unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).enable_section_collision(sm, True, 0, 0)
    unreal.EditorAssetLibrary.save_loaded_asset(sm)
    return sm


def collision_self_test(counts, samples=40):
    """Drop traces onto asphalt triangle centroids; every one must hit a roads-v2 mesh at ~3 cm."""
    import random
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    rng = random.Random(1234)
    files = sorted((COMPILED / "roads_v2").glob("T_*.json"))
    hits = misses = 0
    bad = []
    for _ in range(samples):
        tile = json.loads(rng.choice(files).read_text(encoding="utf-8"))
        m = tile.get("asphalt")
        if not m or not m["t"]:
            continue
        t = rng.choice(m["t"])
        x = sum(m["v"][i][0] for i in t) / 3 + m["origin"][0]
        y = sum(m["v"][i][1] for i in t) / 3 + m["origin"][1]
        hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x * M, -y * M, 5000),
                                                     unreal.Vector(x * M, -y * M, -500),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                     unreal.DrawDebugTrace.NONE, True).to_tuple()
        actor = hit[9]
        if hit[0] and actor and "RoadMesh" in actor.get_actor_label() and abs(hit[4].z - 3.0) < 0.5:
            hits += 1
        else:
            misses += 1
            bad.append("({:.1f},{:.1f})->{}".format(x, y, actor.get_actor_label() if actor else None))
    counts["collision_test_hits"] = hits
    counts["collision_test_misses"] = misses
    if misses:
        unreal.log_warning("[Tricity] collision self-test misses: " + "; ".join(bad[:10]))


def build_road_meshes(base_folder, content_path, counts):
    mats = ensure_road_materials()
    asset_dir = content_path + "/GeneratedAssets/RoadsV2"
    tile_files = sorted((COMPILED / "roads_v2").glob("T_*.json"))
    with unreal.ScopedSlowTask(len(tile_files), "Roads v2 meshes") as task:
        for f in tile_files:
            task.enter_progress_frame(1)
            tile = json.loads(f.read_text(encoding="utf-8"))
            for layer, m in sorted(tile.items()):
                if not m["t"]:
                    continue
                sm = _save_static_mesh(_to_dynamic_mesh(m), "{}/SM_{}_{}".format(asset_dir, f.stem, layer),
                                       layer in COLLIDES)
                ox, oy = m["origin"]
                a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
                a.set_actor_label("{}RoadMesh_{}_{}".format(PREFIX, f.stem, layer))
                a.set_folder_path("{}/RoadsV2/{}".format(base_folder, layer))
                comp = a.static_mesh_component
                comp.set_material(0, mats[layer])
                if layer not in COLLIDES:
                    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                comp.set_editor_property("cast_shadow", layer in ("kerb", "pavement"))
                a.set_editor_property("tags", [unreal.Name(t) for t in ("TricityGenerated", REGION, f.stem, "roads_v2", layer)])
                counts["road_mesh_actors"] += 1
                counts["road_triangles"] += len(m["t"])


def build_lane_splines(base_folder, counts):
    """One actor per lane with a SplineComponent (left-hand traffic lanes, stable ids, successor tags)."""
    doc = json.loads((COMPILED / "lanes.json").read_text(encoding="utf-8"))
    nxt = {}
    for c in doc["connections"]:
        nxt.setdefault(c["from"], []).append(c["to"])
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    lane_z = 0.06 * M
    with unreal.ScopedSlowTask(len(doc["lanes"]), "Lane splines") as task:
        for lane in doc["lanes"]:
            task.enter_progress_frame(1)
            pts = [unreal.Vector(x * M, -y * M, lane_z) for x, y in lane["points"]]
            a = actors_sub.spawn_actor_from_class(unreal.Actor, pts[0])
            handles = sds.k2_gather_subobject_data_for_instance(a)
            params = unreal.AddNewSubobjectParams(parent_handle=handles[0], new_class=unreal.SplineComponent)
            res = sds.add_new_subobject(params)
            handle = res[0] if isinstance(res, (tuple, list)) else res
            comp = lib.get_object(lib.get_data(handle))
            if comp is None:
                actors_sub.destroy_actor(a)
                counts["lane_spline_failures"] += 1
                continue
            comp.set_spline_points(pts, unreal.SplineCoordinateSpace.WORLD, False)
            for i in range(len(pts)):
                comp.set_spline_point_type(i, unreal.SplinePointType.LINEAR, False)   # points are already spline-sampled
            comp.update_spline()
            a.set_actor_label(PREFIX + "Lane_" + lane["id"].replace(":", "_"))
            a.set_folder_path("{}/Lanes/{}".format(base_folder, lane["dir"]))
            tags = ["TricityGenerated", REGION, "lane", "lane:" + lane["id"], "road:" + lane["road"],
                    "dir:" + lane["dir"], "speed_kph:{}".format(lane["speed_kph"]), "drive:left"]
            tags += ["next:" + n for n in nxt.get(lane["id"], [])[:6]]
            a.set_editor_property("tags", [unreal.Name(t) for t in tags])
            counts["lane_splines"] += 1


# ---------------------------------------------------------------- level
def open_or_create_map():
    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        level_sub.load_level(MAP_PATH)
        log("[Tricity] opened existing " + MAP_PATH)
        return False
    ok = level_sub.new_level_from_template(MAP_PATH, TEMPLATE)
    if not ok:
        raise RuntimeError("could not create {} from {}".format(MAP_PATH, TEMPLATE))
    # The template's demo landscape would z-fight with the generated ground; it
    # belongs only to this brand-new map, so remove it. Sky, sun and fog stay.
    for a in actors_sub.get_all_level_actors():
        if isinstance(a, (unreal.Landscape, unreal.LandscapeProxy)) or a.get_class().get_name().startswith("Landscape"):
            actors_sub.destroy_actor(a)
    log("[Tricity] created " + MAP_PATH + " from OpenWorld template")
    return True


def remove_previous_generation():
    """Delete only TRC_* actors, including ones in unloaded World Partition cells."""
    try:
        descs = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
        guids = [d.guid for d in descs if str(d.label).startswith(PREFIX)]
        if guids:
            unreal.WorldPartitionBlueprintLibrary.load_actors(guids)
    except Exception as exc:   # older API / non-WP world: loaded actors only
        unreal.log_warning("[Tricity] could not load unloaded actors: {}".format(exc))
    old = [a for a in actors_sub.get_all_level_actors() if a.get_actor_label().startswith(PREFIX)]
    if old:
        actors_sub.destroy_actors(old)
    log("[Tricity] removed {} previously generated actors".format(len(old)))


def spawn_box(mesh, label, folder, x_m, y_m, z_bottom_m, length_m, width_m, height_m, yaw_enu_deg, mat, tags,
              spatially_loaded=True):
    """Box whose bottom sits at z_bottom_m. ENU (x east, y north, yaw CCW from east) -> Unreal."""
    loc = unreal.Vector(x_m * M, -y_m * M, (z_bottom_m + height_m / 2) * M)
    rot = unreal.Rotator(roll=0.0, pitch=0.0, yaw=-yaw_enu_deg)   # Y axis flipped -> negate yaw
    a = actors_sub.spawn_actor_from_object(mesh, loc, rot)
    a.set_actor_scale3d(unreal.Vector(max(length_m, 0.05), max(width_m, 0.05), max(height_m, 0.02)))
    a.set_actor_label(PREFIX + label)
    a.set_folder_path(folder)
    a.static_mesh_component.set_material(0, mat)
    a.set_editor_property("tags", [unreal.Name(t) for t in tags])
    if not spatially_loaded:
        try:
            a.set_editor_property("is_spatially_loaded", False)
        except Exception:
            pass
    return a


def build():
    manifest = json.loads((COMPILED / "manifest.json").read_text(encoding="utf-8"))
    buildings = json.loads((COMPILED / "buildings.json").read_text(encoding="utf-8"))
    roads = json.loads((COMPILED / "roads.json").read_text(encoding="utf-8"))
    landuse = json.loads((COMPILED / "landuse.json").read_text(encoding="utf-8"))
    places = json.loads(PLACES.read_text(encoding="utf-8"))["places"] if PLACES.exists() else []

    mats = ensure_materials()
    open_or_create_map()
    remove_previous_generation()
    cube = unreal.load_asset(CUBE)

    city, sector = manifest["city_id"], manifest["sector_id"]
    base_folder = "Tricity/{}/{}".format(city, sector)
    seg_tile = {}
    for t in manifest["tiles"]:
        tile = json.loads((COMPILED / "tiles" / (t["id"] + ".json")).read_text(encoding="utf-8"))
        for s in tile["road_segments"]:
            seg_tile[s] = t["id"]
    road_by_id = {r["id"]: r for r in roads["roads"]}
    from collections import defaultdict
    counts = defaultdict(int)
    counts["road_mode"] = ROAD_MODE

    with unreal.ScopedSlowTask(len(roads["segments"]) + len(buildings), "Building Tricity greybox") as task:
        # ground slab (always loaded) so the player never falls before cells stream
        c = manifest["boundary"]["center_local_m"]
        size = manifest["boundary"]["half_size_m"] * 2 + 100
        spawn_box(cube, "Ground_" + REGION, base_folder, c[0], c[1], -1.0, size, size, 1.0, 0.0,
                  mats["Ground"], ["TricityGenerated", REGION, "ground"], spatially_loaded=False)

        for seg in (roads["segments"] if ROAD_MODE == "greybox" else []):
            task.enter_progress_frame(1)
            r = road_by_id[seg["road"]]
            foot = r["kind"] == "footpath"
            # extend each segment by half its width so joints overlap instead of leaving cracks
            length = seg["length_m"] + r["width_m"] * 0.5
            z = 0.02 if foot else 0.0
            spawn_box(cube, "{}_{}".format("Footpath" if foot else "Road", seg["id"].replace(":", "_")),
                      "{}/{}/{}".format(base_folder, "Footpaths" if foot else "Roads", seg_tile.get(seg["id"], "edge")),
                      seg["mid"][0], seg["mid"][1], z, length, r["width_m"], 0.12 if foot else 0.10,
                      seg["yaw_deg"], mats["Footpath" if foot else "Road"],
                      ["TricityGenerated", REGION, seg_tile.get(seg["id"], ""), r["id"], r["highway"]])
            counts["footpaths" if foot else "roads"] += 1

        for b in buildings:
            task.enter_progress_frame(1)
            if b["override"]:
                counts["skipped_override"] += 1
                continue
            if b.get("road_conflict"):
                counts["skipped_on_carriageway"] += 1
                continue
            o = b["obb"]
            spawn_box(cube, "Bldg_{}".format(b["id"]), "{}/Buildings".format(base_folder),
                      o["cx"], o["cy"], 0.0, o["length"], o["width"], b["height_m"], o["yaw_deg"],
                      mats[BUILDING_MAT.get(b["class"], "Unknown")],
                      ["TricityGenerated", REGION, b["id"], b["class"], b.get("source", "")]
                      + (["estimated"] if b["estimated"] else []))
            counts["buildings"] += 1

        for lu in landuse["landuse"]:
            mat = LANDUSE_MAT.get(lu["class"])
            if mat is None or lu["area_m2"] > 200000:     # skip huge zoning polygons (residential etc.)
                continue
            ring = lu["ring"]
            cx, cy, ln, wd, yaw = _obb(ring)
            spawn_box(cube, "Land_{}".format(lu["id"]), "{}/OpenSpace".format(base_folder),
                      cx, cy, -0.05, ln, wd, 0.06, yaw, mats[mat],
                      ["TricityGenerated", REGION, lu["id"], lu["class"], "approx_obb"])
            counts["landuse"] += 1

    if ROAD_MODE == "mesh":
        build_road_meshes(base_folder, manifest["content_path"], counts)
        build_lane_splines(base_folder, counts)
        collision_self_test(counts)

    # landmark markers for the whole Tricity (proves the shared origin lines up)
    for p in places:
        if p.get("status") != "resolved":
            continue
        x, y = p["local_m"]
        spawn_box(cube, "Marker_{}_{}".format(p["city"], p["place"]), "Tricity/Markers",
                  x, y, 0.0, 6, 6, 60, 0.0, mats["Marker"], ["TricityGenerated", "marker", p["place"]])
        txt = actors_sub.spawn_actor_from_class(unreal.TextRenderActor, unreal.Vector(x * M, -y * M, 6500))
        txt.set_actor_label(PREFIX + "Label_" + p["place"])
        txt.set_folder_path("Tricity/Markers")
        comp = txt.text_render
        comp.set_editor_property("text", "{} ({})".format(p["place"], p["city"]))
        comp.set_editor_property("world_size", 600.0)
        comp.set_editor_property("horizontal_alignment", unreal.HorizTextAligment.EHTA_CENTER)
        counts["markers"] += 1

    # Amity marker at the origin (the hand-built campus slots in here later)
    txt = actors_sub.spawn_actor_from_class(unreal.TextRenderActor, unreal.Vector(0, 0, 3000))
    txt.set_actor_label(PREFIX + "Label_AmityOrigin")
    txt.set_folder_path(base_folder)
    txt.text_render.set_editor_property("text", "AMITY (world origin) - hand-built campus goes here")
    txt.text_render.set_editor_property("world_size", 400.0)

    starts = [a for a in actors_sub.get_all_level_actors() if isinstance(a, unreal.PlayerStart)]
    if not starts:
        ps = actors_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, 3000, 200))
        ps.set_actor_label(PREFIX + "PlayerStart")

    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log("[Tricity] BUILD OK {}".format(json.dumps(counts)))
    return counts


def _obb(ring):
    # reuse the compiler's OBB so editor and offline output agree exactly
    import sys
    sys.path.insert(0, str(HERE))
    from tricity.geom import min_area_rect
    return min_area_rect([tuple(p) for p in ring])


if __name__ == "__main__":
    try:
        build()
    except Exception as exc:
        unreal.log_error("[Tricity] BUILD FAILED: {}".format(exc))
        raise
    finally:
        if os.environ.get("TRICITY_NO_QUIT") != "1" and "-unattended" in unreal.SystemLibrary.get_command_line():
            unreal.SystemLibrary.quit_editor()
