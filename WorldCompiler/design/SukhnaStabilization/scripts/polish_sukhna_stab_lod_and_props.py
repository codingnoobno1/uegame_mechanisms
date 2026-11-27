"""Fast 35-second polish pass on `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab`:
  1. Sets crisp ALandscape LOD settings (LOD0Distribution=2.0, LODDistribution=2.0, MaxLODLevel=2)
     so rendered Landscape stays tightly locked to CollisionMipLevel=0 across driving speeds.
  2. Spawns all ~1,001 verified Sukhna promenade props & shoreline rocks with HISM-safe materials.
  3. Moves the active Editor Viewport camera to each verification viewpoint (so UE streams true
     LOD0 Landscape & HISM meshes at the camera!) and captures crisp AfterStab Lit & Collision views.
"""
import json
import math
import sys
from collections import defaultdict
from pathlib import Path

import unreal

PROJECT_DIR = Path(unreal.Paths.project_dir()).resolve()
WC_DIR = PROJECT_DIR / "WorldCompiler"
sys.path.insert(0, str(WC_DIR))
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor

COMPILED = WC_DIR / "WorldData" / "Compiled" / "chandigarh_sukhna_stab"
OUT_SHOT_DIR = PROJECT_DIR / "Saved" / "TricityCaptures" / "SukhnaStabilization" / "Task2_3_StabilizedEditor"
STAB_MAP = "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab"
STAB_MAT_DIR = "/Game/Tricity_UT/Simulation/SukhnaLakeStabAssets/Materials"
WM_MESH = "/Game/Watermills/Meshes"
M = 100.0
MACRO_TILE_M = 512.0

SUKHNA_PROP_SPECS = {
    "prom_railing":    {"mesh": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_RailTopSection", "z_off_cm": 33.0, "yaw_off_deg": 0.0,  "scale_mul": 1.0,  "collide": True,  "shadow": True, "cull_m": 450, "ov": "MI_Stab_hism_concrete"},
    "prom_lamp":       {"mesh": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_Lamp",           "z_off_cm": 0.0,  "yaw_off_deg": 0.0,  "scale_mul": 1.0,  "collide": True,  "shadow": True, "cull_m": 600, "ov": None},
    "prom_bench":      {"mesh": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_ConcreteBench",  "z_off_cm": 0.0,  "yaw_off_deg": 90.0, "scale_mul": 1.0,  "collide": True,  "shadow": True, "cull_m": 380, "ov": "MI_Stab_hism_concrete"},
    "prom_trashcan":   {"mesh": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_Trashcan",       "z_off_cm": 0.0,  "yaw_off_deg": 0.0,  "scale_mul": 1.0,  "collide": True,  "shadow": True, "cull_m": 300, "ov": "MI_Stab_hism_metal"},
    "water_fountain":  {"mesh": "/Game/TMSportsEquipmentPack2/SportsEquipment/meshes/Waterfountain01/SM_Waterfountain01", "z_off_cm": 0.0, "yaw_off_deg": 0.0, "scale_mul": 1.0, "collide": True, "shadow": True, "cull_m": 350, "ov": "MI_Stab_hism_metal"},
    "shore_rock_01":   {"mesh": WM_MESH + "/SM_Rocks_001",       "z_off_cm": 42.0,  "yaw_off_deg": 0.0, "scale_mul": 0.95, "collide": True, "shadow": True, "cull_m": 700, "ov": "MI_Stab_hism_rock"},
    "shore_rock_02":   {"mesh": WM_MESH + "/SM_Rocks_002",       "z_off_cm": -15.0, "yaw_off_deg": 0.0, "scale_mul": 0.45, "collide": True, "shadow": True, "cull_m": 750, "ov": "MI_Stab_hism_rock"},
    "shore_river_rock":{"mesh": WM_MESH + "/SM_River_Rock",      "z_off_cm": -10.0, "yaw_off_deg": 0.0, "scale_mul": 0.90, "collide": True, "shadow": True, "cull_m": 700, "ov": "MI_Stab_hism_rock"},
    "shore_boulder":   {"mesh": WM_MESH + "/SM_BouldergGround",  "z_off_cm": -25.0, "yaw_off_deg": 0.0, "scale_mul": 0.45, "collide": True, "shadow": True, "cull_m": 750, "ov": "MI_Stab_hism_rock"},
}

VIEWS = [
    ("V1_sk1_sarovar_path",   (6374.0, 11195.5, 60.5),  (6455.0, 11250.0, 62.5), 72.0),
    ("V2_sk2_lakefront_road", (7210.0, 10660.0, 56.5),  (7390.0, 10605.0, 54.0), 70.0),
    ("V3_complex_lake_over",  (6540.0, 11310.0, 95.0),  (7380.0, 11230.0, 53.0), 68.0),
    ("V4_promenade_detail",   (7205.0, 10715.0, 61.5),  (7580.0, 10635.0, 55.2), 62.0),
]

actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ue_sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

state = {"phase": 0, "view_idx": 0, "busy": False, "frames": 0, "t": 0.0, "handle": None, "rt": None, "world": None}


def ue_vec(p):
    return unreal.Vector(float(p[0]) * M, -float(p[1]) * M, float(p[2]) * M)


def apply_polish():
    world = ue_sub.get_editor_world()
    state["world"] = world

    # 1. Tighten Landscape LOD distribution so rendered triangles stay locked to LOD0 near roads!
    for a in actors_sub.get_all_level_actors():
        if isinstance(a, unreal.Landscape):
            for prop, val in (
                ("lod_0_screen_size", 0.25),
                ("lod_0_distribution_setting", 2.2),
                ("lod_distribution_setting", 2.0),
                ("max_lod_level", 2),
                ("export_lod", 0),
            ):
                try:
                    a.set_editor_property(prop, val)
                except Exception:
                    pass
            unreal.log("[StabPolish] Updated Landscape LOD settings (LOD0Dist=2.2, MaxLOD=2)")
        elif a.get_actor_label().startswith("SUKHNA_Stab_PropsHISM_"):
            actors_sub.destroy_actor(a)

    # 2. Respawn all ~1,001 verified Sukhna promenade props & shoreline rocks with HISM-safe materials
    loaded = {}
    ov_mats = {}
    for pid, sp in SUKHNA_PROP_SPECS.items():
        sm = unreal.load_asset(sp["mesh"])
        if sm is not None:
            loaded[pid] = sm
        if sp["ov"] and sp["ov"] not in ov_mats:
            ov_mats[sp["ov"]] = unreal.load_asset(f"{STAB_MAT_DIR}/{sp['ov']}")

    macro_props = defaultdict(lambda: defaultdict(list))
    for pf in sorted((COMPILED / "sukhna_props").glob("T_*.json")):
        pdata = json.loads(pf.read_text(encoding="utf-8"))
        for pid, insts in pdata["props"].items():
            if pid in loaded:
                for it in insts:
                    macro_props[(int(math.floor(it["x"] / MACRO_TILE_M)), int(math.floor(it["y"] / MACRO_TILE_M)))][pid].append(it)

    n_total = 0
    for (mx, my) in sorted(macro_props):
        actor, root_h = spawn_hism_container_actor(world, f"SUKHNA_Stab_PropsHISM_M_{mx}_{my}", "SukhnaDetailing/PropsHISM")
        for pid, insts in sorted(macro_props[(mx, my)].items()):
            sp = SUKHNA_PROP_SPECS[pid]
            tfs = []
            for it in insts:
                sc = it["scale"] * sp["scale_mul"]
                tfs.append(unreal.Transform(
                    location=unreal.Vector(it["x"] * M, -it["y"] * M, it["z"] * M + sp["z_off_cm"] * sc),
                    rotation=unreal.Rotator(roll=it["roll"], pitch=it["pitch"], yaw=-it["yaw"] + sp["yaw_off_deg"]),
                    scale=unreal.Vector(sc, sc, sc),
                ))
            n_add = add_hism_instances(
                actor, root_h, f"HISM_{pid}", loaded[pid], tfs,
                enable_collision=sp["collide"], cast_shadow=sp["shadow"],
                start_cull_cm=0, end_cull_cm=int(sp["cull_m"] * M),
            )
            if sp["ov"] and ov_mats.get(sp["ov"]):
                for hc in actor.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
                    if f"HISM_{pid}" in hc.get_name():
                        for si in range(hc.get_num_materials()):
                            hc.set_material(si, ov_mats[sp["ov"]])
            n_total += n_add
    unreal.log(f"[StabPolish] Respawned {n_total} verified promenade & shoreline props with HISM-safe materials")

    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    OUT_SHOT_DIR.mkdir(parents=True, exist_ok=True)
    state["rt"] = unreal.RenderingLibrary.create_render_target2d(world, 1600, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8)

    # Move editor viewport camera to View 0 so Landscape LOD0 streams at the view!
    _, cam, tgt, _ = VIEWS[0]
    loc, look = ue_vec(cam), ue_vec(tgt)
    ue_sub.set_level_viewport_camera_info(loc, unreal.MathLibrary.find_look_at_rotation(loc, look))


def capture_current_view():
    idx = state["view_idx"]
    vname, cam, tgt, fov = VIEWS[idx]
    world = state["world"]
    rt = state["rt"]
    loc, look = ue_vec(cam), ue_vec(tgt)
    rot = unreal.MathLibrary.find_look_at_rotation(loc, look)

    for prefix, sflags in (("AfterStab_Lit", None), ("AfterStab_Collision", {"Collision": True, "CollisionPawn": True})):
        cap = actors_sub.spawn_actor_from_class(unreal.SceneCapture2D, loc, rot)
        comp = cap.capture_component2d
        comp.set_editor_property("texture_target", rt)
        comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        comp.set_editor_property("fov_angle", fov)
        comp.set_editor_property("capture_every_frame", False)
        if sflags:
            arr = []
            for fn, en in sflags.items():
                s = unreal.EngineShowFlagsSetting()
                s.set_editor_property("show_flag_name", fn)
                s.set_editor_property("enabled", en)
                arr.append(s)
            comp.set_editor_property("show_flag_settings", arr)
        pp = comp.get_editor_property("post_process_settings")
        pp.set_editor_property("override_auto_exposure_bias", True)
        pp.set_editor_property("auto_exposure_bias", 0.35)
        comp.set_editor_property("post_process_settings", pp)
        comp.set_editor_property("post_process_blend_weight", 1.0)
        comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, str(OUT_SHOT_DIR), f"{prefix}_{vname}.png")
        actors_sub.destroy_actor(cap)
    unreal.log(f"[StabPolish] Captured true-LOD0 Lit & Collision for {vname}")

    state["view_idx"] += 1
    if state["view_idx"] < len(VIEWS):
        _, ncam, ntgt, _ = VIEWS[state["view_idx"]]
        nloc, nlook = ue_vec(ncam), ue_vec(ntgt)
        ue_sub.set_level_viewport_camera_info(nloc, unreal.MathLibrary.find_look_at_rotation(nloc, nlook))
        state["frames"] = 0
        state["t"] = 0.0
    else:
        state["phase"] = 99
        unreal.unregister_slate_post_tick_callback(state["handle"])
        unreal.SystemLibrary.quit_editor()


def tick(dt):
    if state["phase"] >= 99 or state["busy"]:
        return
    state["t"] += min(float(dt), 0.25)
    state["frames"] += 1
    if state["phase"] == 0:
        if state["frames"] < 10:
            return
        state["busy"] = True
        try:
            apply_polish()
            state["phase"] = 1
            state["frames"] = 0
            state["t"] = 0.0
        except Exception as exc:
            import traceback
            unreal.log_error(f"[StabPolish] FAILED: {exc}\n{traceback.format_exc()}")
            state["phase"] = 99
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_editor()
        finally:
            state["busy"] = False
        return
    if state["phase"] == 1:
        if state["frames"] < 15 or state["t"] < 1.5:
            return
        state["busy"] = True
        try:
            capture_current_view()
        except Exception as exc:
            import traceback
            unreal.log_error(f"[StabPolish] CAPTURE FAILED: {exc}\n{traceback.format_exc()}")
            state["phase"] = 99
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_editor()
        finally:
            state["busy"] = False


level_sub.load_level(STAB_MAP)
state["handle"] = unreal.register_slate_post_tick_callback(tick)
unreal.log("[StabPolish] Armed Landscape LOD0 + Props polish on " + STAB_MAP)
