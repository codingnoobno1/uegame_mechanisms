"""Render multi-angle GPU beauty captures of /Game/Tricity_UT/Simulation/Tricity_TerrainLab.

Run with GPU (do NOT pass -nullrhi):
  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" ^
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/capture_terrain_lab_views.py" -unattended -nosplash
"""
import os
import unreal

MAP_PATH = "/Game/Tricity_UT/Simulation/Tricity_TerrainLab"
OUT_DIR = os.path.join(unreal.Paths.project_saved_dir(), "TricityCaptures", "TerrainLabViews")
M = 100.0
WAIT_SECONDS = float(os.environ.get("TRICITY_CAPTURE_WAIT", "25"))

# Camera & target in local ENU metres (lab spans x=[-376,-124], y=[374,626])
VIEWS = {
    "01_overview_oblique":      ((-145.0, 390.0, 62.0), (-295.0, 510.0, -3.0), 68.0),
    "02_bridge_and_river":      ((-355.0, 445.0, 14.0), (-318.0, 498.0, -3.0), 65.0),
    "03_riverbank_close":       ((-295.0, 535.0, 8.5),  (-325.0, 512.0, -4.5), 68.0),
    "04_park_buildings_roads":  ((-210.0, 445.0, 22.0), (-255.0, 520.0, -1.0), 70.0),
    "05_topdown_lab":           ((-250.0, 500.0, 270.0), (-250.0, 500.1, -2.0), 65.0),
}

actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
state = {"t": 0.0, "done": False, "handle": None}


def ue(p):
    return unreal.Vector(p[0] * M, -p[1] * M, p[2] * M)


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
        pp = comp.get_editor_property("post_process_settings")
        pp.set_editor_property("override_auto_exposure_bias", True)
        pp.set_editor_property("auto_exposure_bias", 0.5)
        comp.set_editor_property("post_process_settings", pp)
        comp.set_editor_property("post_process_blend_weight", 1.0)
        comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, OUT_DIR, name + ".png")
        actors_sub.destroy_actor(cap)
        unreal.log(f"[TerrainLabCapture] wrote {OUT_DIR}/{name}.png")


def tick(dt):
    state["t"] += dt
    if state["done"] or state["t"] < WAIT_SECONDS:
        return
    state["done"] = True
    try:
        capture_all()
    except Exception as exc:
        unreal.log_error(f"[TerrainLabCapture] FAILED: {exc}")
    finally:
        unreal.unregister_slate_post_tick_callback(state["handle"])
        unreal.SystemLibrary.quit_editor()


level_sub.load_level(MAP_PATH)
state["handle"] = unreal.register_slate_post_tick_callback(tick)
unreal.log(f"[TerrainLabCapture] Waiting {WAIT_SECONDS}s for shader compilation...")
