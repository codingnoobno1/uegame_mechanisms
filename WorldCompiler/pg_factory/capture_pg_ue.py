"""Clay renders of PG_001 from the editor (needs a GPU; do NOT pass -nullrhi). The map is not saved.

  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "D:/uegame/amityhorror/amityhorror.uproject"
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/pg_factory/capture_pg_ue.py" -unattended -nosplash -noxgeshadercompile

Loads Tricity_PGLab, adds the PG001_Interior level as an always-loaded sublevel (editor only, not saved), waits for
shaders, then renders SceneCapture2D views to Saved/TricityCaptures/PGFactory/clay/. Scene captures have no Lumen and
no eye adaptation, so interiors use a fixed exposure lift; the in-game views (harness) are the lighting reference.
Env PG_CAPTURE=clay|distance|all (default all).
"""
import json
import os

import unreal

LAB = "/Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGLab"
INTERIOR = "/Game/Tricity_UT/Buildings/PG/Maps/PG001_Interior"
OUT = os.path.join(unreal.Paths.project_saved_dir(), "TricityCaptures", "PGFactory")
WAIT = float(os.environ.get("PG_CAPTURE_WAIT", "75"))
WHICH = os.environ.get("PG_CAPTURE", "all")
CM = 100.0
B = (1.0, 5.0)   # building origin in plot space
F1 = 3.55

# name: (camera m, look-at m, fov, exposure bias, group)
CLAY = {
    "front_elevation":   ((5.0, -48.0, 6.5), (5.0, 8.0, 6.5), 28, 1.5),
    "rear_elevation":    ((5.0, 70.0, 7.5), (5.0, 15.0, 6.5), 28, 1.5),
    "left_elevation":    ((-42.0, 12.0, 6.5), (2.0, 12.0, 6.5), 34, 1.5),
    "right_elevation":   ((52.0, 12.0, 6.5), (8.0, 12.0, 6.5), 34, 1.5),
    "rooftop":           ((9.6, 2.0, 18.5), (3.5, 14.0, 9.8), 62, 1.5),
    "aerial_three_quarter": ((-17.0, -20.0, 23.0), (5.0, 11.0, 4.0), 45, 1.5),
    "street_with_figures": ((8.6, -9.0, 1.7), (4.0, 6.0, 3.0), 70, 1.5),
    "ground_floor_interior": ((B[0] + 4.3, B[1] + 0.9, 0.45 + 1.6), (B[0] + 5.6, B[1] + 8.5, 0.45 + 0.9), 82, 3.5),
    "typical_bedroom":   ((B[0] + 2.85, B[1] + 0.55, F1 + 1.65), (B[0] + 0.9, B[1] + 3.6, F1 + 0.6), 88, 3.5),
    "bathroom":          ((B[0] + 5.05, B[1] + 4.75, F1 + 1.7), (B[0] + 7.7, B[1] + 6.3, F1 + 0.8), 92, 3.5),
    "staircase":         ((B[0] + 3.0, B[1] + 8.8, F1 + 1.75 + 1.55), (B[0] + 0.8, B[1] + 5.6, F1 + 0.6), 84, 3.5),
    "corridor":          ((B[0] + 4.0, B[1] + 0.6, F1 + 1.6), (B[0] + 4.0, B[1] + 13.5, F1 + 1.2), 74, 3.5),
    "balcony":           ((B[0] + 0.4, B[1] - 0.55, F1 + 1.6), (B[0] + 7.6, B[1] - 0.45, F1 + 0.9), 80, 2.0),
}
# distance series: camera at 1.7 m eye height on the road axis, looking at the facade centre (consistent settings)
DIST = {"dist_%04dm" % d: ((5.0, 5.0 - d, 1.7 if d > 5 else 1.7), (5.0, 12.0, 5.5), 60, 1.5)
        for d in (5, 25, 50, 100, 200, 500, 1000)}

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
state = {"t": 0.0, "done": False, "h": None}


def ue(p):
    return unreal.Vector(p[0] * CM, p[1] * CM, p[2] * CM)


def setup():
    level_sub.load_level(LAB)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    try:
        unreal.EditorLevelUtils.add_level_to_world(world, INTERIOR, unreal.LevelStreamingAlwaysLoaded)
        unreal.log("[PGCapture] interior sublevel added for the capture (not saved)")
    except Exception as exc:
        unreal.log_warning("[PGCapture] could not add interior: %s" % exc)


def capture(views, sub):
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    out = os.path.join(OUT, sub)
    os.makedirs(out, exist_ok=True)
    rt = unreal.RenderingLibrary.create_render_target2d(world, 1920, 1080, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    meta = {}
    for name, (cam, tgt, fov, bias) in views.items():
        loc, look = ue(cam), ue(tgt)
        rot = unreal.MathLibrary.find_look_at_rotation(loc, look)
        cap = actors.spawn_actor_from_class(unreal.SceneCapture2D, loc, rot)
        comp = cap.capture_component2d
        comp.set_editor_property("texture_target", rt)
        comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        comp.set_editor_property("fov_angle", fov)
        comp.set_editor_property("capture_every_frame", False)
        pp = comp.get_editor_property("post_process_settings")
        pp.set_editor_property("override_auto_exposure_bias", True)
        pp.set_editor_property("auto_exposure_bias", bias)
        comp.set_editor_property("post_process_settings", pp)
        comp.set_editor_property("post_process_blend_weight", 1.0)
        comp.capture_scene()
        comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, out, name + ".png")
        actors.destroy_actor(cap)
        meta[name] = {"camera_m": cam, "look_at_m": tgt, "fov": fov, "exposure_bias": bias}
        unreal.log("[PGCapture] %s/%s.png" % (sub, name))
    with open(os.path.join(out, "views.json"), "w") as f:
        json.dump(meta, f, indent=1)


def tick(dt):
    state["t"] += dt
    if state["done"] or state["t"] < WAIT:
        return
    state["done"] = True
    try:
        if WHICH in ("clay", "all"):
            capture(CLAY, "clay")
        if WHICH in ("distance", "all"):
            capture(DIST, "distance_editor")
    except Exception as exc:
        unreal.log_error("[PGCapture] FAILED: %s" % exc)
    finally:
        unreal.unregister_slate_post_tick_callback(state["h"])
        unreal.SystemLibrary.quit_editor()


setup()
state["h"] = unreal.register_slate_post_tick_callback(tick)
unreal.log("[PGCapture] waiting %.0f s for shaders / meshes" % WAIT)
