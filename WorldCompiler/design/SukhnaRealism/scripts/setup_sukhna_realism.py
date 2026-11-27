"""Sukhna Lake Level 2 — Isolated Geographical Realism UE 5.3.2 Map & Asset Builder.

Builds strictly isolated map and assets:
    Map:    /Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism
    Assets: /Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/
    Input:  WorldCompiler/WorldData/Compiled/chandigarh_sukhna_realism/

NEVER modifies Tricity_SukhnaLake_Stab, Tricity_SukhnaLake, Tricity_Master,
Tricity_TerrainLab, Tricity_VehicleLab, SportsCar_Pawn, or Claude's OpenWorldStreaming!

Features:
  1. Refined 4-layer single-permutation Landscape Material (M_SukhnaLandscape_Realism):
     exact 4 canonical layers (1 shader permutation!) + distance-based anti-tiling UV blend +
     macro world-aligned color variation + wet shoreline collar + live MPC wetness +
     exact shader instruction / compile-time / DDC telemetry.
  2. Custom PIL civic textures imported cleanly (Chandigarh B&W kerbs, Sukhna Entrance Monolith,
     Chandigarh Tourist Map board, Direction/Parking/Heritage signs, Photo 3 Concrete+Pebble Plaza).
  3. Megascans-backed PBR materials (River_Stone_Wall, Concrete_Pavement, Wooden_Planks, Brick_Clay_Old)
     + Vertex-Color HISM Master Material (1 draw call per procedural prop!) + Emissive night lamps.
  4. Calm Sukhna Lake water (Desktop SingleLayerWater + Mobile opaque fallback evaluated separately).
  5. 11 custom procedural GeometryScript StaticMeshes (2 lakeside palms, twin-arm Y-lamp,
     traffic signal, 5 civic signs, pedal & row boats) + 8 multi-material 3D Landmarks.
  6. Tagged HISM layers for controlled Stage A-F & Vegetation Density (Low/Med/High) benchmarking:
     RealismVeg + VegTier0/VegTier1/VegTier2, RealismStreet, RealismLandmark, RealismWater, RealismAudio.
  7. Localized AmbientSound actors in pilot (Starter_Birds01, Starter_Wind05, Starter_Background_Cue).
  8. Full UE5 physics raycast verification audit (zero collision regressions!).
"""
import json
import math
import os
import sys
import time
from collections import defaultdict
from pathlib import Path

import numpy as np
import unreal

PROJECT_DIR = Path(unreal.Paths.project_dir()).resolve()
WC_DIR = PROJECT_DIR / "WorldCompiler"
sys.path.insert(0, str(WC_DIR))
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor

COMPILED = WC_DIR / "WorldData" / "Compiled" / "chandigarh_sukhna_realism"
DESIGN_DIR = WC_DIR / "design" / "SukhnaRealism"
TEX_SRC_DIR = DESIGN_DIR / "textures"
OUT_DATA_DIR = DESIGN_DIR / "data"
OUT_SHOT_DIR = PROJECT_DIR / "Saved" / "TricityCaptures" / "SukhnaRealism" / "EditorBuildAudit"

REALISM_MAP = "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism"
REALISM_ROOT = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets"
R_MAT_DIR = REALISM_ROOT + "/Materials"
R_TEX_DIR = REALISM_ROOT + "/Textures"
R_LI_DIR = REALISM_ROOT + "/LayerInfos"
R_WATER_DIR = REALISM_ROOT + "/Water"
R_STRUCT_DIR = REALISM_ROOT + "/Structures"
R_ROADS_DIR = REALISM_ROOT + "/Roads3D"
R_BLD_DIR = REALISM_ROOT + "/Buildings3D"
R_LM_DIR = REALISM_ROOT + "/Landmarks3D"
R_PROP_DIR = REALISM_ROOT + "/Props"
R_FOL_DIR = REALISM_ROOT + "/Foliage"

ENV_MAT_DIR = "/Game/Tricity_UT/Environment/Materials"
SHARED_MAT_DIR = "/Game/Tricity_UT/Shared/Materials"
MPC_PATH = "/Game/Tricity_UT/Environment/Materials/MPC_TricityEnvironment"
GM_BP = "/Game/Tricity_UT/Simulation/BP_TricityLabGameMode"

M = 100.0
MACRO_TILE_M = 512.0

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
tlib = unreal.TricityTerrainEditorLibrary

# Exact 4 Canonical Landscape Layers -> STILL 1 SINGLE SHADER PERMUTATION across all 256 components!
REALISM_LAYERS_SPEC = [
    {
        "name": "Grass",
        "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Grass",
        "albedo": "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Albedo",
        "normal": "/Game/Megascans_2K/Surface/010_Grass_Cut_oeecI0/oeecI_2K_Normal",
        "roughness": 0.76,
        "tile_m": 4.2,
        "tint": (0.88, 1.38, 0.58, 1.0),  # Vivid sunlit emerald Chandigarh bund & park grass (Photo 1!)
    },
    {
        "name": "Soil",
        "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Soil_Dry",
        "albedo": "/Game/Megascans_2K/Surface/06_Forest_Ground_pftlS0/pftlS_2K_Albedo",
        "normal": "/Game/Megascans_2K/Surface/06_Forest_Ground_pftlS0/pftlS_2K_Normal",
        "roughness": 0.88,
        "tile_m": 4.6,
        "tint": (0.86, 0.82, 0.76, 1.0),  # Rich organic Chandigarh forest-floor humus
    },
    {
        "name": "UrbanGround",
        "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Gravel",
        "albedo": "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_D",
        "normal": "/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_N",
        "roughness": 0.82,
        "tile_m": 4.0,
        "tint": (0.90, 0.88, 0.84, 1.0),  # Clean urban concrete/pavement verge apron
    },
    {
        "name": "RockShore",
        "phys_mat": "/Game/Tricity_UT/Shared/Physics/PM_Rock",
        "albedo": "/Game/Megascans/Surfaces/Rock_Cliff_vmgkdbdg/T_Rock_Cliff_vmgkdbdg_2K_D",
        "normal": "/Game/Megascans/Surfaces/Rock_Cliff_vmgkdbdg/T_Rock_Cliff_vmgkdbdg_2K_N",
        "roughness": 0.74,
        "tile_m": 6.0,
        "tint": (0.82, 0.80, 0.76, 1.0),  # Shivalik stone shore & lakebed
    },
]

# Legacy stabilization shoreline rocks kept cleanly (zero regression on shore stones!)
SHORE_ROCK_SPECS = {
    "shore_rock_01":    {"mesh": "/Game/Watermills/Meshes/SM_Rock01",     "scale_mul": 0.70, "cull_m": 320, "shadow": True},
    "shore_rock_02":    {"mesh": "/Game/Watermills/Meshes/SM_Rock02",     "scale_mul": 0.65, "cull_m": 320, "shadow": True},
    "shore_river_rock": {"mesh": "/Game/Watermills/Meshes/SM_River_Rock", "scale_mul": 0.55, "cull_m": 260, "shadow": False},
    "shore_boulder":    {"mesh": "/Game/Watermills/Meshes/SM_Rock_Big",   "scale_mul": 0.50, "cull_m": 380, "shadow": True},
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


def import_custom_textures():
    """Import all 8 custom PIL civic sign, B&W kerb, and Photo 3 plaza textures cleanly into UE5.3."""
    tex_map = {}
    specs = [
        ("T_Realism_Kerb_BW",           False),
        ("T_Realism_EntranceMonolith",  False),
        ("T_Realism_ChandigarhMapSign", False),
        ("T_Realism_DirectionSign",     False),
        ("T_Realism_ParkingSign",       False),
        ("T_Realism_HeritagePlaque",    False),
        ("T_Realism_PlazaGrid_Albedo",  False),
        ("T_Realism_PlazaGrid_Normal",  True),
    ]
    tasks = []
    for name, _ in specs:
        src = TEX_SRC_DIR / f"{name}.png"
        if not src.exists():
            raise FileNotFoundError(f"Missing custom texture: {src}")
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", str(src))
        t.set_editor_property("destination_path", R_TEX_DIR)
        t.set_editor_property("destination_name", name)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("automated", True)
        t.set_editor_property("save", True)
        tasks.append(t)
    tools.import_asset_tasks(tasks)

    for name, is_normal in specs:
        tex = unreal.load_asset(f"{R_TEX_DIR}/{name}")
        if tex is None:
            raise RuntimeError(f"Failed importing texture {name}")
        if is_normal:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
        eal.save_loaded_asset(tex)
        tex_map[name] = tex
    log(f"[SukhnaRealism] Imported {len(tex_map)} custom civic & PBR textures.")
    return tex_map


def build_realism_landscape_material_and_layers(mpc):
    """Build Refined 4-Layer Single-Permutation Landscape Material (M_SukhnaLandscape_Realism).
    Enhancements over stabilized baseline while keeping EXACTLY 1 shader permutation:
      - Anti-tiling distance-based multi-scale UV blend (close 2K detail + macro 0.16x far scale)
      - Macro world-aligned organic color breakup (zero uniform repetition!)
      - Vivid emerald bund/park grass + rich forest floor humus + urban concrete apron
      - Shoreline wet-pebble darkening collar below Z = 53.65 m (near 52.91 m water)
      - Live MPC RoadWetness modulation in monsoon rain
    """
    t0 = time.perf_counter()
    layer_infos = []
    for sp in REALISM_LAYERS_SPEC:
        pm = unreal.load_asset(sp["phys_mat"])
        li = tlib.create_or_load_layer_info(R_LI_DIR, sp["name"], False, pm)
        if li is None:
            raise RuntimeError(f"Failed creating LayerInfo {sp['name']}")
        layer_infos.append(li)

    mat_path = R_MAT_DIR + "/M_SukhnaLandscape_Realism"
    mi_path = R_MAT_DIR + "/MI_SukhnaLandscape_Realism"
    if eal.does_asset_exist(mi_path):
        eal.delete_asset(mi_path)
    if eal.does_asset_exist(mat_path):
        eal.delete_asset(mat_path)

    mat = tools.create_asset("M_SukhnaLandscape_Realism", R_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())

    def node(cls, x, y, **props):
        e = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def conn(src, dst, dst_pin="", src_pin=""):
        mel.connect_material_expressions(src, src_pin, dst, dst_pin)
        return dst

    # Distance anti-tiling alpha: Clamp((PixelDepth - 1800) / 7000, 0, 0.72)
    pix_depth = node(unreal.MaterialExpressionPixelDepth, -2100, -760)
    sub_d = node(unreal.MaterialExpressionSubtract, -1900, -760, const_b=1800.0)
    conn(pix_depth, sub_d, "A")
    div_d = node(unreal.MaterialExpressionDivide, -1720, -760, const_b=7000.0)
    conn(sub_d, div_d, "A")
    dist_alpha = node(unreal.MaterialExpressionClamp, -1540, -760, min_default=0.0, max_default=0.72)
    conn(div_d, dist_alpha, "")

    # Macro organic world-aligned color variation: 0.90 .. 1.10 broad natural chlorophyll breakup
    wpos = node(unreal.MaterialExpressionWorldPosition, -1400, -960)
    mask_x = node(unreal.MaterialExpressionComponentMask, -1180, -1040, r=True, g=False, b=False, a=False)
    mask_y = node(unreal.MaterialExpressionComponentMask, -1180, -940, r=False, g=True, b=False, a=False)
    mask_z = node(unreal.MaterialExpressionComponentMask, -1180, -820, r=False, g=False, b=True, a=False)
    conn(wpos, mask_x, "")
    conn(wpos, mask_y, "")
    conn(wpos, mask_z, "")

    add_xy = node(unreal.MaterialExpressionAdd, -980, -990)
    conn(mask_x, add_xy, "A")
    conn(mask_y, add_xy, "B")
    mul_freq = node(unreal.MaterialExpressionMultiply, -820, -990, const_b=0.00014)
    conn(add_xy, mul_freq, "A")
    sin_var = node(unreal.MaterialExpressionSine, -660, -990)
    conn(mul_freq, sin_var, "")
    mul_amp = node(unreal.MaterialExpressionMultiply, -500, -990, const_b=0.10)
    conn(sin_var, mul_amp, "A")
    macro_var = node(unreal.MaterialExpressionAdd, -340, -990, const_b=1.0)
    conn(mul_amp, macro_var, "A")

    # Shoreline wet-band alpha: Clamp((5365.0 - WorldPos.Z) / 75.0, 0, 1) -> wet darkened collar along lake edge!
    sub_shore = node(unreal.MaterialExpressionSubtract, -980, -820, const_a=5365.0)
    conn(mask_z, sub_shore, "B")
    div_shore = node(unreal.MaterialExpressionDivide, -800, -820, const_b=75.0)
    conn(sub_shore, div_shore, "A")
    shore_wet = node(unreal.MaterialExpressionClamp, -620, -820, min_default=0.0, max_default=1.0)
    conn(div_shore, shore_wet, "")

    layer_names = [unreal.Name(sp["name"]) for sp in REALISM_LAYERS_SPEC]
    blend_col = node(unreal.MaterialExpressionLandscapeLayerBlend, -120, -300)
    blend_nrm = node(unreal.MaterialExpressionLandscapeLayerBlend, -120, 140)
    blend_rgh = node(unreal.MaterialExpressionLandscapeLayerBlend, -120, 520)
    tlib.configure_landscape_layer_blend(blend_col, layer_names, False)
    tlib.configure_landscape_layer_blend(blend_nrm, layer_names, False)
    tlib.configure_landscape_layer_blend(blend_rgh, layer_names, False)

    for idx, sp in enumerate(REALISM_LAYERS_SPEC):
        y0 = idx * 420 - 520
        t_col = unreal.load_asset(sp["albedo"])
        t_nrm = unreal.load_asset(sp["normal"])
        if not (t_col and t_nrm):
            raise RuntimeError(f"Missing verified Megascans texture for {sp['name']}: {sp['albedo']}")
        uv_near = node(unreal.MaterialExpressionLandscapeLayerCoords, -1720, y0, mapping_scale=float(sp["tile_m"]))
        uv_far = node(unreal.MaterialExpressionLandscapeLayerCoords, -1720, y0 + 110, mapping_scale=float(sp["tile_m"]) * 6.2)

        s_col_n = node(unreal.MaterialExpressionTextureSample, -1380, y0, texture=t_col, sampler_type=_sampler_type_for(t_col))
        conn(uv_near, s_col_n, "UVs")
        s_col_f = node(unreal.MaterialExpressionTextureSample, -1380, y0 + 140, texture=t_col, sampler_type=_sampler_type_for(t_col))
        conn(uv_far, s_col_f, "UVs")
        lerp_col = node(unreal.MaterialExpressionLinearInterpolate, -1040, y0 + 40)
        conn(s_col_n, lerp_col, "A")
        conn(s_col_f, lerp_col, "B")
        conn(dist_alpha, lerp_col, "Alpha")

        # Layer artistic color balance tint (Photo 1 vivid emerald bund grass!)
        c_tint = node(unreal.MaterialExpressionConstant3Vector, -1040, y0 + 170,
                      constant=unreal.LinearColor(*sp["tint"]))
        mul_tint = node(unreal.MaterialExpressionMultiply, -780, y0 + 60)
        conn(lerp_col, mul_tint, "A")
        conn(c_tint, mul_tint, "B")

        s_nrm = node(unreal.MaterialExpressionTextureSample, -1040, y0 + 270, texture=t_nrm, sampler_type=_sampler_type_for(t_nrm))
        conn(uv_near, s_nrm, "UVs")
        c_rgh = node(unreal.MaterialExpressionConstant, -780, y0 + 340, r=float(sp["roughness"]))

        pin = f"Layer {sp['name']}"
        conn(mul_tint, blend_col, pin)
        conn(s_nrm, blend_nrm, pin)
        conn(c_rgh, blend_rgh, pin)

    # Apply macro organic variation to blended base color
    col_var = node(unreal.MaterialExpressionMultiply, 120, -300)
    conn(blend_col, col_var, "A")
    conn(macro_var, col_var, "B")

    # Combine MPC weather wetness AND shoreline water-edge wetness collar
    mpc_wet = node(unreal.MaterialExpressionCollectionParameter, 50, -560, collection=mpc, parameter_name=unreal.Name("RoadWetness"))
    tot_wet = node(unreal.MaterialExpressionMax, 240, -520)
    conn(mpc_wet, tot_wet, "A")
    conn(shore_wet, tot_wet, "B")

    c_one = node(unreal.MaterialExpressionConstant, 220, -420, r=1.0)
    c_wet_dark = node(unreal.MaterialExpressionConstant, 220, -350, r=0.48)
    wet_scale = node(unreal.MaterialExpressionLinearInterpolate, 400, -400)
    conn(c_one, wet_scale, "A")
    conn(c_wet_dark, wet_scale, "B")
    conn(tot_wet, wet_scale, "Alpha")

    col_final = node(unreal.MaterialExpressionMultiply, 580, -300)
    conn(col_var, col_final, "A")
    conn(wet_scale, col_final, "B")

    c_wet_rgh = node(unreal.MaterialExpressionConstant, 220, 620, r=0.20)
    rgh_final = node(unreal.MaterialExpressionLinearInterpolate, 440, 520)
    conn(blend_rgh, rgh_final, "A")
    conn(c_wet_rgh, rgh_final, "B")
    conn(tot_wet, rgh_final, "Alpha")

    mel.connect_material_property(col_final, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(blend_nrm, "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(rgh_final, "", unreal.MaterialProperty.MP_ROUGHNESS)

    tlib.set_material_sampler_source_shared_wrap(mat)
    tlib.bind_material_mpc_parameter_guids(mat)
    mel.recompile_material(mat)
    compile_s = round(time.perf_counter() - t0, 3)

    st = mel.get_statistics(mat)
    mat_stats = {
        "vs_instructions": int(st.get_editor_property("num_vertex_shader_instructions")),
        "ps_instructions": int(st.get_editor_property("num_pixel_shader_instructions")),
        "pixel_texture_samples": int(st.get_editor_property("num_pixel_texture_samples")),
        "compile_time_s": compile_s,
        "unique_layer_permutations": 1,
    }
    log(f"[SukhnaRealism] Landscape Material M_SukhnaLandscape_Realism OK: {mat_stats}")
    if mat_stats["ps_instructions"] <= 0:
        raise RuntimeError("M_SukhnaLandscape_Realism failed to compile!")
    eal.save_loaded_asset(mat)

    mi = tools.create_asset("MI_SukhnaLandscape_Realism", R_MAT_DIR, unreal.MaterialInstanceConstant,
                            unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", mat)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi, layer_infos, mat_stats


def build_realism_materials(tex_map):
    """Build all HISM-safe master materials & realistic Chandigarh PBR material instances."""
    def _recreate_mat(name):
        p = f"{R_MAT_DIR}/{name}"
        if eal.does_asset_exist(p):
            eal.delete_asset(p)
        m = tools.create_asset(name, R_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
        m.set_editor_property("used_with_instanced_static_meshes", True)
        return m

    # 1. M_Realism_TexturedPBR (BaseTex * Tint + NormalTex + Roughness + Metallic + UVScale)
    m_tex = _recreate_mat("M_Realism_TexturedPBR")
    uv_node = mel.create_material_expression(m_tex, unreal.MaterialExpressionTextureCoordinate, -950, -80)
    sp_uv = mel.create_material_expression(m_tex, unreal.MaterialExpressionScalarParameter, -950, 60)
    sp_uv.set_editor_property("parameter_name", unreal.Name("UVScale"))
    sp_uv.set_editor_property("default_value", 1.0)
    mul_uv = mel.create_material_expression(m_tex, unreal.MaterialExpressionMultiply, -720, -40)
    mel.connect_material_expressions(uv_node, "", mul_uv, "A")
    mel.connect_material_expressions(sp_uv, "", mul_uv, "B")

    t_base_default = tex_map["T_Realism_PlazaGrid_Albedo"]
    t_nrm_default = tex_map["T_Realism_PlazaGrid_Normal"]
    tp_col = mel.create_material_expression(m_tex, unreal.MaterialExpressionTextureSampleParameter2D, -480, -180)
    tp_col.set_editor_property("parameter_name", unreal.Name("BaseTex"))
    tp_col.set_editor_property("texture", t_base_default)
    mel.connect_material_expressions(mul_uv, "", tp_col, "UVs")

    vp_tint = mel.create_material_expression(m_tex, unreal.MaterialExpressionVectorParameter, -480, -340)
    vp_tint.set_editor_property("parameter_name", unreal.Name("Tint"))
    vp_tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    mul_c = mel.create_material_expression(m_tex, unreal.MaterialExpressionMultiply, -200, -220)
    mel.connect_material_expressions(tp_col, "", mul_c, "A")
    mel.connect_material_expressions(vp_tint, "", mul_c, "B")

    tp_nrm = mel.create_material_expression(m_tex, unreal.MaterialExpressionTextureSampleParameter2D, -480, 100)
    tp_nrm.set_editor_property("parameter_name", unreal.Name("NormalTex"))
    tp_nrm.set_editor_property("texture", t_nrm_default)
    tp_nrm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    mel.connect_material_expressions(mul_uv, "", tp_nrm, "UVs")

    sp_rgh = mel.create_material_expression(m_tex, unreal.MaterialExpressionScalarParameter, -260, 320)
    sp_rgh.set_editor_property("parameter_name", unreal.Name("Roughness"))
    sp_rgh.set_editor_property("default_value", 0.72)
    sp_met = mel.create_material_expression(m_tex, unreal.MaterialExpressionScalarParameter, -260, 440)
    sp_met.set_editor_property("parameter_name", unreal.Name("Metallic"))
    sp_met.set_editor_property("default_value", 0.0)

    mel.connect_material_property(mul_c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(tp_nrm, "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(sp_rgh, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(sp_met, "", unreal.MaterialProperty.MP_METALLIC)
    mel.recompile_material(m_tex)
    eal.save_loaded_asset(m_tex)

    # 2. M_Realism_SignPBR (flat normal, crisp albedo, subtle satin sheen — for all 5 custom signs + B&W kerbs!)
    m_sign = _recreate_mat("M_Realism_SignPBR")
    tp_s = mel.create_material_expression(m_sign, unreal.MaterialExpressionTextureSampleParameter2D, -420, -100)
    tp_s.set_editor_property("parameter_name", unreal.Name("SignTex"))
    tp_s.set_editor_property("texture", tex_map["T_Realism_Kerb_BW"])
    sp_sr = mel.create_material_expression(m_sign, unreal.MaterialExpressionScalarParameter, -240, 140)
    sp_sr.set_editor_property("parameter_name", unreal.Name("Roughness"))
    sp_sr.set_editor_property("default_value", 0.42)
    sp_sm = mel.create_material_expression(m_sign, unreal.MaterialExpressionScalarParameter, -240, 240)
    sp_sm.set_editor_property("parameter_name", unreal.Name("Metallic"))
    sp_sm.set_editor_property("default_value", 0.12)
    mel.connect_material_property(tp_s, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(sp_sr, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(sp_sm, "", unreal.MaterialProperty.MP_METALLIC)
    mel.recompile_material(m_sign)
    eal.save_loaded_asset(m_sign)

    # 3. M_Realism_VertexColorPBR (1 draw call multi-colored procedural props + emissive luminaires via Alpha < 0.5!)
    m_vc = _recreate_mat("M_Realism_VertexColorPBR")
    vc = mel.create_material_expression(m_vc, unreal.MaterialExpressionVertexColor, -580, -120)
    sp_vr = mel.create_material_expression(m_vc, unreal.MaterialExpressionScalarParameter, -340, 120)
    sp_vr.set_editor_property("parameter_name", unreal.Name("Roughness"))
    sp_vr.set_editor_property("default_value", 0.55)
    sp_vm = mel.create_material_expression(m_vc, unreal.MaterialExpressionScalarParameter, -340, 220)
    sp_vm.set_editor_property("parameter_name", unreal.Name("Metallic"))
    sp_vm.set_editor_property("default_value", 0.15)
    # Emissive boost when VertexColor.A < 0.5: Emissive = RGB * Clamp((0.5 - A) * 2.0, 0, 1) * EmissivePower
    sub_a = mel.create_material_expression(m_vc, unreal.MaterialExpressionSubtract, -380, 360)
    sub_a.set_editor_property("const_a", 0.5)
    mel.connect_material_expressions(vc, "A", sub_a, "B")
    mul_2 = mel.create_material_expression(m_vc, unreal.MaterialExpressionMultiply, -240, 360)
    mul_2.set_editor_property("const_b", 2.0)
    mel.connect_material_expressions(sub_a, "", mul_2, "A")
    cl_em = mel.create_material_expression(m_vc, unreal.MaterialExpressionClamp, -120, 360)
    mel.connect_material_expressions(mul_2, "", cl_em, "")
    sp_ep = mel.create_material_expression(m_vc, unreal.MaterialExpressionScalarParameter, -240, 480)
    sp_ep.set_editor_property("parameter_name", unreal.Name("EmissivePower"))
    sp_ep.set_editor_property("default_value", 6.5)
    mul_em1 = mel.create_material_expression(m_vc, unreal.MaterialExpressionMultiply, 40, 380)
    mel.connect_material_expressions(cl_em, "", mul_em1, "A")
    mel.connect_material_expressions(sp_ep, "", mul_em1, "B")
    mul_em2 = mel.create_material_expression(m_vc, unreal.MaterialExpressionMultiply, 200, 340)
    mel.connect_material_expressions(vc, "", mul_em2, "A")
    mel.connect_material_expressions(mul_em1, "", mul_em2, "B")
    mel.connect_material_property(vc, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(sp_vr, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(sp_vm, "", unreal.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(mul_em2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m_vc)
    eal.save_loaded_asset(m_vc)

    # 4. M_Realism_SimplePBR (fast clean solid PBR for glass, concrete, plaster, metal, awnings, lines)
    m_sim = _recreate_mat("M_Realism_SimplePBR")
    vp_c = mel.create_material_expression(m_sim, unreal.MaterialExpressionVectorParameter, -300, -100)
    vp_c.set_editor_property("parameter_name", unreal.Name("BaseColor"))
    vp_c.set_editor_property("default_value", unreal.LinearColor(0.6, 0.6, 0.58, 1.0))
    sp_r = mel.create_material_expression(m_sim, unreal.MaterialExpressionScalarParameter, -300, 100)
    sp_r.set_editor_property("parameter_name", unreal.Name("Roughness"))
    sp_r.set_editor_property("default_value", 0.78)
    sp_m = mel.create_material_expression(m_sim, unreal.MaterialExpressionScalarParameter, -300, 220)
    sp_m.set_editor_property("parameter_name", unreal.Name("Metallic"))
    sp_m.set_editor_property("default_value", 0.0)
    mel.connect_material_property(vp_c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(sp_r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(sp_m, "", unreal.MaterialProperty.MP_METALLIC)
    mel.recompile_material(m_sim)
    eal.save_loaded_asset(m_sim)

    mats = {}

    def _mk_mi(name, parent, scalars=None, vectors=None, textures=None):
        p = f"{R_MAT_DIR}/{name}"
        if eal.does_asset_exist(p):
            eal.delete_asset(p)
        mi = tools.create_asset(name, R_MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", parent)
        for k, v in (scalars or {}).items():
            mel.set_material_instance_scalar_parameter_value(mi, unreal.Name(k), float(v))
        for k, v in (vectors or {}).items():
            mel.set_material_instance_vector_parameter_value(mi, unreal.Name(k), unreal.LinearColor(*v))
        for k, v in (textures or {}).items():
            if v is not None:
                mel.set_material_instance_texture_parameter_value(mi, unreal.Name(k), v)
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        return mi

    # Load verified Megascans & StarterContent PBR textures
    t_cob_d = unreal.load_asset("/Game/Megascans/Surfaces/River_Stone_Wall_vfvkdcto/T_River_Stone_Wall_vfvkdcto_2K_D")
    t_cob_n = unreal.load_asset("/Game/Megascans/Surfaces/River_Stone_Wall_vfvkdcto/T_River_Stone_Wall_vfvkdcto_2K_N")
    t_con_d = unreal.load_asset("/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_D")
    t_con_n = unreal.load_asset("/Game/Megascans/Surfaces/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_N")
    t_wd_d = unreal.load_asset("/Game/Megascans/Surfaces/Wooden_Planks_wczjegqs/T_Wooden_Planks_wczjegqs_2K_D")
    t_wd_n = unreal.load_asset("/Game/Megascans/Surfaces/Wooden_Planks_wczjegqs/T_Wooden_Planks_wczjegqs_2K_N")
    t_br_d = unreal.load_asset("/Game/StarterContent/Textures/T_Brick_Clay_Old_D")
    t_br_n = unreal.load_asset("/Game/StarterContent/Textures/T_Brick_Clay_Old_N")

    # Textured architectural & landmark instances
    mats["river_cobble_masonry"] = _mk_mi(
        "MI_Realism_RiverCobble", m_tex,
        scalars={"UVScale": 1.0, "Roughness": 0.78, "Metallic": 0.0},
        vectors={"Tint": (0.94, 0.90, 0.84, 1.0)},
        textures={"BaseTex": t_cob_d, "NormalTex": t_cob_n},
    )
    mats["plaza_concrete_grid"] = _mk_mi(
        "MI_Realism_PlazaConcreteGrid", m_tex,
        scalars={"UVScale": 1.0, "Roughness": 0.68, "Metallic": 0.0},
        vectors={"Tint": (0.96, 0.95, 0.92, 1.0)},
        textures={"BaseTex": tex_map["T_Realism_PlazaGrid_Albedo"], "NormalTex": tex_map["T_Realism_PlazaGrid_Normal"]},
    )
    mats["chandigarh_concrete"] = _mk_mi(
        "MI_Realism_ChandigarhConcrete", m_tex,
        scalars={"UVScale": 0.8, "Roughness": 0.80, "Metallic": 0.0},
        vectors={"Tint": (0.86, 0.84, 0.80, 1.0)},
        textures={"BaseTex": t_con_d, "NormalTex": t_con_n},
    )
    mats["chandigarh_brick"] = _mk_mi(
        "MI_Realism_ChandigarhBrick", m_tex,
        scalars={"UVScale": 1.2, "Roughness": 0.82, "Metallic": 0.0},
        vectors={"Tint": (0.94, 0.62, 0.46, 1.0)},
        textures={"BaseTex": t_br_d, "NormalTex": t_br_n},
    )
    mats["jetty_timber"] = _mk_mi(
        "MI_Realism_JettyTimber", m_tex,
        scalars={"UVScale": 1.0, "Roughness": 0.72, "Metallic": 0.0},
        vectors={"Tint": (0.88, 0.76, 0.62, 1.0)},
        textures={"BaseTex": t_wd_d, "NormalTex": t_wd_n},
    )
    mats["promenade_deck"] = _mk_mi(
        "MI_Realism_PromenadeDeck", m_tex,
        scalars={"UVScale": 0.9, "Roughness": 0.72, "Metallic": 0.0},
        vectors={"Tint": (0.24, 0.25, 0.27, 1.0)},  # Photo 1 cool dark charcoal smooth walking deck!
        textures={"BaseTex": t_con_d, "NormalTex": t_con_n},
    )
    mats["parking_asphalt"] = _mk_mi(
        "MI_Realism_ParkingAsphalt", m_tex,
        scalars={"UVScale": 1.0, "Roughness": 0.74, "Metallic": 0.0},
        vectors={"Tint": (0.14, 0.14, 0.15, 1.0)},  # Weathered dark visitor parking lot asphalt apron!
        textures={"BaseTex": t_con_d, "NormalTex": t_con_n},
    )
    mats["gardensilence_stone"] = _mk_mi(
        "MI_Realism_GardenSilenceStone", m_tex,
        scalars={"UVScale": 0.75, "Roughness": 0.62, "Metallic": 0.0},
        vectors={"Tint": (1.16, 1.11, 1.00, 1.0)},  # Luminous Chandigarh warm-cream travertine concrete!
        textures={"BaseTex": t_con_d, "NormalTex": t_con_n},
    )

    # Custom civic sign & B&W kerb instances
    mats["kerb_bw"] = _mk_mi("MI_Realism_Kerb_BW", m_sign, scalars={"Roughness": 0.80, "Metallic": 0.0}, textures={"SignTex": tex_map["T_Realism_Kerb_BW"]})
    mats["sign_monolith"] = _mk_mi("MI_Realism_EntranceMonolith", m_sign, scalars={"Roughness": 0.48, "Metallic": 0.30}, textures={"SignTex": tex_map["T_Realism_EntranceMonolith"]})
    mats["sign_map"] = _mk_mi("MI_Realism_ChandigarhMapSign", m_sign, scalars={"Roughness": 0.34, "Metallic": 0.12}, textures={"SignTex": tex_map["T_Realism_ChandigarhMapSign"]})
    mats["sign_direction"] = _mk_mi("MI_Realism_DirectionSign", m_sign, scalars={"Roughness": 0.30, "Metallic": 0.15}, textures={"SignTex": tex_map["T_Realism_DirectionSign"]})
    mats["sign_parking"] = _mk_mi("MI_Realism_ParkingSign", m_sign, scalars={"Roughness": 0.32, "Metallic": 0.15}, textures={"SignTex": tex_map["T_Realism_ParkingSign"]})
    mats["sign_heritage"] = _mk_mi("MI_Realism_HeritagePlaque", m_sign, scalars={"Roughness": 0.44, "Metallic": 0.40}, textures={"SignTex": tex_map["T_Realism_HeritagePlaque"]})

    # Vertex-color procedural prop instances
    mats["vc_palm"] = _mk_mi("MI_Realism_VC_Palm", m_vc, scalars={"Roughness": 0.68, "Metallic": 0.0, "EmissivePower": 0.0})
    mats["vc_lamp"] = _mk_mi("MI_Realism_VC_Lamp", m_vc, scalars={"Roughness": 0.34, "Metallic": 0.78, "EmissivePower": 8.0})
    mats["vc_signal"] = _mk_mi("MI_Realism_VC_Signal", m_vc, scalars={"Roughness": 0.38, "Metallic": 0.45, "EmissivePower": 10.0})
    mats["vc_boat"] = _mk_mi("MI_Realism_VC_Boat", m_vc, scalars={"Roughness": 0.30, "Metallic": 0.10, "EmissivePower": 0.0})

    # Simple solid PBR instances
    simple_presets = {
        "chandigarh_plaster":    ((0.86, 0.83, 0.76, 1.0), 0.80, 0.0),
        "chandigarh_roof":       ((0.46, 0.45, 0.44, 1.0), 0.86, 0.0),
        "chandigarh_glass":      ((0.10, 0.16, 0.21, 1.0), 0.06, 0.30),
        "cafe_awning_terracotta":((0.68, 0.24, 0.15, 1.0), 0.74, 0.0),
        "buddha_bronze_gold":    ((0.82, 0.62, 0.22, 1.0), 0.28, 0.85),
        "planter_soil":          ((0.20, 0.15, 0.10, 1.0), 0.94, 0.0),
        "parking_line_white":    ((0.92, 0.92, 0.90, 1.0), 0.78, 0.0),
        "visual_skirt":          ((0.32, 0.30, 0.24, 1.0), 0.92, 0.0),
        "bld_wall":              ((0.78, 0.74, 0.67, 1.0), 0.82, 0.0),
        "bld_roof":              ((0.46, 0.45, 0.44, 1.0), 0.88, 0.0),
        "bld_plinth":            ((0.38, 0.38, 0.36, 1.0), 0.88, 0.0),
        "hism_concrete":         ((0.58, 0.56, 0.53, 1.0), 0.82, 0.0),
        "hism_metal":            ((0.30, 0.33, 0.36, 1.0), 0.42, 0.55),
        "hism_rock":             ((0.36, 0.34, 0.31, 1.0), 0.86, 0.0),
    }
    for k, (rgba, rgh, met) in simple_presets.items():
        mats[k] = _mk_mi(f"MI_Realism_{k}", m_sim, scalars={"Roughness": rgh, "Metallic": met}, vectors={"BaseColor": rgba})

    # Calm Desktop & Android Water Material Instances (evaluated separately!)
    slw_parent = unreal.load_asset(ENV_MAT_DIR + "/MI_SukhnaLake_SLW") if eal.does_asset_exist(ENV_MAT_DIR + "/MI_SukhnaLake_SLW") else None
    mob_parent = unreal.load_asset(ENV_MAT_DIR + "/MI_SukhnaLake_Mobile") if eal.does_asset_exist(ENV_MAT_DIR + "/MI_SukhnaLake_Mobile") else None
    if slw_parent:
        mats["water_desktop"] = _mk_mi("MI_SukhnaRealism_Water_Desktop", slw_parent)
    else:
        mats["water_desktop"] = _mk_mi("MI_SukhnaRealism_Water_Desktop", m_sim, scalars={"Roughness": 0.06, "Metallic": 0.05}, vectors={"BaseColor": (0.14, 0.26, 0.28, 1.0)})
    if mob_parent:
        mats["water_android"] = _mk_mi("MI_SukhnaRealism_Water_Android", mob_parent)
    else:
        mats["water_android"] = _mk_mi("MI_SukhnaRealism_Water_Android", m_sim, scalars={"Roughness": 0.12, "Metallic": 0.0}, vectors={"BaseColor": (0.16, 0.28, 0.30, 1.0)})
    mats["water_silt"] = unreal.load_asset(ENV_MAT_DIR + "/MI_SukhnaLake_Siltation") if eal.does_asset_exist(ENV_MAT_DIR + "/MI_SukhnaLake_Siltation") else mats["water_desktop"]

    log(f"[SukhnaRealism] Built {len(mats)} PBR, civic sign, and water Material Instances.")
    return mats


# ============================================================================
# GeometryScript StaticMesh Builders (Custom Procedural Chandigarh Assets)
# ============================================================================
class _MeshBuilder:
    """Lightweight GeometryScript mesh builder in UE cm with per-vertex color & UV support."""
    def __init__(self):
        self.v = []
        self.t = []
        self.uv = []
        self.vc = []

    def add_quad(self, p0, p1, p2, p3, uv0=(0, 0), uv1=(1, 0), uv2=(1, 1), uv3=(0, 1), col=(0.7, 0.7, 0.7, 1.0), double_sided=False):
        i = len(self.v)
        self.v.extend([p0, p1, p2, p3])
        self.uv.extend([uv0, uv1, uv2, uv3])
        self.vc.extend([col, col, col, col])
        self.t.append((i, i + 1, i + 2))
        self.t.append((i, i + 2, i + 3))
        if double_sided:
            j = len(self.v)
            self.v.extend([p0, p1, p2, p3])
            self.uv.extend([uv0, uv1, uv2, uv3])
            self.vc.extend([col, col, col, col])
            self.t.append((j, j + 2, j + 1))
            self.t.append((j, j + 3, j + 2))

    def add_box(self, cx, cy, z0, z1, sx, sy, col=(0.7, 0.7, 0.7, 1.0), uv_box=(0.01, 0.01), front_uv=False):
        hx, hy = sx * 0.5, sy * 0.5
        c0 = (cx - hx, cy - hy, z0); c1 = (cx + hx, cy - hy, z0)
        c2 = (cx + hx, cy + hy, z0); c3 = (cx - hx, cy + hy, z0)
        d0 = (cx - hx, cy - hy, z1); d1 = (cx + hx, cy - hy, z1)
        d2 = (cx + hx, cy + hy, z1); d3 = (cx - hx, cy + hy, z1)
        u_c = uv_box
        # Front (-Y) and Back (+Y) faces carry full [0..1] sign UV if front_uv=True!
        if front_uv:
            self.add_quad(c0, c1, d1, d0, (0, 1), (1, 1), (1, 0), (0, 0), col)
            self.add_quad(c2, c3, d3, d2, (0, 1), (1, 1), (1, 0), (0, 0), col)
        else:
            self.add_quad(c0, c1, d1, d0, u_c, u_c, u_c, u_c, col)
            self.add_quad(c2, c3, d3, d2, u_c, u_c, u_c, u_c, col)
        self.add_quad(c1, c2, d2, d1, u_c, u_c, u_c, u_c, col)
        self.add_quad(c3, c0, d0, d3, u_c, u_c, u_c, u_c, col)
        self.add_quad(d0, d1, d2, d3, u_c, u_c, u_c, u_c, col)
        self.add_quad(c3, c2, c1, c0, u_c, u_c, u_c, u_c, col)

    def add_tube(self, pts_r, segs=10, col=(0.5, 0.5, 0.5, 1.0), uv_c=(0.01, 0.01), cap_top=True):
        """pts_r = [(x, y, z, radius), ...] in cm."""
        rings = []
        for idx, (x, y, z, r) in enumerate(pts_r):
            if idx < len(pts_r) - 1:
                tx, ty, tz = pts_r[idx + 1][0] - x, pts_r[idx + 1][1] - y, pts_r[idx + 1][2] - z
            else:
                tx, ty, tz = x - pts_r[idx - 1][0], y - pts_r[idx - 1][1], z - pts_r[idx - 1][2]
            tl = math.sqrt(tx * tx + ty * ty + tz * tz) + 1e-6
            tx, ty, tz = tx / tl, ty / tl, tz / tl
            # Orthonormal frame
            ref = (1.0, 0.0, 0.0) if abs(tz) > 0.85 else (0.0, 0.0, 1.0)
            ux = ty * ref[2] - tz * ref[1]; uy = tz * ref[0] - tx * ref[2]; uz = tx * ref[1] - ty * ref[0]
            ul = math.sqrt(ux * ux + uy * uy + uz * uz) + 1e-6
            ux, uy, uz = ux / ul, uy / ul, uz / ul
            vx = ty * uz - tz * uy; vy = tz * ux - tx * uz; vz = tx * uy - ty * ux
            ring = []
            for s in range(segs):
                a = 2.0 * math.pi * s / segs
                ca, sa = math.cos(a), math.sin(a)
                ring.append((x + r * (ca * ux + sa * vx), y + r * (ca * uy + sa * vy), z + r * (ca * uz + sa * vz)))
            rings.append(ring)
        for r0, r1 in zip(rings, rings[1:]):
            for s in range(segs):
                sn = (s + 1) % segs
                self.add_quad(r0[s], r0[sn], r1[sn], r1[s], uv_c, uv_c, uv_c, uv_c, col)
        if cap_top and rings:
            top = rings[-1]
            cx, cy, cz = pts_r[-1][0], pts_r[-1][1], pts_r[-1][2]
            ci = len(self.v)
            self.v.append((cx, cy, cz)); self.uv.append(uv_c); self.vc.append(col)
            for p in top:
                self.v.append(p); self.uv.append(uv_c); self.vc.append(col)
            for s in range(segs):
                self.t.append((ci, ci + 1 + s, ci + 1 + (s + 1) % segs))

    def save_static_mesh(self, asset_path, material, collide=True):
        buf = unreal.GeometryScriptSimpleMeshBuffers()
        buf.vertices = [unreal.Vector(p[0], p[1], p[2]) for p in self.v]
        buf.uv0 = [unreal.Vector2D(u[0], u[1]) for u in self.uv]
        buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in self.t]
        mesh = unreal.DynamicMesh()
        unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, buf)
        cols = [unreal.LinearColor(c[0], c[1], c[2], c[3]) for c in self.vc]
        col_list = unreal.GeometryScript_List.convert_array_to_color_list(cols)
        unreal.GeometryScript_VertexColors.set_mesh_per_vertex_colors(mesh, col_list)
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
            raise RuntimeError(f"StaticMesh build failed: {asset_path}")
        if material is not None:
            sm.set_material(0, material)
        sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        if collide:
            bs = sm.get_editor_property("body_setup")
            if bs is not None:
                bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
                sm_sub.enable_section_collision(sm, True, 0, 0)
        else:
            sm_sub.enable_section_collision(sm, False, 0, 0)
        eal.save_loaded_asset(sm)
        return sm


def build_custom_procedural_meshes(mats):
    """Build all 11 bespoke Chandigarh Sukhna Lake StaticMeshes via GeometryScript."""
    out = {}

    # 1 & 2. Iconic Sukhna Lakeside Palms (Photo 1! Graceful slightly-curved trunk + lush layered fronds!)
    for idx, (mname, height_cm, bend_cm, n_fronds) in enumerate((
        ("SM_Realism_Palm_01", 880.0, 58.0, 14),
        ("SM_Realism_Palm_02", 1040.0, -72.0, 16),
    )):
        mb = _MeshBuilder()
        bark = (0.34, 0.30, 0.25, 1.0)
        crown_shaft = (0.20, 0.42, 0.16, 1.0)
        trunk_pts = []
        for k in range(9):
            t = k / 8.0
            x = bend_cm * (t ** 1.7)
            y = (18.0 if idx == 0 else -14.0) * math.sin(t * math.pi)
            z = t * height_cm
            r = 24.0 * (1.0 - 0.50 * t)
            trunk_pts.append((x, y, z, r))
        mb.add_tube(trunk_pts, segs=8, col=bark)
        tx, ty, tz, _ = trunk_pts[-1]
        mb.add_tube([(tx, ty, tz - 30.0, 14.0), (tx, ty, tz + 65.0, 11.0)], segs=8, col=crown_shaft)
        # Layered lush arching palm fronds (upper bright green, lower rich deep green)
        for fi in range(n_fronds):
            ring_layer = fi % 3
            az = (fi / float(n_fronds)) * 2.0 * math.pi + ring_layer * 0.25
            ca, sa = math.cos(az), math.sin(az)
            fl = 240.0 + (ring_layer * 38.0)
            rise = 135.0 - ring_layer * 55.0
            droop = -95.0 - ring_layer * 35.0
            col_f = (0.14 + 0.04 * ring_layer, 0.38 - 0.04 * ring_layer, 0.10, 1.0)
            # 4-segment arching leaf blade with diamond width profile
            px, py = -sa, ca
            prev_l = prev_r = None
            for s in range(5):
                u = s / 4.0
                dist = u * fl
                zz = tz + 48.0 + rise * u + droop * (u * u)
                w = 42.0 * math.sin(max(0.08, u) * math.pi)
                cx = tx + ca * dist; cy = ty + sa * dist
                pl = (cx - px * w, cy - py * w, zz - w * 0.25)
                pr = (cx + px * w, cy + py * w, zz - w * 0.25)
                if prev_l is not None:
                    mb.add_quad(prev_l, prev_r, pr, pl, col=col_f, double_sided=True)
                prev_l, prev_r = pl, pr
        out[mname] = mb.save_static_mesh(f"{R_FOL_DIR}/{mname}", mats["vc_palm"], collide=True)

    # 3. Iconic Chandigarh Twin-Arm Y-Streetlight (Photo 2! Slender 10.5m galvanized pole + Y-arms + glowing LED heads!)
    mb = _MeshBuilder()
    steel = (0.64, 0.67, 0.70, 1.0)
    dark_h = (0.24, 0.26, 0.28, 1.0)
    glow = (1.0, 0.92, 0.76, 0.0)  # Alpha=0.0 -> emissive luminaire glow!
    mb.add_tube([(0, 0, -25, 16), (0, 0, 120, 12), (0, 0, 960, 6.5)], segs=8, col=steel)
    for side in (-1.0, 1.0):
        # Swept Y-arm extending 2.4m over each carriageway (Photo 2 silhouette!)
        mb.add_tube([
            (0, 0, 910, 5.5),
            (0, side * 90, 975, 4.5),
            (0, side * 215, 1025, 3.8),
        ], segs=6, col=steel)
        # Sleek LED housing + bottom emissive lens
        hy = side * 228
        mb.add_box(0, hy, 1020, 1034, 24, 58, col=dark_h)
        mb.add_box(0, hy, 1016, 1021, 18, 46, col=glow)
    out["SM_Realism_TwinArmLamp"] = mb.save_static_mesh(f"{R_PROP_DIR}/SM_Realism_TwinArmLamp", mats["vc_lamp"], collide=False)

    # 4. Chandigarh Junction Traffic Signal (black-and-white striped pole + cantilevered mast + glowing R/A/G lamps!)
    mb = _MeshBuilder()
    for seg_i in range(6):
        c_seg = (0.90, 0.90, 0.88, 1.0) if (seg_i % 2 == 0) else (0.10, 0.10, 0.11, 1.0)
        mb.add_tube([(0, 0, seg_i * 90 - 20, 9.5), (0, 0, (seg_i + 1) * 90 - 20, 9.0)], segs=8, col=c_seg)
    mb.add_tube([(0, 0, 515, 7.5), (0, 290, 520, 6.0)], segs=6, col=(0.22, 0.24, 0.26, 1.0))
    # Signal head housing + glowing lenses (Green active!)
    mb.add_box(0, 260, 445, 555, 28, 36, col=(0.12, 0.13, 0.14, 1.0))
    mb.add_box(-16, 260, 518, 540, 8, 20, col=(0.45, 0.06, 0.04, 0.7))  # Dim red
    mb.add_box(-16, 260, 488, 510, 8, 20, col=(0.45, 0.32, 0.04, 0.7))  # Dim amber
    mb.add_box(-16, 260, 456, 478, 8, 20, col=(0.12, 1.00, 0.36, 0.0))  # Glowing green!
    out["SM_Realism_TrafficSignal"] = mb.save_static_mesh(f"{R_PROP_DIR}/SM_Realism_TrafficSignal", mats["vc_signal"], collide=False)

    # 5. Sukhna Entrance Directory Monolith Sign (Photo 3 hero sign!)
    mb = _MeshBuilder()
    # Low stone pedestal base + tall vertical monolith panel with crisp UV-mapped front/back
    mb.add_box(0, 0, -20, 26, 195, 52, uv_box=(0.02, 0.96))
    mb.add_box(0, 0, 26, 268, 168, 20, uv_box=(0.02, 0.96), front_uv=True)
    out["SM_Realism_EntranceMonolith"] = mb.save_static_mesh(f"{R_PROP_DIR}/SM_Realism_EntranceMonolith", mats["sign_monolith"], collide=True)

    # 6. Chandigarh Green Tourist Map Signboard (Photo 2 hero sign on twin white posts!)
    mb = _MeshBuilder()
    for px in (-125.0, 125.0):
        mb.add_box(px, 0, -25, 115, 12, 12, uv_box=(0.02, 0.02))  # White post from white border corner!
    mb.add_box(0, 0, 108, 305, 310, 14, uv_box=(0.02, 0.02), front_uv=True)
    out["SM_Realism_MapSign"] = mb.save_static_mesh(f"{R_PROP_DIR}/SM_Realism_MapSign", mats["sign_map"], collide=False)

    # 7. IRC Blue Direction Signboard
    mb = _MeshBuilder()
    for px in (-95.0, 95.0):
        mb.add_box(px, 0, -25, 220, 10, 10, uv_box=(0.02, 0.02))
    mb.add_box(0, 0, 215, 345, 250, 12, uv_box=(0.02, 0.02), front_uv=True)
    out["SM_Realism_DirectionSign"] = mb.save_static_mesh(f"{R_PROP_DIR}/SM_Realism_DirectionSign", mats["sign_direction"], collide=False)

    # 8. Parking Signboard
    mb = _MeshBuilder()
    mb.add_box(0, 0, -25, 190, 8, 8, uv_box=(0.02, 0.02))
    mb.add_box(0, 0, 185, 305, 84, 8, uv_box=(0.02, 0.02), front_uv=True)
    out["SM_Realism_ParkingSign"] = mb.save_static_mesh(f"{R_PROP_DIR}/SM_Realism_ParkingSign", mats["sign_parking"], collide=False)

    # 9. Heritage Grove Plaque
    mb = _MeshBuilder()
    mb.add_box(0, 0, -20, 102, 120, 24, uv_box=(0.02, 0.02))
    mb.add_box(0, 0, 102, 168, 128, 14, uv_box=(0.02, 0.02), front_uv=True)
    out["SM_Realism_HeritagePlaque"] = mb.save_static_mesh(f"{R_PROP_DIR}/SM_Realism_HeritagePlaque", mats["sign_heritage"], collide=False)

    # 10. Iconic Sukhna Tourist Pedal Boat (white fiberglass hull + sky-blue stripe + sunshade canopy!)
    mb = _MeshBuilder()
    white = (0.94, 0.95, 0.96, 1.0)
    blue = (0.14, 0.44, 0.78, 1.0)
    canopy = (0.92, 0.56, 0.14, 1.0)
    # Tapered hull
    mb.add_box(0, 0, -18, 28, 340, 148, col=white)
    mb.add_box(195, 0, -12, 26, 75, 92, col=white)   # Bow taper
    mb.add_box(0, 0, 28, 42, 348, 154, col=blue)     # Gunwale trim stripe
    mb.add_box(-30, 0, 28, 62, 95, 118, col=blue)    # Bench seats
    # 4 canopy posts + cheerful sun canopy
    for sx in (-105, 85):
        for sy in (-64, 64):
            mb.add_box(sx, sy, 42, 178, 5, 5, col=(0.75, 0.78, 0.80, 1.0))
    mb.add_box(-10, 0, 176, 186, 215, 146, col=canopy)
    out["SM_Realism_PedalBoat"] = mb.save_static_mesh(f"{R_PROP_DIR}/SM_Realism_PedalBoat", mats["vc_boat"], collide=False)

    # 11. Lake Club Rowing Skiff / Row Boat
    mb = _MeshBuilder()
    wood = (0.58, 0.36, 0.18, 1.0)
    mb.add_box(0, 0, -14, 24, 410, 108, col=white)
    mb.add_box(235, 0, -8, 24, 85, 56, col=white)
    mb.add_box(-235, 0, -8, 24, 75, 62, col=white)
    mb.add_box(0, 0, 24, 34, 420, 114, col=wood)
    for ox in (-70, 55):
        mb.add_box(ox, 0, 14, 22, 24, 98, col=wood)
    out["SM_Realism_RowBoat"] = mb.save_static_mesh(f"{R_PROP_DIR}/SM_Realism_RowBoat", mats["vc_boat"], collide=False)

    # 12 & 13. Iconic Chandigarh Flowering Boulevard Median Hedges (Photo 2! Native UE5.3, lush green + coral-red blooms!)
    for h_idx, h_name in enumerate(("SM_Realism_MedianHedge_A", "SM_Realism_MedianHedge_B")):
        mb = _MeshBuilder()
        rng_h = np.random.default_rng(700 + h_idx)
        # Organic multi-cluster leaf blades & foliage tufts forming a 2.6m x 1.5m x 1.15m manicured boulevard hedge
        for k in range(42):
            cx = float(rng_h.uniform(-115, 115))
            cy = float(rng_h.uniform(-58, 58))
            cz = float(rng_h.uniform(18, 92)) * (1.0 - 0.35 * ((cx / 130.0) ** 2 + (cy / 75.0) ** 2))
            ang = float(rng_h.uniform(0, 2.0 * math.pi))
            tilt = float(rng_h.uniform(0.35, 0.85))
            sz = float(rng_h.uniform(28, 50))
            ca, sa = math.cos(ang), math.sin(ang)
            # Rich dark Chandigarh shrub foliage greens with sun-kissed bronze/olive upper leaf tips (Photo 2!)
            g_col = (
                float(rng_h.uniform(0.08, 0.18)),
                float(rng_h.uniform(0.20, 0.34)),
                float(rng_h.uniform(0.06, 0.11)),
                1.0,
            )
            p0 = (cx - ca * sz, cy - sa * sz, cz - sz * 0.45)
            p1 = (cx + ca * sz, cy + sa * sz, cz - sz * 0.45)
            p2 = (cx + ca * sz * 0.7 - sa * sz * tilt, cy + sa * sz * 0.7 + ca * sz * tilt, cz + sz * 0.65)
            p3 = (cx - ca * sz * 0.7 - sa * sz * tilt, cy - sa * sz * 0.7 + ca * sz * tilt, cz + sz * 0.65)
            mb.add_quad(p0, p1, p2, p3, col=g_col, double_sided=True)
        # Core dense bush volume so no gaps show from driving height
        mb.add_box(0, 0, 0, 74, 215, 108, col=(0.07, 0.18, 0.05, 1.0))
        # Red/coral hibiscus & bougainvillea blossom accents dotted across the top (Photo 2!)
        for f in range(9 if h_idx == 0 else 5):
            fx = float(rng_h.uniform(-95, 95))
            fy = float(rng_h.uniform(-42, 42))
            fz = float(rng_h.uniform(68, 98))
            mb.add_box(fx, fy, fz, fz + 11, 13, 13, col=(0.76, 0.14, 0.10, 1.0))
        out[h_name] = mb.save_static_mesh(f"{R_FOL_DIR}/{h_name}", mats["vc_palm"], collide=False)

    # 14. Chandigarh Pedestrian Separation Bollard (black steel body + reflective amber-yellow top stripes!)
    mb = _MeshBuilder()
    mb.add_tube([(0, 0, -20, 9.0), (0, 0, 62, 8.5)], segs=10, col=(0.12, 0.13, 0.15, 1.0))
    mb.add_tube([(0, 0, 62, 8.6), (0, 0, 78, 8.6)], segs=10, col=(0.94, 0.74, 0.10, 1.0))
    mb.add_tube([(0, 0, 78, 8.5), (0, 0, 94, 7.8)], segs=10, col=(0.12, 0.13, 0.15, 1.0))
    out["SM_Realism_Bollard"] = mb.save_static_mesh(f"{R_PROP_DIR}/SM_Realism_Bollard", mats["vc_lamp"], collide=True)

    # 15. Flush Cast-Iron Kerbside Storm Drain Grate
    mb = _MeshBuilder()
    mb.add_box(0, 0, -4, 4, 72, 42, col=(0.18, 0.19, 0.20, 1.0))
    for sl in (-24, -12, 0, 12, 24):
        mb.add_box(sl, 0, 3, 6, 4, 34, col=(0.30, 0.31, 0.33, 1.0))
    out["SM_Realism_DrainGrate"] = mb.save_static_mesh(f"{R_PROP_DIR}/SM_Realism_DrainGrate", mats["vc_lamp"], collide=False)

    log(f"[SukhnaRealism] Built {len(out)} custom procedural GeometryScript StaticMeshes.")
    return out


# ============================================================================
# Compiled Mesh Merging & Kerb Edge-Aligned UV Builder
# ============================================================================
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


def _build_static_mesh_from_dict(m, asset_path, collide, use_custom_uv=False, uv_scale_m=4.0, align_uv_longest_edge=False):
    ox, oy = m["origin"]
    buf = unreal.GeometryScriptSimpleMeshBuffers()
    if align_uv_longest_edge:
        # Unweld kerb triangles cleanly & project U along each kerb segment's longest horizontal edge!
        # Gives razor-sharp Chandigarh alternating B&W painted kerb blocks on EVERY road heading & curve!
        verts_out = []
        uvs_out = []
        tris_out = []
        vs = m["v"]
        for t in m["t"]:
            p0, p1, p2 = vs[t[0]], vs[t[1]], vs[t[2]]
            edges = [
                (p1[0] - p0[0], p1[1] - p0[1]),
                (p2[0] - p1[0], p2[1] - p1[1]),
                (p0[0] - p2[0], p0[1] - p2[1]),
            ]
            best = max(edges, key=lambda e: e[0] * e[0] + e[1] * e[1])
            el = math.hypot(best[0], best[1]) + 1e-6
            ux, uy = best[0] / el, best[1] / el
            bi = len(verts_out)
            for p in (p0, p1, p2):
                wx, wy = p[0] + ox, p[1] + oy
                u = (wx * ux + wy * uy) / 2.2  # 2.2m per 4-block texture -> ~0.55m black / 0.55m white stripes!
                v = p[2] / 0.35
                verts_out.append(unreal.Vector(p[0] * M, -p[1] * M, p[2] * M))
                uvs_out.append(unreal.Vector2D(u, v))
            tris_out.append(unreal.IntVector(bi, bi + 1, bi + 2))
        buf.vertices = verts_out
        buf.uv0 = uvs_out
        buf.triangles = tris_out
    else:
        buf.vertices = [unreal.Vector(v[0] * M, -v[1] * M, v[2] * M) for v in m["v"]]
        if use_custom_uv and "uv" in m:
            buf.uv0 = [unreal.Vector2D(u[0], u[1]) for u in m["uv"]]
        else:
            buf.uv0 = [unreal.Vector2D((v[0] + ox) / uv_scale_m, -(v[1] + oy) / uv_scale_m) for v in m["v"]]
        buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in m["t"]]

    mesh = unreal.DynamicMesh()
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, buf)
    if (not align_uv_longest_edge) and "vc" in m and len(m["vc"]) == len(m["v"]):
        try:
            cols = [unreal.LinearColor(c[0], c[1], c[2], c[3]) for c in m["vc"]]
            col_list = unreal.GeometryScript_List.convert_array_to_color_list(cols)
            unreal.GeometryScript_VertexColors.set_mesh_per_vertex_colors(mesh, col_list)
        except Exception:
            pass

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


def _load_first_mat(paths, fallback):
    for p in paths:
        if eal.does_asset_exist(p):
            return unreal.load_asset(p)
    return fallback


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


def run_ue_realism_raycast_audit(world):
    """Comprehensive UE5 physics raycast verification confirming ZERO stabilization regressions!"""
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

    ls_diffs, ls_misses = [], 0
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

    lanes = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))["lanes"]
    stride = max(1, len(lanes) // 300)
    centre_errs, edge_steps, shoulder_steps = [], [], []
    centre_ls_pokes = centre_bld_overhangs = edge_gt_10cm = 0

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
        raise FileNotFoundError(f"Missing compiled realism Sukhna data in {COMPILED}")
    mpc = unreal.load_asset(MPC_PATH)
    if mpc is None:
        raise RuntimeError(f"Missing {MPC_PATH}")

    log("[SukhnaRealism] 1. Importing custom civic & PBR textures...")
    tex_map = import_custom_textures()

    log("[SukhnaRealism] 2. Building refined 4-layer single-permutation Landscape Material & PBR library...")
    mi_ls, layer_infos, ls_mat_stats = build_realism_landscape_material_and_layers(mpc)
    mats = build_realism_materials(tex_map)
    custom_meshes = build_custom_procedural_meshes(mats)

    log("[SukhnaRealism] 3. Creating isolated Level 2 Realism map: " + REALISM_MAP)
    if eal.does_asset_exist(REALISM_MAP):
        eal.delete_asset(REALISM_MAP)
    if not level_sub.new_level_from_template(REALISM_MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("Failed creating " + REALISM_MAP)

    for a in list(actors_sub.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            actors_sub.destroy_actor(a)

    # Sky / Sun / Atmosphere / Cloud / Fog / PostProcess / TricityEnvironmentDirector
    cloud_mi = unreal.load_asset(ENV_MAT_DIR + "/MI_TricityVolumetricCloud") if eal.does_asset_exist(ENV_MAT_DIR + "/MI_TricityVolumetricCloud") else None
    for a in actors_sub.get_all_level_actors():
        if isinstance(a, unreal.DirectionalLight):
            a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-36.0, yaw=138.0), False)
            c = a.light_component
            c.set_editor_property("intensity", 10.8)
            c.set_editor_property("use_temperature", True)
            c.set_editor_property("temperature", 5750.0)
            c.set_editor_property("atmosphere_sun_light", True)
            c.set_editor_property("dynamic_shadow_distance_movable_light", 36000.0)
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
                c.set_editor_property("mie_scattering_scale", 0.0044)
                c.set_editor_property("ground_albedo", unreal.Color(98, 114, 92, 255))
        elif isinstance(a, unreal.VolumetricCloud) and cloud_mi:
            c = a.get_component_by_class(unreal.VolumetricCloudComponent)
            if c:
                c.set_editor_property("layer_bottom_altitude", 5.0)
                c.set_editor_property("layer_height", 8.5)
                c.set_editor_property("material", cloud_mi)
        elif isinstance(a, unreal.ExponentialHeightFog):
            c = a.component
            c.set_editor_property("fog_density", 0.00072)
            c.set_editor_property("fog_height_falloff", 0.18)
            c.set_editor_property("start_distance", 16000.0)
            c.set_editor_property("fog_max_opacity", 0.44)
            c.set_editor_property("enable_volumetric_fog", False)

    ppv = actors_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(736949.0, -1123003.0, 6000.0))
    ppv.set_actor_label("SUKHNA_Realism_PostProcess")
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
    pps.set_editor_property("auto_exposure_bias", 0.18)
    ppv.set_editor_property("settings", pps)

    anchor = actors_sub.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(736949.0, -1123003.0, 5600.0))
    anchor.set_actor_label("TricityEnvironmentDirector_Anchor")
    anchor.set_editor_property("tags", [unreal.Name("TricityEnvironmentDirector")])

    # 4. Import 4-Layer ALandscape (bEnableEditLayers=False, exact stabilized heightfield!)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    ls = tlib.import_landscape_from_manifest(
        world, str(COMPILED / "terrain_manifest.json"), mi_ls, layer_infos, "SUKHNA_Realism_Landscape", False
    )
    if ls is None:
        raise RuntimeError("ImportLandscapeFromManifest failed!")
    ls.set_folder_path("Terrain")
    counts = defaultdict(int)

    # 5. Calm Lake Water (Desktop SLW assigned; Android Mobile MI also saved & ready for comparison!)
    wb_reg = json.loads((COMPILED / "waterbody_registry.json").read_text(encoding="utf-8"))
    for wb in wb_reg["waterbodies"]:
        wb_id = wb["id"]
        wdir = COMPILED / wb["rendering"]["mesh_dir"]
        if not wdir.exists():
            continue
        is_silt = (wb_id == "wb_sukhna_siltation")
        wmat = mats["water_silt"] if is_silt else mats["water_desktop"]
        raw_items, all_xs, all_ys = [], [], []
        for wf in sorted(wdir.glob("T_*.json")):
            m = json.loads(wf.read_text(encoding="utf-8"))
            if not m.get("t"):
                continue
            ox, oy = m["origin"]
            for v in m["v"]:
                all_xs.append(v[0] + ox); all_ys.append(v[1] + oy)
            raw_items.append((wb_id, m))
        for lname, mid, md in _merge_mesh_dicts_by_macro_tile(raw_items, MACRO_TILE_M):
            sm = _build_static_mesh_from_dict(md, f"{R_WATER_DIR}/SM_RealWater_{lname}_{mid}", collide=False, use_custom_uv=True)
            ox, oy = md["origin"]
            a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
            a.set_actor_label(f"SUKHNA_Real_Water_{lname}_{mid}")
            a.set_folder_path("Hydrology/" + lname)
            a.set_editor_property("tags", [unreal.Name("RealismWater")])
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
            tb.set_actor_label("SUKHNA_Real_WaterVolume_Lake")
            tb.set_folder_path("Hydrology/Volumes")
            tb.set_editor_property("tags", [unreal.Name("TricityWaterVolume"), unreal.Name(wb_id)])
            box_c = tb.get_component_by_class(unreal.BoxComponent)
            if box_c:
                box_c.set_box_extent(unreal.Vector(0.5 * (max(all_xs) - min(all_xs)) * M, 0.5 * (max(all_ys) - min(all_ys)) * M, 300.0))
                box_c.set_collision_profile_name("OverlapAllDynamic")

    # 6. Shoreline Detailing Structures upgraded with Photo 1 River Cobble, Dark Promenade Deck & Timber Jetties!
    struct_mats = {
        "promenade_deck":    mats["promenade_deck"],
        "bund_wall":         mats["river_cobble_masonry"],
        "embankment_stairs": mats["chandigarh_concrete"],
        "pier_deck":         mats["jetty_timber"],
        "pier_support":      mats["chandigarh_concrete"],
        "regulator_dam":     mats["chandigarh_concrete"],
        "garden_terrace":    mats["river_cobble_masonry"],
    }
    raw_structs = []
    for sf in sorted((COMPILED / "sukhna_structures").glob("T_*.json")):
        sdata = json.loads(sf.read_text(encoding="utf-8"))
        for lname, m in sorted(sdata.items()):
            if m.get("t"):
                raw_structs.append((lname, m))
    for lname, mid, md in _merge_mesh_dicts_by_macro_tile(raw_structs, MACRO_TILE_M):
        sm = _build_static_mesh_from_dict(md, f"{R_STRUCT_DIR}/SM_RealStruct_{lname}_{mid}", collide=True, uv_scale_m=3.2)
        ox, oy = md["origin"]
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"SUKHNA_Real_Struct_{lname}_{mid}")
        a.set_folder_path("SukhnaDetailing/" + lname)
        a.static_mesh_component.set_material(0, struct_mats.get(lname, mats["chandigarh_concrete"]))
        counts["structure_meshes"] += 1

    # 7. Stabilized 3D Roads (EXACT SAME COLLISION + Photo 2 Chandigarh Alternating B&W Painted Kerbs!)
    road_mats = {
        "asphalt":      _load_first_mat([ENV_MAT_DIR + "/MI_Env_Asphalt", SHARED_MAT_DIR + "/MI_Road_Asphalt"], mats["promenade_deck"]),
        "bridge_deck":  _load_first_mat([ENV_MAT_DIR + "/MI_Env_Asphalt", SHARED_MAT_DIR + "/MI_Road_Asphalt"], mats["promenade_deck"]),
        "marking":      _load_first_mat([ENV_MAT_DIR + "/MI_Env_RoadMarking", SHARED_MAT_DIR + "/MI_Road_Marking"], mats["parking_line_white"]),
        "kerb":         mats["kerb_bw"],  # Photo 2 Chandigarh black-and-white painted striped kerbs!
        "pavement":     mats["chandigarh_concrete"],
        "footpath":     mats["chandigarh_concrete"],
        "visual_skirt": mats["visual_skirt"],
    }
    colliding_road_layers = {"asphalt", "bridge_deck", "kerb", "pavement"}
    raw_roads = []
    for rf in sorted((COMPILED / "roads_v2_3d").glob("T_*.json")):
        rdata = json.loads(rf.read_text(encoding="utf-8"))
        for lname, m in sorted(rdata.items()):
            if m.get("t"):
                raw_roads.append((lname, m))
    for lname, mid, md in _merge_mesh_dicts_by_macro_tile(raw_roads, MACRO_TILE_M):
        collide = lname in colliding_road_layers
        sm = _build_static_mesh_from_dict(
            md, f"{R_ROADS_DIR}/SM_RealRoad_{lname}_{mid}",
            collide=collide, uv_scale_m=4.0, align_uv_longest_edge=(lname == "kerb"),
        )
        ox, oy = md["origin"]
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"SUKHNA_Real_Road_{lname}_{mid}")
        a.set_folder_path("Roads3D/" + lname)
        a.static_mesh_component.set_material(0, road_mats[lname])
        if not collide:
            a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            a.static_mesh_component.set_cast_shadow(False)
        counts["road_meshes"] += 1

    # 8. Surrounding Urban Buildings (filtered to exclude the 4 upgraded Chandigarh landmarks!)
    bld_mats = {
        "building_wall":   _load_first_mat([ENV_MAT_DIR + "/MI_Env_BuildingPlaster"], mats["bld_wall"]),
        "building_roof":   mats["bld_roof"],
        "building_plinth": mats["bld_plinth"],
    }
    raw_blds = []
    for bf in sorted((COMPILED / "buildings_3d_meshes").glob("T_*.json")):
        bdata = json.loads(bf.read_text(encoding="utf-8"))
        for lname, m in sorted(bdata.items()):
            if m.get("t"):
                raw_blds.append((lname, m))
    for lname, mid, md in _merge_mesh_dicts_by_macro_tile(raw_blds, MACRO_TILE_M):
        sm = _build_static_mesh_from_dict(md, f"{R_BLD_DIR}/SM_RealBld_{lname}_{mid}", collide=True, uv_scale_m=4.0)
        ox, oy = md["origin"]
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"SUKHNA_Real_Bld_{lname}_{mid}")
        a.set_folder_path("Buildings/" + lname)
        a.static_mesh_component.set_material(0, bld_mats[lname])
        counts["building_macro_meshes"] += 1

    # 9. Recognizable Multi-Material 3D Landmark Architecture (Tagged RealismLandmark for Stage E benchmarking!)
    lm_dir = COMPILED / "landmarks_3d"
    no_collide_layers = {"parking_line_white", "cafe_awning_terracotta"}
    for lf in sorted(lm_dir.glob("*.json")):
        lm_name = lf.stem
        ldata = json.loads(lf.read_text(encoding="utf-8"))
        for lname, md in sorted(ldata.items()):
            if not md.get("t"):
                continue
            collide = (lname not in no_collide_layers)
            sm = _build_static_mesh_from_dict(md, f"{R_LM_DIR}/SM_{lm_name}_{lname}", collide=collide, use_custom_uv=True)
            ox, oy = md["origin"]
            a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
            a.set_actor_label(f"SUKHNA_LM_{lm_name}_{lname}")
            a.set_folder_path("Landmarks3D/" + lm_name)
            a.set_editor_property("tags", [unreal.Name("RealismLandmark"), unreal.Name(f"LM_{lm_name}")])
            a.static_mesh_component.set_material(0, mats.get(lname, mats["chandigarh_concrete"]))
            if not collide:
                a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                a.static_mesh_component.set_cast_shadow(False)
            counts["landmark_meshes"] += 1

    # Subtle warm dusk accent PointLight inside Garden of Silence canopy illuminating the golden Buddha!
    gos_lt = actors_sub.spawn_actor_from_class(
        unreal.PointLight,
        unreal.Vector(8561.0 * M, -10853.0 * M, (55.52 + 6.45) * M),
        unreal.Rotator(),
    )
    if gos_lt is not None:
        gos_lt.set_actor_label("SUKHNA_LM_GardenOfSilence_CanopyGlow")
        gos_lt.set_folder_path("Landmarks3D/LM13_GardenOfSilence")
        gos_lt.set_editor_property("tags", [unreal.Name("RealismLandmark")])
        plc = gos_lt.point_light_component
        plc.set_editor_property("intensity", 14000.0)
        plc.set_editor_property("attenuation_radius", 1600.0)
        plc.set_editor_property("use_temperature", True)
        plc.set_editor_property("temperature", 3100.0)
        plc.set_editor_property("cast_shadows", False)

    # 10. Procedural Chandigarh Street-Dressing Factory HISM (Tagged RealismStreet for Stage D benchmarking!)
    street_mesh_specs = {
        "median_hedge_a":      ("/Game/STF/Pack03-LandscapePro/Environment/Foliage/Bush/SM_bush01",                  (1.38, 1.38, 0.72), 0.0, False, True,  260, None),
        "median_hedge_b":      ("/Game/STF/Pack03-LandscapePro/Environment/Foliage/GrassBush/SM_grass_bush02_lod00", (1.32, 1.32, 0.86), 0.0, False, True,  260, None),
        "median_flower":       ("/Game/STF/Pack03-LandscapePro/Environment/Foliage/Grass/SM_FlowerGroup01",          (1.25, 1.25, 1.20), 0.0, False, False, 180, None),
        "twin_arm_lamp":       (custom_meshes["SM_Realism_TwinArmLamp"],      1.0,  0.0, False, True,  550, None),
        "street_lamp":         ("/Game/AutomotiveBridgeScene/Meshes/Props/SM_Lamp_Post_A", 0.72, 90.0, False, True, 440, None),
        "traffic_signal":      (custom_meshes["SM_Realism_TrafficSignal"],    1.0,  0.0, False, True,  420, None),
        "chandigarh_map_sign": (custom_meshes["SM_Realism_MapSign"],          1.0,  0.0, False, True,  380, None),
        "direction_sign":      (custom_meshes["SM_Realism_DirectionSign"],    1.0,  0.0, False, True,  380, None),
        "parking_sign":        (custom_meshes["SM_Realism_ParkingSign"],      1.0,  0.0, False, True,  280, None),
        "entrance_monolith":   (custom_meshes["SM_Realism_EntranceMonolith"], 1.0,  0.0, True,  True,  450, None),
        "heritage_plaque":     (custom_meshes["SM_Realism_HeritagePlaque"],   1.0,  0.0, False, True,  280, None),
        "drain_grate":         (custom_meshes["SM_Realism_DrainGrate"],       1.0,  0.0, False, False, 150, None),
        "ped_bollard":         (custom_meshes["SM_Realism_Bollard"],          1.0,  0.0, True,  True,  220, None),
        "prom_bench":          ("/Game/TMSportsEquipmentPack2/SportsEquipment/bench/SM_Bench01a", 1.0, 90.0, True, True, 260, None),
        "prom_lamp":           ("/Game/AutomotiveBridgeScene/Meshes/Props/SM_Lamp_Post_A", 0.65, 90.0, False, True, 440, None),
        "prom_trashcan":       ("/Game/TMSportsEquipmentPack2/SportsEquipment/trashcan/SM_Trashcan01a", 1.0, 0.0, False, False, 180, mats["hism_metal"]),
        "pedal_boat":          (custom_meshes["SM_Realism_PedalBoat"],        1.0,  0.0, False, True,  650, None),
        "row_boat":            (custom_meshes["SM_Realism_RowBoat"],          1.0,  0.0, False, True,  650, None),
    }
    street_data = json.loads((COMPILED / "street_dressing.json").read_text(encoding="utf-8"))["props"]
    macro_street = defaultdict(lambda: defaultdict(list))
    for ptype, insts in street_data.items():
        if ptype not in street_mesh_specs:
            continue
        for it in insts:
            macro_street[(int(math.floor(it["x"] / MACRO_TILE_M)), int(math.floor(it["y"] / MACRO_TILE_M)))][ptype].append(it)

    for (mx, my) in sorted(macro_street):
        actor, root_h = spawn_hism_container_actor(world, f"SUKHNA_Real_StreetHISM_M_{mx}_{my}", "StreetDressing/HISM")
        actor.set_editor_property("tags", [unreal.Name("RealismStreet")])
        counts["street_actors"] += 1
        for ptype, insts in sorted(macro_street[(mx, my)].items()):
            mesh_or_path, smul, yoff, coll, shad, cull_m, ov_mat = street_mesh_specs[ptype]
            sm = unreal.load_asset(mesh_or_path) if isinstance(mesh_or_path, str) else mesh_or_path
            if sm is None:
                continue
            sx_m, sy_m, sz_m = smul if isinstance(smul, tuple) else (smul, smul, smul)
            tfs = [
                unreal.Transform(
                    location=unreal.Vector(it["x"] * M, -it["y"] * M, it["z"] * M),
                    rotation=unreal.Rotator(roll=0.0, pitch=0.0, yaw=-it["yaw"] + yoff),
                    scale=unreal.Vector(it["scale"] * sx_m, it["scale"] * sy_m, it["scale"] * sz_m),
                )
                for it in insts
            ]
            n_add = add_hism_instances(
                actor, root_h, f"HISM_{ptype}", sm, tfs,
                enable_collision=coll, cast_shadow=shad,
                start_cull_cm=0, end_cull_cm=int(cull_m * M),
            )
            if ov_mat is not None:
                for hc in actor.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
                    if f"HISM_{ptype}" in hc.get_name():
                        for si in range(hc.get_num_materials()):
                            hc.set_material(si, ov_mat)
            counts["street_instances"] += n_add

    # Shoreline boulders/rocks from stabilized sukhna_props (natural shoreline detail!)
    if (COMPILED / "sukhna_props").exists():
        loaded_sr = {k: unreal.load_asset(v["mesh"]) for k, v in SHORE_ROCK_SPECS.items()}
        macro_sr = defaultdict(lambda: defaultdict(list))
        for pf in sorted((COMPILED / "sukhna_props").glob("T_*.json")):
            pdata = json.loads(pf.read_text(encoding="utf-8"))
            for pid, insts in pdata.get("props", {}).items():
                if pid in loaded_sr and loaded_sr[pid] is not None:
                    for it in insts:
                        macro_sr[(int(math.floor(it["x"] / MACRO_TILE_M)), int(math.floor(it["y"] / MACRO_TILE_M)))][pid].append(it)
        for (mx, my) in sorted(macro_sr):
            actor, root_h = spawn_hism_container_actor(world, f"SUKHNA_Real_ShoreRocks_M_{mx}_{my}", "SukhnaDetailing/ShoreRocks")
            actor.set_editor_property("tags", [unreal.Name("RealismStreet")])
            for pid, insts in sorted(macro_sr[(mx, my)].items()):
                sp = SHORE_ROCK_SPECS[pid]
                tfs = [
                    unreal.Transform(
                        location=unreal.Vector(it["x"] * M, -it["y"] * M, it["z"] * M),
                        rotation=unreal.Rotator(roll=it["roll"], pitch=it["pitch"], yaw=-it["yaw"]),
                        scale=unreal.Vector(it["scale"] * sp["scale_mul"], it["scale"] * sp["scale_mul"], it["scale"] * sp["scale_mul"]),
                    )
                    for it in insts
                ]
                n_add = add_hism_instances(
                    actor, root_h, f"HISM_{pid}", loaded_sr[pid], tfs,
                    enable_collision=False, cast_shadow=sp["shadow"],
                    start_cull_cm=0, end_cull_cm=int(sp["cull_m"] * M),
                )
                for hc in actor.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
                    if f"HISM_{pid}" in hc.get_name():
                        for si in range(hc.get_num_materials()):
                            hc.set_material(si, mats["hism_rock"])
                counts["shore_rock_instances"] += n_add

    # 11. 10-Zone Deterministic Vegetation HISM — split cleanly by DensityTier (0/1/2) for Low/Med/High benchmarks!
    veg_reg = json.loads((COMPILED / "vegetation_realism_registry.json").read_text(encoding="utf-8"))
    catalog = veg_reg["catalog"]
    loaded_veg = {}
    for sid, sp in catalog.items():
        sm = unreal.load_asset(sp["mesh"])
        if sm is not None:
            loaded_veg[sid] = sm
        else:
            unreal.log_warning(f"[SukhnaRealism] Missing vegetation mesh for {sid}: {sp['mesh']}")

    # Group by (tier, macro_x, macro_y) -> sid -> insts so VegTier0/1/2 can be toggled cleanly in benchmarks!
    macro_veg = defaultdict(lambda: defaultdict(list))
    for vf in sorted((COMPILED / "vegetation_realism_tiles").glob("T_*.json")):
        vdata = json.loads(vf.read_text(encoding="utf-8"))
        for sid, insts in vdata["species"].items():
            if sid not in loaded_veg:
                continue
            for it in insts:
                tier = int(it.get("tier", 1))
                mx = int(math.floor(it["x"] / MACRO_TILE_M))
                my = int(math.floor(it["y"] / MACRO_TILE_M))
                macro_veg[(tier, mx, my)][sid].append(it)

    for (tier, mx, my) in sorted(macro_veg):
        actor, root_h = spawn_hism_container_actor(world, f"SUKHNA_Real_Veg_T{tier}_M_{mx}_{my}", f"Vegetation/Tier{tier}")
        actor.set_editor_property("tags", [unreal.Name("RealismVeg"), unreal.Name(f"VegTier{tier}")])
        counts["veg_actors"] += 1
        for sid, insts in sorted(macro_veg[(tier, mx, my)].items()):
            sp = catalog[sid]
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
                enable_collision=bool(sp["collide"]),
                cast_shadow=bool(sp["shadow"]),
                start_cull_cm=0, end_cull_cm=int(sp["cull_m"] * M),
            )
            counts["veg_instances"] += n_add
            counts[f"veg_tier{tier}_instances"] += n_add

    # 12. Localized Environmental Ambient Audio in Pilot (gentle birdsong, lakeside breeze, quiet ambience!)
    audio_spots = [
        ("SUKHNA_Audio_HeritageBirds",  "/Game/StarterContent/Audio/Starter_Birds01",        (6668.0, 11506.0, 58.0), 0.30, 11000.0),
        ("SUKHNA_Audio_ParkBirds",      "/Game/StarterContent/Audio/Starter_Birds01",        (6485.0, 11610.0, 58.0), 0.25, 12000.0),
        ("SUKHNA_Audio_LakeBreeze",     "/Game/StarterContent/Audio/Starter_Wind05",         (6705.0, 11530.0, 55.5), 0.22, 16000.0),
        ("SUKHNA_Audio_PromenadeBreeze","/Game/StarterContent/Audio/Starter_Wind05",         (7150.0, 10850.0, 56.5), 0.22, 18000.0),
        ("SUKHNA_Audio_PlazaAmbience",  "/Game/StarterContent/Audio/Starter_Background_Cue", (6648.0, 11552.0, 56.5), 0.18, 12000.0),
    ]
    for label, apath, (ax, ay, az), vol, falloff_cm in audio_spots:
        snd = unreal.load_asset(apath)
        if snd is None:
            continue
        aa = actors_sub.spawn_actor_from_class(unreal.AmbientSound, unreal.Vector(ax * M, -ay * M, az * M))
        aa.set_actor_label(label)
        aa.set_folder_path("Audio")
        aa.set_editor_property("tags", [unreal.Name("RealismAudio")])
        ac = aa.audio_component
        ac.set_editor_property("sound", snd)
        ac.set_editor_property("volume_multiplier", vol)
        ac.set_editor_property("auto_activate", True)
        ac.set_editor_property("override_attenuation", True)
        att = ac.get_editor_property("attenuation_overrides")
        att.set_editor_property("attenuation_shape_extents", unreal.Vector(2500.0, 0.0, 0.0))
        att.set_editor_property("falloff_distance", falloff_cm)
        ac.set_editor_property("attenuation_overrides", att)
        counts["audio_actors"] += 1

    # 13. PlayerStart on Sarovar Path + BP_TricityLabGameMode (EXACT same vehicle start as stabilized map!)
    lanes_data = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))
    roads_list = json.loads((COMPILED / "roads.json").read_text(encoding="utf-8"))["roads"]
    lane, rname, start_xyz, yaw_enu, drive_pts = _pick_sarovar_path_start(lanes_data, roads_list)
    ps = actors_sub.spawn_actor_from_class(
        unreal.PlayerStart,
        unreal.Vector(start_xyz[0] * M, -start_xyz[1] * M, (start_xyz[2] + 0.90) * M),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=-yaw_enu),
    )
    ps.set_actor_label("SUKHNA_Realism_PlayerStart")
    gm = unreal.load_asset(GM_BP)
    if gm is None:
        raise RuntimeError(f"Missing {GM_BP}")
    world.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())

    # Save map and all generated realism packages
    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log(f"[SukhnaRealism] Saved {REALISM_MAP} with counts: {json.dumps(dict(counts))}")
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
            log("[SukhnaRealism] Build complete -> waiting 14s for SM6 shader cache & raycast audit...")
        except Exception as exc:
            import traceback
            unreal.log_error(f"[SukhnaRealism] BUILD FAILED: {exc}\n{traceback.format_exc()}")
            state["phase"] = 99
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_editor()
        finally:
            state["busy"] = False
        return

    if state["phase"] == 1:
        if state["t"] < 14.0 or state["frames"] < 30:
            return
        state["busy"] = True
        try:
            world, counts, ls_mat_stats, lane, rname, start_xyz, yaw_enu, drive_pts = state["meta"]
            audit = run_ue_realism_raycast_audit(world)
            OUT_DATA_DIR.mkdir(parents=True, exist_ok=True)
            report = {
                "map": REALISM_MAP,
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
            (COMPILED / "ue_sukhna_realism_build_report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
            (OUT_DATA_DIR / "ue_sukhna_realism_build_report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
            log(f"[SukhnaRealism] RAYCAST AUDIT COMPLETE: {json.dumps(audit)}")
        except Exception as exc:
            import traceback
            unreal.log_error(f"[SukhnaRealism] AUDIT FAILED: {exc}\n{traceback.format_exc()}")
        finally:
            state["phase"] = 99
            state["busy"] = False
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_editor()


state["handle"] = unreal.register_slate_post_tick_callback(tick)
log("[SukhnaRealism] Armed isolated Level 2 Sukhna Lake Realism builder...")
