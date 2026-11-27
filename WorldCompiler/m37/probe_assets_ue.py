"""M3.7A asset audit (editor, read-only for existing assets; UE 5.3.2, timed mode via run_m37_ue.ps1 -Timed).

1. Static-mesh audit of the vegetation / street-furniture folders: LODs, LOD0 triangles, Nanite, bounds, materials,
   simple-collision count  -> WorldCompiler/m37/data/M37_ASSET_AUDIT.json
2. Texture export of every asphalt candidate (PNG) -> D:/uegame/amityhorror_build/M37/tex_export/
3. Look-dev captures: each vegetation candidate alone on a neutral ground in a scratch map
   (/Game/Tricity_UT/Experiments/M37/_Lookdev/LV_M37_AssetLookdev, M3.7-owned) -> D:/uegame/amityhorror_build/M37/lookdev/*.png
Nothing outside /Game/Tricity_UT/Experiments/M37/ is written.
"""
import json
import math
import os
import time
from pathlib import Path

import unreal

WC = Path(r"D:\uegame\amityhorror\WorldCompiler")
OUTJ = WC / "m37/data/M37_ASSET_AUDIT.json"
TEX_OUT = r"D:/uegame/amityhorror_build/M37/tex_export"
LOOK_OUT = r"D:/uegame/amityhorror_build/M37/lookdev"
MAP = "/Game/Tricity_UT/Experiments/M37/_Lookdev/LV_M37_AssetLookdev"
WAIT = float(os.environ.get("M37_WAIT", "150"))
eal = unreal.EditorAssetLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
ses = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)

VEG_DIRS = {
    "PN_OpenWorldFoliage": "/Game/PN_OpenWorldFoliage/Meshes",
    "Megascans_ThatchingGrass": "/Game/Megascans/3D_Plants",
    "STF_LandscapePro": "/Game/STF/Pack03-LandscapePro/Environment/Foliage",
    "EnvironmentPack1": "/Game/EnvironmentPack1/Meshes/Props",
    "AutomotiveBridge_Foliage": "/Game/AutomotiveBridgeScene/Meshes/Foliage",
    "RoadsideConstruction_Plants": "/Game/Scene_RoadsideConstruction/Assets/MS/3D_Plants",
    "SukhnaRealism_Foliage": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Foliage",
    "EuropeanBeech_SimpleWind": "/Game/EuropeanBeech/Geometry/SimpleWind",
}
FURN_DIRS = {
    "SukhnaRealism_Props": "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props",
    "RoadsideConstruction_3D": "/Game/Scene_RoadsideConstruction/Assets/MS/3D",
    "TricityExchange_Meshes": "/Game/Tricity_UT/Shared/Exchange",
    "MaterialLab_Meshes": "/Game/Tricity_UT/MaterialLibrary_India/MaterialLab/Meshes",
}
VEG_NAME_FILTER = ("grass", "tree", "bush", "shrub", "plant", "flower", "clover", "farn", "fern", "weed", "nettle", "ivy", "hedge",
                   "palm", "beech", "pine", "foliage", "weath", "bough", "s_thatching")
ASPHALT_TEX = [
    "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_Fine_Road_vgdlejpew_2K_D",
    "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_Fine_Road_vgdlejpew_2K_N",
    "/Game/Megascans/Surfaces/Fine_Road_vgdlejpew/T_FineRoad_vgdlejpew_2K_ORDp",
    "/Game/AutomotiveBridgeScene/Textures/Environment/T_Asphalt_Cracked_A",
    "/Game/AutomotiveBridgeScene/Textures/Environment/T_Asphalt_Cracked_N",
    "/Game/AutomotiveBridgeScene/Textures/Environment/T_Asphalt_Cracked_R",
    "/Game/AutomotiveBridgeScene/Textures/Environment/T_Asphalt_Cracked_AO",
]
ASPHALT_MATS = ["/Game/AutomotiveBridgeScene/Materials/Environment/MI_AsphaltFine", "/Game/AutomotiveBridgeScene/Materials/Environment/MI_AsphaltFineB"]
ASPHALT_MESH_DIRS = ["/Game/Scene_RoadsideConstruction/Assets/Custom/Urb_Roa_Asphalt_01", "/Game/Scene_RoadsideConstruction/Assets/Custom/Urb_Roa_Street_01",
                     "/Game/Scene_RoadsideConstruction/Assets/Custom/Urb_Roa_Ground_01", "/Game/Scene_RoadsideConstruction/Assets/Custom/Urb_Roa_Sidewalk_01"]


def log(m):
    unreal.log("[M37Probe] " + m)


def mesh_info(sm):
    d = {"path": sm.get_path_name().split(".")[0]}
    try:
        d["lods"] = int(sm.get_num_lods())
    except Exception:
        d["lods"] = None
    try:
        d["tris_lod0"] = int(sm.get_num_triangles(0))
        if d["lods"] and d["lods"] > 1:
            d["tris_lod_last"] = int(sm.get_num_triangles(d["lods"] - 1))
    except Exception as e:
        d["tris_lod0"] = None
    try:
        d["nanite"] = bool(sm.get_editor_property("nanite_settings").get_editor_property("enabled"))
    except Exception:
        d["nanite"] = None
    b = sm.get_bounds()
    d["size_m"] = [round(b.box_extent.x * 2 / 100, 3), round(b.box_extent.y * 2 / 100, 3), round(b.box_extent.z * 2 / 100, 3)]
    d["origin_z_m"] = round((b.origin.z - b.box_extent.z) / 100, 3)
    mats = []
    for s in sm.get_editor_property("static_materials"):
        mi = s.get_editor_property("material_interface")
        if mi:
            ent = {"slot": str(s.get_editor_property("material_slot_name")), "mat": mi.get_path_name().split(".")[0]}
            try:
                base = mi.get_base_material()
                ent["blend"] = str(base.get_editor_property("blend_mode")).split(".")[-1]
                ent["two_sided"] = bool(base.get_editor_property("two_sided"))
            except Exception:
                pass
            mats.append(ent)
    d["materials"] = mats
    try:
        d["simple_collision"] = int(ses.get_simple_collision_count(sm))
    except Exception:
        d["simple_collision"] = None
    try:
        d["lod_screen_sizes"] = [round(x, 3) for x in ses.get_lod_screen_sizes(sm)]
    except Exception:
        pass
    return d


def audit():
    out = {"vegetation": {}, "furniture": {}, "asphalt_materials": {}, "asphalt_meshes": {}}
    for group, dirs, filt in (("vegetation", VEG_DIRS, True), ("furniture", FURN_DIRS, False)):
        for key, d in dirs.items():
            lst = []
            if not eal.does_directory_exist(d):
                out[group][key] = "MISSING DIR " + d
                continue
            for ap in eal.list_assets(d, recursive=True, include_folder=False):
                nm = ap.split("/")[-1].split(".")[0]
                if filt and not any(k in nm.lower() for k in VEG_NAME_FILTER):
                    continue
                ad = eal.find_asset_data(ap)
                if str(ad.asset_class_path.asset_name) != "StaticMesh":
                    continue
                sm = unreal.load_asset(ap)
                if sm:
                    lst.append(mesh_info(sm))
            out[group][key] = lst
            log("%s %s: %d meshes" % (group, key, len(lst)))
    for mp in ASPHALT_MATS:
        mi = unreal.load_asset(mp)
        if not mi:
            continue
        tv = {}
        for p in unreal.MaterialEditingLibrary.get_texture_parameter_names(mi):
            t = unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(mi, p)
            tv[str(p)] = t.get_path_name().split(".")[0] if t else None
        out["asphalt_materials"][mp] = {"parent": mi.get_base_material().get_path_name(), "textures": tv}
    for d in ASPHALT_MESH_DIRS:
        for ap in eal.list_assets(d, recursive=True, include_folder=False):
            a = unreal.load_asset(ap)
            if isinstance(a, unreal.MaterialInstance):
                tv = {}
                for p in unreal.MaterialEditingLibrary.get_texture_parameter_names(a):
                    t = unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(a, p)
                    tv[str(p)] = t.get_path_name().split(".")[0] if t else None
                out["asphalt_materials"][ap.split(".")[0]] = {"textures": tv}
            elif isinstance(a, unreal.Texture2D):
                out["asphalt_meshes"].setdefault(d, []).append(ap.split(".")[0])
    return out


def export_textures(paths):
    os.makedirs(TEX_OUT, exist_ok=True)
    done = []
    for p in paths:
        t = unreal.load_asset(p)
        if not isinstance(t, unreal.Texture2D):
            continue
        task = unreal.AssetExportTask()
        task.object = t
        task.filename = os.path.join(TEX_OUT, p.split("/")[-1] + ".png")
        task.automated = True; task.replace_identical = True; task.prompt = False
        ok = unreal.Exporter.run_asset_export_task(task)
        done.append({"tex": p, "ok": bool(ok), "size": [t.blueprint_get_size_x(), t.blueprint_get_size_y()],
                     "srgb": bool(t.get_editor_property("srgb")), "compression": str(t.get_editor_property("compression_settings")).split(".")[-1]})
    return done


def setup_lookdev(cands):
    if eal.does_asset_exist(MAP):
        eal.delete_asset(MAP)
    les.new_level_from_template(MAP, "/Engine/Maps/Templates/Template_Default")
    for a in list(eas.get_all_level_actors()):
        if isinstance(a, unreal.StaticMeshActor):
            eas.destroy_actor(a)
        elif isinstance(a, unreal.DirectionalLight):
            a.set_actor_rotation(unreal.Rotator(0.0, -40.0, -135.0), False)
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    soil = unreal.load_asset("/Game/Tricity_UT/Environment/Materials/MI_Env_Soil")
    placed = []
    for i, sm in enumerate(cands):
        col, row = i % 12, i // 12
        x, y = col * 3000.0, row * 3000.0
        g = eas.spawn_actor_from_object(cube, unreal.Vector(x, y, -50.0), unreal.Rotator())
        g.set_actor_scale3d(unreal.Vector(29.0, 29.0, 1.0))
        if soil:
            g.static_mesh_component.set_material(0, soil)
        a = eas.spawn_actor_from_object(sm, unreal.Vector(x, y, 0.0), unreal.Rotator(0.0, 0.0, 30.0))
        b = sm.get_bounds()
        placed.append((sm.get_path_name().split(".")[0], x, y, b.box_extent, b.origin))
    les.save_current_level()
    return placed


def capture_all(placed):
    os.makedirs(LOOK_OUT, exist_ok=True)
    world = ues.get_editor_world()
    rt = unreal.RenderingLibrary.create_render_target2d(world, 640, 640, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    meta = []
    for k, (path, x, y, ext, org) in enumerate(placed):
        r = max(ext.x, ext.y, ext.z, 15.0)
        tgt = unreal.Vector(x, y, max(org.z, ext.z * 0.6))
        loc = unreal.Vector(x - r * 2.3, y - r * 1.2, tgt.z + r * 0.55)
        cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, loc, unreal.MathLibrary.find_look_at_rotation(loc, tgt))
        comp = cap.capture_component2d
        comp.set_editor_property("texture_target", rt)
        comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        comp.set_editor_property("fov_angle", 50.0)
        comp.capture_scene(); comp.capture_scene()
        nm = "%03d_%s" % (k, path.split("/")[-1])
        unreal.RenderingLibrary.export_render_target(world, rt, LOOK_OUT, nm + ".png")
        eas.destroy_actor(cap)
        meta.append({"file": nm + ".png", "mesh": path})
    (WC / "m37/data/M37_LOOKDEV_INDEX.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    log("captured %d" % len(meta))


STATE = {"t": 0.0, "done": False}


def main_phase1():
    (WC / "m37/data").mkdir(parents=True, exist_ok=True)
    rep = audit()
    rep["texture_exports"] = export_textures(ASPHALT_TEX + [p for v in rep["asphalt_materials"].values() for p in v["textures"].values() if p]
                                             + [p for v in rep["asphalt_meshes"].values() for p in v])
    OUTJ.write_text(json.dumps(rep, indent=1), encoding="utf-8")
    log("audit written")
    cands = []
    for key, lst in rep["vegetation"].items():
        if not isinstance(lst, list):
            continue
        for d in lst:
            if key == "Megascans_ThatchingGrass" and not any(v in d["path"] for v in ("Var1_", "Var4_", "Var8_", "Var12_", "Var16_")):
                continue
            if key == "PN_OpenWorldFoliage" and not (d["path"].endswith("_01") or "flower" in d["path"]):
                continue
            sm = unreal.load_asset(d["path"])
            if sm:
                cands.append(sm)
    STATE["placed"] = setup_lookdev(cands)
    log("lookdev placed %d; waiting %.0fs" % (len(cands), WAIT))


def tick(dt):
    STATE["t"] += dt
    if STATE["done"] or STATE["t"] < WAIT:
        return
    if les.is_in_play_in_editor():
        les.editor_request_end_play(); STATE["t"] = WAIT - 5.0; return
    STATE["done"] = True
    try:
        capture_all(STATE["placed"])
        log("DONE")
    except Exception as exc:
        unreal.log_error("[M37Probe] FAILED: %s" % exc)
    finally:
        unreal.unregister_slate_post_tick_callback(STATE["h"])
        unreal.SystemLibrary.quit_editor()


try:
    main_phase1()
    STATE["h"] = unreal.register_slate_post_tick_callback(tick)
except Exception as exc:
    unreal.log_error("[M37Probe] FAILED phase1: %s" % exc)
    unreal.SystemLibrary.quit_editor()
