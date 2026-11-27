"""Build Sukhna Lake Watermills-Integrated Materials & Isolated Hero Map (/Game/Tricity_UT/Simulation/Tricity_SukhnaLake).

Run headless with GPU RHI (NO -nullrhi so DX12 SM6 shaders compile & verify PS > 0):
  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" ^
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/setup_sukhna_lake.py" ^
      -unattended -nosplash -noxgeshadercompile -nop4

STRICT SCOPE GUARD:
  - Creates ONLY under:
      /Game/Tricity_UT/Environment/Materials/{M_SukhnaLake_SLW,MI_SukhnaLake_SLW,
                                              MI_SukhnaLake_Watermills,MI_SukhnaLake_Mobile,
                                              MI_SukhnaLake_Siltation,MI_SukhnaSpillway_Water}
      /Game/Tricity_UT/Simulation/SukhnaLakeAssets/{Water,Structures,RoadsV2_3D}
      /Game/Tricity_UT/Simulation/Tricity_SukhnaLake
  - Reuses already-imported /Game/Watermills/ wave normals, foam, translucent/opaque shaders,
    pond-scum siltation shader, stone/wood architectural materials, and 6-LOD shoreline boulders.
  - NEVER touches Tricity_Master, TRC_Ground_mohali_82a_amity, Tricity_VehicleLab,
    Tricity_EnvironmentLab, Tricity_TerrainLab, original Amity Horror maps, or Plugins/TricityVehicleInteraction.
"""
import json
import math
import os
import random
import sys
from collections import defaultdict
from pathlib import Path

import unreal

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from tricity.terrain_provider import TerrainElevationProvider  # noqa: E402
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor  # noqa: E402

COMPILED = HERE / "WorldData" / "Compiled" / "chandigarh_sukhna"

SIM = "/Game/Tricity_UT/Simulation"
SUKHNA_MAP = SIM + "/Tricity_SukhnaLake"
ASSETS_ROOT = SIM + "/SukhnaLakeAssets"
WATER_MESH_DIR = ASSETS_ROOT + "/Water"
STRUCT_MESH_DIR = ASSETS_ROOT + "/Structures"
ROADS_3D_DIR = ASSETS_ROOT + "/RoadsV2_3D"
GM_BP = SIM + "/BP_TricityLabGameMode"

ENV_MAT_DIR = "/Game/Tricity_UT/Environment/Materials"
LAYER_INFO_DIR = ENV_MAT_DIR + "/Layers"
PHYS_DIR = "/Game/Tricity_UT/Shared/Physics"
SHARED_MAT_DIR = "/Game/Tricity_UT/Shared/Materials"
WM_MAT = "/Game/Watermills/Materials"
WM_TEX = "/Game/Watermills/Textures"
WM_MESH = "/Game/Watermills/Meshes"

M = 100.0  # UE centimetres per metre
MACRO_TILE_M = 512.0  # Macro tile grouping for fast build & clean culling across 4,032 x 4,032 m

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
tlib = unreal.TricityTerrainEditorLibrary
log = unreal.log


def ensure_dirs():
    for d in (ENV_MAT_DIR, LAYER_INFO_DIR, PHYS_DIR, ASSETS_ROOT, WATER_MESH_DIR, STRUCT_MESH_DIR, ROADS_3D_DIR):
        if not eal.does_directory_exist(d):
            eal.make_directory(d)


class MatBuilder:
    def __init__(self, mat):
        self.mat = mat

    def node(self, cls, x, y, **props):
        e = mel.create_material_expression(self.mat, cls, int(x), int(y))
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def conn(self, src, dst, dst_pin="", src_pin=""):
        mel.connect_material_expressions(src, src_pin, dst, dst_pin)
        return dst

    def c1(self, val, x, y):
        return self.node(unreal.MaterialExpressionConstant, x, y, r=float(val))

    def c3(self, r, g, b, x, y):
        return self.node(unreal.MaterialExpressionConstant3Vector, x, y, constant=unreal.LinearColor(r, g, b, 1.0))

    def sp(self, name, val, x, y):
        return self.node(unreal.MaterialExpressionScalarParameter, x, y,
                         parameter_name=unreal.Name(name), default_value=float(val))

    def vp(self, name, rgba, x, y):
        return self.node(unreal.MaterialExpressionVectorParameter, x, y,
                         parameter_name=unreal.Name(name), default_value=unreal.LinearColor(*rgba))

    def mpc_p(self, mpc, name, x, y):
        return self.node(unreal.MaterialExpressionCollectionParameter, x, y,
                         collection=mpc, parameter_name=unreal.Name(name))

    def mask(self, src, r=False, g=False, b=False, a=False, x=0, y=0, src_pin=""):
        m = self.node(unreal.MaterialExpressionComponentMask, x, y, r=r, g=g, b=b, a=a)
        self.conn(src, m, "", src_pin)
        return m

    def add(self, a, b, x, y, ap="", bp=""):
        n = self.node(unreal.MaterialExpressionAdd, x, y)
        self.conn(a, n, "A", ap)
        self.conn(b, n, "B", bp)
        return n

    def mul(self, a, b, x, y, ap="", bp=""):
        n = self.node(unreal.MaterialExpressionMultiply, x, y)
        self.conn(a, n, "A", ap)
        self.conn(b, n, "B", bp)
        return n

    def div(self, a, b, x, y, ap="", bp=""):
        n = self.node(unreal.MaterialExpressionDivide, x, y)
        self.conn(a, n, "A", ap)
        self.conn(b, n, "B", bp)
        return n

    def lerp(self, a, b, alpha, x, y, ap="", bp="", alp=""):
        n = self.node(unreal.MaterialExpressionLinearInterpolate, x, y)
        self.conn(a, n, "A", ap)
        self.conn(b, n, "B", bp)
        self.conn(alpha, n, "Alpha", alp)
        return n

    def clamp01(self, src, x, y, sp=""):
        n = self.node(unreal.MaterialExpressionClamp, x, y, min_default=0.0, max_default=1.0)
        self.conn(src, n, "", sp)
        return n

    def oneminus(self, src, x, y, sp=""):
        n = self.node(unreal.MaterialExpressionOneMinus, x, y)
        self.conn(src, n, "", sp)
        return n


def _sampler_type_for(tex):
    cs = tex.get_editor_property("compression_settings")
    srgb = bool(tex.get_editor_property("srgb"))
    if cs == unreal.TextureCompressionSettings.TC_NORMALMAP:
        return unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
    if cs == unreal.TextureCompressionSettings.TC_MASKS:
        return unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    if cs == unreal.TextureCompressionSettings.TC_GRAYSCALE:
        return unreal.MaterialSamplerType.SAMPLERTYPE_GRAYSCALE if srgb else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE
    if cs == unreal.TextureCompressionSettings.TC_ALPHA:
        return unreal.MaterialSamplerType.SAMPLERTYPE_ALPHA
    return unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if srgb else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR


def verify_material_compiled(mat, label):
    if isinstance(mat, unreal.Material):
        tlib.bind_material_mpc_parameter_guids(mat)
        mel.recompile_material(mat)
    else:
        mel.update_material_instance(mat)
    stats = mel.get_statistics(mat)
    ps = int(stats.get_editor_property("num_pixel_shader_instructions"))
    vs = int(stats.get_editor_property("num_vertex_shader_instructions"))
    samplers = int(stats.get_editor_property("num_pixel_texture_samples"))
    log(f"[SukhnaLake] Shader OK {label}: VS={vs} PS={ps} TexSamples={samplers}")
    if ps <= 0:
        raise RuntimeError(f"Material {label} failed shader compilation (PS={ps})!")
    eal.save_loaded_asset(mat)
    return {"vs": vs, "ps": ps, "tex_samples": samplers}


def _create_mi(name, parent_path, scalars=None, vectors=None):
    mi_path = f"{ENV_MAT_DIR}/{name}"
    if eal.does_asset_exist(mi_path):
        eal.delete_asset(mi_path)
    parent = unreal.load_asset(parent_path)
    if parent is None:
        raise RuntimeError(f"Missing parent material: {parent_path}")
    mi = tools.create_asset(name, ENV_MAT_DIR, unreal.MaterialInstanceConstant,
                            unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, unreal.Name(k), float(v))
    for k, rgba in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(
            mi, unreal.Name(k), unreal.LinearColor(rgba[0], rgba[1], rgba[2], rgba[3])
        )
    stats = verify_material_compiled(mi, name)
    return mi, stats


# ============================================================================
# 1. Sukhna Lake Water Material Suite (Integrating Imported /Game/Watermills/)
# ============================================================================
def build_sukhna_water_materials(mpc):
    tex_w1 = unreal.load_asset(WM_TEX + "/T_Lake_Waves01_Normals")
    tex_w2 = unreal.load_asset(WM_TEX + "/T_Lake_Waves02_Normals")
    tex_sub = unreal.load_asset(WM_TEX + "/T_Water_Normal_Subtle")
    tex_foam = unreal.load_asset(WM_TEX + "/T_Pond_Foam")
    for name, t in (("T_Lake_Waves01_Normals", tex_w1), ("T_Lake_Waves02_Normals", tex_w2),
                    ("T_Water_Normal_Subtle", tex_sub), ("T_Pond_Foam", tex_foam)):
        if t is None:
            raise RuntimeError(f"Missing imported Watermills texture: {name}")

    # A. Hero Windows SingleLayerWater Master using Watermills wave normals + foam + live MPC weather
    slw_path = ENV_MAT_DIR + "/M_SukhnaLake_SLW"
    mi_slw_path = ENV_MAT_DIR + "/MI_SukhnaLake_SLW"
    if eal.does_asset_exist(mi_slw_path):
        eal.delete_asset(mi_slw_path)
    if eal.does_asset_exist(slw_path):
        eal.delete_asset(slw_path)

    mat = tools.create_asset("M_SukhnaLake_SLW", ENV_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("two_sided", True)
    tlib.set_material_single_layer_water(mat, True)
    b = MatBuilder(mat)

    # VertexColor: R = depth_norm (0..1 over 4.9 m), G = shore_dist_norm (0..1 over 35 m)
    vc = b.node(unreal.MaterialExpressionVertexColor, -1400, -480)
    vc_depth = b.mask(vc, r=True, x=-1160, y=-520)
    vc_shore = b.mask(vc, g=True, x=-1160, y=-400)

    # Seamless world-tiled UVs (compiled UV0 = 1 unit per 20 m across Sukhna basin)
    tc0 = b.node(unreal.MaterialExpressionTextureCoordinate, -1650, 80)
    uv_w1 = b.mul(tc0, b.sp("Wave1Tiling", 1.15, -1480, 140), -1300, 60)
    uv_w2 = b.mul(tc0, b.sp("Wave2Tiling", 2.40, -1480, 280), -1300, 220)
    uv_sub = b.mul(tc0, b.sp("MicroRippleTiling", 5.80, -1480, 420), -1300, 380)
    uv_foam = b.mul(tc0, b.sp("FoamTiling", 4.20, -1480, -240), -1300, -260)

    pan_w1 = b.node(unreal.MaterialExpressionPanner, -1080, 60, speed_x=0.025, speed_y=-0.018)
    b.conn(uv_w1, pan_w1, "Coordinate")
    pan_w2 = b.node(unreal.MaterialExpressionPanner, -1080, 220, speed_x=-0.020, speed_y=0.026)
    b.conn(uv_w2, pan_w2, "Coordinate")
    pan_sub = b.node(unreal.MaterialExpressionPanner, -1080, 380, speed_x=0.048, speed_y=0.032)
    b.conn(uv_sub, pan_sub, "Coordinate")
    pan_foam = b.node(unreal.MaterialExpressionPanner, -1080, -260, speed_x=0.014, speed_y=-0.011)
    b.conn(uv_foam, pan_foam, "Coordinate")

    sn_w1 = b.node(unreal.MaterialExpressionTextureSample, -820, 60,
                   texture=tex_w1, sampler_type=_sampler_type_for(tex_w1))
    b.conn(pan_w1, sn_w1, "UVs")
    sn_w2 = b.node(unreal.MaterialExpressionTextureSample, -820, 220,
                   texture=tex_w2, sampler_type=_sampler_type_for(tex_w2))
    b.conn(pan_w2, sn_w2, "UVs")
    sn_sub = b.node(unreal.MaterialExpressionTextureSample, -820, 380,
                    texture=tex_sub, sampler_type=_sampler_type_for(tex_sub))
    b.conn(pan_sub, sn_sub, "UVs")
    s_foam = b.node(unreal.MaterialExpressionTextureSample, -820, -260,
                    texture=tex_foam, sampler_type=_sampler_type_for(tex_foam))
    b.conn(pan_foam, s_foam, "UVs")

    nrm_big = b.lerp(sn_w1, sn_w2, b.c1(0.5, -620, 160), -500, 120)
    nrm_all = b.lerp(nrm_big, sn_sub, b.c1(0.32, -460, 320), -300, 200)

    # Live MPC_TricityEnvironment wind + rain wave modulation
    mpc_rain = b.mpc_p(mpc, "RainIntensity", -640, 520)
    mpc_wind = b.mpc_p(mpc, "WindIntensity", -640, 620)
    wave_str = b.clamp01(
        b.add(b.sp("BaseWaveStrength", 0.28, -440, 480),
              b.mul(b.add(mpc_rain, mpc_wind, -440, 580), b.c1(0.45, -440, 660), -280, 560),
              -120, 520),
        40, 520,
    )
    nrm_final = b.lerp(b.c3(0.0, 0.0, 1.0, -120, 300), nrm_all, wave_str, 180, 200)

    # Shoreline foam mask (shore_dist_norm < 0.20 modulated by Watermills T_Pond_Foam)
    shore_band = b.oneminus(b.clamp01(b.div(vc_shore, b.sp("ShoreFoamWidth", 0.20, -960, -340), -820, -380), -660, -380), -500, -380)
    foam_tex_r = b.mask(s_foam, r=True, x=-560, y=-240)
    foam_mask = b.clamp01(b.mul(shore_band, b.add(b.c1(0.28, -480, -180), b.mul(foam_tex_r, b.c1(1.35, -480, -240), -360, -240), -220, -240), -80, -320), 60, -320)

    # Shivalik silt-jade shallow -> emerald-slate deep water tint
    col_sh = b.vp("ShallowWaterTint", (0.12, 0.24, 0.19, 1.0), -660, -640)
    col_dp = b.vp("DeepWaterTint", (0.025, 0.095, 0.115, 1.0), -660, -520)
    col_base = b.lerp(col_sh, col_dp, vc_depth, -360, -560)
    col_foam = b.vp("ShoreFoamColor", (0.76, 0.80, 0.78, 1.0), -240, -440)
    col_final = b.lerp(col_base, col_foam, b.mul(foam_mask, b.sp("FoamOpacity", 0.42, -100, -400), 60, -420), 240, -520)

    rgh_water = b.sp("WaterRoughness", 0.045, -100, -80)
    rgh_final = b.lerp(rgh_water, b.c1(0.32, -100, -10), foam_mask, 180, -60)

    mel.connect_material_property(col_final, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rgh_final, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(b.c1(0.58, 180, 50), "", unreal.MaterialProperty.MP_SPECULAR)
    mel.connect_material_property(nrm_final, "", unreal.MaterialProperty.MP_NORMAL)

    # SingleLayerWater scattering & absorption tuned for Sukhna's Himalayan reservoir turbidity
    slw_out = b.node(unreal.MaterialExpressionSingleLayerWaterMaterialOutput, 360, 400)
    b.conn(b.vp("SLW_Scattering", (0.015, 0.036, 0.026, 1.0), 60, 340), slw_out, "ScatteringCoefficients")
    b.conn(b.vp("SLW_Absorption", (0.21, 0.115, 0.155, 1.0), 60, 440), slw_out, "AbsorptionCoefficients")
    b.conn(b.c1(0.38, 120, 540), slw_out, "PhaseG")
    b.conn(b.c1(1.0, 120, 610), slw_out, "ColorScaleBehindWater")

    tlib.set_material_sampler_source_shared_wrap(mat)
    slw_stats = verify_material_compiled(mat, "M_SukhnaLake_SLW")

    mi_slw, mi_slw_stats = _create_mi("MI_SukhnaLake_SLW", slw_path)

    # B. Watermills Native Lake Material Instance (tuned to Sukhna world center & emerald palette)
    mi_wm_lake, mi_wm_stats = _create_mi(
        "MI_SukhnaLake_Watermills", WM_MAT + "/MM_Lake_Cheaper",
        scalars={"Roughness": 0.06, "Lake_Tiling": 0.25, "Master_Intensity": 0.45, "WaterNormal_Intensity": 0.65},
        vectors={
            "Colour": (0.10, 0.24, 0.20, 1.0),
            "ColourDeep": (0.02, 0.08, 0.11, 1.0),
            "LakeCentre": (736949.0, -1123003.0, 5291.0, 1.0),
        },
    )

    # C. Android ES3.1 Mobile Opaque Water Instance (Watermills MM_Water_Opaque, PS=343, 9 samplers!)
    mi_mobile, mi_mob_stats = _create_mi(
        "MI_SukhnaLake_Mobile", WM_MAT + "/MM_Water_Opaque",
        scalars={"Roughness": 0.07, "Fresnel Power": 4.2, "Wave Height": 0.0, "Wave Size": 2.5},
        vectors={
            "Water_Colour_Light": (0.12, 0.25, 0.21, 1.0),
            "Water_Colour_Dark": (0.025, 0.09, 0.12, 1.0),
        },
    )

    # D. Sanctuary Shallow Siltation Margin Instance (Watermills MI_PondScum_Cheaper)
    mi_silt, mi_silt_stats = _create_mi(
        "MI_SukhnaLake_Siltation", WM_MAT + "/MI_PondScum_Cheaper",
        scalars={"Opacity": 0.68, "Roughness": 0.18, "SurfaceMask_Coverage": 0.45, "Base_Algae_Intensity": 0.55},
        vectors={
            "Base_Algae_Tint": (0.14, 0.22, 0.11, 1.0),
            "SurfacePlants_Tint": (0.18, 0.28, 0.13, 1.0),
        },
    )

    # E. Regulator Dam Spillway Waterfall Instance (Watermills MI_Lake_Waterfall_Cheaper)
    mi_spill, mi_spill_stats = _create_mi(
        "MI_SukhnaSpillway_Water", WM_MAT + "/MI_Lake_Waterfall_Cheaper",
        scalars={"Roughness": 0.10, "Master_Speed": 0.85},
        vectors={"Colour": (0.20, 0.34, 0.30, 1.0), "ColourDeep": (0.05, 0.14, 0.16, 1.0)},
    )

    return {
        "mi_slw": mi_slw,
        "mi_watermills": mi_wm_lake,
        "mi_mobile": mi_mobile,
        "mi_silt": mi_silt,
        "mi_spill": mi_spill,
        "shader_stats": {
            "M_SukhnaLake_SLW": slw_stats,
            "MI_SukhnaLake_SLW": mi_slw_stats,
            "MI_SukhnaLake_Watermills": mi_wm_stats,
            "MI_SukhnaLake_Mobile": mi_mob_stats,
            "MI_SukhnaLake_Siltation": mi_silt_stats,
            "MI_SukhnaSpillway_Water": mi_spill_stats,
        },
    }


# ============================================================================
# 2. Macro-Tiled Mesh Merging & StaticMesh Asset Builder
# ============================================================================
def _merge_mesh_dicts_by_macro_tile(tile_layer_items, macro_size_m=MACRO_TILE_M):
    """Merge 128 m tile dicts `(layer_name, mesh_dict)` into `512 m` macro-tiles to cut asset count 10x."""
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


def _build_static_mesh_from_dict(m, asset_path, collide, use_custom_uv=False, uv_scale_m=4.0, reuse_existing=False):
    if reuse_existing and eal.does_asset_exist(asset_path):
        sm = unreal.load_asset(asset_path)
        if sm is not None:
            return sm
    ox, oy = m["origin"]
    buf = unreal.GeometryScriptSimpleMeshBuffers()
    buf.vertices = [unreal.Vector(v[0] * M, -v[1] * M, v[2] * M) for v in m["v"]]
    if use_custom_uv and "uv" in m:
        buf.uv0 = [unreal.Vector2D(u[0], u[1]) for u in m["uv"]]
    else:
        buf.uv0 = [unreal.Vector2D((v[0] + ox) / uv_scale_m, -(v[1] + oy) / uv_scale_m) for v in m["v"]]
    buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in m["t"]]
    if "vc" in m and len(m["vc"]) == len(m["v"]):
        buf.vertex_colors = [unreal.LinearColor(c[0], c[1], c[2], c[3]) for c in m["vc"]]

    mesh = unreal.DynamicMesh()
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, buf)

    if "vc" in m and len(m["vc"]) == len(m["v"]):
        try:
            cols = [unreal.LinearColor(c[0], c[1], c[2], c[3]) for c in m["vc"]]
            col_list = unreal.GeometryScript_List.convert_array_to_color_list(cols)
            unreal.GeometryScript_VertexColors.set_mesh_per_vertex_colors(mesh, col_list)
        except Exception as exc:
            unreal.log_warning(f"[SukhnaLake] VertexColor bake fallback on {asset_path}: {exc}")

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
            # Toggle False -> True to force UE 5.3 Chaos TriMesh physics rebuild (True alone early-outs!)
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


def _load_existing_layer_infos(mat_reg):
    layer_infos = []
    for layer in mat_reg["layers"]:
        lname = layer["layer_name"]
        pm = unreal.load_asset(layer["physical_material"])
        li = tlib.create_or_load_layer_info(LAYER_INFO_DIR, lname, False, pm)
        if li is None:
            raise RuntimeError(f"Missing LayerInfo for {lname}")
        layer_infos.append(li)
    return layer_infos


# ============================================================================
# 3. Prop Catalog (Verified local meshes + exact bbox-calibrated pivot offsets!)
# ============================================================================
SUKHNA_PROP_SPECS = {
    # Promenade street furniture (verified in /Game/AutomotiveBridgeScene & TMSportsEquipmentPack2)
    "prom_railing": {
        "mesh": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_RailTopSection",
        "z_off_cm": 33.0, "yaw_off_deg": 0.0, "scale_mul": 1.0, "collide": True, "shadow": True, "cull_m": 450,
    },
    "prom_lamp": {
        "mesh": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_Lamp",
        "z_off_cm": 0.0, "yaw_off_deg": 0.0, "scale_mul": 1.0, "collide": True, "shadow": True, "cull_m": 600,
    },
    "prom_bench": {
        "mesh": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_ConcreteBench",
        "z_off_cm": 0.0, "yaw_off_deg": 90.0, "scale_mul": 1.0, "collide": True, "shadow": True, "cull_m": 380,
    },
    "prom_trashcan": {
        "mesh": "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_Trashcan",
        "z_off_cm": 0.0, "yaw_off_deg": 0.0, "scale_mul": 1.0, "collide": True, "shadow": True, "cull_m": 300,
    },
    "water_fountain": {
        "mesh": "/Game/TMSportsEquipmentPack2/SportsEquipment/meshes/Waterfountain01/SM_Waterfountain01",
        "z_off_cm": 0.0, "yaw_off_deg": 0.0, "scale_mul": 1.0, "collide": True, "shadow": True, "cull_m": 350,
    },
    # Natural North/East Wildlife Sanctuary & Shoe Island Boulders (imported /Game/Watermills/ 6-LOD rocks!)
    "shore_rock_01": {
        "mesh": WM_MESH + "/SM_Rocks_001",
        "z_off_cm": 42.0, "yaw_off_deg": 0.0, "scale_mul": 0.95, "collide": True, "shadow": True, "cull_m": 700,
    },
    "shore_rock_02": {
        "mesh": WM_MESH + "/SM_Rocks_002",
        "z_off_cm": -15.0, "yaw_off_deg": 0.0, "scale_mul": 0.45, "collide": True, "shadow": True, "cull_m": 750,
    },
    "shore_river_rock": {
        "mesh": WM_MESH + "/SM_River_Rock",
        "z_off_cm": -10.0, "yaw_off_deg": 0.0, "scale_mul": 0.90, "collide": True, "shadow": True, "cull_m": 700,
    },
    "shore_boulder": {
        "mesh": WM_MESH + "/SM_BouldergGround",
        "z_off_cm": -25.0, "yaw_off_deg": 0.0, "scale_mul": 0.45, "collide": True, "shadow": True, "cull_m": 750,
    },
}


def _pick_sarovar_path_drive_start(lanes_data, roads_list):
    """Pick a smooth 3D lane on Sarovar Path / Uttar Marg approaching Sukhna Lake Complex."""
    name_by_road = {r["id"]: (r.get("name") or "") for r in roads_list}
    cands = []
    for l in lanes_data["lanes"]:
        rname = name_by_road.get(l["road"], "")
        pts = l["points"]
        if len(pts) < 5:
            continue
        # Restrict to scenic lakefront approach corridor (SW complex + Sarovar Path + Uttar Marg)
        in_pts = [p for p in pts if 6100.0 <= p[0] <= 7600.0 and 10300.0 <= p[1] <= 11850.0]
        if len(in_pts) < 4:
            continue
        L_in = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(in_pts, in_pts[1:]))
        is_sarovar = 1 if ("Sarovar" in rname or "Uttar" in rname) else 0
        cands.append((is_sarovar, L_in, rname, l, in_pts))
    cands.sort(key=lambda x: (x[0], x[1]), reverse=True)
    _, L_in, rname, lane, ipts = cands[0]
    a, b = ipts[0], ipts[1]
    yaw_enu = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    return lane, rname, a, yaw_enu, ipts, L_in


# ============================================================================
# 4. Isolated Sukhna Lake Map Assembly
# ============================================================================
def build_sukhna_map(mi_landscape, layer_infos, water_mats):
    if eal.does_asset_exist(SUKHNA_MAP):
        eal.delete_asset(SUKHNA_MAP)
    if not level_sub.new_level_from_template(SUKHNA_MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("Failed to create " + SUKHNA_MAP)

    for a in list(actors_sub.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            actors_sub.destroy_actor(a)

    # 1. Environment Director compatible Sky / Sun / Atmosphere / Clouds / Fog / PostProcess
    cloud_mi = unreal.load_asset(ENV_MAT_DIR + "/MI_TricityVolumetricCloud") if eal.does_asset_exist(ENV_MAT_DIR + "/MI_TricityVolumetricCloud") else None
    sun = sky = atmos = cloud = fog = None
    for a in actors_sub.get_all_level_actors():
        if isinstance(a, unreal.DirectionalLight):
            sun = a
        elif isinstance(a, unreal.SkyLight):
            sky = a
        elif isinstance(a, unreal.SkyAtmosphere):
            atmos = a
        elif isinstance(a, unreal.VolumetricCloud):
            cloud = a
        elif isinstance(a, unreal.ExponentialHeightFog):
            fog = a

    if sun:
        # Scenic late-morning Himalayan sun grazing Shivalik foothills across the lake
        sun.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-38.0, yaw=132.0), False)
        c = sun.light_component
        c.set_editor_property("intensity", 10.5)
        c.set_editor_property("use_temperature", True)
        c.set_editor_property("temperature", 5650.0)
        c.set_editor_property("atmosphere_sun_light", True)
        c.set_editor_property("dynamic_shadow_distance_movable_light", 35000.0)
        c.set_editor_property("dynamic_shadow_cascades", 4)
    if sky:
        c = sky.light_component
        c.set_editor_property("intensity", 1.10)
        c.set_editor_property("real_time_capture", False)
        c.set_editor_property("lower_hemisphere_is_black", True)
        c.set_editor_property("lower_hemisphere_color", unreal.LinearColor(0.08, 0.10, 0.09, 1.0))
    if atmos:
        c = atmos.get_component_by_class(unreal.SkyAtmosphereComponent)
        if c:
            c.set_editor_property("rayleigh_scattering_scale", 0.0331)
            c.set_editor_property("mie_scattering_scale", 0.0042)
            c.set_editor_property("ground_albedo", unreal.Color(102, 114, 96, 255))
    if cloud and cloud_mi:
        c = cloud.get_component_by_class(unreal.VolumetricCloudComponent)
        if c:
            c.set_editor_property("layer_bottom_altitude", 5.0)
            c.set_editor_property("layer_height", 8.5)
            c.set_editor_property("material", cloud_mi)
    if fog:
        c = fog.component
        c.set_editor_property("fog_density", 0.0008)
        c.set_editor_property("fog_height_falloff", 0.18)
        c.set_editor_property("start_distance", 12000.0)
        c.set_editor_property("fog_max_opacity", 0.45)
        c.set_editor_property("enable_volumetric_fog", False)

    ppv = actors_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(736949.0, -1123003.0, 6000.0))
    ppv.set_actor_label("SUKHNA_PostProcessVolume_BoundedExposure")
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

    # 2. Import Native 2017 x 2017 Sukhna Lake + Shivalik Foothills ALandscape (4,032 x 4,032 m @ 2 m/quad)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    manifest_path = str(COMPILED / "terrain_manifest.json")
    ls = tlib.import_landscape_from_manifest(
        world, manifest_path, mi_landscape, layer_infos, "SUKHNA_Landscape_Shivalik", True
    )
    if ls is None:
        raise RuntimeError("ImportLandscapeFromManifest failed for Sukhna Lake!")
    ls.set_folder_path("Terrain")

    counts = {
        "water_lake_meshes": 0, "water_silt_meshes": 0,
        "structure_meshes": 0, "road_meshes": 0, "buildings": 0,
        "prop_actors": 0, "prop_hism_comps": 0, "prop_instances": 0,
        "veg_actors": 0, "veg_hism_comps": 0, "veg_instances": 0,
    }

    # 3. Spawn Macro-Tiled Sukhna Lake Water Surface (MI_SukhnaLake_SLW) & Sanctuary Siltation (MI_SukhnaLake_Siltation)
    wb_reg = json.loads((COMPILED / "waterbody_registry.json").read_text(encoding="utf-8"))
    for wb in wb_reg["waterbodies"]:
        wb_id = wb["id"]
        wdir = COMPILED / wb["rendering"]["mesh_dir"]
        if not wdir.exists():
            continue
        is_silt = (wb_id == "wb_sukhna_siltation")
        wmat = water_mats["mi_silt"] if is_silt else water_mats["mi_slw"]
        raw_items = []
        all_xs, all_ys, all_zs = [], [], []
        for wf in sorted(wdir.glob("T_*.json")):
            m = json.loads(wf.read_text(encoding="utf-8"))
            if not m.get("t"):
                continue
            ox, oy = m["origin"]
            for v in m["v"]:
                all_xs.append(v[0] + ox)
                all_ys.append(v[1] + oy)
                all_zs.append(v[2])
            raw_items.append((wb_id, m))

        for _, mid, md in _merge_mesh_dicts_by_macro_tile(raw_items, MACRO_TILE_M):
            asset_path = f"{WATER_MESH_DIR}/SM_{wb_id}_{mid}"
            sm = _build_static_mesh_from_dict(md, asset_path, collide=False, use_custom_uv=True, reuse_existing=True)
            ox, oy = md["origin"]
            a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
            a.set_actor_label(f"SUKHNA_Water_{wb_id}_{mid}")
            a.set_folder_path("Hydrology/Siltation" if is_silt else "Hydrology/LakeWater")
            a.static_mesh_component.set_material(0, wmat)
            a.static_mesh_component.set_collision_profile_name("NoCollision")
            a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            a.static_mesh_component.set_editor_property("cast_shadow", False)
            if is_silt:
                counts["water_silt_meshes"] += 1
            else:
                counts["water_lake_meshes"] += 1

        if wb["gameplay"]["spawn_water_volume"] and all_xs:
            cx_w = 0.5 * (min(all_xs) + max(all_xs))
            cy_w = 0.5 * (min(all_ys) + max(all_ys))
            cz_w = 52.91 - 2.4
            tb = actors_sub.spawn_actor_from_class(
                unreal.TriggerBox, unreal.Vector(cx_w * M, -cy_w * M, cz_w * M), unreal.Rotator()
            )
            tb.set_actor_label("SUKHNA_WaterVolume_Lake")
            tb.set_folder_path("Hydrology/Volumes")
            tb.set_editor_property("tags", [unreal.Name("TricityWaterVolume"), unreal.Name(wb_id)])
            box_c = tb.get_component_by_class(unreal.BoxComponent)
            if box_c:
                box_c.set_box_extent(unreal.Vector(
                    0.5 * (max(all_xs) - min(all_xs)) * M,
                    0.5 * (max(all_ys) - min(all_ys)) * M,
                    300.0,
                ))
                box_c.set_collision_profile_name("OverlapAllDynamic")

    # 4. Spawn Macro-Tiled Sukhna Architectural Detailing Structures (Promenade, Bund Wall, Piers, Stairs, Dam, Garden)
    struct_mats = {
        "promenade_deck": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", ENV_MAT_DIR + "/MI_Env_Footpath"]),
        "bund_wall": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", WM_MAT + "/MM_Foundation"]),
        "embankment_stairs": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", ENV_MAT_DIR + "/MI_Env_Kerb"]),
        "pier_deck": _load_first_mat([WM_MAT + "/MM_WoodenBeam", ENV_MAT_DIR + "/MI_Env_Pavement"]),
        "pier_support": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", WM_MAT + "/MM_Foundation"]),
        "regulator_dam": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", ENV_MAT_DIR + "/MI_Env_Pavement"]),
        "garden_terrace": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", ENV_MAT_DIR + "/MI_Env_Footpath"]),
    }
    raw_structs = []
    for sf in sorted((COMPILED / "sukhna_structures").glob("T_*.json")):
        sdata = json.loads(sf.read_text(encoding="utf-8"))
        for lname, m in sorted(sdata.items()):
            if m.get("t"):
                raw_structs.append((lname, m))

    for lname, mid, md in _merge_mesh_dicts_by_macro_tile(raw_structs, MACRO_TILE_M):
        asset_path = f"{STRUCT_MESH_DIR}/SM_Sukhna_{lname}_{mid}"
        sm = _build_static_mesh_from_dict(md, asset_path, collide=True, use_custom_uv=False, uv_scale_m=3.5, reuse_existing=True)
        ox, oy = md["origin"]
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"SUKHNA_Struct_{lname}_{mid}")
        a.set_folder_path("SukhnaDetailing/" + lname)
        if struct_mats.get(lname):
            a.static_mesh_component.set_material(0, struct_mats[lname])
        counts["structure_meshes"] += 1

    # 5. Spawn Macro-Tiled 3D Roads V2 across the entire 4x4 km Sukhna basin (Sarovar Path, Uttar Marg, Vigyan Path, etc.)
    road_mats = {
        "asphalt": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Asphalt", SHARED_MAT_DIR + "/MI_Road_Asphalt"]),
        "bridge_deck": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Asphalt", SHARED_MAT_DIR + "/MI_Road_Asphalt"]),
        "marking": _load_first_mat([ENV_MAT_DIR + "/MI_Env_RoadMarking", SHARED_MAT_DIR + "/MI_Road_Marking"]),
        "kerb": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", SHARED_MAT_DIR + "/MI_Road_Kerb"]),
        "pavement": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", SHARED_MAT_DIR + "/MI_Road_Pavement"]),
        "footpath": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Footpath", SHARED_MAT_DIR + "/MI_Road_Footpath"]),
        "bridge_parapet": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", SHARED_MAT_DIR + "/MI_Road_Kerb"]),
        "bridge_pier": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", SHARED_MAT_DIR + "/MI_Road_Pavement"]),
        "retaining_wall": _load_first_mat([WM_MAT + "/MM_Foundation", ENV_MAT_DIR + "/MI_Env_Pavement"]),
    }
    colliding_road_layers = {"asphalt", "bridge_deck", "bridge_parapet", "bridge_pier",
                             "retaining_wall", "kerb", "pavement", "footpath"}
    raw_roads = []
    for rf in sorted((COMPILED / "roads_v2_3d").glob("T_*.json")):
        rdata = json.loads(rf.read_text(encoding="utf-8"))
        for lname, m in sorted(rdata.items()):
            if m.get("t"):
                raw_roads.append((lname, m))

    for lname, mid, md in _merge_mesh_dicts_by_macro_tile(raw_roads, MACRO_TILE_M):
        collide = lname in colliding_road_layers
        asset_path = f"{ROADS_3D_DIR}/SM_Road_{lname}_{mid}"
        sm = _build_static_mesh_from_dict(md, asset_path, collide=collide, use_custom_uv=False, uv_scale_m=4.0, reuse_existing=True)
        ox, oy = md["origin"]
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"SUKHNA_Road3D_{lname}_{mid}")
        a.set_folder_path("Roads3D/" + lname)
        if road_mats.get(lname):
            a.static_mesh_component.set_material(0, road_mats[lname])
        if not collide:
            a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        counts["road_meshes"] += 1

    # 6. Spawn All 262 Plinth-Grounded OSM Buildings (Chef Lakeview, Lake Club, Watch Tower, Sectors 1/4/5/6/26)
    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
    mat_bldg = _load_first_mat([ENV_MAT_DIR + "/MI_Env_BuildingPlaster", SHARED_MAT_DIR + "/MI_Greybox_Residential"])
    mat_plinth = _load_first_mat([WM_MAT + "/MM_Foundation", ENV_MAT_DIR + "/MI_Env_Kerb"])

    for b in json.loads((COMPILED / "buildings_3d.json").read_text(encoding="utf-8")):
        f = b.get("foundation")
        if not f:
            continue
        o = b["obb"]
        yaw_ue = -o["yaw_deg"]
        p_h = max(0.4, f["plinth_height_m"])
        p_mid_z = f["z_plinth_bottom_m"] + p_h * 0.5
        pl = actors_sub.spawn_actor_from_object(
            cube, unreal.Vector(o["cx"] * M, -o["cy"] * M, p_mid_z * M),
            unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw_ue),
        )
        pl.set_actor_scale3d(unreal.Vector(o["length"] + 0.3, o["width"] + 0.3, p_h))
        pl.set_actor_label(f"SUKHNA_Plinth_{b['id']}")
        pl.set_folder_path("Buildings/Plinths")
        pl.static_mesh_component.set_material(0, mat_plinth)

        b_mid_z = f["z_floor_m"] + b["height_m"] * 0.5
        ba = actors_sub.spawn_actor_from_object(
            cube, unreal.Vector(o["cx"] * M, -o["cy"] * M, b_mid_z * M),
            unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw_ue),
        )
        ba.set_actor_scale3d(unreal.Vector(o["length"], o["width"], b["height_m"]))
        ba.set_actor_label(f"SUKHNA_Bldg_{b['id']}")
        ba.set_folder_path("Buildings/Structures")
        ba.static_mesh_component.set_material(0, mat_bldg)
        counts["buildings"] += 1

    # 7. Spawn Macro-Grouped HISM Promenade Street Furniture & Watermills Shoreline Boulders (1,001 props)
    loaded_props = {}
    for pid, spec in SUKHNA_PROP_SPECS.items():
        sm = unreal.load_asset(spec["mesh"])
        if sm is None:
            raise RuntimeError(f"Verified prop mesh missing: {spec['mesh']}")
        loaded_props[pid] = sm

    macro_props = defaultdict(lambda: defaultdict(list))
    for pf in sorted((COMPILED / "sukhna_props").glob("T_*.json")):
        pdata = json.loads(pf.read_text(encoding="utf-8"))
        for pid, insts in pdata["props"].items():
            if pid not in loaded_props:
                continue
            for it in insts:
                mx = int(math.floor(it["x"] / MACRO_TILE_M))
                my = int(math.floor(it["y"] / MACRO_TILE_M))
                macro_props[(mx, my)][pid].append(it)

    for (mx, my) in sorted(macro_props):
        actor, root_h = spawn_hism_container_actor(world, f"SUKHNA_PropsHISM_M_{mx}_{my}", "SukhnaDetailing/PropsHISM")
        counts["prop_actors"] += 1
        for pid, insts in sorted(macro_props[(mx, my)].items()):
            spec = SUKHNA_PROP_SPECS[pid]
            tfs = []
            for it in insts:
                sc = it["scale"] * spec["scale_mul"]
                yaw_ue = -it["yaw"] + spec["yaw_off_deg"]
                tfs.append(unreal.Transform(
                    location=unreal.Vector(it["x"] * M, -it["y"] * M, it["z"] * M + spec["z_off_cm"] * sc),
                    rotation=unreal.Rotator(roll=it["roll"], pitch=it["pitch"], yaw=yaw_ue),
                    scale=unreal.Vector(sc, sc, sc),
                ))
            n_add = add_hism_instances(
                actor, root_h, f"HISM_{pid}", loaded_props[pid], tfs,
                enable_collision=spec["collide"], cast_shadow=spec["shadow"],
                start_cull_cm=0, end_cull_cm=int(spec["cull_m"] * M),
            )
            counts["prop_hism_comps"] += 1
            counts["prop_instances"] += n_add

    # 8. Spawn Macro-Grouped HISM Vegetation (20,413 Shivalik foothills, Wildlife Sanctuary, Park & Shoreline plants!)
    veg_reg = json.loads((COMPILED / "vegetation_registry.json").read_text(encoding="utf-8"))
    sp_by_id = {s["id"]: s for s in veg_reg["species_catalog"]}
    loaded_veg = {}
    for sid, sp in sp_by_id.items():
        if sp["platform_rules"]["windows_enabled"]:
            sm = unreal.load_asset(sp["mesh_path"])
            if sm is None:
                raise RuntimeError(f"Verified vegetation mesh missing: {sp['mesh_path']}")
            loaded_veg[sid] = sm

    macro_veg = defaultdict(lambda: defaultdict(list))
    for vf in sorted((COMPILED / "vegetation_tiles").glob("T_*.json")):
        vdata = json.loads(vf.read_text(encoding="utf-8"))
        for sid, insts in vdata["species"].items():
            if sid not in loaded_veg:
                continue
            for it in insts:
                mx = int(math.floor(it["x"] / MACRO_TILE_M))
                my = int(math.floor(it["y"] / MACRO_TILE_M))
                macro_veg[(mx, my)][sid].append(it)

    for (mx, my) in sorted(macro_veg):
        actor, root_h = spawn_hism_container_actor(world, f"SUKHNA_VegHISM_M_{mx}_{my}", "Vegetation/HISM")
        counts["veg_actors"] += 1
        for sid, insts in sorted(macro_veg[(mx, my)].items()):
            sp = sp_by_id[sid]
            pr = sp["platform_rules"]
            enable_coll = (sp["collision_policy"] != "NO_COLLISION")
            # Long vista draw distance for Shivalik forest trees visible across the 2.2 km lake!
            is_tree = str(sp.get("stratum", "")).startswith("tree") or sid.startswith("tree_")
            cull_m = max(int(pr["cull_distance_win_m"]), 2200 if is_tree else 260)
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
                enable_collision=enable_coll, cast_shadow=bool(pr["cast_shadow_win"]),
                start_cull_cm=0, end_cull_cm=int(cull_m * M),
            )
            counts["veg_hism_comps"] += 1
            counts["veg_instances"] += n_add

    # 9. PlayerStart on Sarovar Path overlooking Sukhna Lake Complex + BP_TricityLabGameMode
    lanes_data = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))
    roads_doc = json.loads((COMPILED / "roads.json").read_text(encoding="utf-8"))
    roads_list = roads_doc.get("roads", []) if isinstance(roads_doc, dict) else roads_doc
    lane, road_name, start_xyz, yaw_enu, drive_pts, drive_len = _pick_sarovar_path_drive_start(lanes_data, roads_list)
    ps = actors_sub.spawn_actor_from_class(
        unreal.PlayerStart,
        unreal.Vector(start_xyz[0] * M, -start_xyz[1] * M, (start_xyz[2] + 0.90) * M),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=-yaw_enu),
    )
    ps.set_actor_label("SUKHNA_PlayerStart_" + lane["id"].replace(":", "_"))

    gm = unreal.load_asset(GM_BP)
    if gm is None:
        raise RuntimeError(f"Missing {GM_BP}")
    ws = world.get_world_settings()
    ws.set_editor_property("default_game_mode", gm.generated_class())

    # Save level and packages
    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log(f"[SukhnaLake] Saved {SUKHNA_MAP}: {json.dumps(counts)}")

    # 10. Automated Collision & Elevation Verification Audit (T-SUKHNA-01..06)
    provider = TerrainElevationProvider.from_dir(COMPILED)
    audit = run_sukhna_collision_audit(world, provider)
    return {
        "map": SUKHNA_MAP,
        "landscape_actor": ls.get_actor_label(),
        "counts": counts,
        "start_road": road_name,
        "start_lane": lane["id"],
        "start_local_m": start_xyz,
        "start_yaw_enu_deg": round(yaw_enu, 2),
        "drive_path_points": drive_pts,
        "drive_path_length_m": round(drive_len, 2),
        "collision_audit": audit,
    }


def _trace_down(world, x_cm, y_cm, z0_cm, z1_cm):
    res = tlib.trace_vertical_down(world, x_cm, y_cm, z0_cm, z1_cm)
    if res is None:
        return False, 0.0, "", "", ""
    if len(res) == 4:
        return True, float(res[0]), str(res[1]), str(res[2]), str(res[3])
    return bool(res[0]), float(res[1]), str(res[2]), str(res[3]), str(res[4])


def run_sukhna_collision_audit(world, provider):
    rng = random.Random(2026)

    # A. 200 3D Road asphalt traces (zero Landscape poke-throughs!)
    asphalt_pts = []
    for rf in sorted((COMPILED / "roads_v2_3d").glob("T_*.json")):
        rdata = json.loads(rf.read_text(encoding="utf-8"))
        m = rdata.get("asphalt")
        if not m or not m.get("t"):
            continue
        ox, oy = m["origin"]
        for t in m["t"][::max(1, len(m["t"]) // 6)]:
            cx = (m["v"][t[0]][0] + m["v"][t[1]][0] + m["v"][t[2]][0]) / 3.0 + ox
            cy = (m["v"][t[0]][1] + m["v"][t[1]][1] + m["v"][t[2]][1]) / 3.0 + oy
            cz = (m["v"][t[0]][2] + m["v"][t[1]][2] + m["v"][t[2]][2]) / 3.0
            if provider.x_min + 20 < cx < provider.x_max - 20 and provider.y_min + 20 < cy < provider.y_max - 20:
                asphalt_pts.append((cx, cy, cz))

    road_hits = road_misses = poke_throughs = 0
    road_errs = []
    for x, y, ez in rng.sample(asphalt_pts, min(200, len(asphalt_pts))):
        hit, hz_cm, lbl, cls, _ = _trace_down(world, x * M, -y * M, (ez + 15.0) * M, (ez - 15.0) * M)
        if not hit:
            road_misses += 1
        elif "Landscape" in cls or "Landscape" in lbl:
            poke_throughs += 1
        elif "Road3D" in lbl or abs(hz_cm / M - ez) < 0.30:
            road_hits += 1
            road_errs.append(abs(hz_cm / M - ez))
        else:
            road_misses += 1

    # B. 200 Open Landscape + Shivalik foothills traces
    excl = (COMPILED / "weightmaps" / "VegetationExclusionMask.r8").read_bytes()
    w, h = provider.width, provider.height
    open_cells = [(c, r) for r in range(16, h - 16, 16) for c in range(16, w - 16, 16) if excl[r * w + c] == 0]
    ls_hits = ls_misses = 0
    ls_errs = []
    pms = set()
    shivalik_max_hit_m = -999.0
    for c, r in rng.sample(open_cells, min(200, len(open_cells))):
        x = provider.x_min + c * provider.spacing_m + 0.37
        y = provider.y_max - r * provider.spacing_m - 0.29
        ez = provider.quantized_height_m(x, y)
        hit, hz_cm, lbl, cls, pm = _trace_down(world, x * M, -y * M, (ez + 25.0) * M, (ez - 25.0) * M)
        if hit and ("VegHISM" in lbl or "PropsHISM" in lbl):
            hit, hz_cm, lbl, cls, pm = _trace_down(world, x * M, -y * M, (ez + 0.6) * M, (ez - 2.0) * M)
        if hit and ("Landscape" in cls or "Landscape" in lbl):
            ls_hits += 1
            ls_errs.append(abs(hz_cm / M - ez))
            shivalik_max_hit_m = max(shivalik_max_hit_m, hz_cm / M)
            if pm:
                pms.add(pm)
        else:
            ls_misses += 1

    # C. 80 Carved Lakebed traces (verify water mesh is non-blocking & lakebed catches below 52.91 m)
    bed_hits = bed_misses = 0
    bed_min_z = 999.0
    bed_pts = []
    for wf in sorted((COMPILED / "water_meshes" / "wb_sukhna_lake").glob("T_*.json")):
        m = json.loads(wf.read_text(encoding="utf-8"))
        ox, oy = m["origin"]
        for v in m["v"][::max(1, len(m["v"]) // 4)]:
            x, y, zw = v[0] + ox, v[1] + oy, v[2]
            eb = provider.quantized_height_m(x, y)
            if eb < zw - 0.3:
                bed_pts.append((x, y, zw, eb))
    for x, y, zw, eb in rng.sample(bed_pts, min(80, len(bed_pts))):
        hit, hz_cm, lbl, cls, _ = _trace_down(world, x * M, -y * M, (zw + 1.0) * M, (eb - 3.0) * M)
        if hit and ("Landscape" in cls or "Landscape" in lbl) and (hz_cm / M) < zw:
            bed_hits += 1
            bed_min_z = min(bed_min_z, hz_cm / M)
        elif hit and ("pier" in lbl.lower() or "bund" in lbl.lower()):
            continue
        else:
            bed_misses += 1

    # D. Shoe Island traces (verified OSM way/360445772 centroid at 6794.1, 11600.7)
    shoe_hits = 0
    shoe_max_z = -999.0
    for dx in (-14, 0, 14):
        for dy in (-10, 0, 10):
            x, y = 6794.1 + dx, 11600.7 + dy
            hit, hz_cm, lbl, cls, _ = _trace_down(world, x * M, -y * M, 70.0 * M, 45.0 * M)
            if hit and (hz_cm / M) > 54.0:
                shoe_hits += 1
                shoe_max_z = max(shoe_max_z, hz_cm / M)

    # E. Promenade deck & bund wall traces
    prom_pts = []
    for sf in sorted((COMPILED / "sukhna_structures").glob("T_*.json")):
        sdata = json.loads(sf.read_text(encoding="utf-8"))
        m = sdata.get("promenade_deck")
        if not m or not m.get("t"):
            continue
        ox, oy = m["origin"]
        for t in m["t"][::max(1, len(m["t"]) // 6)]:
            cx = (m["v"][t[0]][0] + m["v"][t[1]][0] + m["v"][t[2]][0]) / 3.0 + ox
            cy = (m["v"][t[0]][1] + m["v"][t[1]][1] + m["v"][t[2]][1]) / 3.0 + oy
            cz = (m["v"][t[0]][2] + m["v"][t[1]][2] + m["v"][t[2]][2]) / 3.0
            prom_pts.append((cx, cy, cz))
    prom_hits = prom_misses = 0
    for x, y, ez in rng.sample(prom_pts, min(50, len(prom_pts))):
        hit, hz_cm, lbl, cls, _ = _trace_down(world, x * M, -y * M, (ez + 10.0) * M, (ez - 5.0) * M)
        if hit and ("promenade_deck" in lbl or "Struct" in lbl or "PropsHISM" in lbl) and abs(hz_cm / M - ez) < 2.8:
            prom_hits += 1
        else:
            prom_misses += 1

    audit = {
        "asphalt_traces": min(200, len(asphalt_pts)),
        "asphalt_hits": road_hits,
        "asphalt_misses": road_misses,
        "landscape_poke_throughs": poke_throughs,
        "asphalt_max_err_m": round(max(road_errs), 4) if road_errs else None,
        "landscape_hits": ls_hits,
        "landscape_misses": ls_misses,
        "landscape_max_err_m": round(max(ls_errs), 4) if ls_errs else None,
        "landscape_mean_err_m": round(sum(ls_errs) / len(ls_errs), 5) if ls_errs else None,
        "shivalik_max_hit_z_m": round(shivalik_max_hit_m, 2),
        "physical_materials_hit": sorted(pms),
        "lakebed_hits_below_water": bed_hits,
        "lakebed_misses": bed_misses,
        "lakebed_deepest_hit_z_m": round(bed_min_z, 3) if bed_hits else None,
        "shoe_island_hits_above_54m": shoe_hits,
        "shoe_island_max_z_m": round(shoe_max_z, 3) if shoe_hits else None,
        "promenade_hits": prom_hits,
        "promenade_misses": prom_misses,
    }
    log("[SukhnaLake] COLLISION AUDIT: " + json.dumps(audit))
    return audit


def main():
    ensure_dirs()
    if os.environ.get("TRICITY_AUDIT_ONLY") == "1":
        if not level_sub.load_level(SUKHNA_MAP):
            raise RuntimeError(f"Failed to load saved {SUKHNA_MAP}")
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        if os.environ.get("TRICITY_COOK_COLLISION") == "1":
            sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
            fixed_sms = set()
            for a in actors_sub.get_all_level_actors():
                lbl = a.get_actor_label()
                if not ("SUKHNA_Road3D_" in lbl or "SUKHNA_Struct_" in lbl):
                    continue
                if "_marking_" in lbl:
                    continue
                comp = a.static_mesh_component
                sm = comp.static_mesh if comp else None
                if sm is None:
                    continue
                path_n = sm.get_path_name()
                if path_n not in fixed_sms:
                    bs = sm.get_editor_property("body_setup")
                    if bs is not None:
                        bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
                        bs.set_editor_property("double_sided_geometry", True)
                    sm_sub.enable_section_collision(sm, False, 0, 0)
                    sm_sub.enable_section_collision(sm, True, 0, 0)
                    eal.save_loaded_asset(sm)
                    fixed_sms.add(path_n)
                comp.set_static_mesh(None)
                comp.set_static_mesh(sm)
            level_sub.save_current_level()
            unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
            log(f"[SukhnaLake] Re-cooked ComplexAsSimple Chaos TriMesh collision on {len(fixed_sms)} StaticMeshes & saved level")
        if os.environ.get("TRICITY_POLISH") == "1":
            sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
            mat_pave = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", ENV_MAT_DIR + "/MI_Env_Footpath"])
            mat_kerb = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", SHARED_MAT_DIR + "/MI_Road_Kerb"])
            n_water = n_struct = n_hism_lod = 0
            fixed_water_sms = set()
            for a in actors_sub.get_all_level_actors():
                lbl = a.get_actor_label()
                if "SUKHNA_Water_" in lbl:
                    comp = a.static_mesh_component
                    if comp:
                        comp.set_collision_profile_name("NoCollision")
                        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                        sm = comp.static_mesh
                        if sm and sm.get_path_name() not in fixed_water_sms:
                            sm_sub.enable_section_collision(sm, False, 0, 0)
                            eal.save_loaded_asset(sm)
                            fixed_water_sms.add(sm.get_path_name())
                        comp.set_static_mesh(None)
                        comp.set_static_mesh(sm)
                        n_water += 1
                elif "SUKHNA_Struct_" in lbl:
                    comp = a.static_mesh_component
                    if comp:
                        if any(k in lbl for k in ("promenade_deck", "embankment_stairs", "garden_terrace")):
                            comp.set_material(0, mat_pave)
                            n_struct += 1
                        elif any(k in lbl for k in ("bund_wall", "regulator_dam", "pier_support")):
                            comp.set_material(0, mat_kerb)
                            n_struct += 1
                elif "SUKHNA_VegHISM_" in lbl:
                    for hc in a.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
                        sm = hc.static_mesh
                        if sm is None:
                            continue
                        n_lods = sm_sub.get_lod_count(sm)
                        last_tris = sm.get_num_triangles(n_lods - 1) if n_lods > 0 else 9999
                        if n_lods >= 3 and last_tris < 250:
                            # Clamp out broken 40-tri octahedron LOD4 impostor -> use lush leafy LOD2 (1-based=3)
                            hc.set_editor_property("forced_lod_model", min(3, n_lods - 1))
                            n_hism_lod += 1
                elif isinstance(a, unreal.SkyLight):
                    c = a.light_component
                    c.set_editor_property("intensity", 1.55)
                    c.set_editor_property("real_time_capture", True)
                    c.set_editor_property("lower_hemisphere_is_black", False)
                    c.set_editor_property("lower_hemisphere_color", unreal.LinearColor(0.14, 0.17, 0.12, 1.0))
                elif isinstance(a, unreal.DirectionalLight):
                    a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-42.0, yaw=128.0), False)
                    c = a.light_component
                    c.set_editor_property("intensity", 11.0)
                    c.set_editor_property("temperature", 5850.0)
                elif isinstance(a, unreal.VolumetricCloud):
                    c = a.get_component_by_class(unreal.VolumetricCloudComponent)
                    if c:
                        c.set_editor_property("layer_bottom_altitude", 8.5)
                        c.set_editor_property("layer_height", 5.5)
                elif isinstance(a, unreal.ExponentialHeightFog):
                    c = a.component
                    c.set_editor_property("fog_density", 0.0005)
                    c.set_editor_property("start_distance", 18000.0)
            level_sub.save_current_level()
            unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
            log(f"[SukhnaLake] Polish applied: water_nocoll={n_water}, structs_remat={n_struct}, hism_lod_clamped={n_hism_lod}")
        provider = TerrainElevationProvider.from_dir(COMPILED)
        lanes_data = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))
        roads_doc = json.loads((COMPILED / "roads.json").read_text(encoding="utf-8"))
        roads_list = roads_doc.get("roads", []) if isinstance(roads_doc, dict) else roads_doc
        lane, road_name, start_xyz, yaw_enu, drive_pts, drive_len = _pick_sarovar_path_drive_start(lanes_data, roads_list)
        audit = run_sukhna_collision_audit(world, provider)
        shader_stats = {}
        for nm in ("M_SukhnaLake_SLW", "MI_SukhnaLake_SLW", "MI_SukhnaLake_Watermills",
                   "MI_SukhnaLake_Mobile", "MI_SukhnaLake_Siltation", "MI_SukhnaSpillway_Water"):
            a = unreal.load_asset(f"{ENV_MAT_DIR}/{nm}")
            if a:
                st = mel.get_statistics(a)
                shader_stats[nm] = {
                    "vs": int(st.get_editor_property("num_vertex_shader_instructions")),
                    "ps": int(st.get_editor_property("num_pixel_shader_instructions")),
                    "tex_samples": int(st.get_editor_property("num_pixel_texture_samples")),
                }
        all_actors = actors_sub.get_all_level_actors()
        hism_prop_inst = sum(
            c.get_instance_count() for a in all_actors if "PropsHISM" in a.get_actor_label()
            for c in a.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
        )
        hism_veg_inst = sum(
            c.get_instance_count() for a in all_actors if "VegHISM" in a.get_actor_label()
            for c in a.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
        )
        report = {
            "map": SUKHNA_MAP,
            "landscape_actor": "SUKHNA_Landscape_Shivalik",
            "counts": {
                "total_level_actors": len(all_actors),
                "prop_instances_verified_in_saved_map": hism_prop_inst,
                "veg_instances_verified_in_saved_map": hism_veg_inst,
            },
            "start_road": road_name,
            "start_lane": lane["id"],
            "start_local_m": start_xyz,
            "start_yaw_enu_deg": round(yaw_enu, 2),
            "drive_path_points": drive_pts,
            "drive_path_length_m": round(drive_len, 2),
            "collision_audit": audit,
            "water_shader_stats": shader_stats,
        }
        out_path = COMPILED / "ue_sukhna_build_report.json"
        out_path.write_text(json.dumps(report, indent=2), encoding="utf-8")
        log(f"[SukhnaLake] AUDIT COMPLETE -> {out_path}")
        return

    mat_reg = json.loads((COMPILED / "landscape_material_registry.json").read_text(encoding="utf-8"))
    mpc = unreal.load_asset(mat_reg["mpc_asset"])
    if mpc is None:
        raise RuntimeError(f"Missing live weather MPC: {mat_reg['mpc_asset']}")

    mi_landscape = unreal.load_asset(ENV_MAT_DIR + "/MI_TricityLandscape_Master")
    if mi_landscape is None:
        raise RuntimeError("Missing MI_TricityLandscape_Master (expected built in Environment/Materials)")

    layer_infos = _load_existing_layer_infos(mat_reg)
    water_mats = build_sukhna_water_materials(mpc)
    report = build_sukhna_map(mi_landscape, layer_infos, water_mats)
    report["water_shader_stats"] = water_mats["shader_stats"]

    out_path = COMPILED / "ue_sukhna_build_report.json"
    out_path.write_text(json.dumps(report, indent=2), encoding="utf-8")
    log(f"[SukhnaLake] COMPLETE -> {out_path}")


try:
    main()
except Exception as exc:
    unreal.log_error(f"[SukhnaLake] FAILED: {exc}")
    raise
