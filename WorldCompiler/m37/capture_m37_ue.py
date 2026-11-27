"""M3.7 editor evidence captures (SceneCapture2D, no keyboard/mouse input, map is not saved).
Env: M37_CAPTURE_MAP (map path), M37_VIEWS (views.json), M37_OUT (output dir), M37_WAIT (s, shader/streaming wait).
Lighting presets are an EDITOR APPROXIMATION of the environment director (sun rotation, sky light, MPC time/wetness); the in-game
director (TricityEnvironmentSubsystem) is not running in these captures. Exposure: auto-exposure with persistent capture state,
captured repeatedly until it settles, plus a fixed per-preset compensation - identical for before/after maps.
"""
import json
import os

import unreal

MAP = os.environ["M37_CAPTURE_MAP"]
VIEWS = json.loads(open(os.environ["M37_VIEWS"], encoding="utf-8").read())["views"]
OUT = os.environ["M37_OUT"]
WAIT = float(os.environ.get("M37_WAIT", "330"))   # < ~300 s left foliage textures non-resident in the corridor (verified 2026-11-27)
ONLY = [s for s in os.environ.get("M37_ONLY", "").split(",") if s]
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
PRESETS = {   # sun rotator (pitch, yaw), sun lux scale, sky light scale, MPC time-of-day hours, wetness, puddles, exposure bias
    "morning":   ((-16.0, 180.0), 0.85, 0.8, 7.75, 0.0, 0.0, 0.3),
    "midday":    ((-62.0, -80.0), 1.0, 1.0, 12.5, 0.0, 0.0, 0.0),
    "afternoon": ((-38.0, -40.0), 1.0, 1.0, 15.5, 0.0, 0.0, 0.0),
    "sunset":    ((-5.0, 10.0), 0.6, 0.6, 18.0, 0.0, 0.0, 0.5),
    "night":     ((25.0, 10.0), 0.0, 0.05, 21.0, 0.0, 0.0, 0.0),
    "wet":       ((-50.0, -60.0), 0.55, 0.9, 13.0, 1.0, 0.55, 0.0),
}


def log(m):
    unreal.log("[M37Cap] " + m)


def apply_preset(world, name, base):
    rot, sun_k, sky_k, tod, wet, pud, _ = PRESETS[name]
    mpc = unreal.load_asset("/Game/Tricity_UT/Environment/Materials/MPC_TricityEnvironment")
    for a in eas.get_all_level_actors():
        if isinstance(a, unreal.DirectionalLight):
            a.set_actor_rotation(unreal.Rotator(0.0, rot[0], rot[1]), False)
            a.light_component.set_intensity(base["sun"] * sun_k)
        elif isinstance(a, unreal.SkyLight):
            c = a.light_component
            c.set_intensity(base["sky"] * sky_k)
            try:
                c.recapture_sky()
            except Exception:
                pass
    if mpc:
        K = getattr(unreal, "MaterialLibrary", None) or getattr(unreal, "KismetMaterialLibrary")
        K.set_scalar_parameter_value(world, mpc, "TimeOfDayNormalized", tod / 24.0)
        K.set_scalar_parameter_value(world, mpc, "RoadWetness", wet)
        K.set_scalar_parameter_value(world, mpc, "PuddleIntensity", pud)


def capture():
    world = ues.get_editor_world()
    os.makedirs(OUT, exist_ok=True)
    base = {"sun": 10.0, "sky": 1.0}
    for a in eas.get_all_level_actors():
        if isinstance(a, unreal.DirectionalLight):
            base["sun"] = a.light_component.get_editor_property("intensity")
        elif isinstance(a, unreal.SkyLight):
            base["sky"] = a.light_component.get_editor_property("intensity")
    rt = unreal.RenderingLibrary.create_render_target2d(world, 1920, 1080, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    meta = []
    cur = None
    for v in VIEWS:
        if ONLY and v["name"] not in ONLY:
            continue
        if v["preset"] != cur:
            apply_preset(world, v["preset"], base); cur = v["preset"]
        loc, look = unreal.Vector(*v["loc"]), unreal.Vector(*v["look_at"])
        cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, loc, unreal.MathLibrary.find_look_at_rotation(loc, look))
        comp = cap.capture_component2d
        comp.set_editor_property("texture_target", rt)
        comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        comp.set_editor_property("fov_angle", v["fov"])
        comp.set_editor_property("capture_every_frame", False)
        comp.set_editor_property("always_persist_rendering_state", True)
        pp = comp.get_editor_property("post_process_settings")
        pp.set_editor_property("override_auto_exposure_bias", True)
        pp.set_editor_property("auto_exposure_bias", 1.0 + PRESETS[v["preset"]][6])
        pp.set_editor_property("override_auto_exposure_speed_up", True); pp.set_editor_property("auto_exposure_speed_up", 20.0)
        pp.set_editor_property("override_auto_exposure_speed_down", True); pp.set_editor_property("auto_exposure_speed_down", 20.0)
        comp.set_editor_property("post_process_settings", pp)
        comp.set_editor_property("post_process_blend_weight", 1.0)
        for _ in range(6):
            comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, OUT, v["name"] + ".png")
        eas.destroy_actor(cap)
        meta.append({"name": v["name"], "preset": v["preset"], "loc_cm": v["loc"], "look_at_cm": v["look_at"], "fov": v["fov"]})
        log(v["name"])
    with open(os.path.join(OUT, "captures.json"), "w") as f:
        json.dump({"map": MAP, "method": "editor SceneCapture2D, FinalColorLDR, presets = editor approximation of the environment director",
                   "views": meta}, f, indent=1)
    log("DONE %d views" % len(meta))


S = {"t": 0.0, "done": False}


def tick(dt):
    S["t"] += dt
    if S["done"] or S["t"] < WAIT:
        return
    if les.is_in_play_in_editor():
        les.editor_request_end_play(); S["t"] = WAIT - 5.0; return
    S["done"] = True
    try:
        capture()
    except Exception as exc:
        import traceback
        unreal.log_error("[M37Cap] FAILED: %s %s" % (exc, traceback.format_exc()))
    finally:
        unreal.unregister_slate_post_tick_callback(S["h"])
        unreal.SystemLibrary.quit_editor()


les.load_level(MAP)
S["h"] = unreal.register_slate_post_tick_callback(tick)
log("waiting %.0fs" % WAIT)
