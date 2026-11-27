"""Build Isolated Tricity Road Lab (Milestone M2) in Unreal Engine 5.3.2.

Builds strictly inside /Game/Tricity_UT/RoadLab/ for 252 m, 128 m, and 256 m
Road Solver V3 chunk variants without touching Tricity_Master, SportsCar_Pawn,
M1 Compiled_v3_pilot outputs, legacy road generators, or Claude's OWS files.

Run headless with GPU RHI (NO -nullrhi so DX12 SM6 shaders compile & verify PS > 0):
  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" ^
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/setup_road_lab_ue.py" ^
      -unattended -nosplash -noxgeshadercompile -nop4

Optional environment variables:
  ROADLAB_CHUNKS=252,128,256   (comma-separated chunk sizes to build; default all 3)
  ROADLAB_SKIP_SHARED=1        (reuse existing RoadLab Landscape material/water assets)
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

TERRAIN_DIR = HERE / "WorldData" / "Compiled_v3_roadlab_terrain"
CHUNK_DATA_DIRS = {
    252: HERE / "WorldData" / "Compiled_v3_pilot" / "mohali_82a_amity",
    128: HERE / "WorldData" / "Compiled_v3_roadlab_128m" / "mohali_82a_amity",
    256: HERE / "WorldData" / "Compiled_v3_roadlab_256m" / "mohali_82a_amity",
}
REPORT_DIR = HERE / "design" / "RoadArchitecture" / "M2_Delivery" / "data"

RL_ROOT = "/Game/Tricity_UT/RoadLab"
RL_MAT_DIR = RL_ROOT + "/Materials"
RL_LAYER_DIR = RL_MAT_DIR + "/Layers"
RL_WATER_DIR = RL_ROOT + "/Water"
RL_MAP_DIR = RL_ROOT + "/Maps"

# Read-only verified existing UE 5.3.2 assets (NEVER saved or modified!)
ENV_MAT_DIR = "/Game/Tricity_UT/Environment/Materials"
SHARED_MAT_DIR = "/Game/Tricity_UT/Shared/Materials"
PHYS_DIR = "/Game/Tricity_UT/Shared/Physics"
GM_BP = "/Game/Tricity_UT/Simulation/BP_TricityLabGameMode"
MPC_ENV = ENV_MAT_DIR + "/MPC_TricityEnvironment"
WATER_MAT_PATH = ENV_MAT_DIR + "/M_TricityWater_SLW"
WATER_MAT_FALLBACK = ENV_MAT_DIR + "/MI_SukhnaSpillway_Water"

LAMP_MESH_PATH = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_TwinArmLamp"
TREE_MESH_PATHS = [
    "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01",
    "/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree02/SM_green-tree02",
]

# 4 single-permutation Landscape layers matching Compiled_v3_roadlab_terrain/terrain_manifest.json
LANDSCAPE_4L = [
    {
        "name": "Grass",
        "pm": PHYS_DIR + "/PM_Grass",
        "albedo": "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Albedo",
        "normal": "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Normal",
        "rough": "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Roughness",
        "ordp_g": False,
        "tile_m": 3.0,
    },
    {
        "name": "Soil",
        "pm": PHYS_DIR + "/PM_Soil_Dry",
        "albedo": "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220/pjut22_2K_Albedo",
        "normal": "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220/pjut22_2K_Normal",
        "rough": "/Game/Megascans_2K/Surface/08_Soil_Dirt_pjut220/pjut22_2K_Roughness",
        "ordp_g": False,
        "tile_m": 3.5,
    },
    {
        "name": "UrbanGround",
        "pm": PHYS_DIR + "/PM_Concrete",
        "albedo": "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_D",
        "normal": "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_N",
        "rough": "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_ConcretePavement_wfxjchj_2K_ORDp",
        "ordp_g": True,
        "tile_m": 2.5,
    },
    {
        "name": "RockShore",
        "pm": PHYS_DIR + "/PM_Rock",
        "albedo": "/Game/Megascans/Surfaces/Rock_Cliff_vmgkdbdg/T_Rock_Cliff_vmgkdbdg_2K_D",
        "normal": "/Game/Megascans/Surfaces/Rock_Cliff_vmgkdbdg/T_Rock_Cliff_vmgkdbdg_2K_N",
        "rough": "/Game/Megascans/Surfaces/Rock_Cliff_vmgkdbdg/T_RockCliff_vmgkdbdg_2K_ORDp",
        "ordp_g": True,
        "tile_m": 4.0,
    },
]

# Visual layer ordering & multi-LOD layer retention
VISUAL_LAYER_ORDER = [
    "asphalt",
    "bridge_deck",
    "marking",
    "kerb",
    "pavement",
    "footpath",
    "visual_skirt",
    "bridge_parapet",
    "bridge_pier",
    "retaining_wall",
]
LOD1_LAYERS = {
    "asphalt", "bridge_deck", "kerb", "pavement", "footpath",
    "bridge_parapet", "bridge_pier", "retaining_wall",
}
LOD2_LAYERS = {
    "asphalt", "bridge_deck", "bridge_parapet", "bridge_pier", "retaining_wall",
}
LOD_SCREEN_SIZES = [1.0, 0.42, 0.18]

M = 100.0  # UE cm per metre

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
ses = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
tlib = unreal.TricityTerrainEditorLibrary
GS_E = unreal.GeometryScript_MeshEdits
GS_M = unreal.GeometryScript_Materials
GS_NEW = unreal.GeometryScript_NewAssetUtils


def log(msg):
    unreal.log("[RoadLab] " + msg)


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


def _sampler_type_for(tex):
    cs = tex.get_editor_property("compression_settings")
    srgb = bool(tex.get_editor_property("srgb"))
    if cs == unreal.TextureCompressionSettings.TC_NORMALMAP:
        return unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
    if cs == unreal.TextureCompressionSettings.TC_MASKS:
        return unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    if cs == unreal.TextureCompressionSettings.TC_GRAYSCALE:
        return (unreal.MaterialSamplerType.SAMPLERTYPE_GRAYSCALE
                if srgb else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    if cs == unreal.TextureCompressionSettings.TC_ALPHA:
        return unreal.MaterialSamplerType.SAMPLERTYPE_ALPHA
    return (unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
            if srgb else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)


# ============================================================================
# 1. Isolated 4-Layer Single-Permutation RoadLab Landscape Material & LayerInfos
# ============================================================================
def ensure_landscape_material_and_layers(skip_existing=False):
    ensure_dirs([RL_ROOT, RL_MAT_DIR, RL_LAYER_DIR, RL_WATER_DIR, RL_MAP_DIR])

    layer_infos = []
    for cfg in LANDSCAPE_4L:
        pm = unreal.load_asset(cfg["pm"]) if eal.does_asset_exist(cfg["pm"]) else None
        li = tlib.create_or_load_layer_info(RL_LAYER_DIR, cfg["name"], False, pm)
        if li is None:
            raise RuntimeError(f"Failed creating RoadLab LayerInfo {cfg['name']}")
        layer_infos.append(li)

    master_path = RL_MAT_DIR + "/M_RoadLabLandscape_4L"
    mi_path = RL_MAT_DIR + "/MI_RoadLabLandscape_4L"
    if skip_existing and eal.does_asset_exist(mi_path):
        mi = unreal.load_asset(mi_path)
        if mi is not None:
            return mi, layer_infos, {"reused": True}

    if eal.does_asset_exist(mi_path):
        eal.delete_asset(mi_path)
    if eal.does_asset_exist(master_path):
        eal.delete_asset(master_path)

    mpc = unreal.load_asset(MPC_ENV)
    mat = tools.create_asset("M_RoadLabLandscape_4L", RL_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())

    def node(cls, x, y, **props):
        e = mel.create_material_expression(mat, cls, int(x), int(y))
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def conn(src, dst, dst_pin="", src_pin=""):
        mel.connect_material_expressions(src, src_pin, dst, dst_pin)
        return dst

    layer_names = [unreal.Name(c["name"]) for c in LANDSCAPE_4L]
    blend_col = node(unreal.MaterialExpressionLandscapeLayerBlend, -200, -300)
    blend_nrm = node(unreal.MaterialExpressionLandscapeLayerBlend, -200, 120)
    blend_rgh = node(unreal.MaterialExpressionLandscapeLayerBlend, -200, 520)
    tlib.configure_landscape_layer_blend(blend_col, layer_names, False)
    tlib.configure_landscape_layer_blend(blend_nrm, layer_names, False)
    tlib.configure_landscape_layer_blend(blend_rgh, layer_names, False)

    for idx, cfg in enumerate(LANDSCAPE_4L):
        y0 = idx * 320 - 500
        t_col = unreal.load_asset(cfg["albedo"])
        t_nrm = unreal.load_asset(cfg["normal"])
        t_rgh = unreal.load_asset(cfg["rough"])
        if not (t_col and t_nrm and t_rgh):
            raise RuntimeError(f"Missing verified Megascans texture for RoadLab layer {cfg['name']}")
        uv = node(unreal.MaterialExpressionLandscapeLayerCoords, -1200, y0, mapping_scale=float(cfg["tile_m"]))
        sc = node(unreal.MaterialExpressionTextureSample, -900, y0, texture=t_col, sampler_type=_sampler_type_for(t_col))
        conn(uv, sc, "UVs")
        sn = node(unreal.MaterialExpressionTextureSample, -900, y0 + 110, texture=t_nrm, sampler_type=_sampler_type_for(t_nrm))
        conn(uv, sn, "UVs")
        sr = node(unreal.MaterialExpressionTextureSample, -900, y0 + 210, texture=t_rgh, sampler_type=_sampler_type_for(t_rgh))
        conn(uv, sr, "UVs")
        rm = node(unreal.MaterialExpressionComponentMask, -640, y0 + 210,
                  r=(not cfg["ordp_g"]), g=cfg["ordp_g"], b=False, a=False)
        conn(sr, rm)
        pin = f"Layer {cfg['name']}"
        conn(sc, blend_col, pin)
        conn(sn, blend_nrm, pin)
        conn(rm, blend_rgh, pin)

    # Live MPC_TricityEnvironment weather wetness darkening + glossy roughness
    if mpc is not None:
        mpc_wet = node(unreal.MaterialExpressionCollectionParameter, 50, -500,
                       collection=mpc, parameter_name=unreal.Name("RoadWetness"))
        dark_k = node(unreal.MaterialExpressionConstant, 50, -380, r=0.45)
        col_dark = node(unreal.MaterialExpressionMultiply, 240, -340)
        conn(blend_col, col_dark, "A")
        conn(dark_k, col_dark, "B")
        col_out = node(unreal.MaterialExpressionLinearInterpolate, 440, -300)
        conn(blend_col, col_out, "A")
        conn(col_dark, col_out, "B")
        conn(mpc_wet, col_out, "Alpha")

        wet_r = node(unreal.MaterialExpressionConstant, 50, 620, r=0.18)
        rgh_out = node(unreal.MaterialExpressionLinearInterpolate, 440, 520)
        conn(blend_rgh, rgh_out, "A")
        conn(wet_r, rgh_out, "B")
        conn(mpc_wet, rgh_out, "Alpha")
    else:
        col_out = blend_col
        rgh_out = blend_rgh

    mel.connect_material_property(col_out, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(blend_nrm, "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(rgh_out, "", unreal.MaterialProperty.MP_ROUGHNESS)

    tlib.set_material_sampler_source_shared_wrap(mat)
    tlib.bind_material_mpc_parameter_guids(mat)
    mel.recompile_material(mat)
    stats = mel.get_statistics(mat)
    ps = int(stats.get_editor_property("num_pixel_shader_instructions"))
    vs = int(stats.get_editor_property("num_vertex_shader_instructions"))
    ts = int(stats.get_editor_property("num_pixel_texture_samples"))
    log(f"M_RoadLabLandscape_4L compiled: VS={vs} PS={ps} TexSamples={ts}")
    if ps <= 0:
        raise RuntimeError("M_RoadLabLandscape_4L failed shader compilation (PS=0)")
    eal.save_loaded_asset(mat)

    mi = tools.create_asset("MI_RoadLabLandscape_4L", RL_MAT_DIR,
                            unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", mat)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi, layer_infos, {"vs": vs, "ps": ps, "tex_samples": ts}


# ============================================================================
# 2. RoadLab Water StaticMeshes (Shared Across All 3 Maps, NO_COLLISION)
# ============================================================================
def _build_single_mesh(v_enu, t_list, origin_enu, asset_path, collide=False, uv_override=None, vc_override=None):
    ox, oy = origin_enu
    buf = unreal.GeometryScriptSimpleMeshBuffers()
    buf.vertices = [unreal.Vector(v[0] * M, -v[1] * M, v[2] * M) for v in v_enu]
    if uv_override is not None and len(uv_override) == len(v_enu):
        buf.uv0 = [unreal.Vector2D(u[0], u[1]) for u in uv_override]
    else:
        buf.uv0 = [unreal.Vector2D((v[0] + ox) / 4.0, -(v[1] + oy) / 4.0) for v in v_enu]
    buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in t_list]
    if vc_override is not None and len(vc_override) == len(v_enu):
        buf.vertex_colors = [unreal.LinearColor(c[0], c[1], c[2], c[3]) for c in vc_override]

    dm = unreal.DynamicMesh()
    GS_E.append_buffers_to_mesh(dm, buf)
    if vc_override is not None and len(vc_override) == len(v_enu):
        try:
            cols = [unreal.LinearColor(c[0], c[1], c[2], c[3]) for c in vc_override]
            col_list = unreal.GeometryScript_List.convert_array_to_color_list(cols)
            unreal.GeometryScript_VertexColors.set_mesh_per_vertex_colors(dm, col_list)
        except Exception:
            pass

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
        # Critical UE 5.3.2 TriMesh cook toggle
        ses.enable_section_collision(sm, False, 0, 0)
        ses.enable_section_collision(sm, True, 0, 0)
    else:
        ses.enable_section_collision(sm, False, 0, 0)
    eal.save_loaded_asset(sm)
    return sm


def ensure_water_meshes(skip_existing=False):
    wb_reg = json.loads((TERRAIN_DIR / "waterbody_registry.json").read_text(encoding="utf-8"))
    water_assets = []
    for wb in wb_reg.get("waterbodies", []):
        wdir = TERRAIN_DIR / wb["rendering"]["mesh_dir"]
        if not wdir.exists():
            continue
        for wf in sorted(wdir.glob("T_*.json")):
            m = json.loads(wf.read_text(encoding="utf-8"))
            if not m.get("t"):
                continue
            ox, oy = m["origin"]
            asset_path = f"{RL_WATER_DIR}/SM_RLWater_{wb['id']}_{wf.stem}"
            if not (skip_existing and eal.does_asset_exist(asset_path)):
                _build_single_mesh(
                    m["v"], m["t"], (ox, oy), asset_path,
                    collide=False, uv_override=m.get("uv"), vc_override=m.get("vc"),
                )
            water_assets.append({"asset": asset_path, "ox": ox, "oy": oy, "label": f"RL_Water_{wf.stem}"})
    log(f"Shared river water meshes ready: {len(water_assets)}")
    return water_assets, wb_reg


# ============================================================================
# 3. Road Solver V3 Multi-Material Multi-LOD Visual & Invisible Collision Meshes
# ============================================================================
def _load_road_materials():
    m_asph = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Asphalt", SHARED_MAT_DIR + "/MI_Road_Asphalt"])
    m_mark = _load_first_mat([ENV_MAT_DIR + "/MI_Env_RoadMarking", SHARED_MAT_DIR + "/MI_Road_Marking"])
    m_kerb = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", SHARED_MAT_DIR + "/MI_Road_Kerb"])
    m_pave = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", SHARED_MAT_DIR + "/MI_Road_Pavement"])
    m_foot = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Footpath", SHARED_MAT_DIR + "/MI_Road_Footpath"])
    m_soil = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Soil", SHARED_MAT_DIR + "/MI_Greybox_Ground"])
    return {
        "asphalt": m_asph,
        "bridge_deck": m_asph,
        "marking": m_mark,
        "kerb": m_kerb,
        "pavement": m_pave,
        "footpath": m_foot,
        "visual_skirt": m_soil,
        "bridge_parapet": m_kerb,
        "bridge_pier": m_pave,
        "retaining_wall": m_pave,
    }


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
        buf.vertices = [
            unreal.Vector((v[0] + dx_o) * M, -(v[1] + dy_o) * M, v[2] * M)
            for v in v_list
        ]
        buf.uv0 = [
            unreal.Vector2D((v[0] + lox) / 4.0, -(v[1] + loy) / 4.0)
            for v in v_list
        ]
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


def _create_visual_chunk_mesh(chunk_json, asset_path, tmp_dir, road_mats):
    meta = chunk_json["meta"]
    origin = meta["origin_enu_m"]
    layers = chunk_json["layers"]

    dm0, used0 = _build_multilayer_dynamic_mesh(layers, origin, allowed_layers=None)
    if not used0:
        return None, {}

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

    # Material slot assignment matching LOD0 slot indices
    sm.set_editor_property("static_materials", [
        unreal.StaticMaterial(material_interface=road_mats[ln], material_slot_name=unreal.Name(ln))
        for ln, _ in used0
    ])
    for s in range(len(used0)):
        ses.enable_section_collision(sm, False, 0, s)

    lod_tris = [sum(n for _, n in used0)]
    lod_screens = [LOD_SCREEN_SIZES[0]]

    # Build true LOD1 & LOD2 preserving material slot mapping by reusing exact LOD0 slot map
    slot_index_by_layer = {ln: idx for idx, (ln, _) in enumerate(used0)}
    for lod_idx, allowed in ((1, LOD1_LAYERS), (2, LOD2_LAYERS)):
        # Build DynamicMesh with material IDs mapped directly to LOD0 slot indices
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
            lod_screens.append(LOD_SCREEN_SIZES[lod_idx])

    if len(lod_screens) > 1:
        ses.set_lod_screen_sizes(sm, lod_screens)
    eal.save_loaded_asset(sm)
    return sm, {"lod_tris": lod_tris, "lod_screens": lod_screens, "num_lods": len(lod_tris)}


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


# ============================================================================
# 4. RoadLab Map Assembly + Automated UE 5.3.2 Raycast Audit
# ============================================================================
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


def _audit_map_collision(world, chunk_dir, provider, water_assets):
    rng = random.Random(202604)
    asphalt_pts = []
    bridge_pts = []
    for cf in sorted((chunk_dir / "roads_v3_collision").glob("*.json")):
        cd = json.loads(cf.read_text(encoding="utf-8"))
        ox, oy = cd["meta"]["origin_enu_m"]
        for lname, bucket in (("asphalt", asphalt_pts), ("bridge_deck", bridge_pts)):
            ld = cd.get("drivable_layers", {}).get(lname)
            if not ld or not ld.get("t"):
                continue
            lox, loy = ld.get("origin", [ox, oy])
            for t in ld["t"]:
                cx = (ld["v"][t[0]][0] + ld["v"][t[1]][0] + ld["v"][t[2]][0]) / 3.0 + lox
                cy = (ld["v"][t[0]][1] + ld["v"][t[1]][1] + ld["v"][t[2]][1]) / 3.0 + loy
                cz = (ld["v"][t[0]][2] + ld["v"][t[1]][2] + ld["v"][t[2]][2]) / 3.0
                if -990.0 <= cx <= 990.0 and -990.0 <= cy <= 990.0:
                    bucket.append((cx, cy, cz))

    road_hits = road_misses = ls_pokes = 0
    road_errs = []
    sample_a = rng.sample(asphalt_pts, min(300, len(asphalt_pts)))
    for x, y, ez in sample_a:
        hit, hz_cm, lbl, cls_n, _ = _trace_down(world, x * M, -y * M, (ez + 15.0) * M, (ez - 15.0) * M)
        if not hit:
            road_misses += 1
        elif "Landscape" in cls_n or "Landscape" in lbl:
            ls_pokes += 1
        elif "_Col_" in lbl:
            road_hits += 1
            road_errs.append(abs(hz_cm / M - ez))
        else:
            if abs(hz_cm / M - ez) < 0.25:
                road_hits += 1
                road_errs.append(abs(hz_cm / M - ez))
            else:
                road_misses += 1

    br_hits = br_misses = 0
    br_errs = []
    sample_b = rng.sample(bridge_pts, min(40, len(bridge_pts)))
    for x, y, ez in sample_b:
        hit, hz_cm, lbl, cls_n, _ = _trace_down(world, x * M, -y * M, (ez + 15.0) * M, (ez - 15.0) * M)
        if hit and "_Col_" in lbl and abs(hz_cm / M - ez) < 0.15:
            br_hits += 1
            br_errs.append(abs(hz_cm / M - ez))
        else:
            br_misses += 1

    # Landscape open traces (random coordinates away from roads: just verify Landscape exists below)
    ls_hits = ls_misses = 0
    for _ in range(120):
        rx = rng.uniform(-900.0, 900.0)
        ry = rng.uniform(-900.0, 900.0)
        ez = provider.quantized_height_m(rx, ry)
        hit, hz_cm, lbl, cls_n, _ = _trace_down(world, rx * M, -ry * M, (ez + 30.0) * M, (ez - 30.0) * M)
        if hit:
            ls_hits += 1
        else:
            ls_misses += 1

    return {
        "asphalt_traces": len(sample_a),
        "asphalt_hits": road_hits,
        "asphalt_misses": road_misses,
        "landscape_poke_throughs": ls_pokes,
        "asphalt_max_err_m": round(max(road_errs), 4) if road_errs else None,
        "bridge_traces": len(sample_b),
        "bridge_hits": br_hits,
        "bridge_misses": br_misses,
        "bridge_max_err_m": round(max(br_errs), 4) if br_errs else None,
        "ground_traces_hit": ls_hits,
        "ground_traces_miss": ls_misses,
    }


def _pick_player_start(chunk_dir):
    """Place PlayerStart on straight RC08 commercial avenue (osm_way_501699867:8617432028-4924289387:f0)."""
    lanes = json.loads((chunk_dir / "navigation" / "lanes_3d.json").read_text(encoding="utf-8"))["lanes"]
    target = None
    for l in lanes:
        if l["id"] == "osm_way_501699867:8617432028-4924289387:f0":
            target = l
            break
    if target is None:
        target = max(lanes, key=lambda x: x.get("length_m", 0.0))
    pts = target["points"]
    a, b = pts[1], pts[min(4, len(pts) - 1)]
    yaw_enu = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    return target["id"], a, yaw_enu


def build_variant(chunk_m, mi_landscape, layer_infos, water_assets, road_mats, provider):
    t0 = time.time()
    chunk_dir = CHUNK_DATA_DIRS[chunk_m]
    if not chunk_dir.exists():
        raise RuntimeError(f"Missing compiled V3 dataset for {chunk_m}m: {chunk_dir}")

    asset_dir = f"{RL_ROOT}/Chunks_{chunk_m}m"
    tmp_lod_dir = asset_dir + "/LODSrcTmp"
    map_path = f"{RL_MAP_DIR}/Tricity_RoadLab_{chunk_m}m_Src"
    ensure_dirs([asset_dir, tmp_lod_dir])

    # 1. Build Visual (3-LOD, NO_COLLISION) & Collision (ComplexAsSimple) StaticMesh assets
    vis_records = []
    col_records = []
    lod_totals = [0, 0, 0]
    col_tris_total = 0

    for vf in sorted((chunk_dir / "roads_v3_visual").glob("*.json")):
        vd = json.loads(vf.read_text(encoding="utf-8"))
        cid = vd["meta"]["chunk_id"]
        ox, oy = vd["meta"]["origin_enu_m"]
        ap = f"{asset_dir}/SM_RL{chunk_m}_Vis_{cid}"
        sm, info = _create_visual_chunk_mesh(vd, ap, tmp_lod_dir, road_mats)
        if sm is not None:
            vis_records.append({"cid": cid, "asset": ap, "ox": ox, "oy": oy, **info})
            for i, nt in enumerate(info["lod_tris"][:3]):
                lod_totals[i] += nt

    for cf in sorted((chunk_dir / "roads_v3_collision").glob("*.json")):
        cd = json.loads(cf.read_text(encoding="utf-8"))
        cid = cd["meta"]["chunk_id"]
        ox, oy = cd["meta"]["origin_enu_m"]
        ap = f"{asset_dir}/SM_RL{chunk_m}_Col_{cid}"
        sm, nt = _create_collision_chunk_mesh(cd, ap)
        if sm is not None:
            col_records.append({"cid": cid, "asset": ap, "ox": ox, "oy": oy, "tris": nt})
            col_tris_total += nt

    log(f"[{chunk_m}m] Built {len(vis_records)} visual (LOD0/1/2 tris={lod_totals}) + {len(col_records)} collision ({col_tris_total} tris) meshes in {time.time() - t0:.1f}s")

    # 2. Create fresh isolated source map from Template_Default
    if eal.does_asset_exist(map_path):
        eal.delete_asset(map_path)
    if not level_sub.new_level_from_template(map_path, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("Failed creating level " + map_path)

    _setup_lighting_and_env()
    world = ues.get_editor_world()

    # 3. Import V3-graded RoadLab Landscape (enable_edit_layers=False, 4 single-perm layers)
    ls = tlib.import_landscape_from_manifest(
        world, str(TERRAIN_DIR / "terrain_manifest.json"),
        mi_landscape, layer_infos, f"RL{chunk_m}_Landscape_82A", False,
    )
    if ls is None:
        raise RuntimeError(f"ImportLandscapeFromManifest failed for {chunk_m}m")
    ls.set_folder_path("Terrain")
    try:
        ls.set_editor_property("is_spatially_loaded", True)
        ls.set_editor_property("runtime_grid", "MainGrid")
    except Exception:
        pass

    # 4. Spawn Visual road chunks (MainGrid, NO_COLLISION)
    for rec in vis_records:
        sm = unreal.load_asset(rec["asset"])
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(rec["ox"] * M, -rec["oy"] * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"RL{chunk_m}_Vis_{rec['cid']}")
        a.set_folder_path(f"RoadsV3_{chunk_m}m/Visual")
        a.set_editor_property("is_spatially_loaded", True)
        a.set_editor_property("runtime_grid", "MainGrid")
        a.set_editor_property("tags", [unreal.Name("RoadLabVisual"), unreal.Name(f"Chunk_{chunk_m}m")])
        c = a.static_mesh_component
        c.set_collision_profile_name("NoCollision")
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_editor_property("cast_shadow", True)

    # 5. Spawn invisible Collision road chunks (CollisionGrid, BlockAll ComplexAsSimple)
    for rec in col_records:
        sm = unreal.load_asset(rec["asset"])
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(rec["ox"] * M, -rec["oy"] * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"RL{chunk_m}_Col_{rec['cid']}")
        a.set_folder_path(f"RoadsV3_{chunk_m}m/Collision")
        a.set_editor_property("is_spatially_loaded", True)
        a.set_editor_property("runtime_grid", "CollisionGrid")
        a.set_editor_property("tags", [unreal.Name("RoadLabCollision"), unreal.Name(f"Chunk_{chunk_m}m")])
        a.set_actor_hidden_in_game(True)
        c = a.static_mesh_component
        c.set_visibility(False, True)
        c.set_hidden_in_game(True, True)
        c.set_editor_property("cast_shadow", False)
        c.set_collision_profile_name("BlockAll")
        c.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)

    # 6. Spawn carved river water meshes (MainGrid, NO_COLLISION)
    mat_water = _load_first_mat([WATER_MAT_PATH, WATER_MAT_FALLBACK])
    for wrec in water_assets:
        sm = unreal.load_asset(wrec["asset"])
        if sm is None:
            continue
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(wrec["ox"] * M, -wrec["oy"] * M, 0.0), unreal.Rotator())
        a.set_actor_label(wrec["label"])
        a.set_folder_path("Hydrology/Water")
        a.set_editor_property("is_spatially_loaded", True)
        a.set_editor_property("runtime_grid", "MainGrid")
        c = a.static_mesh_component
        if mat_water:
            c.set_material(0, mat_water)
        c.set_collision_profile_name("NoCollision")
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_editor_property("cast_shadow", False)

    # 7. Spawn decoupled Roadside HISM Props grouped per chunk (MainGrid)
    prop_file = chunk_dir / "roadside_anchors" / "street_prop_anchors.json"
    sm_lamp = unreal.load_asset(LAMP_MESH_PATH) if eal.does_asset_exist(LAMP_MESH_PATH) else None
    sm_trees = [unreal.load_asset(p) for p in TREE_MESH_PATHS if eal.does_asset_exist(p)]
    prop_actors = 0
    prop_instances = 0
    if prop_file.exists() and (sm_lamp or sm_trees):
        anchors = json.loads(prop_file.read_text(encoding="utf-8")).get("anchors", [])
        by_chunk = defaultdict(lambda: {"lamp": [], "tree0": [], "tree1": []})
        for an in anchors:
            loc = an["location_enu_m"]
            if not (-990.0 <= loc[0] <= 990.0 and -990.0 <= loc[1] <= 990.0):
                continue
            cid = an.get("chunk_id") or f"C{chunk_m}_0_0"
            ch = an.get("channel", "")
            yaw_ue = -float(an.get("yaw_deg", 0.0))
            if ch == "streetlight" and sm_lamp is not None:
                tr = unreal.Transform(
                    location=unreal.Vector(loc[0] * M, -loc[1] * M, loc[2] * M),
                    rotation=unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw_ue),
                    scale=unreal.Vector(1.0, 1.0, 1.0),
                )
                by_chunk[cid]["lamp"].append(tr)
            elif "tree" in ch and sm_trees:
                idx = int(an.get("deterministic_seed", 0)) % len(sm_trees)
                sc = 0.85 + (int(an.get("deterministic_seed", 0)) % 30) * 0.01
                tr = unreal.Transform(
                    location=unreal.Vector(loc[0] * M, -loc[1] * M, loc[2] * M),
                    rotation=unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw_ue),
                    scale=unreal.Vector(sc, sc, sc),
                )
                by_chunk[cid][f"tree{idx}"].append(tr)

        for cid, buckets in sorted(by_chunk.items()):
            if not any(buckets.values()):
                continue
            actor, root_h = spawn_hism_container_actor(world, f"RL{chunk_m}_Props_{cid}", f"RoadsV3_{chunk_m}m/Props")
            if actor is None:
                continue
            actor.set_editor_property("is_spatially_loaded", True)
            actor.set_editor_property("runtime_grid", "MainGrid")
            prop_actors += 1
            if buckets["lamp"] and sm_lamp is not None:
                prop_instances += int(add_hism_instances(
                    actor, root_h, "HISM_StreetLamp", sm_lamp, buckets["lamp"],
                    True, True, 0, int(240.0 * M),
                ))
            for ti, sm_t in enumerate(sm_trees):
                trs = buckets.get(f"tree{ti}", [])
                if trs:
                    prop_instances += int(add_hism_instances(
                        actor, root_h, f"HISM_RoadsideTree_{ti}", sm_t, trs,
                        False, True, 0, int(360.0 * M),
                    ))

    # 8. Place PlayerStart on straight RC08 commercial avenue & assign BP_TricityLabGameMode
    lane_id, start_xyz, yaw_enu = _pick_player_start(chunk_dir)
    ps = actors_sub.spawn_actor_from_class(
        unreal.PlayerStart,
        unreal.Vector(start_xyz[0] * M, -start_xyz[1] * M, (start_xyz[2] + 0.90) * M),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=-yaw_enu),
    )
    ps.set_actor_label(f"RL{chunk_m}_PlayerStart")
    ps.set_editor_property("is_spatially_loaded", False)

    gm = unreal.load_asset(GM_BP)
    if gm is None:
        raise RuntimeError(f"Missing {GM_BP}")
    world.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())

    # 9. Save level + dirty packages & run live UE 5.3.2 physics raycast audit
    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    audit = _audit_map_collision(world, chunk_dir, provider, water_assets)
    elapsed = round(time.time() - t0, 1)
    summary = {
        "chunk_size_m": chunk_m,
        "map_path": map_path,
        "visual_chunks": len(vis_records),
        "collision_chunks": len(col_records),
        "visual_lod_tris": {"lod0": lod_totals[0], "lod1": lod_totals[1], "lod2": lod_totals[2]},
        "collision_tris": col_tris_total,
        "water_actors": len(water_assets),
        "roadside_hism_actors": prop_actors,
        "roadside_hism_instances": prop_instances,
        "player_start_lane": lane_id,
        "player_start_enu_m": [round(x, 3) for x in start_xyz],
        "player_start_yaw_ue_deg": round(-yaw_enu, 2),
        "collision_audit": audit,
        "build_seconds": elapsed,
    }
    log(f"[{chunk_m}m] SAVED {map_path} in {elapsed}s -> audit={json.dumps(audit)}")
    return summary


def main():
    t_all = time.time()
    chunks_env = os.environ.get("ROADLAB_CHUNKS", "252,128,256")
    chunk_list = [int(x.strip()) for x in chunks_env.split(",") if x.strip()]
    skip_shared = os.environ.get("ROADLAB_SKIP_SHARED", "0") == "1"

    mi_landscape, layer_infos, ls_mat_stats = ensure_landscape_material_and_layers(skip_existing=skip_shared)
    water_assets, _ = ensure_water_meshes(skip_existing=skip_shared)
    road_mats = _load_road_materials()
    provider = TerrainElevationProvider.from_dir(TERRAIN_DIR)

    report = {
        "engine_version": "5.3.2",
        "landscape_material_stats": ls_mat_stats,
        "shared_water_meshes": len(water_assets),
        "variants": {},
        "status": "ok",
    }
    for cm in chunk_list:
        report["variants"][f"{cm}m"] = build_variant(cm, mi_landscape, layer_infos, water_assets, road_mats, provider)

    report["total_seconds"] = round(time.time() - t_all, 1)
    REPORT_DIR.mkdir(parents=True, exist_ok=True)
    out_file = REPORT_DIR / "roadlab_ue_build_report.json"
    out_file.write_text(json.dumps(report, indent=2), encoding="utf-8")
    log(f"ALL ROADLAB VARIANTS COMPLETE ({report['total_seconds']}s) -> {out_file}")


try:
    main()
except Exception as exc:
    import traceback
    unreal.log_error("[RoadLab] FAILED:\n" + traceback.format_exc())
    raise
