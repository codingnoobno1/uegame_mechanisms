"""Build Phase M3.0 RoadLab Correction & Endurance Maps in Unreal Engine 5.3.2.

Strictly isolated under `/Game/Tricity_UT/RoadLab/` — NEVER modifies:
  - Tricity_Master or any production map
  - SportsCar_Pawn
  - M1 Compiled_v3_pilot/ or M2 Tricity_RoadLab_{128,252,256}m_Src_WP
  - Claude's OWS files

Builds:
  1. Probes UE 5.3.2 `SetLodScreenSizes` behavior on misordered `[1.0, 1.15, 0.55]`
     vs strictly monotonic descending thresholds (Fix 3) and applies valid ordered LODs.
  2. Imports M3.0 Sector 82A (`Compiled_v3_roadlab_m30_252m`) with Fix 4 raised
     `median_kerb` + `median_cap` (visual & collision strictly separated!) and runs
     live UE 5.3.2 physics raycast audits on asphalt (300), bridges (40), ground (120),
     AND raised medians (60).
  3. Duplicates the identical clean source map to 3 LandscapeGridSize variants for
     Fix 2 (`_LGS1_Src`, `_LGS2_Src`, `_LGS4_Src`).
  4. Builds isolated 5.04 km (5 Macro-Tiles, 20 x 252 m chunks) `RC01_Expressway`
     endurance highway (`Tricity_RoadLab_Endurance_252m_Src`) for 200 km/h & 260 km/h
     cold-streaming + raised median impact tests.
"""
import json
import math
import os
import random
import sys
import time
from collections import defaultdict
from pathlib import Path

import unreal

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from tricity.terrain_provider import TerrainElevationProvider  # noqa: E402
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor  # noqa: E402

TERRAIN_82A_DIR = HERE / "WorldData" / "Compiled_v3_roadlab_terrain"
ROADS_M30_DIR = HERE / "WorldData" / "Compiled_v3_roadlab_m30_252m" / "mohali_82a_amity"
ENDURANCE_DIR = HERE / "WorldData" / "Compiled_v3_roadlab_endurance"
REPORT_DIR = HERE / "design" / "RoadArchitecture" / "M3_Delivery" / "data"

RL_ROOT = "/Game/Tricity_UT/RoadLab"
RL_MAT_DIR = RL_ROOT + "/Materials"
RL_LAYER_DIR = RL_MAT_DIR + "/Layers"
RL_WATER_DIR = RL_ROOT + "/Water"
RL_MAP_DIR = RL_ROOT + "/Maps"
M30_CHUNK_DIR = RL_ROOT + "/Chunks_M30_252m"
END_CHUNK_DIR = RL_ROOT + "/Chunks_Endurance_252m"

ENV_MAT_DIR = "/Game/Tricity_UT/Environment/Materials"
SHARED_MAT_DIR = "/Game/Tricity_UT/Shared/Materials"
GM_BP = "/Game/Tricity_UT/Simulation/BP_TricityLabGameMode"
WATER_MAT_PATH = ENV_MAT_DIR + "/M_TricityWater_SLW"
WATER_MAT_FALLBACK = ENV_MAT_DIR + "/MI_SukhnaSpillway_Water"

LAMP_MESH_PATH = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_TwinArmLamp"
HEDGE_MESH_PATHS = [
    "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Foliage/SM_Realism_MedianHedge_A",
    "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Foliage/SM_Realism_MedianHedge_B",
]
TREE_MESH_PATHS = [
    "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01",
    "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree02/SM_green-tree02",
]
KERB_BW_MAT = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/MI_Realism_Kerb_BW"

VISUAL_LAYER_ORDER = [
    "asphalt",
    "bridge_deck",
    "marking",
    "kerb",
    "pavement",
    "median_kerb",
    "median_cap",
    "footpath",
    "cycleway",
    "visual_skirt",
    "bridge_parapet",
    "bridge_pier",
    "retaining_wall",
]
LOD1_LAYERS = {
    "asphalt", "bridge_deck", "kerb", "pavement", "median_kerb", "median_cap",
    "footpath", "cycleway", "bridge_parapet", "bridge_pier", "retaining_wall",
}
LOD2_LAYERS = {
    "asphalt", "bridge_deck", "median_cap",
    "bridge_parapet", "bridge_pier", "retaining_wall",
}

M = 100.0

eal = unreal.EditorAssetLibrary
ses = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
tlib = unreal.TricityTerrainEditorLibrary
GS_E = unreal.GeometryScript_MeshEdits
GS_M = unreal.GeometryScript_Materials
GS_NEW = unreal.GeometryScript_NewAssetUtils


def log(msg):
    unreal.log("[RoadLabM30] " + msg)


def ensure_dirs(dirs):
    for d in dirs:
        if not eal.does_directory_exist(d):
            eal.make_directory(d)


def _load_first_mat(paths):
    for p in paths:
        if eal.does_asset_exist(p):
            m = unreal.load_asset(p)
            if m is not None:
                return m
    return unreal.load_asset(SHARED_MAT_DIR + "/MI_Road_Kerb")


def _load_road_materials():
    m_asph = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Asphalt", SHARED_MAT_DIR + "/MI_Road_Asphalt"])
    m_mark = _load_first_mat([ENV_MAT_DIR + "/MI_Env_RoadMarking", SHARED_MAT_DIR + "/MI_Road_Marking"])
    m_kerb = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", SHARED_MAT_DIR + "/MI_Road_Kerb"])
    m_kerb_bw = _load_first_mat([KERB_BW_MAT, ENV_MAT_DIR + "/MI_Env_Kerb"])
    m_pave = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", SHARED_MAT_DIR + "/MI_Road_Pavement"])
    m_foot = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Footpath", SHARED_MAT_DIR + "/MI_Road_Footpath"])
    m_soil = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Soil", SHARED_MAT_DIR + "/MI_Greybox_Ground"])
    return {
        "asphalt": m_asph,
        "bridge_deck": m_asph,
        "marking": m_mark,
        "kerb": m_kerb,
        "pavement": m_pave,
        "median_kerb": m_kerb_bw,
        "median_cap": m_pave,
        "footpath": m_foot,
        "cycleway": m_foot,
        "visual_skirt": m_soil,
        "bridge_parapet": m_kerb,
        "bridge_pier": m_pave,
        "retaining_wall": m_pave,
    }


def _build_single_mesh(v_enu, t_list, origin_enu, asset_path, collide=False):
    ox, oy = origin_enu
    buf = unreal.GeometryScriptSimpleMeshBuffers()
    buf.vertices = [unreal.Vector(v[0] * M, -v[1] * M, v[2] * M) for v in v_enu]
    buf.uv0 = [unreal.Vector2D((v[0] + ox) / 4.0, -(v[1] + oy) / 4.0) for v in v_enu]
    buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in t_list]
    dm = unreal.DynamicMesh()
    GS_E.append_buffers_to_mesh(dm, buf)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", True)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", collide)
    if eal.does_asset_exist(asset_path):
        eal.delete_asset(asset_path)
    res = GS_NEW.create_new_static_mesh_asset_from_mesh(dm, asset_path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        raise RuntimeError("StaticMesh creation failed: " + asset_path)
    if collide:
        bs = sm.get_editor_property("body_setup")
        if bs is not None:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            bs.set_editor_property("double_sided_geometry", True)
        ses.enable_section_collision(sm, False, 0, 0)
        ses.enable_section_collision(sm, True, 0, 0)
    else:
        ses.enable_section_collision(sm, False, 0, 0)
    eal.save_loaded_asset(sm)
    return sm


def _build_multilayer_dynamic_mesh(layers_dict, chunk_origin_enu, allowed_layers=None):
    ox, oy = float(chunk_origin_enu[0]), float(chunk_origin_enu[1])
    used = []
    dm = unreal.DynamicMesh()
    for lname in VISUAL_LAYER_ORDER:
        if allowed_layers is not None and lname not in allowed_layers:
            continue
        ld = layers_dict.get(lname)
        if not ld or not ld.get("t"):
            continue
        lox, loy = ld.get("origin", [ox, oy])
        dx_o, dy_o = float(lox) - ox, float(loy) - oy
        v_list = ld["v"]
        t_list = ld["t"]
        buf = unreal.GeometryScriptSimpleMeshBuffers()
        buf.vertices = [unreal.Vector((v[0] + dx_o) * M, -(v[1] + dy_o) * M, v[2] * M) for v in v_list]
        buf.uv0 = [unreal.Vector2D((v[0] + lox) / 4.0, -(v[1] + loy) / 4.0) for v in v_list]
        buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in t_list]
        tmp = unreal.DynamicMesh()
        GS_E.append_buffers_to_mesh(tmp, buf)
        GS_M.enable_material_i_ds(tmp)
        mat_idx = len(used)
        if mat_idx > 0:
            GS_M.remap_material_i_ds(tmp, 0, mat_idx)
        GS_E.append_mesh(dm, tmp, unreal.Transform())
        used.append((lname, len(t_list)))
    return dm, used


def _probe_ue53_lod_screen_sizes(sm):
    """Fix 3 Investigation: Empirically probe how UE 5.3.2 `SetLodScreenSizes`
    handles misordered `[1.0, 1.15, 0.55]` vs monotonic `> 1.0` `[3.50, 1.40, 0.72]`
    vs monotonic `<= 1.0` `[1.0, 0.78, 0.48]`."""
    probe = {}
    cases = [
        ("proposed_misordered_1_115_055", [1.0, 1.15, 0.55]),
        ("monotonic_gt1_350_140_072", [3.50, 1.40, 0.72]),
        ("monotonic_gt1_300_115_055", [3.00, 1.15, 0.55]),
        ("monotonic_le1_100_078_048", [1.00, 0.78, 0.48]),
    ]
    for name, vals in cases:
        try:
            ok = bool(ses.set_lod_screen_sizes(sm, vals))
            readback = [round(float(x), 4) for x in (ses.get_lod_screen_sizes(sm) or [])]
            probe[name] = {"input": vals, "set_returned": ok, "readback": readback}
        except Exception as exc:
            probe[name] = {"input": vals, "error": str(exc)}
    log("UE 5.3.2 SetLodScreenSizes probe: " + json.dumps(probe))
    # Choose the verified valid strictly-descending threshold set that triggers LOD0 -> LOD1 -> LOD2
    # for 252 m chunks (where measured screen_size = ~451/dist at 70 deg FOV:
    # 35 m -> 11.74, 232 m -> 1.94, 380 m -> 1.19, 541 m -> 0.83, 680 m -> 0.66).
    # If UE 5.3.2 accepts > 1.0 screen sizes cleanly, use [3.50, 1.40, 0.72] ->
    #   LOD0 (< ~320 m), LOD1 (~320..625 m, -57% tris), LOD2 (> ~625 m, -80% tris)!
    gt1_rb = probe.get("monotonic_gt1_350_140_072", {}).get("readback", [])
    if len(gt1_rb) >= 3 and gt1_rb[0] > gt1_rb[1] > gt1_rb[2] and gt1_rb[1] >= 1.35:
        chosen = [3.50, 1.40, 0.72]
    else:
        chosen = [1.00, 0.85, 0.55]
    ses.set_lod_screen_sizes(sm, chosen)
    probe["chosen_valid_monotonic_thresholds"] = chosen
    probe["chosen_readback"] = [round(float(x), 4) for x in (ses.get_lod_screen_sizes(sm) or [])]
    return probe, chosen


def _create_visual_chunk_mesh(chunk_json, asset_path, tmp_dir, road_mats, lod_screens_target, run_probe=False):
    meta = chunk_json["meta"]
    origin = meta["origin_enu_m"]
    layers = chunk_json["layers"]

    dm0, used0 = _build_multilayer_dynamic_mesh(layers, origin, allowed_layers=None)
    if not used0:
        return None, {}, None

    if eal.does_asset_exist(asset_path):
        eal.delete_asset(asset_path)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", True)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", False)

    res = GS_NEW.create_new_static_mesh_asset_from_mesh(dm0, asset_path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        raise RuntimeError("Visual chunk mesh creation failed: " + asset_path)

    sm.set_editor_property("static_materials", [
        unreal.StaticMaterial(material_interface=road_mats[ln], material_slot_name=unreal.Name(ln))
        for ln, _ in used0
    ])
    for s in range(len(used0)):
        ses.enable_section_collision(sm, False, 0, s)

    lod_tris = [sum(n for _, n in used0)]
    slot_index_by_layer = {ln: idx for idx, (ln, _) in enumerate(used0)}
    for lod_idx, allowed in ((1, LOD1_LAYERS), (2, LOD2_LAYERS)):
        ox, oy = float(origin[0]), float(origin[1])
        dm_lod = unreal.DynamicMesh()
        tris_l = 0
        for ln, _ in used0:
            if ln not in allowed:
                continue
            ld = layers.get(ln)
            if not ld or not ld.get("t"):
                continue
            lox, loy = ld.get("origin", [ox, oy])
            dx_o, dy_o = float(lox) - ox, float(loy) - oy
            buf = unreal.GeometryScriptSimpleMeshBuffers()
            buf.vertices = [unreal.Vector((v[0] + dx_o) * M, -(v[1] + dy_o) * M, v[2] * M) for v in ld["v"]]
            buf.uv0 = [unreal.Vector2D((v[0] + lox) / 4.0, -(v[1] + loy) / 4.0) for v in ld["v"]]
            buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in ld["t"]]
            tmp = unreal.DynamicMesh()
            GS_E.append_buffers_to_mesh(tmp, buf)
            GS_M.enable_material_i_ds(tmp)
            target_id = slot_index_by_layer[ln]
            if target_id > 0:
                GS_M.remap_material_i_ds(tmp, 0, target_id)
            GS_E.append_mesh(dm_lod, tmp, unreal.Transform())
            tris_l += len(ld["t"])
        if tris_l <= 0:
            continue
        src_path = f"{tmp_dir}/{asset_path.rsplit('/', 1)[-1]}_LOD{lod_idx}Src"
        if eal.does_asset_exist(src_path):
            eal.delete_asset(src_path)
        src_res = GS_NEW.create_new_static_mesh_asset_from_mesh(dm_lod, src_path, opts)
        src_sm = src_res[0] if isinstance(src_res, (tuple, list)) else src_res
        if src_sm is not None:
            src_sm.set_editor_property("static_materials", [
                unreal.StaticMaterial(material_interface=road_mats[ln], material_slot_name=unreal.Name(ln))
                for ln, _ in used0
            ])
            ses.set_lod_from_static_mesh(sm, len(lod_tris), src_sm, 0, True)
            eal.delete_asset(src_path)
            lod_tris.append(tris_l)

    probe_out = None
    if run_probe and len(lod_tris) >= 3:
        probe_out, lod_screens_target = _probe_ue53_lod_screen_sizes(sm)

    use_screens = lod_screens_target[:len(lod_tris)]
    if len(use_screens) > 1:
        ses.set_lod_screen_sizes(sm, use_screens)
    actual_rb = [round(float(x), 4) for x in (ses.get_lod_screen_sizes(sm) or [])]
    eal.save_loaded_asset(sm)
    return sm, {"lod_tris": lod_tris, "lod_screens": actual_rb, "num_lods": len(lod_tris)}, (probe_out, lod_screens_target)


def _create_collision_chunk_mesh(chunk_json, asset_path):
    meta = chunk_json["meta"]
    ox, oy = float(meta["origin_enu_m"][0]), float(meta["origin_enu_m"][1])
    all_v = []
    all_t = []
    for group in ("drivable_layers", "barrier_layers"):
        for _, ld in sorted(chunk_json.get(group, {}).items()):
            if not ld or not ld.get("t"):
                continue
            lox, loy = ld.get("origin", [ox, oy])
            dx_o, dy_o = float(lox) - ox, float(loy) - oy
            base = len(all_v)
            for v in ld["v"]:
                all_v.append([v[0] + dx_o, v[1] + dy_o, v[2]])
            for t in ld["t"]:
                all_t.append([t[0] + base, t[1] + base, t[2] + base])
    if not all_t:
        return None, 0
    sm = _build_single_mesh(all_v, all_t, (ox, oy), asset_path, collide=True)
    return sm, len(all_t)


def _setup_lighting_and_env():
    for a in list(actors_sub.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            actors_sub.destroy_actor(a)

    cloud_mi = unreal.load_asset(ENV_MAT_DIR + "/MI_TricityVolumetricCloud") if eal.does_asset_exist(ENV_MAT_DIR + "/MI_TricityVolumetricCloud") else None
    for a in actors_sub.get_all_level_actors():
        try:
            a.set_editor_property("is_spatially_loaded", False)
        except Exception:
            pass
        if isinstance(a, unreal.DirectionalLight):
            a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-48.0, yaw=142.0), False)
            c = a.light_component
            c.set_editor_property("intensity", 10.5)
            c.set_editor_property("use_temperature", True)
            c.set_editor_property("temperature", 5750.0)
            c.set_editor_property("atmosphere_sun_light", True)
            c.set_editor_property("dynamic_shadow_distance_movable_light", 24000.0)
            c.set_editor_property("dynamic_shadow_cascades", 4)
        elif isinstance(a, unreal.SkyLight):
            c = a.light_component
            c.set_editor_property("intensity", 1.45)
            c.set_editor_property("real_time_capture", True)
            c.set_editor_property("lower_hemisphere_is_black", False)
            c.set_editor_property("lower_hemisphere_color", unreal.LinearColor(0.12, 0.14, 0.10, 1.0))
        elif isinstance(a, unreal.SkyAtmosphere):
            c = a.get_component_by_class(unreal.SkyAtmosphereComponent)
            if c:
                c.set_editor_property("rayleigh_scattering_scale", 0.0331)
                c.set_editor_property("mie_scattering_scale", 0.0042)
                c.set_editor_property("ground_albedo", unreal.Color(112, 108, 98, 255))
        elif isinstance(a, unreal.VolumetricCloud) and cloud_mi:
            c = a.get_component_by_class(unreal.VolumetricCloudComponent)
            if c:
                c.set_editor_property("layer_bottom_altitude", 4.5)
                c.set_editor_property("layer_height", 8.0)
                c.set_editor_property("material", cloud_mi)
        elif isinstance(a, unreal.ExponentialHeightFog):
            c = a.component
            c.set_editor_property("fog_density", 0.0020)
            c.set_editor_property("fog_height_falloff", 0.24)
            c.set_editor_property("start_distance", 3500.0)
            c.set_editor_property("fog_max_opacity", 0.65)
            c.set_editor_property("enable_volumetric_fog", False)

    ppv = actors_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0.0, 0.0, 200.0))
    ppv.set_actor_label("RL_PostProcessVolume_BoundedExposure")
    ppv.set_editor_property("is_spatially_loaded", False)
    ppv.set_editor_property("unbound", True)
    ppv.set_editor_property("priority", 10.0)
    pps = ppv.get_editor_property("settings")
    pps.set_editor_property("override_auto_exposure_method", True)
    pps.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM)
    pps.set_editor_property("override_auto_exposure_min_brightness", True)
    pps.set_editor_property("auto_exposure_min_brightness", -0.8)
    pps.set_editor_property("override_auto_exposure_max_brightness", True)
    pps.set_editor_property("auto_exposure_max_brightness", 1.8)
    pps.set_editor_property("override_auto_exposure_bias", True)
    pps.set_editor_property("auto_exposure_bias", 0.20)
    ppv.set_editor_property("settings", pps)

    anchor = actors_sub.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(0.0, 0.0, 100.0))
    anchor.set_actor_label("TricityEnvironmentDirector_Anchor")
    anchor.set_editor_property("is_spatially_loaded", False)
    anchor.set_editor_property("tags", [unreal.Name("TricityEnvironmentDirector")])


def _trace_down(world, x_cm, y_cm, z0_cm, z1_cm):
    res = tlib.trace_vertical_down(world, x_cm, y_cm, z0_cm, z1_cm)
    if res is None:
        return False, 0.0, "", "", ""
    if len(res) == 4:
        return True, float(res[0]), str(res[1]), str(res[2]), str(res[3])
    return bool(res[0]), float(res[1]), str(res[2]), str(res[3]), str(res[4])


def _audit_collision_with_medians(world, chunk_dir, provider, bounds_xy):
    rng = random.Random(202605)
    x0, x1, y0, y1 = bounds_xy
    asphalt_pts, bridge_pts, median_pts = [], [], []
    for cf in sorted((chunk_dir / "roads_v3_collision").glob("*.json")):
        cd = json.loads(cf.read_text(encoding="utf-8"))
        ox, oy = cd["meta"]["origin_enu_m"]
        for lname, bucket in (("asphalt", asphalt_pts), ("bridge_deck", bridge_pts), ("median_cap", median_pts)):
            ld = cd.get("drivable_layers", {}).get(lname)
            if not ld or not ld.get("t"):
                continue
            lox, loy = ld.get("origin", [ox, oy])
            for t in ld["t"]:
                cx = (ld["v"][t[0]][0] + ld["v"][t[1]][0] + ld["v"][t[2]][0]) / 3.0 + lox
                cy = (ld["v"][t[0]][1] + ld["v"][t[1]][1] + ld["v"][t[2]][1]) / 3.0 + loy
                cz = (ld["v"][t[0]][2] + ld["v"][t[1]][2] + ld["v"][t[2]][2]) / 3.0
                if x0 <= cx <= x1 and y0 <= cy <= y1:
                    bucket.append((cx, cy, cz))

    def _run_bucket(pts, cap):
        hits = misses = pokes = 0
        errs = []
        samp = rng.sample(pts, min(cap, len(pts))) if pts else []
        for x, y, ez in samp:
            hit, hz_cm, lbl, cls_n, _ = _trace_down(world, x * M, -y * M, (ez + 15.0) * M, (ez - 15.0) * M)
            if not hit:
                misses += 1
            elif "Landscape" in cls_n or "Landscape" in lbl:
                pokes += 1
            elif "_Col_" in lbl:
                hits += 1
                errs.append(abs(hz_cm / M - ez))
            else:
                if abs(hz_cm / M - ez) < 0.25:
                    hits += 1
                    errs.append(abs(hz_cm / M - ez))
                else:
                    misses += 1
        return {"traces": len(samp), "hits": hits, "misses": misses, "landscape_pokes": pokes,
                "max_err_m": round(max(errs), 4) if errs else None}

    ls_hits = ls_misses = 0
    for _ in range(120):
        rx = rng.uniform(x0 + 40.0, x1 - 40.0)
        ry = rng.uniform(y0 + 40.0, y1 - 40.0)
        ez = provider.quantized_height_m(rx, ry)
        hit, _, _, _, _ = _trace_down(world, rx * M, -ry * M, (ez + 30.0) * M, (ez - 30.0) * M)
        if hit:
            ls_hits += 1
        else:
            ls_misses += 1

    return {
        "asphalt": _run_bucket(asphalt_pts, 300),
        "bridge_deck": _run_bucket(bridge_pts, 40),
        "median_cap": _run_bucket(median_pts, 60),
        "ground_hits": ls_hits,
        "ground_misses": ls_misses,
    }


def _spawn_road_chunks_and_props(world, vis_records, col_records, chunk_dir, tag_prefix, bounds_xy):
    x0, x1, y0, y1 = bounds_xy
    for rec in vis_records:
        sm = unreal.load_asset(rec["asset"])
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(rec["ox"] * M, -rec["oy"] * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"{tag_prefix}_Vis_{rec['cid']}")
        a.set_folder_path(f"{tag_prefix}/Visual")
        a.set_editor_property("is_spatially_loaded", True)
        a.set_editor_property("runtime_grid", "MainGrid")
        a.set_editor_property("tags", [unreal.Name("RoadLabVisual"), unreal.Name(tag_prefix)])
        c = a.static_mesh_component
        c.set_collision_profile_name("NoCollision")
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_editor_property("cast_shadow", True)

    for rec in col_records:
        sm = unreal.load_asset(rec["asset"])
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(rec["ox"] * M, -rec["oy"] * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"{tag_prefix}_Col_{rec['cid']}")
        a.set_folder_path(f"{tag_prefix}/Collision")
        a.set_editor_property("is_spatially_loaded", True)
        a.set_editor_property("runtime_grid", "CollisionGrid")
        a.set_editor_property("tags", [unreal.Name("RoadLabCollision"), unreal.Name(tag_prefix)])
        a.set_actor_hidden_in_game(True)
        c = a.static_mesh_component
        c.set_visibility(False, True)
        c.set_hidden_in_game(True, True)
        c.set_editor_property("cast_shadow", False)
        c.set_collision_profile_name("BlockAll")
        c.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)

    prop_file = chunk_dir / "roadside_anchors" / "street_prop_anchors.json"
    sm_lamp = unreal.load_asset(LAMP_MESH_PATH) if eal.does_asset_exist(LAMP_MESH_PATH) else None
    sm_trees = [unreal.load_asset(p) for p in TREE_MESH_PATHS if eal.does_asset_exist(p)]
    sm_hedges = [unreal.load_asset(p) for p in HEDGE_MESH_PATHS if eal.does_asset_exist(p)]
    prop_actors = prop_instances = 0
    if prop_file.exists() and (sm_lamp or sm_trees or sm_hedges):
        anchors = json.loads(prop_file.read_text(encoding="utf-8")).get("anchors", [])
        by_chunk = defaultdict(lambda: {"lamp": [], "tree0": [], "tree1": [], "hedge0": [], "hedge1": []})
        for an in anchors:
            loc = an["location_enu_m"]
            if not (x0 <= loc[0] <= x1 and y0 <= loc[1] <= y1):
                continue
            cid = an.get("chunk_id") or "C252_p0000_p0000"
            ch = an.get("channel", "")
            yaw_ue = -float(an.get("yaw_deg", 0.0))
            seed = int(an.get("deterministic_seed", 0))
            if ch in ("streetlight", "median_lamp") and sm_lamp is not None:
                by_chunk[cid]["lamp"].append(unreal.Transform(
                    location=unreal.Vector(loc[0] * M, -loc[1] * M, loc[2] * M),
                    rotation=unreal.Rotator(0.0, 0.0, yaw_ue),
                    scale=unreal.Vector(1.0, 1.0, 1.0),
                ))
            elif ch == "median_shrub" and sm_hedges:
                idx = seed % len(sm_hedges)
                by_chunk[cid][f"hedge{idx}"].append(unreal.Transform(
                    location=unreal.Vector(loc[0] * M, -loc[1] * M, loc[2] * M),
                    rotation=unreal.Rotator(0.0, 0.0, yaw_ue),
                    scale=unreal.Vector(0.85, 0.85, 0.85),
                ))
            elif "tree" in ch and sm_trees:
                idx = seed % len(sm_trees)
                sc = 0.85 + (seed % 30) * 0.01
                by_chunk[cid][f"tree{idx}"].append(unreal.Transform(
                    location=unreal.Vector(loc[0] * M, -loc[1] * M, loc[2] * M),
                    rotation=unreal.Rotator(0.0, 0.0, yaw_ue),
                    scale=unreal.Vector(sc, sc, sc),
                ))
        for cid, buckets in sorted(by_chunk.items()):
            if not any(buckets.values()):
                continue
            actor, root_h = spawn_hism_container_actor(world, f"{tag_prefix}_Props_{cid}", f"{tag_prefix}/Props")
            if actor is None:
                continue
            actor.set_editor_property("is_spatially_loaded", True)
            actor.set_editor_property("runtime_grid", "MainGrid")
            prop_actors += 1
            if buckets["lamp"] and sm_lamp is not None:
                prop_instances += int(add_hism_instances(
                    actor, root_h, "HISM_StreetLamp", sm_lamp, buckets["lamp"], True, True, 0, int(240.0 * M)
                ))
            for ti, sm_t in enumerate(sm_trees):
                if buckets[f"tree{ti}"]:
                    prop_instances += int(add_hism_instances(
                        actor, root_h, f"HISM_RoadsideTree_{ti}", sm_t, buckets[f"tree{ti}"], False, True, 0, int(360.0 * M)
                    ))
            for hi, sm_h in enumerate(sm_hedges):
                if buckets[f"hedge{hi}"]:
                    prop_instances += int(add_hism_instances(
                        actor, root_h, f"HISM_MedianHedge_{hi}", sm_h, buckets[f"hedge{hi}"], False, True, 0, int(200.0 * M)
                    ))
    return prop_actors, prop_instances


def _build_chunk_assets(chunk_dir, asset_dir, prefix, road_mats, do_lod_probe=False, lod_screens_target=None):
    tmp_dir = asset_dir + "/LODSrcTmp"
    ensure_dirs([asset_dir, tmp_dir])
    vis_records, col_records = [], []
    lod_totals = [0, 0, 0]
    col_tris_total = 0
    lod_probe_report = None
    lod_screens_use = list(lod_screens_target or [3.50, 1.40, 0.72])
    probed = not do_lod_probe

    for vf in sorted((chunk_dir / "roads_v3_visual").glob("*.json")):
        vd = json.loads(vf.read_text(encoding="utf-8"))
        cid = vd["meta"]["chunk_id"]
        ox, oy = vd["meta"]["origin_enu_m"]
        ap = f"{asset_dir}/SM_{prefix}_Vis_{cid}"
        sm, info, pr = _create_visual_chunk_mesh(
            vd, ap, tmp_dir, road_mats, lod_screens_use, run_probe=(not probed)
        )
        if pr and pr[0] is not None:
            lod_probe_report = pr[0]
            lod_screens_use = list(pr[1])
            probed = True
        if sm is not None:
            vis_records.append({"cid": cid, "asset": ap, "ox": ox, "oy": oy, **info})
            for i, nt in enumerate(info["lod_tris"][:3]):
                lod_totals[i] += nt

    for cf in sorted((chunk_dir / "roads_v3_collision").glob("*.json")):
        cd = json.loads(cf.read_text(encoding="utf-8"))
        cid = cd["meta"]["chunk_id"]
        ox, oy = cd["meta"]["origin_enu_m"]
        ap = f"{asset_dir}/SM_{prefix}_Col_{cid}"
        sm, nt = _create_collision_chunk_mesh(cd, ap)
        if sm is not None:
            col_records.append({"cid": cid, "asset": ap, "ox": ox, "oy": oy, "tris": nt})
            col_tris_total += nt

    return vis_records, col_records, lod_totals, col_tris_total, lod_probe_report, lod_screens_use


def main():
    t0 = time.time()
    mi_ls = unreal.load_asset(RL_MAT_DIR + "/MI_RoadLabLandscape_4L")
    if mi_ls is None:
        raise RuntimeError("Missing M2 MI_RoadLabLandscape_4L; run setup_road_lab_ue.py first")
    layer_infos = [
        unreal.load_asset(f"{RL_LAYER_DIR}/{n}_LayerInfo") or unreal.load_asset(f"{RL_LAYER_DIR}/{n}")
        for n in ("Grass", "Soil", "UrbanGround", "RockShore")
    ]
    if any(li is None for li in layer_infos):
        # Fallback: find LayerInfo assets in RL_LAYER_DIR
        by_name = {}
        for a_path in eal.list_assets(RL_LAYER_DIR, recursive=False):
            a_obj = unreal.load_asset(a_path)
            if isinstance(a_obj, unreal.LandscapeLayerInfoObject):
                by_name[str(a_obj.get_editor_property("layer_name"))] = a_obj
        layer_infos = [by_name[n] for n in ("Grass", "Soil", "UrbanGround", "RockShore")]

    road_mats = _load_road_materials()
    gm = unreal.load_asset(GM_BP)
    mat_water = _load_first_mat([WATER_MAT_PATH, WATER_MAT_FALLBACK])

    # ------------------------------------------------------------------
    # PART 1: Sector 82A M3.0 Map (Fix 3 Ordered LODs + Fix 4 Medians)
    #         Duplicated cleanly to _LGS1_Src, _LGS2_Src, _LGS4_Src (Fix 2)
    # ------------------------------------------------------------------
    vis82, col82, lod82, coltris82, lod_probe, chosen_lods = _build_chunk_assets(
        ROADS_M30_DIR, M30_CHUNK_DIR, "RLM30", road_mats, do_lod_probe=True
    )
    log(f"M3.0 82A chunks built: vis={len(vis82)} (LOD tris={lod82}), col={len(col82)} ({coltris82} tris), chosen_lods={chosen_lods}")

    src_lgs1 = f"{RL_MAP_DIR}/Tricity_RoadLab_252m_M30_LGS1_Src"
    if eal.does_asset_exist(src_lgs1):
        eal.delete_asset(src_lgs1)
    if not level_sub.new_level_from_template(src_lgs1, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("Failed creating " + src_lgs1)
    _setup_lighting_and_env()
    world = ues.get_editor_world()

    ls82 = tlib.import_landscape_from_manifest(
        world, str(TERRAIN_82A_DIR / "terrain_manifest.json"), mi_ls, layer_infos, "RLM30_Landscape_82A", False
    )
    ls82.set_folder_path("Terrain")
    ls82.set_editor_property("is_spatially_loaded", True)
    ls82.set_editor_property("runtime_grid", "MainGrid")

    pa82, pi82 = _spawn_road_chunks_and_props(world, vis82, col82, ROADS_M30_DIR, "RLM30", (-990.0, 990.0, -990.0, 990.0))

    # Reuse shared RoadLab water meshes
    wb_reg = json.loads((TERRAIN_82A_DIR / "waterbody_registry.json").read_text(encoding="utf-8"))
    water_spawned = 0
    for wb in wb_reg.get("waterbodies", []):
        wdir = TERRAIN_82A_DIR / wb["rendering"]["mesh_dir"]
        if not wdir.exists():
            continue
        for wf in sorted(wdir.glob("T_*.json")):
            ap = f"{RL_WATER_DIR}/SM_RLWater_{wb['id']}_{wf.stem}"
            sm_w = unreal.load_asset(ap) if eal.does_asset_exist(ap) else None
            if sm_w is None:
                continue
            m = json.loads(wf.read_text(encoding="utf-8"))
            ox, oy = m["origin"]
            a = actors_sub.spawn_actor_from_object(sm_w, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
            a.set_actor_label(f"RLM30_Water_{wf.stem}")
            a.set_folder_path("Hydrology/Water")
            a.set_editor_property("is_spatially_loaded", True)
            a.set_editor_property("runtime_grid", "MainGrid")
            c = a.static_mesh_component
            if mat_water:
                c.set_material(0, mat_water)
            c.set_collision_profile_name("NoCollision")
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            c.set_editor_property("cast_shadow", False)
            water_spawned += 1

    # PlayerStart matching M2 canonical RC08 start
    ps = actors_sub.spawn_actor_from_class(
        unreal.PlayerStart, unreal.Vector(8228.0, 4839.0, 221.7), unreal.Rotator(0.0, 0.0, 52.72)
    )
    ps.set_actor_label("RLM30_PlayerStart")
    ps.set_editor_property("is_spatially_loaded", False)
    world.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())
    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)

    prov82 = TerrainElevationProvider.from_dir(TERRAIN_82A_DIR)
    audit82 = _audit_collision_with_medians(world, ROADS_M30_DIR, prov82, (-990.0, 990.0, -990.0, 990.0))
    log("M3.0 82A static raycast audit (incl. raised median_cap): " + json.dumps(audit82))

    # Duplicate clean source map to LGS2 and LGS4 for apples-to-apples Fix 2 comparison
    for suf in ("LGS2", "LGS4"):
        dst = f"{RL_MAP_DIR}/Tricity_RoadLab_252m_M30_{suf}_Src"
        if eal.does_asset_exist(dst):
            eal.delete_asset(dst)
        if not eal.duplicate_asset(src_lgs1, dst):
            raise RuntimeError(f"Failed duplicating {src_lgs1} -> {dst}")

    # ------------------------------------------------------------------
    # PART 2: Isolated 5.04 km Endurance Highway Map (200 & 260 km/h)
    # ------------------------------------------------------------------
    end_roads_dir = ENDURANCE_DIR / "roads"
    end_terr_dir = ENDURANCE_DIR / "terrain"
    vis_e, col_e, lod_e, coltris_e, _, _ = _build_chunk_assets(
        end_roads_dir, END_CHUNK_DIR, "RLEnd", road_mats, do_lod_probe=False, lod_screens_target=chosen_lods
    )

    end_map = f"{RL_MAP_DIR}/Tricity_RoadLab_Endurance_252m_Src"
    if eal.does_asset_exist(end_map):
        eal.delete_asset(end_map)
    if not level_sub.new_level_from_template(end_map, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("Failed creating " + end_map)
    _setup_lighting_and_env()
    world_e = ues.get_editor_world()

    ls_e = tlib.import_landscape_from_manifest(
        world_e, str(end_terr_dir / "terrain_manifest.json"), mi_ls, layer_infos, "RLEnd_Landscape_5km", False
    )
    ls_e.set_folder_path("Terrain")
    ls_e.set_editor_property("is_spatially_loaded", True)
    ls_e.set_editor_property("runtime_grid", "MainGrid")

    pa_e, pi_e = _spawn_road_chunks_and_props(world_e, vis_e, col_e, end_roads_dir, "RLEnd", (0.0, 5040.0, -252.0, 252.0))

    # PlayerStart at start of EB RC01 lane (x=60 m, y=+5.5 m ENU -> UE X=6000, Y=-550, yaw=0 East)
    prov_e = TerrainElevationProvider.from_dir(end_terr_dir)
    z0_e = prov_e.quantized_height_m(60.0, 5.5)
    ps_e = actors_sub.spawn_actor_from_class(
        unreal.PlayerStart, unreal.Vector(6000.0, -550.0, (z0_e + 1.0) * M), unreal.Rotator(0.0, 0.0, 0.0)
    )
    ps_e.set_actor_label("RLEnd_PlayerStart")
    ps_e.set_editor_property("is_spatially_loaded", False)
    world_e.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())
    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)

    audit_e = _audit_collision_with_medians(world_e, end_roads_dir, prov_e, (40.0, 4980.0, -200.0, 200.0))
    log("M3.0 5 km Endurance static raycast audit: " + json.dumps(audit_e))

    REPORT_DIR.mkdir(parents=True, exist_ok=True)
    report = {
        "engine_version": "5.3.2",
        "lod_screen_size_probe": lod_probe,
        "chosen_lod_screen_sizes": chosen_lods,
        "sector82a_m30": {
            "source_maps": [
                f"{RL_MAP_DIR}/Tricity_RoadLab_252m_M30_LGS1_Src",
                f"{RL_MAP_DIR}/Tricity_RoadLab_252m_M30_LGS2_Src",
                f"{RL_MAP_DIR}/Tricity_RoadLab_252m_M30_LGS4_Src",
            ],
            "visual_chunks": len(vis82),
            "collision_chunks": len(col82),
            "visual_lod_tris": {"lod0": lod82[0], "lod1": lod82[1], "lod2": lod82[2]},
            "collision_tris": coltris82,
            "prop_actors": pa82,
            "prop_instances": pi82,
            "water_actors": water_spawned,
            "collision_audit": audit82,
        },
        "endurance_5km": {
            "source_map": end_map,
            "visual_chunks": len(vis_e),
            "collision_chunks": len(col_e),
            "visual_lod_tris": {"lod0": lod_e[0], "lod1": lod_e[1], "lod2": lod_e[2]},
            "collision_tris": coltris_e,
            "prop_actors": pa_e,
            "prop_instances": pi_e,
            "collision_audit": audit_e,
        },
        "elapsed_seconds": round(time.time() - t0, 1),
        "status": "ok",
    }
    out_p = REPORT_DIR / "roadlab_m30_ue_build_report.json"
    out_p.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    log(f"M3.0 UE build COMPLETE ({report['elapsed_seconds']}s) -> {out_p}")


if __name__ == "__main__":
    main()
