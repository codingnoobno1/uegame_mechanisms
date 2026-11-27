"""Task 2 & 3 Isolated Stabilized Sukhna Lake UE 5.3.2 Map Builder.

Builds strictly isolated map and assets:
    Map:    /Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab
    Assets: /Game/Tricity_UT/Simulation/SukhnaLakeStabAssets/
    Input:  WorldCompiler/WorldData/Compiled/chandigarh_sukhna_stab/

NEVER touches Tricity_SukhnaLake, Tricity_Master, Tricity_TerrainLab, Tricity_VehicleLab,
PG_001 assets, or Claude's OpenWorldStreaming files!

Run with GPU UnrealEditor.exe (so shaders compile & cache cleanly in SM6 DDC during build!):
  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" ^
      -ExecCmds="py D:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/scripts/setup_sukhna_stab.py" ^
      -unattended -nosplash -noxgeshadercompile -nop4
"""
import json
import math
import os
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np
import unreal

PROJECT_DIR = Path(unreal.Paths.project_dir()).resolve()
WC_DIR = PROJECT_DIR / "WorldCompiler"
sys.path.insert(0, str(WC_DIR))
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor

COMPILED = WC_DIR / "WorldData" / "Compiled" / "chandigarh_sukhna_stab"
OUT_SHOT_DIR = PROJECT_DIR / "Saved" / "TricityCaptures" / "SukhnaStabilization" / "Task2_3_StabilizedEditor"
OUT_DATA_DIR = WC_DIR / "design" / "SukhnaStabilization" / "data"

STAB_MAP = "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab"
STAB_ROOT = "/Game/Tricity_UT/Simulation/SukhnaLakeStabAssets"
STAB_MAT_DIR = STAB_ROOT + "/Materials"
STAB_LI_DIR = STAB_ROOT + "/LayerInfos"
STAB_WATER_DIR = STAB_ROOT + "/Water"
STAB_STRUCT_DIR = STAB_ROOT + "/Structures"
STAB_ROADS_DIR = STAB_ROOT + "/Roads3D"
STAB_BLD_DIR = STAB_ROOT + "/Buildings3D"

ENV_MAT_DIR = "/Game/Tricity_UT/Environment/Materials"
SHARED_MAT_DIR = "/Game/Tricity_UT/Shared/Materials"
MPC_PATH = "/Game/Tricity_UT/Environment/Materials/MPC_TricityEnvironment"
GM_BP = "/Game/Tricity_UT/Simulation/BP_TricityLabGameMode"
WM_MAT = "/Game/Watermills/Materials"

M = 100.0
MACRO_TILE_M = 512.0

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
tlib = unreal.TricityTerrainEditorLibrary

# 4 Canonical Landscape Layers -> 1 single UE shader permutation across all 256 components!
STAB_LAYERS_SPEC = [
    {
        "name": "Grass",
        "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Grass",
        "albedo": "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Albedo",
        "normal": "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Normal",
        "roughness": 0.82,
        "tile_m": 4.0,
    },
    {
        "name": "Soil",
        "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Soil_Dry",
        "albedo": "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220/pjut22_2K_Albedo",
        "normal": "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220/pjut22_2K_Normal",
        "roughness": 0.88,
        "tile_m": 4.5,
    },
    {
        "name": "UrbanGround",
        "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Gravel",
        "albedo": "/Game/Megascans/Surfaces/Gravel_Ground_vmgmafun/T_Gravel_Ground_vmgmafun_2K_D",
        "normal": "/Game/Megascans/Surfaces/Gravel_Ground_vmgmafun/T_Gravel_Ground_vmgmafun_2K_N",
        "roughness": 0.84,
        "tile_m": 3.5,
    },
    {
        "name": "RockShore",
        "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Rock",
        "albedo": "/Game/Megascans/Surfaces/Rock_Cliff_vmgkdbdg/T_Rock_Cliff_vmgkdbdg_2K_D",
        "normal": "/Game/Megascans/Surfaces/Rock_Cliff_vmgkdbdg/T_Rock_Cliff_vmgkdbdg_2K_N",
        "roughness": 0.78,
        "tile_m": 6.0,
    },
]

# Verified prop specs (identical geometry, clean HISM-safe material overrides for unflagged 3rd-party mats!)
SUKHNA_PROP_SPECS = {
    "prom_railing":   {"mesh": "/Game/AutomotiveBridgeScene/Meshes/Props/SM_Barrier_A",            "scale_mul": 0.90, "z_off_cm": 0.0,  "yaw_off_deg": 0.0,  "collide": True,  "shadow": True,  "cull_m": 320, "override_mat_key": "hism_concrete"},
    "prom_lamp":      {"mesh": "/Game/AutomotiveBridgeScene/Meshes/Props/SM_Lamp_Post_A",          "scale_mul": 0.65, "z_off_cm": 0.0,  "yaw_off_deg": 90.0, "collide": False, "shadow": True,  "cull_m": 420, "override_mat_key": None},
    "prom_bench":     {"mesh": "/Game/TMSportsEquipmentPack2/SportsEquipment/bench/SM_Bench01a",   "scale_mul": 1.0,  "z_off_cm": 0.0,  "yaw_off_deg": 90.0, "collide": True,  "shadow": True,  "cull_m": 220, "override_mat_key": None},
    "prom_trashcan":  {"mesh": "/Game/TMSportsEquipmentPack2/SportsEquipment/trashcan/SM_Trashcan01a", "scale_mul": 1.0, "z_off_cm": 0.0, "yaw_off_deg": 0.0, "collide": False, "shadow": False, "cull_m": 160, "override_mat_key": "hism_metal"},
    "water_fountain": {"mesh": "/Game/Watermills/Meshes/SM_SquarePillar02",                        "scale_mul": 0.65, "z_off_cm": 0.0,  "yaw_off_deg": 0.0,  "collide": True,  "shadow": True,  "cull_m": 180, "override_mat_key": "hism_concrete"},
    "shore_rock_01":  {"mesh": "/Game/Watermills/Meshes/SM_Rock01",                                "scale_mul": 0.70, "z_off_cm": 0.0,  "yaw_off_deg": 0.0,  "collide": False, "shadow": True,  "cull_m": 320, "override_mat_key": "hism_rock"},
    "shore_rock_02":  {"mesh": "/Game/Watermills/Meshes/SM_Rock02",                                "scale_mul": 0.65, "z_off_cm": 0.0,  "yaw_off_deg": 0.0,  "collide": False, "shadow": True,  "cull_m": 320, "override_mat_key": "hism_rock"},
    "shore_river_rock": {"mesh": "/Game/Watermills/Meshes/SM_River_Rock",                          "scale_mul": 0.55, "z_off_cm": 0.0,  "yaw_off_deg": 0.0,  "collide": False, "shadow": False, "cull_m": 260, "override_mat_key": "hism_rock"},
    "shore_boulder":  {"mesh": "/Game/Watermills/Meshes/SM_Rock_Big",                              "scale_mul": 0.50, "z_off_cm": 0.0,  "yaw_off_deg": 0.0,  "collide": False, "shadow": True,  "cull_m": 380, "override_mat_key": "hism_rock"},
}

VERIFY_VIEWS = {
    "V1_sk1_sarovar_path":   ((6374.0, 11195.5, 60.5),  (6455.0, 11250.0, 62.5), 72.0),
    "V2_sk2_lakefront_road": ((7210.0, 10660.0, 56.5),  (7390.0, 10605.0, 54.0), 70.0),
    "V3_complex_lake_over":  ((6540.0, 11310.0, 95.0),  (7380.0, 11230.0, 53.0), 68.0),
    "V4_promenade_detail":   ((7205.0, 10715.0, 61.5),  (7580.0, 10635.0, 55.2), 62.0),
}


def log(msg):
    unreal.log(msg)


def _sampler_type_for(tex):
    cs = tex.get_editor_property("compression_settings")
    srgb = bool(tex.get_editor_property("srgb"))
    if cs == unreal.TextureCompressionSettings.TC_NORMALMAP:
        return unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
    if cs == unreal.TextureCompressionSettings.TC_MASKS:
        return unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    if cs == unreal.TextureCompressionSettings.TC_GRAYSCALE:
        return unreal.MaterialSamplerType.SAMPLERTYPE_GRAYSCALE if srgb else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE
    return unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if srgb else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR


def build_stab_landscape_material_and_layers(mpc):
    """Build ultra-fast 4-layer single-permutation Landscape material + 4 LayerInfo assets."""
    layer_infos = []
    for sp in STAB_LAYERS_SPEC:
        pm = unreal.load_asset(sp["phys_mat"])
        li = tlib.create_or_load_layer_info(STAB_LI_DIR, sp["name"], False, pm)
        if li is None:
            raise RuntimeError(f"Failed creating LayerInfo {sp['name']}")
        layer_infos.append(li)

    mat_path = STAB_MAT_DIR + "/M_SukhnaLandscape_Stab"
    mi_path = STAB_MAT_DIR + "/MI_SukhnaLandscape_Stab"
    if eal.does_asset_exist(mi_path):
        eal.delete_asset(mi_path)
    if eal.does_asset_exist(mat_path):
        eal.delete_asset(mat_path)

    mat = tools.create_asset("M_SukhnaLandscape_Stab", STAB_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())

    def node(cls, x, y, **props):
        e = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def conn(src, dst, dst_pin="", src_pin=""):
        mel.connect_material_expressions(src, src_pin, dst, dst_pin)
        return dst

    layer_names = [unreal.Name(sp["name"]) for sp in STAB_LAYERS_SPEC]
    blend_col = node(unreal.MaterialExpressionLandscapeLayerBlend, -200, -300)
    blend_nrm = node(unreal.MaterialExpressionLandscapeLayerBlend, -200, 100)
    blend_rgh = node(unreal.MaterialExpressionLandscapeLayerBlend, -200, 480)
    tlib.configure_landscape_layer_blend(blend_col, layer_names, False)
    tlib.configure_landscape_layer_blend(blend_nrm, layer_names, False)
    tlib.configure_landscape_layer_blend(blend_rgh, layer_names, False)

    for idx, sp in enumerate(STAB_LAYERS_SPEC):
        y0 = idx * 320 - 520
        t_col = unreal.load_asset(sp["albedo"])
        t_nrm = unreal.load_asset(sp["normal"])
        if not (t_col and t_nrm):
            raise RuntimeError(f"Missing verified Megascans texture for {sp['name']}")
        uv = node(unreal.MaterialExpressionLandscapeLayerCoords, -1400, y0, mapping_scale=float(sp["tile_m"]))
        s_col = node(unreal.MaterialExpressionTextureSample, -1050, y0, texture=t_col, sampler_type=_sampler_type_for(t_col))
        conn(uv, s_col, "UVs")
        s_nrm = node(unreal.MaterialExpressionTextureSample, -1050, y0 + 160, texture=t_nrm, sampler_type=_sampler_type_for(t_nrm))
        conn(uv, s_nrm, "UVs")
        c_rgh = node(unreal.MaterialExpressionConstant, -1050, y0 + 280, r=float(sp["roughness"]))

        pin = f"Layer {sp['name']}"
        conn(s_col, blend_col, pin)
        conn(s_nrm, blend_nrm, pin)
        conn(c_rgh, blend_rgh, pin)

    # Subtle live MPC weather wetness modulation (darkens soil/grass & lowers roughness in monsoon rain)
    mpc_wet = node(unreal.MaterialExpressionCollectionParameter, 50, -520, collection=mpc, parameter_name=unreal.Name("RoadWetness"))
    c_wet_dark = node(unreal.MaterialExpressionConstant, 50, -380, r=0.52)
    c_one = node(unreal.MaterialExpressionConstant, 50, -450, r=1.0)
    wet_scale = node(unreal.MaterialExpressionLinearInterpolate, 240, -420)
    conn(c_one, wet_scale, "A")
    conn(c_wet_dark, wet_scale, "B")
    conn(mpc_wet, wet_scale, "Alpha")

    col_final = node(unreal.MaterialExpressionMultiply, 420, -300)
    conn(blend_col, col_final, "A")
    conn(wet_scale, col_final, "B")

    c_wet_rgh = node(unreal.MaterialExpressionConstant, 150, 560, r=0.22)
    rgh_final = node(unreal.MaterialExpressionLinearInterpolate, 380, 480)
    conn(blend_rgh, rgh_final, "A")
    conn(c_wet_rgh, rgh_final, "B")
    conn(mpc_wet, rgh_final, "Alpha")

    mel.connect_material_property(col_final, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(blend_nrm, "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(rgh_final, "", unreal.MaterialProperty.MP_ROUGHNESS)

    tlib.set_material_sampler_source_shared_wrap(mat)
    tlib.bind_material_mpc_parameter_guids(mat)
    mel.recompile_material(mat)
    st = mel.get_statistics(mat)
    mat_stats = {
        "vs": int(st.get_editor_property("num_vertex_shader_instructions")),
        "ps": int(st.get_editor_property("num_pixel_shader_instructions")),
        "tex_samples": int(st.get_editor_property("num_pixel_texture_samples")),
    }
    log(f"[SukhnaStab] Landscape Material OK: {mat_stats}")
    if mat_stats["ps"] <= 0:
        raise RuntimeError("M_SukhnaLandscape_Stab failed to compile!")
    eal.save_loaded_asset(mat)

    mi = tools.create_asset("MI_SukhnaLandscape_Stab", STAB_MAT_DIR, unreal.MaterialInstanceConstant,
                            unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", mat)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi, layer_infos, mat_stats


def build_clean_stab_materials():
    """Build lightweight HISM-safe master material + clean architectural/prop instances (0 missing HISM flags!)."""
    master_p = STAB_MAT_DIR + "/M_Stab_SimplePBR"
    if eal.does_asset_exist(master_p):
        master = unreal.load_asset(master_p)
    else:
        master = tools.create_asset("M_Stab_SimplePBR", STAB_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
        master.set_editor_property("used_with_instanced_static_meshes", True)
        vp_col = mel.create_material_expression(master, unreal.MaterialExpressionVectorParameter, -300, -100)
        vp_col.set_editor_property("parameter_name", unreal.Name("BaseColor"))
        vp_col.set_editor_property("default_value", unreal.LinearColor(0.62, 0.60, 0.56, 1.0))
        sp_rgh = mel.create_material_expression(master, unreal.MaterialExpressionScalarParameter, -300, 120)
        sp_rgh.set_editor_property("parameter_name", unreal.Name("Roughness"))
        sp_rgh.set_editor_property("default_value", 0.78)
        sp_met = mel.create_material_expression(master, unreal.MaterialExpressionScalarParameter, -300, 240)
        sp_met.set_editor_property("parameter_name", unreal.Name("Metallic"))
        sp_met.set_editor_property("default_value", 0.0)
        mel.connect_material_property(vp_col, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(sp_rgh, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mel.connect_material_property(sp_met, "", unreal.MaterialProperty.MP_METALLIC)
        mel.recompile_material(master)
        eal.save_loaded_asset(master)

    presets = {
        "bld_wall":       ((0.76, 0.72, 0.65, 1.0), 0.82, 0.0),
        "bld_roof":       ((0.46, 0.45, 0.44, 1.0), 0.88, 0.0),
        "bld_plinth":     ((0.36, 0.36, 0.35, 1.0), 0.90, 0.0),  # Clean architectural concrete (NO mossy green!)
        "visual_skirt":   ((0.34, 0.31, 0.25, 1.0), 0.92, 0.0),  # Compacted gravel/earth road verge
        "hism_concrete":  ((0.52, 0.51, 0.49, 1.0), 0.84, 0.0),
        "hism_rock":      ((0.35, 0.33, 0.30, 1.0), 0.88, 0.0),
        "hism_metal":     ((0.28, 0.31, 0.34, 1.0), 0.48, 0.35),
    }
    out = {}
    for key, (rgba, rgh, met) in presets.items():
        name = f"MI_Stab_{key}"
        p = f"{STAB_MAT_DIR}/{name}"
        if eal.does_asset_exist(p):
            eal.delete_asset(p)
        mi = tools.create_asset(name, STAB_MAT_DIR, unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", master)
        mel.set_material_instance_vector_parameter_value(mi, unreal.Name("BaseColor"), unreal.LinearColor(*rgba))
        mel.set_material_instance_scalar_parameter_value(mi, unreal.Name("Roughness"), float(rgh))
        mel.set_material_instance_scalar_parameter_value(mi, unreal.Name("Metallic"), float(met))
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        out[key] = mi
    return out


def _merge_mesh_dicts_by_macro_tile(tile_layer_items, macro_size_m=MACRO_TILE_M):
    buckets = defaultdict(lambda: {"v": [], "t": [], "uv": [], "vc": [], "has_uv": True, "has_vc": True})
    for lname, m in tile_layer_items:
        if not m.get("t"):
            continue
        ox, oy = m["origin"]
        mx = int(math.floor(ox / macro_size_m))
        my = int(math.floor(oy / macro_size_m))
        key = (lname, mx, my)
        b = buckets[key]
        mox = (mx + 0.5) * macro_size_m
        moy = (my + 0.5) * macro_size_m
        base_i = len(b["v"])
        dx, dy = ox - mox, oy - moy
        for v in m["v"]:
            b["v"].append((v[0] + dx, v[1] + dy, v[2]))
        for t in m["t"]:
            b["t"].append((t[0] + base_i, t[1] + base_i, t[2] + base_i))
        if "uv" in m and len(m["uv"]) == len(m["v"]):
            b["uv"].extend(m["uv"])
        else:
            b["has_uv"] = False
        if "vc" in m and len(m["vc"]) == len(m["v"]):
            b["vc"].extend(m["vc"])
        else:
            b["has_vc"] = False

    out = []
    for (lname, mx, my) in sorted(buckets):
        b = buckets[(lname, mx, my)]
        mox = (mx + 0.5) * macro_size_m
        moy = (my + 0.5) * macro_size_m
        md = {"origin": [mox, moy], "v": b["v"], "t": b["t"]}
        if b["has_uv"] and len(b["uv"]) == len(b["v"]):
            md["uv"] = b["uv"]
        if b["has_vc"] and len(b["vc"]) == len(b["v"]):
            md["vc"] = b["vc"]
        out.append((lname, f"M_{mx}_{my}", md))
    return out


def _build_static_mesh_from_dict(m, asset_path, collide, use_custom_uv=False, uv_scale_m=4.0):
    ox, oy = m["origin"]
    buf = unreal.GeometryScriptSimpleMeshBuffers()
    buf.vertices = [unreal.Vector(v[0] * M, -v[1] * M, v[2] * M) for v in m["v"]]
    if use_custom_uv and "uv" in m:
        buf.uv0 = [unreal.Vector2D(u[0], u[1]) for u in m["uv"]]
    else:
        buf.uv0 = [unreal.Vector2D((v[0] + ox) / uv_scale_m, -(v[1] + oy) / uv_scale_m) for v in m["v"]]
    buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in m["t"]]

    mesh = unreal.DynamicMesh()
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, buf)
    if "vc" in m and len(m["vc"]) == len(m["v"]):
        try:
            cols = [unreal.LinearColor(c[0], c[1], c[2], c[3]) for c in m["vc"]]
            col_list = unreal.GeometryScript_List.convert_array_to_color_list(cols)
            unreal.GeometryScript_VertexColors.set_mesh_per_vertex_colors(mesh, col_list)
        except Exception as exc:
            unreal.log_warning(f"[SukhnaStab] VC fallback on {asset_path}: {exc}")

    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", True)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", collide)
    if eal.does_asset_exist(asset_path):
        eal.delete_asset(asset_path)
    res = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, asset_path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        raise RuntimeError(f"StaticMesh creation failed: {asset_path}")
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if collide:
        bs = sm.get_editor_property("body_setup")
        if bs is not None:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            bs.set_editor_property("double_sided_geometry", True)
            sm_sub.enable_section_collision(sm, False, 0, 0)
            sm_sub.enable_section_collision(sm, True, 0, 0)
    else:
        sm_sub.enable_section_collision(sm, False, 0, 0)
    eal.save_loaded_asset(sm)
    return sm


def _load_first_mat(paths):
    for p in paths:
        if eal.does_asset_exist(p):
            return unreal.load_asset(p)
    return unreal.load_asset(SHARED_MAT_DIR + "/MI_Road_Kerb")


def _pick_sarovar_path_start(lanes_data, roads_list):
    road_by_id = {r["id"]: r for r in roads_list}
    best = None
    for l in lanes_data["lanes"]:
        r = road_by_id.get(l["road"])
        if not r or r["highway"] not in ("secondary", "tertiary"):
            continue
        pts = l["points"]
        if len(pts) < 4:
            continue
        mid = pts[len(pts) // 2]
        if 6340.0 <= mid[0] <= 6650.0 and 11160.0 <= mid[1] <= 11420.0:
            score = l["length_m"] + (200.0 if "Sarovar" in str(r.get("name", "")) else 0.0)
            if best is None or score > best[0]:
                best = (score, l, r.get("name") or "Sarovar Path")
    if best is None:
        l = max(lanes_data["lanes"], key=lambda x: x["length_m"])
        best = (l["length_m"], l, "Sukhna Arterial")
    _, lane, rname = best
    pts = lane["points"]
    a, b = pts[0], pts[min(2, len(pts) - 1)]
    yaw_enu = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    return lane, rname, a, yaw_enu, pts


def run_ue_stabilized_raycast_audit(world):
    """Comprehensive UE5 physics raycast verification on the newly built stabilized map."""
    manifest = json.loads((COMPILED / "terrain_manifest.json").read_text(encoding="utf-8"))
    ls = manifest["landscape"]
    w, h = ls["vertices_x"], ls["vertices_y"]
    spacing = float(ls["quad_spacing_m"])
    z_scale = float(ls["scale_cm"][2])
    x_min = float(manifest["bounds_local_m"]["x_min"])
    y_max = float(manifest["bounds_local_m"]["y_max"])
    u16 = np.fromfile(COMPILED / "heightmap_u16.r16", dtype="<u2").reshape((h, w))
    z_u16 = (u16.astype(np.float64) - 32768.0) / (12800.0 / z_scale)

    def interp_u16(x, y):
        fx = (x - x_min) / spacing
        fy = (y_max - y) / spacing
        c0 = max(0, min(w - 2, int(math.floor(fx))))
        r0 = max(0, min(h - 2, int(math.floor(fy))))
        tx, ty = fx - c0, fy - r0
        return float((1 - tx) * (1 - ty) * z_u16[r0, c0] + tx * (1 - ty) * z_u16[r0, c0 + 1]
                     + (1 - tx) * ty * z_u16[r0 + 1, c0] + tx * ty * z_u16[r0 + 1, c0 + 1])

    # 1. 256 Landscape component checks
    ls_diffs = []
    ls_misses = 0
    for iy in range(16):
        for ix in range(16):
            x = x_min + (ix + 0.5) * 252.0
            y = y_max - (iy + 0.5) * 252.0
            r = tlib.trace_vertical_down(world, x * M, -y * M, 30000.0, -5000.0)
            if not r:
                ls_misses += 1
                continue
            if "Landscape" in str(r[2]):
                ls_diffs.append((float(r[0]) / M - interp_u16(x, y)) * 100.0)

    # 2. 300 Road centre + 600 road edge + 600 shoulder raycasts
    lanes = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))["lanes"]
    stride = max(1, len(lanes) // 300)
    centre_errs = []
    centre_ls_pokes = 0
    centre_bld_overhangs = 0
    edge_steps = []
    edge_gt_10cm = 0
    shoulder_steps = []

    for ln in lanes[::stride]:
        pts = ln["points"]
        if len(pts) < 2:
            continue
        hw = float(ln.get("width_m", 3.5)) * 0.5
        mid = len(pts) // 2
        p0, p1 = pts[mid], pts[min(len(pts) - 1, mid + 1)]
        dx, dy = p1[0] - p0[0], p1[1] - p0[1]
        L = math.hypot(dx, dy)
        if L < 0.5:
            continue
        nx, ny = -dy / L, dx / L
        cx, cy, cz = p0[0], p0[1], p0[2]
        rc = tlib.trace_vertical_down(world, cx * M, -cy * M, (cz + 25.0) * M, (cz - 15.0) * M)
        if not rc:
            continue
        zc_hit = float(rc[0]) / M
        err_cm = (zc_hit - cz) * 100.0
        centre_errs.append(err_cm)
        if "Landscape" in str(rc[2]):
            centre_ls_pokes += 1
        if "Bld_" in str(rc[1]) or err_cm > 80.0:
            centre_bld_overhangs += 1

        for sign in (1.0, -1.0):
            ex, ey = cx + sign * nx * (hw + 0.15), cy + sign * ny * (hw + 0.15)
            re = tlib.trace_vertical_down(world, ex * M, -ey * M, (cz + 15.0) * M, (cz - 15.0) * M)
            sx, sy = cx + sign * nx * (hw + 2.5), cy + sign * ny * (hw + 2.5)
            rs = tlib.trace_vertical_down(world, sx * M, -sy * M, (cz + 15.0) * M, (cz - 15.0) * M)
            if re:
                dz_e = (float(re[0]) / M - zc_hit) * 100.0
                edge_steps.append(dz_e)
                if abs(dz_e) > 10.0:
                    edge_gt_10cm += 1
            if rs:
                shoulder_steps.append((float(rs[0]) / M - zc_hit) * 100.0)

    def _s(a):
        if not a:
            return {"count": 0}
        arr = np.array(a, dtype=np.float64)
        return {
            "count": int(arr.size),
            "min": round(float(np.min(arr)), 2),
            "p05": round(float(np.percentile(arr, 5)), 2),
            "p50": round(float(np.percentile(arr, 50)), 2),
            "p95": round(float(np.percentile(arr, 95)), 2),
            "max": round(float(np.max(arr)), 2),
            "abs_p95": round(float(np.percentile(np.abs(arr), 95)), 2),
            "abs_max": round(float(np.max(np.abs(arr))), 2),
        }

    return {
        "landscape_collision_vs_u16_cm": _s(ls_diffs),
        "landscape_probe_misses": ls_misses,
        "road_centre_err_cm": _s(centre_errs),
        "road_centre_landscape_pokes": centre_ls_pokes,
        "road_centre_building_overhangs": centre_bld_overhangs,
        "road_edge_step_cm": _s(edge_steps),
        "road_edge_steps_gt_10cm": edge_gt_10cm,
        "road_shoulder_2_5m_cm": _s(shoulder_steps),
    }


def build_all():
    if not (COMPILED / "terrain_manifest.json").exists():
        raise FileNotFoundError(f"Missing compiled stabilized Sukhna data in {COMPILED}")

    mpc = unreal.load_asset(MPC_PATH)
    if mpc is None:
        raise RuntimeError(f"Missing {MPC_PATH}")

    log("[SukhnaStab] 1. Building 4-layer single-permutation Landscape material + clean PBR materials...")
    mi_ls, layer_infos, ls_mat_stats = build_stab_landscape_material_and_layers(mpc)
    stab_mats = build_clean_stab_materials()

    log("[SukhnaStab] 2. Creating isolated map " + STAB_MAP)
    if eal.does_asset_exist(STAB_MAP):
        eal.delete_asset(STAB_MAP)
    if not level_sub.new_level_from_template(STAB_MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("Failed to create " + STAB_MAP)

    for a in list(actors_sub.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            actors_sub.destroy_actor(a)

    # Sky / Sun / Atmosphere / Cloud / Fog / PostProcess / WeatherDirector
    cloud_mi = unreal.load_asset(ENV_MAT_DIR + "/MI_TricityVolumetricCloud") if eal.does_asset_exist(ENV_MAT_DIR + "/MI_TricityVolumetricCloud") else None
    for a in actors_sub.get_all_level_actors():
        if isinstance(a, unreal.DirectionalLight):
            a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-38.0, yaw=132.0), False)
            c = a.light_component
            c.set_editor_property("intensity", 10.5)
            c.set_editor_property("use_temperature", True)
            c.set_editor_property("temperature", 5650.0)
            c.set_editor_property("atmosphere_sun_light", True)
            c.set_editor_property("dynamic_shadow_distance_movable_light", 35000.0)
            c.set_editor_property("dynamic_shadow_cascades", 4)
        elif isinstance(a, unreal.SkyLight):
            c = a.light_component
            c.set_editor_property("intensity", 1.15)
            c.set_editor_property("real_time_capture", False)
            c.set_editor_property("lower_hemisphere_is_black", True)
            c.set_editor_property("lower_hemisphere_color", unreal.LinearColor(0.08, 0.10, 0.09, 1.0))
        elif isinstance(a, unreal.SkyAtmosphere):
            c = a.get_component_by_class(unreal.SkyAtmosphereComponent)
            if c:
                c.set_editor_property("rayleigh_scattering_scale", 0.0331)
                c.set_editor_property("mie_scattering_scale", 0.0042)
                c.set_editor_property("ground_albedo", unreal.Color(102, 114, 96, 255))
        elif isinstance(a, unreal.VolumetricCloud) and cloud_mi:
            c = a.get_component_by_class(unreal.VolumetricCloudComponent)
            if c:
                c.set_editor_property("layer_bottom_altitude", 5.0)
                c.set_editor_property("layer_height", 8.5)
                c.set_editor_property("material", cloud_mi)
        elif isinstance(a, unreal.ExponentialHeightFog):
            c = a.component
            c.set_editor_property("fog_density", 0.00075)
            c.set_editor_property("fog_height_falloff", 0.18)
            c.set_editor_property("start_distance", 14000.0)
            c.set_editor_property("fog_max_opacity", 0.42)
            c.set_editor_property("enable_volumetric_fog", False)

    ppv = actors_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(736949.0, -1123003.0, 6000.0))
    ppv.set_actor_label("SUKHNA_Stab_PostProcess")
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
    pps.set_editor_property("auto_exposure_bias", 0.15)
    ppv.set_editor_property("settings", pps)

    anchor = actors_sub.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(736949.0, -1123003.0, 5600.0))
    anchor.set_actor_label("TricityEnvironmentDirector_Anchor")
    anchor.set_editor_property("tags", [unreal.Name("TricityEnvironmentDirector")])

    # 3. Import Stabilized 4-Layer ALandscape with bEnableEditLayers=False!
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    manifest_path = str(COMPILED / "terrain_manifest.json")
    ls = tlib.import_landscape_from_manifest(
        world, manifest_path, mi_ls, layer_infos, "SUKHNA_Stab_Landscape", False
    )
    if ls is None:
        raise RuntimeError("ImportLandscapeFromManifest failed!")
    ls.set_folder_path("Terrain")
    log(f"[SukhnaStab] Imported Landscape with {len(ls.get_components_by_class(unreal.LandscapeComponent))} components (EditLayers=False)")

    counts = defaultdict(int)

    # 4. Water meshes (strictly NoCollision, reusing verified MI_SukhnaLake_SLW & MI_SukhnaLake_Siltation)
    mi_slw = _load_first_mat([ENV_MAT_DIR + "/MI_SukhnaLake_SLW", ENV_MAT_DIR + "/MI_SukhnaLake_Mobile"])
    mi_silt = _load_first_mat([ENV_MAT_DIR + "/MI_SukhnaLake_Siltation", ENV_MAT_DIR + "/MI_SukhnaLake_SLW"])
    wb_reg = json.loads((COMPILED / "waterbody_registry.json").read_text(encoding="utf-8"))
    for wb in wb_reg["waterbodies"]:
        wb_id = wb["id"]
        wdir = COMPILED / wb["rendering"]["mesh_dir"]
        if not wdir.exists():
            continue
        is_silt = (wb_id == "wb_sukhna_siltation")
        wmat = mi_silt if is_silt else mi_slw
        raw_items = []
        all_xs, all_ys = [], []
        for wf in sorted(wdir.glob("T_*.json")):
            m = json.loads(wf.read_text(encoding="utf-8"))
            if not m.get("t"):
                continue
            ox, oy = m["origin"]
            for v in m["v"]:
                all_xs.append(v[0] + ox)
                all_ys.append(v[1] + oy)
            raw_items.append((wb_id, m))
        for lname, mid, md in _merge_mesh_dicts_by_macro_tile(raw_items, MACRO_TILE_M):
            sm = _build_static_mesh_from_dict(md, f"{STAB_WATER_DIR}/SM_StabWater_{lname}_{mid}", collide=False, use_custom_uv=True)
            ox, oy = md["origin"]
            a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
            a.set_actor_label(f"SUKHNA_Stab_Water_{lname}_{mid}")
            a.set_folder_path("Hydrology/" + lname)
            a.static_mesh_component.set_material(0, wmat)
            a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            a.static_mesh_component.set_cast_shadow(False)
            counts["water_meshes"] += 1
        if wb["gameplay"]["spawn_water_volume"] and all_xs:
            tb = actors_sub.spawn_actor_from_class(
                unreal.TriggerBox,
                unreal.Vector(0.5 * (min(all_xs) + max(all_xs)) * M, -0.5 * (min(all_ys) + max(all_ys)) * M, (52.91 - 2.4) * M),
                unreal.Rotator(),
            )
            tb.set_actor_label("SUKHNA_Stab_WaterVolume_Lake")
            tb.set_folder_path("Hydrology/Volumes")
            tb.set_editor_property("tags", [unreal.Name("TricityWaterVolume"), unreal.Name(wb_id)])
            box_c = tb.get_component_by_class(unreal.BoxComponent)
            if box_c:
                box_c.set_box_extent(unreal.Vector(0.5 * (max(all_xs) - min(all_xs)) * M, 0.5 * (max(all_ys) - min(all_ys)) * M, 300.0))
                box_c.set_collision_profile_name("OverlapAllDynamic")

    # 5. Shoreline detailing structures
    struct_mats = {
        "promenade_deck": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", ENV_MAT_DIR + "/MI_Env_Footpath"]),
        "bund_wall": stab_mats["bld_plinth"],
        "embankment_stairs": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", ENV_MAT_DIR + "/MI_Env_Kerb"]),
        "pier_deck": _load_first_mat([WM_MAT + "/MM_WoodenBeam", ENV_MAT_DIR + "/MI_Env_Pavement"]),
        "pier_support": stab_mats["bld_plinth"],
        "regulator_dam": stab_mats["hism_concrete"],
        "garden_terrace": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", ENV_MAT_DIR + "/MI_Env_Footpath"]),
    }
    raw_structs = []
    for sf in sorted((COMPILED / "sukhna_structures").glob("T_*.json")):
        sdata = json.loads(sf.read_text(encoding="utf-8"))
        for lname, m in sorted(sdata.items()):
            if m.get("t"):
                raw_structs.append((lname, m))
    for lname, mid, md in _merge_mesh_dicts_by_macro_tile(raw_structs, MACRO_TILE_M):
        sm = _build_static_mesh_from_dict(md, f"{STAB_STRUCT_DIR}/SM_StabStruct_{lname}_{mid}", collide=True, uv_scale_m=3.5)
        ox, oy = md["origin"]
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"SUKHNA_Stab_Struct_{lname}_{mid}")
        a.set_folder_path("SukhnaDetailing/" + lname)
        if struct_mats.get(lname):
            a.static_mesh_component.set_material(0, struct_mats[lname])
        counts["structure_meshes"] += 1

    # 6. Stabilized Macro-Tiled 3D Roads (beveled kerbs + non-colliding visual_skirt/marking/footpath!)
    road_mats = {
        "asphalt": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Asphalt", SHARED_MAT_DIR + "/MI_Road_Asphalt"]),
        "bridge_deck": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Asphalt", SHARED_MAT_DIR + "/MI_Road_Asphalt"]),
        "marking": _load_first_mat([ENV_MAT_DIR + "/MI_Env_RoadMarking", SHARED_MAT_DIR + "/MI_Road_Marking"]),
        "kerb": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", SHARED_MAT_DIR + "/MI_Road_Kerb"]),
        "pavement": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", SHARED_MAT_DIR + "/MI_Road_Pavement"]),
        "footpath": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Footpath", SHARED_MAT_DIR + "/MI_Road_Footpath"]),
        "visual_skirt": stab_mats["visual_skirt"],
    }
    # CRITICAL COLLISION POLICY: NO collision on visual_skirt, marking, or footpath (zero overlapping barriers!)
    colliding_road_layers = {"asphalt", "bridge_deck", "kerb", "pavement"}
    raw_roads = []
    for rf in sorted((COMPILED / "roads_v2_3d").glob("T_*.json")):
        rdata = json.loads(rf.read_text(encoding="utf-8"))
        for lname, m in sorted(rdata.items()):
            if m.get("t"):
                raw_roads.append((lname, m))
    for lname, mid, md in _merge_mesh_dicts_by_macro_tile(raw_roads, MACRO_TILE_M):
        collide = lname in colliding_road_layers
        sm = _build_static_mesh_from_dict(md, f"{STAB_ROADS_DIR}/SM_StabRoad_{lname}_{mid}", collide=collide, uv_scale_m=4.0)
        ox, oy = md["origin"]
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"SUKHNA_Stab_Road_{lname}_{mid}")
        a.set_folder_path("Roads3D/" + lname)
        if road_mats.get(lname):
            a.static_mesh_component.set_material(0, road_mats[lname])
        if not collide:
            a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            a.static_mesh_component.set_cast_shadow(False)
        counts["road_meshes"] += 1

    # 7. Exact Concave Polygon Buildings Merged by 512 m Macro-Tile (0 OBB road overhangs, ~40 actors vs 524!)
    bld_mats = {
        "building_wall": _load_first_mat([ENV_MAT_DIR + "/MI_Env_BuildingPlaster"]) or stab_mats["bld_wall"],
        "building_roof": stab_mats["bld_roof"],
        "building_plinth": stab_mats["bld_plinth"],
    }
    raw_blds = []
    for bf in sorted((COMPILED / "buildings_3d_meshes").glob("T_*.json")):
        bdata = json.loads(bf.read_text(encoding="utf-8"))
        for lname, m in sorted(bdata.items()):
            if m.get("t"):
                raw_blds.append((lname, m))
    for lname, mid, md in _merge_mesh_dicts_by_macro_tile(raw_blds, MACRO_TILE_M):
        sm = _build_static_mesh_from_dict(md, f"{STAB_BLD_DIR}/SM_StabBld_{lname}_{mid}", collide=True, uv_scale_m=4.0)
        ox, oy = md["origin"]
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"SUKHNA_Stab_Bld_{lname}_{mid}")
        a.set_folder_path("Buildings/" + lname)
        if bld_mats.get(lname):
            a.static_mesh_component.set_material(0, bld_mats[lname])
        counts["building_macro_meshes"] += 1

    # 8. Props HISM (with clean HISM-safe material override where 3rd-party mats missed bUsedWithInstancedStaticMeshes!)
    loaded_props = {}
    for pid, spec in SUKHNA_PROP_SPECS.items():
        sm = unreal.load_asset(spec["mesh"])
        if sm is not None:
            loaded_props[pid] = sm
    macro_props = defaultdict(lambda: defaultdict(list))
    for pf in sorted((COMPILED / "sukhna_props").glob("T_*.json")):
        pdata = json.loads(pf.read_text(encoding="utf-8"))
        for pid, insts in pdata["props"].items():
            if pid in loaded_props:
                for it in insts:
                    macro_props[(int(math.floor(it["x"] / MACRO_TILE_M)), int(math.floor(it["y"] / MACRO_TILE_M)))][pid].append(it)
    for (mx, my) in sorted(macro_props):
        actor, root_h = spawn_hism_container_actor(world, f"SUKHNA_Stab_PropsHISM_M_{mx}_{my}", "SukhnaDetailing/PropsHISM")
        counts["prop_actors"] += 1
        for pid, insts in sorted(macro_props[(mx, my)].items()):
            spec = SUKHNA_PROP_SPECS[pid]
            tfs = []
            for it in insts:
                sc = it["scale"] * spec["scale_mul"]
                tfs.append(unreal.Transform(
                    location=unreal.Vector(it["x"] * M, -it["y"] * M, it["z"] * M + spec["z_off_cm"] * sc),
                    rotation=unreal.Rotator(roll=it["roll"], pitch=it["pitch"], yaw=-it["yaw"] + spec["yaw_off_deg"]),
                    scale=unreal.Vector(sc, sc, sc),
                ))
            n_add = add_hism_instances(
                actor, root_h, f"HISM_{pid}", loaded_props[pid], tfs,
                enable_collision=spec["collide"], cast_shadow=spec["shadow"],
                start_cull_cm=0, end_cull_cm=int(spec["cull_m"] * M),
            )
            ov_key = spec.get("override_mat_key")
            if ov_key and ov_key in stab_mats:
                for hc in actor.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
                    if hc.get_name().endswith(f"HISM_{pid}") or f"HISM_{pid}" in hc.get_name():
                        for slot_i in range(hc.get_num_materials()):
                            hc.set_material(slot_i, stab_mats[ov_key])
            counts["prop_instances"] += n_add

    # 9. Grounded Vegetation HISM
    veg_reg = json.loads((COMPILED / "vegetation_registry.json").read_text(encoding="utf-8"))
    sp_by_id = {s["id"]: s for s in veg_reg["species_catalog"]}
    loaded_veg = {}
    for sid, sp in sp_by_id.items():
        if sp["platform_rules"]["windows_enabled"]:
            sm = unreal.load_asset(sp["mesh_path"])
            if sm is not None:
                loaded_veg[sid] = sm
    macro_veg = defaultdict(lambda: defaultdict(list))
    for vf in sorted((COMPILED / "vegetation_tiles").glob("T_*.json")):
        vdata = json.loads(vf.read_text(encoding="utf-8"))
        for sid, insts in vdata["species"].items():
            if sid in loaded_veg:
                for it in insts:
                    macro_veg[(int(math.floor(it["x"] / MACRO_TILE_M)), int(math.floor(it["y"] / MACRO_TILE_M)))][sid].append(it)
    for (mx, my) in sorted(macro_veg):
        actor, root_h = spawn_hism_container_actor(world, f"SUKHNA_Stab_VegHISM_M_{mx}_{my}", "Vegetation/HISM")
        counts["veg_actors"] += 1
        for sid, insts in sorted(macro_veg[(mx, my)].items()):
            sp = sp_by_id[sid]
            pr = sp["platform_rules"]
            is_tree = str(sp.get("stratum", "")).startswith("tree") or sid.startswith("tree_")
            cull_m = max(int(pr["cull_distance_win_m"]), 2200 if is_tree else 240)
            tfs = [
                unreal.Transform(
                    location=unreal.Vector(it["x"] * M, -it["y"] * M, it["z"] * M),
                    rotation=unreal.Rotator(roll=it["roll"], pitch=it["pitch"], yaw=-it["yaw"]),
                    scale=unreal.Vector(it["scale"], it["scale"], it["scale"]),
                )
                for it in insts
            ]
            n_add = add_hism_instances(
                actor, root_h, f"HISM_{sid}", loaded_veg[sid], tfs,
                enable_collision=(sp["collision_policy"] != "NO_COLLISION"),
                cast_shadow=bool(pr["cast_shadow_win"]),
                start_cull_cm=0, end_cull_cm=int(cull_m * M),
            )
            counts["veg_instances"] += n_add

    # 10. PlayerStart on Sarovar Path + BP_TricityLabGameMode
    lanes_data = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))
    roads_list = json.loads((COMPILED / "roads.json").read_text(encoding="utf-8"))["roads"]
    lane, rname, start_xyz, yaw_enu, drive_pts = _pick_sarovar_path_start(lanes_data, roads_list)
    ps = actors_sub.spawn_actor_from_class(
        unreal.PlayerStart,
        unreal.Vector(start_xyz[0] * M, -start_xyz[1] * M, (start_xyz[2] + 0.90) * M),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=-yaw_enu),
    )
    ps.set_actor_label("SUKHNA_Stab_PlayerStart")
    gm = unreal.load_asset(GM_BP)
    if gm is None:
        raise RuntimeError(f"Missing {GM_BP}")
    world.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())

    # Save map and all packages
    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log(f"[SukhnaStab] Saved {STAB_MAP} with counts: {json.dumps(dict(counts))}")
    return world, dict(counts), ls_mat_stats, lane, rname, start_xyz, yaw_enu, drive_pts


state = {"phase": 0, "busy": False, "t": 0.0, "frames": 0, "handle": None, "meta": None}


def tick(dt):
    if state["phase"] >= 99 or state["busy"]:
        return
    state["t"] += min(float(dt), 0.25)
    state["frames"] += 1
    if state["phase"] == 0:
        if state["frames"] < 5:
            return
        state["busy"] = True
        try:
            state["meta"] = build_all()
            state["phase"] = 1
            state["t"] = 0.0
            state["frames"] = 0
            log("[SukhnaStab] Build complete -> waiting 12s for SM6 shader cache & verification captures...")
        except Exception as exc:
            import traceback
            unreal.log_error(f"[SukhnaStab] BUILD FAILED: {exc}\n{traceback.format_exc()}")
            state["phase"] = 99
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_editor()
        finally:
            state["busy"] = False
        return

    if state["phase"] == 1:
        if state["t"] < 12.0 or state["frames"] < 30:
            return
        state["busy"] = True
        try:
            world, counts, ls_mat_stats, lane, rname, start_xyz, yaw_enu, drive_pts = state["meta"]
            # Run systematic UE5 physics raycast audit
            audit = run_ue_stabilized_raycast_audit(world)
            # Capture after-stabilization editor views + collision vis views!
            OUT_SHOT_DIR.mkdir(parents=True, exist_ok=True)
            OUT_DATA_DIR.mkdir(parents=True, exist_ok=True)
            rt = unreal.RenderingLibrary.create_render_target2d(world, 1600, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8)

            def _ue(p):
                return unreal.Vector(p[0] * M, -p[1] * M, p[2] * M)

            for prefix, sflags in (("AfterStab_Lit", None), ("AfterStab_Collision", {"Collision": True, "CollisionPawn": True})):
                for vname, (cam, tgt, fov) in VERIFY_VIEWS.items():
                    loc, look = _ue(cam), _ue(tgt)
                    rot = unreal.MathLibrary.find_look_at_rotation(loc, look)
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

            report = {
                "map": STAB_MAP,
                "landscape_material_stats": ls_mat_stats,
                "counts": counts,
                "total_level_actors": len(actors_sub.get_all_level_actors()),
                "start_road": rname,
                "start_lane": lane["id"],
                "start_local_m": start_xyz,
                "start_yaw_enu_deg": round(yaw_enu, 2),
                "drive_path_points": drive_pts,
                "raycast_audit": audit,
            }
            (COMPILED / "ue_sukhna_stab_build_report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
            (OUT_DATA_DIR / "task2_3_ue_stabilized_audit.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
            log(f"[SukhnaStab] AUDIT COMPLETE: {json.dumps(audit)}")
        except Exception as exc:
            import traceback
            unreal.log_error(f"[SukhnaStab] AUDIT FAILED: {exc}\n{traceback.format_exc()}")
        finally:
            state["phase"] = 99
            state["busy"] = False
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_editor()


state["handle"] = unreal.register_slate_post_tick_callback(tick)
log("[SukhnaStab] Armed isolated stabilized Sukhna Lake builder...")
