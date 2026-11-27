"""EXP-01 editor captures of LV_EXP01_SectorStreaming_Src (SceneCapture2D; needs a GPU, no keyboard/mouse input).
Out: Saved/TricityCaptures/EXP01/phase1/*.png + views.json. The map is not modified."""
import json
import os
from pathlib import Path

import unreal

WC = Path(r"D:\uegame\amityhorror\WorldCompiler")
L = json.loads((WC / "WorldData/EXP01/exp01_layout.json").read_text(encoding="utf-8"))
MAP = "/Game/Tricity_UT/GameplayLabs/EXP01/LV_EXP01_SectorStreaming_Src"
OUT = os.path.join(unreal.Paths.project_saved_dir(), "TricityCaptures", "EXP01", "phase1")
WAIT = float(os.environ.get("EXP01_CAPTURE_WAIT", "90"))
F = L["frame"]; O, U, V, V0, PL = F["origin_enu"], F["u"], F["v"], F["V0"], F["plane_abc"]


def enu(u, v): return (O[0] + u * U[0] + v * V[0], O[1] + u * U[1] + v * V[1])
def zp(u, v): return PL[0] + PL[1] * u + PL[2] * v
def P(u, v, dz): e, n = enu(u, v); return (e, n, zp(u, v) + dz)


HW = zp(-200, V0) - 0.3   # approx road level near the sector edge
VIEWS = {   # name: (camera (e,n,z), look-at (e,n,z), fov)
    "aerial_overview": (P(-420, -260, 260), P(0, V0 + 200, 0), 60),
    "highway_800m": (P(-1000 + 0, 4, 1.6)[:2] + (HW + 1.6,), P(-150, V0 + 40, 6), 60),
    "highway_400m": (P(-600, 4, 1.6)[:2] + (HW + 1.6,), P(-120, V0 + 40, 6), 60),
    "highway_250m": (P(-450, 4, 1.6)[:2] + (HW + 1.6,), P(-100, V0 + 40, 6), 60),
    "highway_100m": (P(-300, 4, 1.6)[:2] + (HW + 1.6,), P(-80, V0 + 30, 6), 60),
    "entrance": (P(0, -6, 1.6), P(0, V0 + 60, 4), 70),
    "coaching_row_parking": (P(-90, V0 + 20, 1.7), P(-60, V0 + 48, 6), 75),
    "electronics_row": (P(60, V0 + 95, 1.7), P(90, V0 + 76, 5), 75),
    "service_lane": (P(-160, V0 + 61, 1.7), P(-60, V0 + 61, 4), 70),
    "green_belt": (P(-40, V0 + 125, 1.7), P(60, V0 + 135, 4), 70),
    "residential_street": (P(-180, V0 + 220.5, 1.7), P(-40, V0 + 220.5, 3), 65),
    "roundabout_view": (P(240, -20, 60), P(347, 62, 0), 60),
}


def ue(p): return unreal.Vector(p[0] * 100.0, -p[1] * 100.0, p[2] * 100.0)


def capture():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    os.makedirs(OUT, exist_ok=True)
    rt = unreal.RenderingLibrary.create_render_target2d(world, 1920, 1080, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    meta = {}
    for name, (cam, tgt, fov) in VIEWS.items():
        loc, look = ue(cam), ue(tgt)
        cap = actors.spawn_actor_from_class(unreal.SceneCapture2D, loc, unreal.MathLibrary.find_look_at_rotation(loc, look))
        comp = cap.capture_component2d
        comp.set_editor_property("texture_target", rt)
        comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        comp.set_editor_property("fov_angle", fov)
        comp.set_editor_property("capture_every_frame", False)
        pp = comp.get_editor_property("post_process_settings")
        pp.set_editor_property("override_auto_exposure_bias", True)
        pp.set_editor_property("auto_exposure_bias", 1.0)
        comp.set_editor_property("post_process_settings", pp)
        comp.set_editor_property("post_process_blend_weight", 1.0)
        comp.capture_scene(); comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, OUT, name + ".png")
        actors.destroy_actor(cap)
        meta[name] = {"camera_enu_z": [round(x, 2) for x in cam], "look_at_enu_z": [round(x, 2) for x in tgt], "fov": fov}
        unreal.log("[EXP01Capture] %s.png" % name)
    with open(os.path.join(OUT, "views.json"), "w") as f:
        json.dump(meta, f, indent=1)
    unreal.log("[EXP01Capture] DONE %d views -> %s" % (len(meta), OUT))


state = {"t": 0.0, "done": False}


LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def tick(dt):
    state["t"] += dt
    if state["done"] or state["t"] < WAIT:
        return
    if LES.is_in_play_in_editor():       # a stray key in the editor window can start PIE; end it and retry, never capture PIE
        if not state.get("pie_seen"):
            unreal.log_warning("[EXP01Capture] PIE was started in this editor window (not by this script) - ending it")
        state["pie_seen"] = state.get("pie_seen", 0) + 1
        LES.editor_request_end_play()
        state["t"] = WAIT - 5.0
        if state["pie_seen"] > 20:
            state["done"] = True
            unreal.log_error("[EXP01Capture] FAILED: PIE kept restarting")
            unreal.unregister_slate_post_tick_callback(state["h"]); unreal.SystemLibrary.quit_editor()
        return
    state["done"] = True
    try:
        capture()
    except Exception as exc:
        unreal.log_error("[EXP01Capture] FAILED: %s" % exc)
    finally:
        unreal.unregister_slate_post_tick_callback(state["h"])
        unreal.SystemLibrary.quit_editor()


unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
state["h"] = unreal.register_slate_post_tick_callback(tick)
unreal.log("[EXP01Capture] waiting %.0f s for shaders / meshes" % WAIT)
