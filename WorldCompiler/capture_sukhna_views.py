"""Render 6 multi-angle 1600x900 GPU beauty captures of /Game/Tricity_UT/Simulation/Tricity_SukhnaLake.

Run with UnrealEditor.exe (GPU RHI, NO -nullrhi):
  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" ^
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/capture_sukhna_views.py" ^
      -unattended -nosplash -noxgeshadercompile -nop4
"""
import os
import unreal

MAP_PATH = "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake"
OUT_DIR = os.path.join(unreal.Paths.project_saved_dir(), "TricityCaptures", "SukhnaLakeViews")
M = 100.0
WAIT_SECONDS = float(os.environ.get("TRICITY_CAPTURE_WAIT", "28"))

# Camera & target in local ENU metres (Sukhna spans x=[5700, 9732], y=[9600, 13632], water Z=52.91 m)
VIEWS = {
    "01_complex_shivalik_panorama":      ((6580.0, 11360.0, 78.0),  (7880.0, 11430.0, 62.0), 68.0),
    "02_promenade_bund_detail":          ((7205.0, 10715.0, 61.5),  (7580.0, 10635.0, 55.2), 62.0),
    "03_shoe_island_and_piers":          ((6640.0, 11380.0, 82.0),  (6830.0, 11610.0, 54.5), 62.0),
    "04_sanctuary_siltation_shore":      ((7860.0, 11440.0, 66.0),  (7420.0, 11590.0, 53.0), 66.0),
    "05_regulator_dam_garden_silence":   ((8460.0, 10720.0, 92.0),  (8810.0, 10935.0, 56.0), 64.0),
    "06_topdown_sukhna_basin":           ((7716.0, 11260.0, 2650.0), (7716.0, 11340.0, 53.0), 68.0),
}

actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
state = {"t": 0.0, "done": False, "handle": None}


def ue(p):
    return unreal.Vector(p[0] * M, -p[1] * M, p[2] * M)


def capture_all():
    import json
    from pathlib import Path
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
        pp.set_editor_property("auto_exposure_bias", 0.35)
        comp.set_editor_property("post_process_settings", pp)
        comp.set_editor_property("post_process_blend_weight", 1.0)
        comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, OUT_DIR, name + ".png")
        actors_sub.destroy_actor(cap)
        unreal.log(f"[SukhnaCapture] wrote {OUT_DIR}/{name}.png")

    # Quick lakebed + GPU shader check on loaded GPU world
    tlib = unreal.TricityTerrainEditorLibrary
    mel = unreal.MaterialEditingLibrary
    probes = {}
    for k, (x, y) in (("lake_center", (7369.5, 11230.0)), ("lake_east", (8000.0, 11100.0)),
                      ("shoe_island", (6794.1, 11600.7)), ("prom_mid", (7425.0, 10649.5)),
                      ("sarovar_start", (6378.63, 11198.03))):
        r = tlib.trace_vertical_down(world, x * M, -y * M, 10000.0, 3500.0)
        probes[k] = [round(float(r[0]) / M, 3), str(r[1]), str(r[2]), str(r[3])] if r else None
    shaders = {}
    for nm in ("M_SukhnaLake_SLW", "MI_SukhnaLake_SLW", "MI_SukhnaLake_Watermills",
               "MI_SukhnaLake_Mobile", "MI_SukhnaLake_Siltation", "MI_SukhnaSpillway_Water"):
        a = unreal.load_asset("/Game/Tricity_UT/Environment/Materials/" + nm)
        if a:
            st = mel.get_statistics(a)
            shaders[nm] = {
                "vs": int(st.get_editor_property("num_vertex_shader_instructions")),
                "ps": int(st.get_editor_property("num_pixel_shader_instructions")),
                "tex_samples": int(st.get_editor_property("num_pixel_texture_samples")),
            }
    Path(OUT_DIR, "gpu_capture_diagnostics.json").write_text(
        json.dumps({"probes": probes, "shaders": shaders}, indent=2), encoding="utf-8"
    )
    unreal.log("[SukhnaCapture] diagnostics: " + json.dumps(probes))


def tick(dt):
    state["t"] += dt
    if state["done"] or state["t"] < WAIT_SECONDS:
        return
    state["done"] = True
    try:
        capture_all()
    except Exception as exc:
        unreal.log_error(f"[SukhnaCapture] FAILED: {exc}")
    finally:
        unreal.unregister_slate_post_tick_callback(state["handle"])
        unreal.SystemLibrary.quit_editor()


level_sub.load_level(MAP_PATH)
state["handle"] = unreal.register_slate_post_tick_callback(tick)
unreal.log(f"[SukhnaCapture] Waiting {WAIT_SECONDS}s for shader & Landscape LOD streaming...")
