"""Render real Unreal screenshots of Tricity_Master (needs a GPU; do NOT pass -nullrhi).

  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" ^
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/capture_views.py" -unattended -nosplash

Loads every generated actor (World Partition keeps most cells unloaded in the
editor), waits for shaders/meshes to finish compiling, then renders each view
with a SceneCapture2D into a render target and writes PNGs to
Saved/TricityCaptures/. The map is not modified or saved.
Views are given in local metres (x East, y North, z Up) of the shared frame.
"""
import os

import unreal

MAP_PATH = "/Game/Tricity_UT/MasterWorld/Tricity_Master"
OUT_DIR = os.path.join(unreal.Paths.project_saved_dir(), "TricityCaptures")
M = 100.0
# name: (camera xyz m, look-at xyz m, fov)
VIEWS = {
    "roundabout_oblique": ((-70.0, -120.0, 55.0), (20.0, -30.0, 0.0), 70.0),
    "street_level":       ((40.0, -95.0, 1.7), (95.0, -70.0, 1.0), 80.0),
    "topdown_amity":      ((0.0, 0.0, 420.0), (0.0, 0.0001, 0.0), 75.0),
}
WAIT_SECONDS = float(os.environ.get("TRICITY_CAPTURE_WAIT", "90"))


def _street_view_from_lanes():
    """Driver's-eye view: on the longest 40 km/h (tertiary) forward lane nearest Amity, looking ~35 m ahead."""
    import json
    import math
    from pathlib import Path
    p = Path(__file__).resolve().parent / "WorldData" / "Compiled" / "mohali_82a_amity" / "lanes.json"
    if not p.exists():
        return
    lanes = [l for l in json.loads(p.read_text(encoding="utf-8"))["lanes"]
             if l["speed_kph"] >= 40 and l["dir"] == "f" and l["length_m"] > 80]
    if not lanes:
        return
    lane = min(lanes, key=lambda l: math.hypot(*l["points"][0]) - l["length_m"] * 0.2)
    pts = lane["points"]
    a = pts[0]
    b = next((q for q in pts if math.hypot(q[0] - a[0], q[1] - a[1]) > 35), pts[-1])
    VIEWS["street_level"] = ((a[0], a[1], 1.6), (b[0], b[1], 1.2), 80.0)
    unreal.log("[TricityCapture] street view on lane " + lane["id"])


_street_view_from_lanes()

actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
state = {"t": 0.0, "done": False, "handle": None}


def ue(p):
    return unreal.Vector(p[0] * M, -p[1] * M, p[2] * M)


def load_generated():
    level_sub.load_level(MAP_PATH)
    try:
        descs = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
        guids = [d.guid for d in descs]
        unreal.WorldPartitionBlueprintLibrary.load_actors(guids)
        unreal.log("[TricityCapture] loaded {} actor descs".format(len(guids)))
    except Exception as exc:
        unreal.log_warning("[TricityCapture] load_actors failed: {}".format(exc))


def capture_all():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    os.makedirs(OUT_DIR, exist_ok=True)
    rt = unreal.RenderingLibrary.create_render_target2d(world, 1600, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    for name, (cam, target, fov) in VIEWS.items():
        loc, tgt = ue(cam), ue(target)
        rot = unreal.MathLibrary.find_look_at_rotation(loc, tgt)
        cap = actors_sub.spawn_actor_from_class(unreal.SceneCapture2D, loc, rot)
        comp = cap.capture_component2d
        comp.set_editor_property("texture_target", rt)
        comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        comp.set_editor_property("fov_angle", fov)
        comp.set_editor_property("capture_every_frame", False)
        # scene captures have no eye adaptation; lift exposure so the greybox is readable
        pp = comp.get_editor_property("post_process_settings")
        pp.set_editor_property("override_auto_exposure_bias", True)
        pp.set_editor_property("auto_exposure_bias", 2.0)
        comp.set_editor_property("post_process_settings", pp)
        comp.set_editor_property("post_process_blend_weight", 1.0)
        comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, OUT_DIR, name + ".png")
        actors_sub.destroy_actor(cap)
        unreal.log("[TricityCapture] wrote {}/{}".format(OUT_DIR, name))


def collision_probe():
    """Fire vertical traces at known road / kerb / open-ground points and log what they hit."""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    probes = {"asphalt_near_amity": (24.7, -20.9), "airport_road": (777.6, 830.4), "open_ground": (-600.0, 200.0)}
    for name, (x, y) in probes.items():
        start, end = ue((x, y, 50.0)), ue((x, y, -5.0))
        hit = unreal.SystemLibrary.line_trace_single(world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                     False, [], unreal.DrawDebugTrace.NONE, True)
        hr = hit.to_tuple() if hasattr(hit, "to_tuple") else None
        actor = hr[9] if hr and len(hr) > 9 else None
        z = hr[4].z if hr else None
        unreal.log("[TricityCapture] trace {}: hit={} z_cm={} actor={}".format(
            name, bool(hr and hr[0]), None if z is None else round(z, 2),
            actor.get_actor_label() if actor else None))


def tick(dt):
    state["t"] += dt
    if state["done"] or state["t"] < WAIT_SECONDS:
        return
    state["done"] = True
    try:
        collision_probe()
        capture_all()
    except Exception as exc:
        unreal.log_error("[TricityCapture] FAILED: {}".format(exc))
    finally:
        unreal.unregister_slate_post_tick_callback(state["handle"])
        unreal.SystemLibrary.quit_editor()


load_generated()
state["handle"] = unreal.register_slate_post_tick_callback(tick)
unreal.log("[TricityCapture] waiting {} s for shader/mesh compilation".format(WAIT_SECONDS))
