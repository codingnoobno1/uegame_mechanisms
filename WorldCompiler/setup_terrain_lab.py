"""Build Tricity Terrain System Materials (M4) & Isolated Tricity_TerrainLab Map (M6).

Run headless (editor closed, after building amityhorrorEditor with UTricityTerrainEditorLibrary):
  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" ^
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/setup_terrain_lab.py" -unattended -nosplash -nullrhi

STRICT SCOPE GUARD:
  - Creates ONLY under:
      /Game/Tricity_UT/Environment/Materials/{M_TricityLandscape_Master,MI_TricityLandscape_Master,
                                              M_TricityWater_SLW,M_TricityWater_Mobile,Layers/LI_*}
      /Game/Tricity_UT/Shared/Physics/PM_*
      /Game/Tricity_UT/Simulation/TerrainLabAssets/{RoadsV2_3D,Water}
      /Game/Tricity_UT/Simulation/Tricity_TerrainLab
  - NEVER touches Tricity_Master, TRC_Ground_mohali_82a_amity, Tricity_VehicleLab,
    Tricity_EnvironmentLab, original Amity Horror maps, or Plugins/TricityVehicleInteraction.
"""
import json
import math
import random
import sys
from pathlib import Path

import unreal

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from tricity.terrain_provider import TerrainElevationProvider  # noqa: E402
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor  # noqa: E402

COMPILED = HERE / "WorldData" / "Compiled" / "tricity_terrainlab_82a"

SIM = "/Game/Tricity_UT/Simulation"
LAB_MAP = SIM + "/Tricity_TerrainLab"
LAB_ASSETS = SIM + "/TerrainLabAssets"
ROADS_3D_DIR = LAB_ASSETS + "/RoadsV2_3D"
WATER_MESH_DIR = LAB_ASSETS + "/Water"
GM_BP = SIM + "/BP_TricityLabGameMode"

ENV_MAT_DIR = "/Game/Tricity_UT/Environment/Materials"
LAYER_INFO_DIR = ENV_MAT_DIR + "/Layers"
PHYS_DIR = "/Game/Tricity_UT/Shared/Physics"
SHARED_MAT_DIR = "/Game/Tricity_UT/Shared/Materials"

M = 100.0  # UE centimetres per metre

eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
tlib = unreal.TricityTerrainEditorLibrary
log = unreal.log


# ============================================================================
# Helpers
# ============================================================================
def ensure_dirs():
    for d in (ENV_MAT_DIR, LAYER_INFO_DIR, PHYS_DIR, LAB_ASSETS, ROADS_3D_DIR, WATER_MESH_DIR):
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

    def sub(self, a, b, x, y, ap="", bp=""):
        n = self.node(unreal.MaterialExpressionSubtract, x, y)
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
    tlib.bind_material_mpc_parameter_guids(mat)
    mel.recompile_material(mat)
    stats = mel.get_statistics(mat)
    ps = int(stats.get_editor_property("num_pixel_shader_instructions"))
    vs = int(stats.get_editor_property("num_vertex_shader_instructions"))
    samplers = int(stats.get_editor_property("num_pixel_texture_samples"))
    log(f"[TerrainLab] Shader OK {label}: VS={vs} PS={ps} TexSamples={samplers}")
    if ps <= 0:
        raise RuntimeError(f"Material {label} failed shader compilation (PS={ps})!")
    eal.save_loaded_asset(mat)
    return {"vs": vs, "ps": ps, "tex_samples": samplers}


# ============================================================================
# 1. Physical Materials (10 layers with Chaos tire friction) + LayerInfo assets
# ============================================================================
PHYS_FRICTION = {
    "PM_Grass": 0.65,
    "PM_Grass_Dry": 0.68,
    "PM_Soil_Dry": 0.72,
    "PM_Mud_Wet": 0.42,
    "PM_Sand": 0.55,
    "PM_Gravel": 0.75,
    "PM_Rock": 0.85,
    "PM_Riverbed": 0.38,
    "PM_Soil_Farmland": 0.58,
    "PM_Concrete": 0.95,
}


def ensure_physical_materials(mat_reg):
    pm_map = {}
    for layer in mat_reg["layers"]:
        pm_path = layer["physical_material"]
        pm_name = pm_path.rsplit("/", 1)[-1]
        if eal.does_asset_exist(pm_path):
            pm = unreal.load_asset(pm_path)
        else:
            f = unreal.PhysicalMaterialFactoryNew()
            pm = tools.create_asset(pm_name, PHYS_DIR, unreal.PhysicalMaterial, f)
        pm.set_editor_property("friction", float(PHYS_FRICTION.get(pm_name, 0.7)))
        pm.set_editor_property("restitution", 0.05)
        eal.save_loaded_asset(pm)
        pm_map[layer["layer_name"]] = pm
    log(f"[TerrainLab] Ready: {len(pm_map)} UPhysicalMaterial assets in {PHYS_DIR}")
    return pm_map


def ensure_layer_infos(mat_reg, pm_map):
    layer_infos = []
    for layer in mat_reg["layers"]:
        lname = layer["layer_name"]
        li = tlib.create_or_load_layer_info(LAYER_INFO_DIR, lname, False, pm_map[lname])
        if li is None:
            raise RuntimeError(f"Failed to create ULandscapeLayerInfoObject for {lname}")
        layer_infos.append(li)
    log(f"[TerrainLab] Ready: {len(layer_infos)} ULandscapeLayerInfoObject assets in {LAYER_INFO_DIR}")
    return layer_infos


# ============================================================================
# 2. 10-Layer Weather-Aware Landscape Master Material (M4)
# ============================================================================
def build_landscape_master_material(mat_reg, mpc):
    master_path = ENV_MAT_DIR + "/M_TricityLandscape_Master"
    mi_path = ENV_MAT_DIR + "/MI_TricityLandscape_Master"

    if eal.does_asset_exist(mi_path):
        eal.delete_asset(mi_path)
    if eal.does_asset_exist(master_path):
        eal.delete_asset(master_path)

    mat = tools.create_asset("M_TricityLandscape_Master", ENV_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    b = MatBuilder(mat)

    layer_names = [unreal.Name(l["layer_name"]) for l in mat_reg["layers"]]

    # Three 10-layer LandscapeLayerBlend nodes (UE strips unpainted layers per component -> <=4 compiled!)
    blend_col = b.node(unreal.MaterialExpressionLandscapeLayerBlend, -300, -400)
    blend_nrm = b.node(unreal.MaterialExpressionLandscapeLayerBlend, -300, 100)
    blend_rgh = b.node(unreal.MaterialExpressionLandscapeLayerBlend, -300, 600)
    tlib.configure_landscape_layer_blend(blend_col, layer_names, False)
    tlib.configure_landscape_layer_blend(blend_nrm, layer_names, False)
    tlib.configure_landscape_layer_blend(blend_rgh, layer_names, False)

    # Anti-tiling distance alpha (0 near -> 1 far over 80 m using LWC-safe PixelDepth)
    pdepth = b.node(unreal.MaterialExpressionPixelDepth, -2400, -900)
    dist_alpha = b.clamp01(b.div(pdepth, b.c1(8000.0, -2250, -820), -2100, -900), -1900, -900)

    rock_outputs = None

    for idx, layer in enumerate(mat_reg["layers"]):
        lname = layer["layer_name"]
        src = layer["source_textures"]
        y0 = idx * 420 - 1600

        t_col = unreal.load_asset(src["base_color"])
        t_nrm = unreal.load_asset(src["normal"])
        t_rgh = unreal.load_asset(src["roughness_or_ordp"])
        if not (t_col and t_nrm and t_rgh):
            raise RuntimeError(f"Missing verified Megascans texture for layer {lname}: {src}")

        uv_near = b.node(unreal.MaterialExpressionLandscapeLayerCoords, -2100, y0,
                         mapping_scale=float(layer["tile_meters_near"]))
        uv_far = b.node(unreal.MaterialExpressionLandscapeLayerCoords, -2100, y0 + 110,
                        mapping_scale=float(layer["tile_meters_far"]))

        # Base color near + macro anti-tiling far blend
        st_col = _sampler_type_for(t_col)
        s_col_n = b.node(unreal.MaterialExpressionTextureSample, -1750, y0, texture=t_col, sampler_type=st_col)
        b.conn(uv_near, s_col_n, "UVs")
        s_col_f = b.node(unreal.MaterialExpressionTextureSample, -1750, y0 + 140, texture=t_col, sampler_type=st_col)
        b.conn(uv_far, s_col_f, "UVs")
        col_out = b.lerp(s_col_n, s_col_f, dist_alpha, -1350, y0)

        # Normal map (near tiling — crisp detail, saves 10 extra samplers on Mobile!)
        s_nrm = b.node(unreal.MaterialExpressionTextureSample, -1750, y0 + 260,
                       texture=t_nrm, sampler_type=_sampler_type_for(t_nrm))
        b.conn(uv_near, s_nrm, "UVs")

        # Roughness (standalone grayscale or ORDp Green channel)
        s_rgh = b.node(unreal.MaterialExpressionTextureSample, -1450, y0 + 260,
                       texture=t_rgh, sampler_type=_sampler_type_for(t_rgh))
        b.conn(uv_near, s_rgh, "UVs")
        rgh_out = b.mask(s_rgh, g=True, x=-1180, y=y0 + 260) if src["uses_ordp_green"] else b.mask(s_rgh, r=True, x=-1180, y=y0 + 260)

        # Connect into each 10-layer LandscapeLayerBlend input pin ("Layer <Name>")
        pin_name = f"Layer {lname}"
        b.conn(col_out, blend_col, pin_name)
        b.conn(s_nrm, blend_nrm, pin_name)
        b.conn(rgh_out, blend_rgh, pin_name)

        if lname == "Rock":
            rock_outputs = (col_out, s_nrm, rgh_out)

    # Auto-slope cliff rock override (steep slopes > 32 deg -> WorldNormal.Z < 0.85 blend toward Rock)
    wn = b.node(unreal.MaterialExpressionVertexNormalWS, -600, -900)
    nz = b.mask(wn, b=True, x=-420, y=-900)
    # slope_rock = 1 - clamp((nz - 0.72) / 0.13, 0, 1)
    rock_alpha = b.oneminus(
        b.clamp01(b.div(b.sub(nz, b.c1(0.72, -320, -820), -200, -900), b.c1(0.13, -100, -820), -40, -900), 100, -900),
        240, -900,
    )

    col_base = b.lerp(blend_col, rock_outputs[0], rock_alpha, 200, -400) if rock_outputs else blend_col
    nrm_base = b.lerp(blend_nrm, rock_outputs[1], rock_alpha, 200, 100) if rock_outputs else blend_nrm
    rgh_base = b.lerp(blend_rgh, rock_outputs[2], rock_alpha, 200, 600) if rock_outputs else blend_rgh

    # Live MPC_TricityEnvironment Weather Integration (Wetness, Puddles, Dust)
    mpc_wet = b.mpc_p(mpc, "RoadWetness", 200, -700)
    mpc_pud = b.mpc_p(mpc, "PuddleIntensity", 200, -580)
    mpc_dust = b.mpc_p(mpc, "SurfaceDust", 200, -460)
    mpc_dust_col = b.mask(b.mpc_p(mpc, "DustTintColor", 200, -340), r=True, g=True, b=True, x=420, y=-340)
    mpc_pud_col = b.mask(b.mpc_p(mpc, "PuddleTintColor", 200, -220), r=True, g=True, b=True, x=420, y=-220)

    # Flatness mask for standing puddles (only on relatively level terrain nz > 0.94)
    flat_mask = b.clamp01(b.div(b.sub(nz, b.c1(0.94, 300, -950), 420, -900), b.c1(0.05, 520, -950), 600, -900), 740, -900)
    pud_eff = b.mul(mpc_pud, flat_mask, 740, -680)

    # 1) Dust tint in dry summer
    dust_w = b.mul(mpc_dust, b.c1(0.32, 460, -480), 580, -460)
    col_dust = b.lerp(col_base, mpc_dust_col, dust_w, 720, -420)

    # 2) Rain wetness porous darkening (x0.48 when fully wet)
    wet_dark = b.lerp(b.c1(1.0, 640, -620), b.c1(0.48, 640, -560), mpc_wet, 820, -580)
    col_wet = b.mul(col_dust, wet_dark, 980, -420)

    # 3) Subtle puddle tint in pooled low-slope areas
    col_final = b.lerp(col_wet, mpc_pud_col, b.mul(pud_eff, b.c1(0.35, 980, -520), 1100, -500), 1240, -420)

    # Normal flattening under standing puddles
    flat_nrm = b.c3(0.0, 0.0, 1.0, 820, 220)
    nrm_final = b.lerp(nrm_base, flat_nrm, pud_eff, 1120, 100)

    # Roughness: dust raises slightly, rain drops toward 0.16, puddles drop to 0.05
    rgh_wet = b.lerp(rgh_base, b.c1(0.16, 760, 680), mpc_wet, 940, 600)
    rgh_final = b.clamp01(b.lerp(rgh_wet, b.c1(0.05, 1040, 700), pud_eff, 1160, 600), 1320, 600)

    mel.connect_material_property(col_final, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(nrm_final, "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(rgh_final, "", unreal.MaterialProperty.MP_ROUGHNESS)

    # Shared: Wrap on EVERY TextureSample (critical for Mobile ES3.1 <= 16 hardware samplers!)
    n_shared = tlib.set_material_sampler_source_shared_wrap(mat)
    log(f"[TerrainLab] Set Shared:Wrap on {n_shared} TextureSamples in M_TricityLandscape_Master")

    stats = verify_material_compiled(mat, "M_TricityLandscape_Master")

    mi = tools.create_asset("MI_TricityLandscape_Master", ENV_MAT_DIR,
                            unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", mat)
    eal.save_loaded_asset(mi)
    return mat, mi, stats


# ============================================================================
# 3. Dual-Tier Water Materials: M_TricityWater_SLW (Win) & M_TricityWater_Mobile
# ============================================================================
def build_water_materials(mpc):
    water_nrm_tex = unreal.load_asset("/Game/StarterContent/Textures/T_Water_N")
    if water_nrm_tex is None:
        raise RuntimeError("Missing /Game/StarterContent/Textures/T_Water_N")

    # --- A. Windows SingleLayerWater Master ---
    slw_path = ENV_MAT_DIR + "/M_TricityWater_SLW"
    if eal.does_asset_exist(slw_path):
        eal.delete_asset(slw_path)
    mat_slw = tools.create_asset("M_TricityWater_SLW", ENV_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat_slw.set_editor_property("two_sided", True)
    tlib.set_material_single_layer_water(mat_slw, True)
    b = MatBuilder(mat_slw)

    # VertexColor: R = depth_norm, G = shore_dist_norm
    vc = b.node(unreal.MaterialExpressionVertexColor, -1200, -400)
    vc_depth = b.mask(vc, r=True, x=-980, y=-440)
    vc_shore = b.mask(vc, g=True, x=-980, y=-340)

    # Dual scrolling water ripples along UV0 (U = along flow, V = across channel)
    tc0 = b.node(unreal.MaterialExpressionTextureCoordinate, -1400, 100)
    uv_a = b.mul(tc0, b.c1(2.2, -1250, 160), -1100, 100)
    uv_b = b.mul(tc0, b.c1(3.7, -1250, 320), -1100, 260)
    pan_a = b.node(unreal.MaterialExpressionPanner, -900, 100, speed_x=-0.18, speed_y=0.03)
    b.conn(uv_a, pan_a, "Coordinate")
    pan_b = b.node(unreal.MaterialExpressionPanner, -900, 260, speed_x=-0.11, speed_y=-0.05)
    b.conn(uv_b, pan_b, "Coordinate")

    sn_a = b.node(unreal.MaterialExpressionTextureSample, -660, 100,
                  texture=water_nrm_tex, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    b.conn(pan_a, sn_a, "UVs")
    sn_b = b.node(unreal.MaterialExpressionTextureSample, -660, 260,
                  texture=water_nrm_tex, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    b.conn(pan_b, sn_b, "UVs")
    nrm_mix = b.lerp(sn_a, sn_b, b.c1(0.5, -520, 340), -420, 180)

    # Wind + Rain boost ripple strength via MPC
    mpc_rain = b.mpc_p(mpc, "RainIntensity", -660, 440)
    mpc_wind = b.mpc_p(mpc, "WindIntensity", -660, 540)
    ripple_amt = b.clamp01(b.add(b.c1(0.32, -460, 420), b.mul(b.add(mpc_rain, mpc_wind, -480, 500), b.c1(0.45, -480, 580), -340, 500), -200, 460), -60, 460)
    nrm_final = b.lerp(b.c3(0.0, 0.0, 1.0, -240, 280), nrm_mix, ripple_amt, 120, 180)

    # Shoreline foam where shore_dist_norm < 0.18
    foam = b.oneminus(b.clamp01(b.div(vc_shore, b.c1(0.18, -820, -240), -680, -300), -520, -300), -360, -300)
    col_shallow = b.vp("ShallowWaterTint", (0.14, 0.24, 0.20, 1.0), -640, -560)
    col_deep = b.vp("DeepWaterTint", (0.04, 0.11, 0.12, 1.0), -640, -460)
    col_water = b.lerp(col_shallow, col_deep, vc_depth, -360, -500)
    col_final = b.lerp(col_water, b.c3(0.68, 0.72, 0.70, -220, -380), b.mul(foam, b.c1(0.38, -220, -280), -100, -300), 80, -460)

    rgh_final = b.lerp(b.c1(0.04, -220, -80), b.c1(0.28, -220, -20), foam, 80, -60)

    mel.connect_material_property(col_final, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rgh_final, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(b.c1(0.55, 80, 40), "", unreal.MaterialProperty.MP_SPECULAR)
    mel.connect_material_property(nrm_final, "", unreal.MaterialProperty.MP_NORMAL)

    # SingleLayerWaterMaterialOutput expression (scattering / absorption for realistic Tricity river silt)
    slw_out = b.node(unreal.MaterialExpressionSingleLayerWaterMaterialOutput, 260, 420)
    b.conn(b.c3(0.012, 0.025, 0.018, 0, 380), slw_out, "ScatteringCoefficients")
    b.conn(b.c3(0.16, 0.11, 0.18, 0, 460), slw_out, "AbsorptionCoefficients")
    b.conn(b.c1(0.35, 40, 540), slw_out, "PhaseG")
    b.conn(b.c1(1.0, 40, 610), slw_out, "ColorScaleBehindWater")

    tlib.set_material_sampler_source_shared_wrap(mat_slw)
    slw_stats = verify_material_compiled(mat_slw, "M_TricityWater_SLW")

    # --- B. Android Mobile Translucent Water Material (<= 4 samplers, zero SLW pass) ---
    mob_path = ENV_MAT_DIR + "/M_TricityWater_Mobile"
    if eal.does_asset_exist(mob_path):
        eal.delete_asset(mob_path)
    mat_mob = tools.create_asset("M_TricityWater_Mobile", ENV_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat_mob.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat_mob.set_editor_property("two_sided", True)
    bm = MatBuilder(mat_mob)

    vcm = bm.node(unreal.MaterialExpressionVertexColor, -900, -300)
    vc_d = bm.mask(vcm, r=True, x=-680, y=-320)
    vc_s = bm.mask(vcm, g=True, x=-680, y=-220)
    c_m = bm.lerp(bm.c3(0.14, 0.24, 0.20, -680, -480), bm.c3(0.04, 0.11, 0.12, -680, -400), vc_d, -420, -420)
    op_m = bm.lerp(bm.c1(0.52, -460, -140), bm.c1(0.92, -460, -60), vc_s, -220, -100)
    pan_m = bm.node(unreal.MaterialExpressionPanner, -700, 140, speed_x=-0.16, speed_y=0.02)
    bm.conn(bm.mul(bm.node(unreal.MaterialExpressionTextureCoordinate, -1020, 140), bm.c1(2.5, -900, 200), -860, 140), pan_m, "Coordinate")
    sn_m = bm.node(unreal.MaterialExpressionTextureSample, -460, 140,
                   texture=water_nrm_tex, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    bm.conn(pan_m, sn_m, "UVs")
    nrm_m = bm.lerp(bm.c3(0.0, 0.0, 1.0, -240, 220), sn_m, bm.c1(0.35, -240, 300), 20, 160)

    mel.connect_material_property(c_m, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(bm.c1(0.08, 20, -40), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(op_m, "", unreal.MaterialProperty.MP_OPACITY)
    mel.connect_material_property(nrm_m, "", unreal.MaterialProperty.MP_NORMAL)

    tlib.set_material_sampler_source_shared_wrap(mat_mob)
    mob_stats = verify_material_compiled(mat_mob, "M_TricityWater_Mobile")
    return mat_slw, mat_mob, {"slw": slw_stats, "mobile": mob_stats}


# ============================================================================
# 4. Mesh Generation Helpers (3D Roads, Bridges, Parapets, Retaining Walls, Water)
# ============================================================================
def _build_static_mesh_from_dict(m, asset_path, collide, use_custom_uv=False):
    ox, oy = m["origin"]
    buf = unreal.GeometryScriptSimpleMeshBuffers()
    buf.vertices = [unreal.Vector(v[0] * M, -v[1] * M, v[2] * M) for v in m["v"]]
    if use_custom_uv and "uv" in m:
        buf.uv0 = [unreal.Vector2D(u[0], u[1]) for u in m["uv"]]
    else:
        buf.uv0 = [unreal.Vector2D((v[0] + ox) / 4.0, -(v[1] + oy) / 4.0) for v in m["v"]]
    buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in m["t"]]
    if "vc" in m and len(m["vc"]) == len(m["v"]):
        buf.vertex_colors = [unreal.LinearColor(c[0], c[1], c[2], c[3]) for c in m["vc"]]

    mesh = unreal.DynamicMesh()
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, buf)

    # Bake vertex colors for water meshes (R=depth_norm, G=shore_dist_norm, B=flow_u, A=flow_v)
    if "vc" in m and len(m["vc"]) == len(m["v"]):
        try:
            cols = [unreal.LinearColor(c[0], c[1], c[2], c[3]) for c in m["vc"]]
            col_list = unreal.GeometryScript_List.convert_array_to_color_list(cols)
            unreal.GeometryScript_VertexColors.set_mesh_per_vertex_colors(mesh, col_list)
        except Exception as exc:
            unreal.log_warning(f"[TerrainLab] VertexColor bake fallback on {asset_path}: {exc}")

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


def _load_first_mat(paths, fallback_color=(0.35, 0.35, 0.35)):
    for p in paths:
        if eal.does_asset_exist(p):
            return unreal.load_asset(p)
    return unreal.load_asset(SHARED_MAT_DIR + "/MI_Road_Kerb")


# ============================================================================
# 5. Isolated Map Assembly: /Game/Tricity_UT/Simulation/Tricity_TerrainLab
# ============================================================================
def _pick_bridge_approach_start(lanes_data, crossings, provider):
    """Pick a 3D lane inside the lab that approaches/crosses a bridge (or longest interior lane)."""
    lanes = lanes_data["lanes"]
    x0, y0 = provider.x_min + 18.0, provider.y_min + 18.0
    x1, y1 = provider.x_max - 18.0, provider.y_max - 18.0
    bridge_roads = {c["road_osm_id"] for c in crossings if c["crossing_type"] == "bridge"}

    def inside_pts(l):
        return [p for p in l["points"] if x0 <= p[0] <= x1 and y0 <= p[1] <= y1]

    # Prefer a lane on a road with a bridge crossing that has >= 25 m inside the lab
    cands = []
    for l in lanes:
        ipts = inside_pts(l)
        if len(ipts) < 3:
            continue
        L_in = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(ipts, ipts[1:]))
        is_br = l["road"] in bridge_roads
        cands.append((1 if is_br else 0, L_in, l, ipts))
    cands.sort(key=lambda x: (x[0], x[1]), reverse=True)
    _, L_in, lane, ipts = cands[0]
    a, b = ipts[0], ipts[1]
    yaw_enu = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    return lane, a, yaw_enu, ipts, L_in


def build_terrain_lab_map(mi_landscape, layer_infos, mat_water_slw):
    if eal.does_asset_exist(LAB_MAP):
        eal.delete_asset(LAB_MAP)
    if not level_sub.new_level_from_template(LAB_MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("Failed to create " + LAB_MAP)

    # Clear template floor and start
    for a in list(actors_sub.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            actors_sub.destroy_actor(a)

    # 1. Configure Environment Director compatible Sky / Sun / Fog / Clouds / PostProcess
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
        sun.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-48.0, yaw=142.0), False)
        c = sun.light_component
        c.set_editor_property("intensity", 10.5)
        c.set_editor_property("use_temperature", True)
        c.set_editor_property("temperature", 5750.0)
        c.set_editor_property("atmosphere_sun_light", True)
        c.set_editor_property("dynamic_shadow_distance_movable_light", 22000.0)
        c.set_editor_property("dynamic_shadow_cascades", 4)
    if sky:
        c = sky.light_component
        c.set_editor_property("intensity", 1.45)
        c.set_editor_property("real_time_capture", True)
        c.set_editor_property("lower_hemisphere_is_black", False)
        c.set_editor_property("lower_hemisphere_color", unreal.LinearColor(0.12, 0.14, 0.10, 1.0))
    if atmos:
        c = atmos.get_component_by_class(unreal.SkyAtmosphereComponent)
        if c:
            c.set_editor_property("rayleigh_scattering_scale", 0.0331)
            c.set_editor_property("mie_scattering_scale", 0.0042)
            c.set_editor_property("ground_albedo", unreal.Color(112, 108, 98, 255))
    if cloud and cloud_mi:
        c = cloud.get_component_by_class(unreal.VolumetricCloudComponent)
        if c:
            c.set_editor_property("layer_bottom_altitude", 4.5)
            c.set_editor_property("layer_height", 8.0)
            c.set_editor_property("material", cloud_mi)
    if fog:
        c = fog.component
        c.set_editor_property("fog_density", 0.0022)
        c.set_editor_property("fog_height_falloff", 0.24)
        c.set_editor_property("start_distance", 3500.0)
        c.set_editor_property("fog_max_opacity", 0.65)
        c.set_editor_property("enable_volumetric_fog", False)

    ppv = actors_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(-25000.0, -50000.0, 200.0))
    ppv.set_actor_label("TLAB_PostProcessVolume_BoundedExposure")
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

    anchor = actors_sub.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(-25000.0, -50000.0, 100.0))
    anchor.set_actor_label("TricityEnvironmentDirector_Anchor")
    anchor.set_editor_property("tags", [unreal.Name("TricityEnvironmentDirector")])

    # 2. Import native 253 x 253 UE Landscape with 5 Edit Layers + 10 LayerInfos + PhysicalMaterials
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    manifest_path = str(COMPILED / "terrain_manifest.json")
    ls = tlib.import_landscape_from_manifest(
        world, manifest_path, mi_landscape, layer_infos, "TLAB_Landscape_82A", True
    )
    if ls is None:
        raise RuntimeError("ImportLandscapeFromManifest failed!")
    ls.set_folder_path("Terrain")

    # 3. Build & Spawn 3D Roads V2 + Bridges + Parapets + Abutments + Retaining Walls
    layer_mats = {
        "asphalt": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Asphalt", SHARED_MAT_DIR + "/MI_Road_Asphalt"]),
        "bridge_deck": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Asphalt", SHARED_MAT_DIR + "/MI_Road_Asphalt"]),
        "marking": _load_first_mat([ENV_MAT_DIR + "/MI_Env_RoadMarking", SHARED_MAT_DIR + "/MI_Road_Marking"]),
        "kerb": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", SHARED_MAT_DIR + "/MI_Road_Kerb"]),
        "pavement": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", SHARED_MAT_DIR + "/MI_Road_Pavement"]),
        "footpath": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Footpath", SHARED_MAT_DIR + "/MI_Road_Footpath"]),
        "bridge_parapet": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", SHARED_MAT_DIR + "/MI_Road_Kerb"]),
        "bridge_pier": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", SHARED_MAT_DIR + "/MI_Road_Pavement"]),
        "retaining_wall": _load_first_mat([ENV_MAT_DIR + "/MI_Env_Pavement", SHARED_MAT_DIR + "/MI_Road_Pavement"]),
    }
    colliding_road_layers = {"asphalt", "bridge_deck", "bridge_parapet", "bridge_pier",
                             "retaining_wall", "kerb", "pavement", "footpath"}

    counts = {"road_meshes": 0, "buildings": 0, "water_meshes": 0, "veg_actors": 0, "veg_hism_comps": 0, "veg_instances": 0}
    for tf in sorted((COMPILED / "roads_v2_3d").glob("T_*.json")):
        tid = tf.stem
        tdata = json.loads(tf.read_text(encoding="utf-8"))
        for lname, m in sorted(tdata.items()):
            if not m.get("t"):
                continue
            collide = lname in colliding_road_layers
            asset_path = f"{ROADS_3D_DIR}/SM_{tid}_{lname}"
            sm = _build_static_mesh_from_dict(m, asset_path, collide=collide)
            ox, oy = m["origin"]
            a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
            a.set_actor_label(f"TLAB_Road3D_{tid}_{lname}")
            a.set_folder_path("Roads3D/" + lname)
            if layer_mats.get(lname):
                a.static_mesh_component.set_material(0, layer_mats[lname])
            if not collide:
                a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            counts["road_meshes"] += 1

    # 4. Spawn Plinth-Grounded 3D Buildings (plinth extends underground -> zero floating corners!)
    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
    mat_bldg = _load_first_mat([ENV_MAT_DIR + "/MI_Env_BuildingPlaster", SHARED_MAT_DIR + "/MI_Greybox_Residential"])
    mat_plinth = _load_first_mat([ENV_MAT_DIR + "/MI_Env_Kerb", SHARED_MAT_DIR + "/MI_Road_Kerb"])

    for b in json.loads((COMPILED / "buildings_3d.json").read_text(encoding="utf-8")):
        f = b.get("foundation")
        if not f:
            continue
        o = b["obb"]
        yaw_ue = -o["yaw_deg"]
        # Plinth box: z_plinth_bottom_m -> z_floor_m
        p_h = max(0.4, f["plinth_height_m"])
        p_mid_z = f["z_plinth_bottom_m"] + p_h * 0.5
        pl = actors_sub.spawn_actor_from_object(
            cube, unreal.Vector(o["cx"] * M, -o["cy"] * M, p_mid_z * M),
            unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw_ue),
        )
        pl.set_actor_scale3d(unreal.Vector(o["length"] + 0.3, o["width"] + 0.3, p_h))
        pl.set_actor_label(f"TLAB_Plinth_{b['id']}")
        pl.set_folder_path("Buildings/Plinths")
        pl.static_mesh_component.set_material(0, mat_plinth)

        # Building body: z_floor_m -> z_floor_m + height_m
        b_mid_z = f["z_floor_m"] + b["height_m"] * 0.5
        ba = actors_sub.spawn_actor_from_object(
            cube, unreal.Vector(o["cx"] * M, -o["cy"] * M, b_mid_z * M),
            unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw_ue),
        )
        ba.set_actor_scale3d(unreal.Vector(o["length"], o["width"], b["height_m"]))
        ba.set_actor_label(f"TLAB_Bldg_{b['id']}")
        ba.set_folder_path("Buildings/Structures")
        ba.static_mesh_component.set_material(0, mat_bldg)
        counts["buildings"] += 1

    # 5. Build & Spawn Carved River Tiled Water Meshes (NO_COLLISION) + Gameplay Overlap Volume
    wb_reg = json.loads((COMPILED / "waterbody_registry.json").read_text(encoding="utf-8"))
    for wb in wb_reg["waterbodies"]:
        wdir = COMPILED / wb["rendering"]["mesh_dir"]
        if not wdir.exists():
            continue
        all_xs, all_ys, all_zs = [], [], []
        for wf in sorted(wdir.glob("T_*.json")):
            tid = wf.stem
            m = json.loads(wf.read_text(encoding="utf-8"))
            if not m.get("t"):
                continue
            ox, oy = m["origin"]
            for v in m["v"]:
                all_xs.append(v[0] + ox)
                all_ys.append(v[1] + oy)
                all_zs.append(v[2])
            asset_path = f"{WATER_MESH_DIR}/SM_{wb['id']}_{tid}"
            sm = _build_static_mesh_from_dict(m, asset_path, collide=False, use_custom_uv=True)
            a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
            a.set_actor_label(f"TLAB_Water_{wb['id']}_{tid}")
            a.set_folder_path("Hydrology/WaterSurface")
            a.static_mesh_component.set_material(0, mat_water_slw)
            a.static_mesh_component.set_collision_profile_name("NoCollision")
            a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            a.static_mesh_component.set_editor_property("cast_shadow", False)
            counts["water_meshes"] += 1
        # Spawn non-blocking overlap TriggerBox covering river channel for gameplay wade/stall detection
        if wb["gameplay"]["spawn_water_volume"] and all_xs:
            cx_w = 0.5 * (min(all_xs) + max(all_xs))
            cy_w = 0.5 * (min(all_ys) + max(all_ys))
            cz_w = 0.5 * (min(all_zs) + max(all_zs)) - 0.8
            tb = actors_sub.spawn_actor_from_class(
                unreal.TriggerBox, unreal.Vector(cx_w * M, -cy_w * M, cz_w * M), unreal.Rotator()
            )
            tb.set_actor_label(f"TLAB_WaterVolume_{wb['id']}")
            tb.set_folder_path("Hydrology/Volumes")
            tb.set_editor_property("tags", [unreal.Name("TricityWaterVolume"), unreal.Name(wb["id"])])
            box_c = tb.get_component_by_class(unreal.BoxComponent)
            if box_c:
                box_c.set_box_extent(unreal.Vector(
                    max(500.0, 0.5 * (max(all_xs) - min(all_xs)) * M),
                    max(500.0, 0.5 * (max(all_ys) - min(all_ys)) * M),
                    250.0,
                ))
                box_c.set_collision_profile_name("OverlapAllDynamic")

    # 6. Spawn Tile-Grouped HISM Vegetation Actors (ZERO single-actor-per-plant!)
    veg_reg = json.loads((COMPILED / "vegetation_registry.json").read_text(encoding="utf-8"))
    sp_by_id = {s["id"]: s for s in veg_reg["species_catalog"]}
    loaded_meshes = {}
    for sid, sp in sp_by_id.items():
        if sp["platform_rules"]["windows_enabled"]:
            sm = unreal.load_asset(sp["mesh_path"])
            if sm is None:
                raise RuntimeError(f"Verified vegetation mesh missing: {sp['mesh_path']}")
            loaded_meshes[sid] = sm

    for vf in sorted((COMPILED / "vegetation_tiles").glob("T_*.json")):
        vdata = json.loads(vf.read_text(encoding="utf-8"))
        tid = vdata["tile_id"]
        # One lightweight container Actor per tile holding one serialized HISM component per species
        actor, root_h = spawn_hism_container_actor(world, f"TLAB_VegHISM_{tid}", "Vegetation/HISM")
        if actor is None:
            raise RuntimeError(f"Failed to spawn vegetation container actor for {tid}")
        counts["veg_actors"] += 1

        for sid, insts in sorted(vdata["species"].items()):
            if not insts or sid not in loaded_meshes:
                continue
            sp = sp_by_id[sid]
            pr = sp["platform_rules"]
            enable_coll = (sp["collision_policy"] != "NO_COLLISION")
            transforms = [
                unreal.Transform(
                    location=unreal.Vector(it["x"] * M, -it["y"] * M, it["z"] * M),
                    rotation=unreal.Rotator(roll=it["roll"], pitch=it["pitch"], yaw=-it["yaw"]),
                    scale=unreal.Vector(it["scale"], it["scale"], it["scale"]),
                )
                for it in insts
            ]
            added = add_hism_instances(
                actor, root_h,
                f"HISM_{sid}",
                loaded_meshes[sid],
                transforms,
                enable_coll,
                bool(pr["cast_shadow_win"]),
                0,
                int(pr["cull_distance_win_m"] * M),
            )
            counts["veg_hism_comps"] += 1
            counts["veg_instances"] += int(added)

    # 7. Place PlayerStart on 3D bridge-approach lane & bind BP_TricityLabGameMode
    provider = TerrainElevationProvider.from_dir(COMPILED)
    lanes_data = json.loads((COMPILED / "lanes_3d.json").read_text(encoding="utf-8"))
    lane, start_xyz, yaw_enu, drive_pts, drive_len = _pick_bridge_approach_start(
        lanes_data, wb_reg["crossings"], provider
    )
    ps = actors_sub.spawn_actor_from_class(
        unreal.PlayerStart,
        unreal.Vector(start_xyz[0] * M, -start_xyz[1] * M, (start_xyz[2] + 0.90) * M),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=-yaw_enu),
    )
    ps.set_actor_label("TLAB_PlayerStart_" + lane["id"].replace(":", "_"))

    gm = unreal.load_asset(GM_BP)
    if gm is None:
        raise RuntimeError(f"Missing {GM_BP} (required for Chaos SportsCar_Pawn)")
    ws = world.get_world_settings()
    ws.set_editor_property("default_game_mode", gm.generated_class())

    # Save map and Landscape
    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log(f"[TerrainLab] Saved {LAB_MAP}: {json.dumps(counts)}")

    # 8. Automated Collision & Elevation Verification Audit (T-COL-01 & T-COL-02)
    audit = run_collision_audit(world, provider, wb_reg)
    report = {
        "map": LAB_MAP,
        "landscape_actor": ls.get_actor_label(),
        "counts": counts,
        "start_lane": lane["id"],
        "start_local_m": start_xyz,
        "start_yaw_enu_deg": round(yaw_enu, 2),
        "drive_path_points": drive_pts,
        "drive_path_length_m": round(drive_len, 2),
        "collision_audit": audit,
    }
    return report


def _trace_down(world, x_cm, y_cm, z0_cm, z1_cm):
    res = tlib.trace_vertical_down(world, x_cm, y_cm, z0_cm, z1_cm)
    if res is None:
        return False, 0.0, "", "", ""
    if len(res) == 4:
        return True, float(res[0]), str(res[1]), str(res[2]), str(res[3])
    return bool(res[0]), float(res[1]), str(res[2]), str(res[3]), str(res[4])


def run_collision_audit(world, provider, wb_reg):
    """Run 200 asphalt traces + 200 landscape traces + bridge/riverbed traces."""
    rng = random.Random(2026)

    # A. 200 3D Asphalt & Bridge Deck traces
    asphalt_pts = []
    bridge_pts = []
    for tf in sorted((COMPILED / "roads_v2_3d").glob("T_*.json")):
        tdata = json.loads(tf.read_text(encoding="utf-8"))
        for lname, bucket in (("asphalt", asphalt_pts), ("bridge_deck", bridge_pts)):
            m = tdata.get(lname)
            if not m or not m.get("t"):
                continue
            ox, oy = m["origin"]
            for t in m["t"]:
                cx = (m["v"][t[0]][0] + m["v"][t[1]][0] + m["v"][t[2]][0]) / 3.0 + ox
                cy = (m["v"][t[0]][1] + m["v"][t[1]][1] + m["v"][t[2]][1]) / 3.0 + oy
                cz = (m["v"][t[0]][2] + m["v"][t[1]][2] + m["v"][t[2]][2]) / 3.0
                bucket.append((cx, cy, cz))

    road_hits = road_misses = landscape_poke_throughs = 0
    road_errs = []
    sample_asphalt = rng.sample(asphalt_pts, min(200, len(asphalt_pts)))
    for x, y, expected_z in sample_asphalt:
        hit, hit_z_cm, actor_lbl, comp_cls, pm_name = _trace_down(
            world, x * M, -y * M, (expected_z + 15.0) * M, (expected_z - 15.0) * M
        )
        if not hit:
            road_misses += 1
        elif "Landscape" in comp_cls or "Landscape" in actor_lbl:
            landscape_poke_throughs += 1
        elif "Road3D" in actor_lbl:
            road_hits += 1
            road_errs.append(abs(hit_z_cm / M - expected_z))
        else:
            # Could hit a parapet/building overhang near edge; still count if hit is within 20cm
            if abs(hit_z_cm / M - expected_z) < 0.25:
                road_hits += 1
                road_errs.append(abs(hit_z_cm / M - expected_z))
            else:
                road_misses += 1

    # B. Bridge deck traces
    br_hits = br_misses = 0
    for x, y, expected_z in rng.sample(bridge_pts, min(25, len(bridge_pts))):
        hit, hit_z_cm, actor_lbl, comp_cls, _ = _trace_down(
            world, x * M, -y * M, (expected_z + 15.0) * M, (expected_z - 15.0) * M
        )
        if hit and "bridge_deck" in actor_lbl and abs(hit_z_cm / M - expected_z) < 0.15:
            br_hits += 1
        else:
            br_misses += 1

    # C. 200 Open Landscape traces (unexcluded ground)
    excl_bytes = (COMPILED / "weightmaps" / "VegetationExclusionMask.r8").read_bytes()
    ls_hits = ls_misses = 0
    ls_errs = []
    phys_mats_seen = set()
    w, h = provider.width, provider.height
    open_cells = [
        (c, r) for r in range(8, h - 8, 2) for c in range(8, w - 8, 2)
        if excl_bytes[r * w + c] == 0
    ]
    for c, r in rng.sample(open_cells, min(200, len(open_cells))):
        x = provider.x_min + c * provider.spacing_m + 0.23
        y = provider.y_max - r * provider.spacing_m - 0.17
        exp_z = provider.quantized_height_m(x, y)
        hit, hit_z_cm, actor_lbl, comp_cls, pm_name = _trace_down(
            world, x * M, -y * M, (exp_z + 30.0) * M, (exp_z - 30.0) * M
        )
        if hit and ("Landscape" in comp_cls or "Landscape" in actor_lbl):
            ls_hits += 1
            ls_errs.append(abs(hit_z_cm / M - exp_z))
            if pm_name:
                phys_mats_seen.add(pm_name)
        elif hit and "VegHISM" in actor_lbl:
            # Trace hit a tree trunk directly at sample point — trace again from 0.5 m above ground
            hit2, hit_z_cm2, actor_lbl2, comp_cls2, pm_name2 = _trace_down(
                world, x * M, -y * M, (exp_z + 0.5) * M, (exp_z - 2.0) * M
            )
            if hit2 and ("Landscape" in comp_cls2 or "Landscape" in actor_lbl2):
                ls_hits += 1
                ls_errs.append(abs(hit_z_cm2 / M - exp_z))
                if pm_name2:
                    phys_mats_seen.add(pm_name2)
            else:
                ls_misses += 1
        else:
            ls_misses += 1

    # D. Riverbed collision traces (prove water mesh is non-blocking & riverbed Landscape catches traces!)
    rb_hits = rb_misses = 0
    for wf in sorted((COMPILED / "water_meshes").glob("*/*.json")):
        m = json.loads(wf.read_text(encoding="utf-8"))
        ox, oy = m["origin"]
        for v in m["v"][::max(1, len(m["v"]) // 15)]:
            x, y, zw = v[0] + ox, v[1] + oy, v[2]
            if not provider.is_in_bounds(x, y):
                continue
            exp_bed = provider.quantized_height_m(x, y)
            if exp_bed >= zw - 0.1:
                continue  # skip bank tuck edges
            hit, hit_z_cm, actor_lbl, comp_cls, _ = _trace_down(
                world, x * M, -y * M, (zw + 0.5) * M, (exp_bed - 3.0) * M
            )
            if hit and ("Landscape" in comp_cls or "Landscape" in actor_lbl) and (hit_z_cm / M) < zw:
                rb_hits += 1
            elif hit and "Road3D" in actor_lbl:
                continue  # directly under a bridge pier
            else:
                rb_misses += 1

    audit = {
        "asphalt_traces": len(sample_asphalt),
        "asphalt_hits": road_hits,
        "asphalt_misses": road_misses,
        "landscape_poke_throughs": landscape_poke_throughs,
        "asphalt_max_err_m": round(max(road_errs), 4) if road_errs else None,
        "bridge_hits": br_hits,
        "bridge_misses": br_misses,
        "landscape_hits": ls_hits,
        "landscape_misses": ls_misses,
        "landscape_max_err_m": round(max(ls_errs), 4) if ls_errs else None,
        "landscape_mean_err_m": round(sum(ls_errs) / len(ls_errs), 5) if ls_errs else None,
        "physical_materials_hit": sorted(phys_mats_seen),
        "riverbed_hits_below_water": rb_hits,
        "riverbed_misses": rb_misses,
    }
    log("[TerrainLab] COLLISION AUDIT: " + json.dumps(audit))
    return audit


def main():
    ensure_dirs()
    mat_reg = json.loads((COMPILED / "landscape_material_registry.json").read_text(encoding="utf-8"))
    mpc = unreal.load_asset(mat_reg["mpc_asset"])
    if mpc is None:
        raise RuntimeError(f"Missing live weather MPC: {mat_reg['mpc_asset']}")

    pm_map = ensure_physical_materials(mat_reg)
    layer_infos = ensure_layer_infos(mat_reg, pm_map)
    _, mi_landscape, ls_mat_stats = build_landscape_master_material(mat_reg, mpc)
    mat_water_slw, _, water_mat_stats = build_water_materials(mpc)
    report = build_terrain_lab_map(mi_landscape, layer_infos, mat_water_slw)
    report["material_shader_stats"] = {"landscape": ls_mat_stats, "water": water_mat_stats}

    out_path = COMPILED / "ue_lab_build_report.json"
    out_path.write_text(json.dumps(report, indent=2), encoding="utf-8")
    log(f"[TerrainLab] COMPLETE -> {out_path}")


try:
    main()
except Exception as exc:
    unreal.log_error(f"[TerrainLab] FAILED: {exc}")
    raise
