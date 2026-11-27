"""Create the isolated vehicle test lab (UE 5.3, Python 3.9). Run with the editor CLOSED:

  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" ^
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/setup_vehicle_lab.py" -unattended -nosplash -nullrhi

Idempotent. Steps:
  1. Epic's vehicle-template kit stays at its original paths (/Game/VehicleTemplate,
     /Game/Vehicles), copied from the engine's own template. Moving it from Python is unsafe in
     5.3 (no redirector fix-up API; a scripted move left the pawn with dangling mesh refs), so it
     is isolated by folder instead and can be moved later with the editor's Fix Up Redirectors.
  2. BP_TricityLabGameMode (child of the template's VehicleAdvGameMode) with the
     SportsCar pawn as default pawn. Temporary test vehicle; Antigravity owns the real one.
  3. /Game/Tricity_UT/Simulation/Tricity_VehicleLab: a 640 m window of the real Sector 82A
     roads-v2 meshes (same shared coordinates as Tricity_Master), nearby greybox buildings,
     ground, sky/sun from the engine's default template, PlayerStart on a left-hand lane.
"""
import json
import math
from pathlib import Path

import unreal

HERE = Path(__file__).resolve().parent
COMPILED = HERE / "WorldData" / "Compiled" / "mohali_82a_amity"
SIM = "/Game/Tricity_UT/Simulation"
KIT = "/Game"                     # template kit lives at /Game/VehicleTemplate and /Game/Vehicles
LAB = SIM + "/Tricity_VehicleLab"
ROADS = "/Game/Tricity_UT/Mohali/Sectors/Sector_82A/GeneratedAssets/RoadsV2"
MAT_DIR = "/Game/Tricity_UT/Shared/Materials"
WINDOW = (-3, 1, -3, 1)          # tile ix0, ix1, iy0, iy1 (128 m tiles) -> 640 x 640 m around Amity
M = 100.0
LAB_INFO = HERE / "WorldData" / "vehicle_lab.json"

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
log = unreal.log


def ensure_game_mode():
    gm_bp_path = SIM + "/BP_TricityLabGameMode"
    pawn_bp = unreal.load_asset(KIT + "/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn")
    parent_bp = unreal.load_asset(KIT + "/VehicleTemplate/Blueprints/VehicleAdvGameMode")
    if pawn_bp is None or parent_bp is None:
        raise RuntimeError("vehicle kit not found under " + KIT)
    for bp in (pawn_bp, parent_bp):
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    # the pawn must have its rigged skeletal mesh and anim blueprint (catches broken kits)
    pawn_cdo = unreal.get_default_object(pawn_bp.generated_class())
    mesh = pawn_cdo.get_editor_property("mesh")
    skm = mesh.get_editor_property("skeletal_mesh_asset") if mesh else None
    anim = mesh.get_editor_property("anim_class") if mesh else None
    if skm is None or anim is None:
        raise RuntimeError("SportsCar_Pawn is missing its skeletal mesh or anim BP (mesh={}, anim={})".format(skm, anim))
    log("[TricityLab] pawn mesh {} anim {}".format(skm.get_path_name(), anim.get_path_name()))
    if eal.does_asset_exist(gm_bp_path):
        gm = unreal.load_asset(gm_bp_path)
    else:
        f = unreal.BlueprintFactory()
        f.set_editor_property("parent_class", parent_bp.generated_class())
        gm = tools.create_asset("BP_TricityLabGameMode", SIM, unreal.Blueprint, f)
    cdo = unreal.get_default_object(gm.generated_class())
    cdo.set_editor_property("default_pawn_class", pawn_bp.generated_class())
    unreal.BlueprintEditorLibrary.compile_blueprint(gm)
    eal.save_loaded_asset(gm)
    parent_cdo = unreal.get_default_object(parent_bp.generated_class())
    log("[TricityLab] game mode ok; template default pawn was {}, lab uses {}".format(
        parent_cdo.get_editor_property("default_pawn_class"), pawn_bp.generated_class()))
    return gm


def pick_lane():
    """Longest 40 km/h forward lane fully inside the lab window (the car starts at its first point)."""
    lanes = json.loads((COMPILED / "lanes.json").read_text(encoding="utf-8"))["lanes"]
    x0, x1 = WINDOW[0] * 128, (WINDOW[1] + 1) * 128
    y0, y1 = WINDOW[2] * 128, (WINDOW[3] + 1) * 128
    inside = [l for l in lanes if l["speed_kph"] >= 40 and l["dir"] == "f"
              and all(x0 + 20 < p[0] < x1 - 20 and y0 + 20 < p[1] < y1 - 20 for p in l["points"])]
    lane = max(inside, key=lambda l: l["length_m"])
    a, b = lane["points"][0], lane["points"][1]
    yaw_enu = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    return lane, a, yaw_enu


def build_lab(gm):
    if eal.does_asset_exist(LAB):
        eal.delete_asset(LAB)                       # lab is fully generated; safe to rebuild
    if not level_sub.new_level_from_template(LAB, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("could not create " + LAB)
    for a in actors_sub.get_all_level_actors():
        if isinstance(a, unreal.StaticMeshActor) or isinstance(a, unreal.PlayerStart):
            actors_sub.destroy_actor(a)             # template floor / start; replaced below

    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
    counts = {"road_meshes": 0, "buildings": 0}
    cx = (WINDOW[0] + WINDOW[1] + 1) * 64.0
    cy = (WINDOW[2] + WINDOW[3] + 1) * 64.0
    g = actors_sub.spawn_actor_from_object(cube, unreal.Vector(cx * M, -cy * M, -50.0), unreal.Rotator())
    g.set_actor_scale3d(unreal.Vector(700.0, 700.0, 1.0))
    g.set_actor_label("LAB_Ground")
    g.static_mesh_component.set_material(0, unreal.load_asset(MAT_DIR + "/MI_Greybox_Ground"))

    layer_mat = {"asphalt": "Asphalt", "marking": "Marking", "kerb": "Kerb", "pavement": "Pavement",
                 "footpath": "Footpath"}
    for ix in range(WINDOW[0], WINDOW[1] + 1):
        for iy in range(WINDOW[2], WINDOW[3] + 1):
            tid = "T_{}{:04d}_{}{:04d}".format("p" if ix >= 0 else "m", abs(ix), "p" if iy >= 0 else "m", abs(iy))
            for layer, mat in layer_mat.items():
                path = "{}/SM_{}_{}".format(ROADS, tid, layer)
                if not eal.does_asset_exist(path):
                    continue
                sm = unreal.load_asset(path)
                ox, oy = ix * 128 + 64.0, iy * 128 + 64.0
                a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
                a.set_actor_label("LAB_Road_{}_{}".format(tid, layer))
                a.set_folder_path("Roads/" + layer)
                a.static_mesh_component.set_material(0, unreal.load_asset("{}/MI_Road_{}".format(MAT_DIR, mat)))
                if layer == "marking":
                    a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                counts["road_meshes"] += 1

    bmat = unreal.load_asset(MAT_DIR + "/MI_Greybox_Residential")
    for b in json.loads((COMPILED / "buildings.json").read_text(encoding="utf-8")):
        if b["override"] or b.get("road_conflict"):
            continue
        ix, iy = math.floor(b["centroid"][0] / 128), math.floor(b["centroid"][1] / 128)
        if not (WINDOW[0] <= ix <= WINDOW[1] and WINDOW[2] <= iy <= WINDOW[3]):
            continue
        o = b["obb"]
        a = actors_sub.spawn_actor_from_object(
            cube, unreal.Vector(o["cx"] * M, -o["cy"] * M, b["height_m"] * 50.0),
            unreal.Rotator(roll=0.0, pitch=0.0, yaw=-o["yaw_deg"]))
        a.set_actor_scale3d(unreal.Vector(o["length"], o["width"], b["height_m"]))
        a.set_actor_label("LAB_Bldg_" + b["id"])
        a.set_folder_path("Buildings")
        a.static_mesh_component.set_material(0, bmat)
        counts["buildings"] += 1

    lane, start, yaw_enu = pick_lane()
    ps = actors_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(start[0] * M, -start[1] * M, 120.0),
                                           unreal.Rotator(roll=0.0, pitch=0.0, yaw=-yaw_enu))
    ps.set_actor_label("LAB_PlayerStart_" + lane["id"].replace(":", "_"))

    ws = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_world_settings()
    ws.set_editor_property("default_game_mode", gm.generated_class())
    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)

    info = {"map": LAB, "game_mode": gm.get_path_name(), "start_lane": lane["id"], "start_local_m": start,
            "start_yaw_enu_deg": round(yaw_enu, 2), "lane_points": lane["points"], "lane_length_m": lane["length_m"],
            "window_tiles": WINDOW, **counts}
    LAB_INFO.write_text(json.dumps(info, indent=2), encoding="utf-8")
    log("[TricityLab] LAB OK " + json.dumps({k: v for k, v in info.items() if k != "lane_points"}))


try:
    build_lab(ensure_game_mode())
except Exception as exc:
    unreal.log_error("[TricityLab] FAILED: {}".format(exc))
    raise
