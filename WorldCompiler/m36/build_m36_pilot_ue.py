"""M3.6 Unreal builder (UE 5.3.2; UnrealEditor-Cmd -ExecutePythonScript, run through run_m36_ue.ps1 under the Unreal lock).

  M36_MODE=pilot (default)  -> /Game/Tricity_UT/Experiments/M36/LV_RoadFactoryV4_Pilot   (Demo A, real Purv Marg segment)
  M36_MODE=lab              -> /Game/Tricity_UT/Experiments/M36/LV_RoadFactoryV4_Lab     (Demo B, synthetic profile lab)

Everything is created under /Game/Tricity_UT/Experiments/M36/ (materials, meshes, game mode, maps).
Reads only: WorldData/Compiled_v4_highway/<segment>, WorldData/M36/{terrain,context,pilot_plan.json}, existing shared textures/props.
Never modifies: Tricity Master, FreeRoam, EXP01, RefKit maps, M3.1-M3.4 outputs, corridor collision assets, shared textures.
"""
import glob
import json
import math
import os
import sys
import time
from collections import defaultdict
from pathlib import Path

import unreal

ROOT = Path(r"D:\uegame\amityhorror")
WC = ROOT / "WorldCompiler"
for p in (WC, WC / "m35"):
    if str(p) not in sys.path:
        sys.path.insert(0, str(p))
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor  # noqa: E402
from tricity.road_v4.section import build_section  # noqa: E402

MODE = os.environ.get("M36_MODE", "pilot")
V4 = WC / "WorldData/Compiled_v4_highway"
M36W = WC / "WorldData/M36"
REPORT = WC / ("m36/M36_%s_BUILD_REPORT.json" % MODE.upper())
BASE = "/Game/Tricity_UT/Experiments/M36"
MATD = BASE + "/Materials"
MESHD = BASE + "/Meshes"
MAP = BASE + ("/LV_RoadFactoryV4_Pilot" if MODE == "pilot" else "/LV_RoadFactoryV4_Lab")
ENV = "/Game/Tricity_UT/Environment/Materials"
SUK = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets"
EXCH = "/Game/Tricity_UT/Shared/Exchange/material_set"
MEGA = "/Game/Megascans/Surfaces"
M = 100.0

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
ses = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
tools = unreal.AssetToolsHelpers.get_asset_tools()
GS_E = unreal.GeometryScript_MeshEdits
GS_M = unreal.GeometryScript_Materials
GS_NEW = unreal.GeometryScript_NewAssetUtils
LOG, WARN = [], []


def log(m):
    LOG.append(m); unreal.log("[M36] " + m)


def warn(m):
    WARN.append(m); unreal.log_warning("[M36] WARN " + m)


def load_first(paths):
    for p in paths:
        if p and eal.does_asset_exist(p):
            a = unreal.load_asset(p)
            if a is not None:
                return a
    return None


def ensure_dir(d):
    if not eal.does_directory_exist(d):
        eal.make_directory(d)


# =============================================================================================== materials
class MB:
    def __init__(self, mat):
        self.mat = mat; self.y = 0

    def node(self, cls, x=0, y=0, **props):
        e = mel.create_material_expression(self.mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def c(self, src, dst, pin="", spin=""):
        mel.connect_material_expressions(src, spin, dst, pin); return dst

    def k(self, v):
        return self.node(unreal.MaterialExpressionConstant, r=float(v))

    def sp(self, n, v):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=unreal.Name(n), default_value=float(v))

    def vp(self, n, rgba):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=unreal.Name(n), default_value=unreal.LinearColor(*rgba))

    def bin(self, cls, a, b, ap="", bp=""):
        n = self.node(cls); self.c(a, n, "A", ap); self.c(b, n, "B", bp); return n

    def add(self, a, b): return self.bin(unreal.MaterialExpressionAdd, a, b)
    def sub(self, a, b): return self.bin(unreal.MaterialExpressionSubtract, a, b)
    def mul(self, a, b): return self.bin(unreal.MaterialExpressionMultiply, a, b)

    def lerp(self, a, b, t):
        n = self.node(unreal.MaterialExpressionLinearInterpolate); self.c(a, n, "A"); self.c(b, n, "B"); self.c(t, n, "Alpha"); return n

    def sat(self, a):
        n = self.node(unreal.MaterialExpressionSaturate); self.c(a, n); return n

    def mask(self, a, r=False, g=False, b=False, al=False, spin=""):
        n = self.node(unreal.MaterialExpressionComponentMask, r=r, g=g, b=b, a=al); self.c(a, n, "", spin); return n

    def mpc(self, coll, name):
        return self.node(unreal.MaterialExpressionCollectionParameter, collection=coll, parameter_name=unreal.Name(name))

    def custom(self, code, inputs, desc):
        ins = []
        for nm, _ in inputs:
            ci = unreal.CustomInput(); ci.set_editor_property("input_name", unreal.Name(nm)); ins.append(ci)
        n = self.node(unreal.MaterialExpressionCustom, code=code, description=desc, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                      inputs=ins)
        for nm, src in inputs:
            self.c(src, n, nm)
        return n

    def noise(self, pos, scale, levels):
        n = self.node(unreal.MaterialExpressionNoise, scale=scale, levels=levels, output_min=0.0, output_max=1.0,
                      noise_function=unreal.NoiseFunction.NOISEFUNCTION_SIMPLEX_TEX)
        self.c(pos, n, "Position"); return n


def sampler_type(tex):
    cs = tex.get_editor_property("compression_settings"); srgb = tex.get_editor_property("srgb")
    T = unreal.TextureCompressionSettings; S = unreal.MaterialSamplerType
    if cs == T.TC_NORMALMAP:
        return S.SAMPLERTYPE_NORMAL
    if cs == T.TC_MASKS:
        return S.SAMPLERTYPE_MASKS
    if cs in (T.TC_GRAYSCALE, T.TC_ALPHA):
        return S.SAMPLERTYPE_GRAYSCALE if srgb else S.SAMPLERTYPE_LINEAR_GRAYSCALE
    return S.SAMPLERTYPE_COLOR if srgb else S.SAMPLERTYPE_LINEAR_COLOR


WEAR_HLSL = """float x = (T - Off) / LaneW;
float f = frac(x);
float w = exp(-pow((f - 0.27) / Wd, 2.0)) + exp(-pow((f - 0.73) / Wd, 2.0));
return saturate(w) * step(0.0, x) * step(x, Lanes);"""
EDGE_HLSL = """float d = min(T - T0, T1 - T);
return saturate(1.0 - d / DW);"""


def build_surface_master(name, types):
    """UV-driven road surface master. UV0 = road-aligned texture coords (chainage/tile, lateral/tile) from the v4 factory,
    UV1 = (global chainage m, lateral t m) for wheel-path wear and edge dust; world-space noise only for macro variation/patches;
    weather from MPC_TricityEnvironment (RoadWetness, PuddleIntensity, SurfaceDust, DustTintColor)."""
    path = MATD + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset(name, MATD, unreal.Material, unreal.MaterialFactoryNew())
    b = MB(mat)
    mpc = unreal.load_asset(ENV + "/MPC_TricityEnvironment")
    uv0 = b.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv1 = b.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    uvs = b.mask(b.vp("UVScale", (1.0, 1.0, 0.0, 0.0)), r=True, g=True)
    uvt = b.mul(uv0, uvs)

    def tex(pname, default, st):
        e = b.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=unreal.Name(pname), sampler_type=st)
        e.set_editor_property("texture", default)
        b.c(uvt, e, "UVs"); return e
    bc_t = tex("BaseColorTex", types["bc"][0], types["bc"][1])
    n_t = tex("NormalTex", types["n"][0], types["n"][1])
    o_t = tex("ORMTex", types["orm"][0], types["orm"][1])
    # baked-paint removal (Megascans Fine_Road has a dashed white line baked into its scan; with road-aligned UVs it would repeat as
    # ghost dashes): paint pixels (high luminance) are replaced by the same texture half a tile across, where the scan has no paint.
    uvt_alt = b.add(uvt, b.mask(b.vp("DePaintOffset", (0.0, 0.5, 0.0, 0.0)), r=True, g=True))

    def tex_alt(pname, default, st):
        e = b.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=unreal.Name(pname), sampler_type=st)
        e.set_editor_property("texture", default)
        b.c(uvt_alt, e, "UVs"); return e
    bc_a = tex_alt("BaseColorTex", types["bc"][0], types["bc"][1])
    n_a = tex_alt("NormalTex", types["n"][0], types["n"][1])
    o_a = tex_alt("ORMTex", types["orm"][0], types["orm"][1])
    dot = b.node(unreal.MaterialExpressionDotProduct)
    b.c(b.mask(bc_t, r=True, g=True, b=True), dot, "A")
    b.c(b.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0.3, 0.59, 0.11, 1)), dot, "B")
    pmask = b.sat(b.mul(b.sub(dot, b.sp("DePaintThreshold", 0.20)), b.sp("DePaintSharpness", 9.0)))
    # blurred luminance (mip bias +2.5) widens the mask over the paint's soft edges, which a per-pixel threshold misses
    blur = b.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=unreal.Name("BaseColorTex"), sampler_type=types["bc"][1],
                  mip_value_mode=unreal.TextureMipValueMode.TMVM_MIP_BIAS, const_mip_value=0)
    blur.set_editor_property("texture", types["bc"][0])
    b.c(uvt, blur, "UVs"); b.c(b.k(2.5), blur, "Bias")
    dot2 = b.node(unreal.MaterialExpressionDotProduct)
    b.c(b.mask(blur, r=True, g=True, b=True), dot2, "A")
    b.c(b.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0.3, 0.59, 0.11, 1)), dot2, "B")
    pmask = b.node(unreal.MaterialExpressionMax); b.c(b.sat(b.mul(b.sub(dot, b.sp("DePaintThreshold", 0.20)), b.sp("DePaintSharpness", 9.0))), pmask, "A")
    b.c(b.sat(b.mul(b.sub(dot2, b.sp("DePaintBlurThreshold", 0.13)), b.k(14.0))), pmask, "B")
    sw = {}
    for key, main, alt, chans in (("bc", bc_t, bc_a, dict(r=True, g=True, b=True)), ("n", n_t, n_a, dict(r=True, g=True, b=True)),
                                  ("o", o_t, o_a, dict(r=True, g=True, b=True))):
        mixed = b.lerp(b.mask(main, **chans), b.mask(alt, **chans), pmask)
        s_ = b.node(unreal.MaterialExpressionStaticSwitchParameter, parameter_name=unreal.Name("RemoveBakedPaint"), default_value=False)
        b.c(mixed, s_, "True"); b.c(b.mask(main, **chans), s_, "False")
        sw[key] = s_
    wpos = b.node(unreal.MaterialExpressionWorldPosition)
    t_lat = b.mask(uv1, g=True)
    # --- parameters
    tint = b.mask(b.vp("AlbedoTint", (1, 1, 1, 1)), r=True, g=True, b=True)
    rmin, rmax = b.sp("RoughnessMin", 0.45), b.sp("RoughnessMax", 0.95)
    nstr = b.sp("NormalStrength", 1.0)
    macro_s = b.sp("MacroStrength", 0.10)
    age = b.sp("Age", 0.0); age_l = b.sp("AgeLighten", 1.25)
    wear_s = b.sp("WearStrength", 0.0); wear_d = b.sp("WearDarken", 0.80)
    dust_s = b.sp("EdgeDustStrength", 0.0); dust_u = b.sp("UniformDust", 0.0)
    patch_s = b.sp("PatchStrength", 0.0); patch_a = b.sp("PatchAmount", 0.25)
    wet_d = b.sp("WetDarken", 0.50); wet_r = b.sp("WetRoughness", 0.10); wet_resp = b.sp("WetnessResponse", 1.0)
    # --- masks
    n_macro = b.noise(wpos, 0.0012, 3)
    n_patch = b.noise(wpos, 0.0022, 2)
    macro = b.lerp(b.sub(b.k(1.0), macro_s), b.add(b.k(1.0), macro_s), n_macro)
    patch = b.mul(b.sat(b.mul(b.sub(n_patch, b.sub(b.k(1.0), patch_a)), b.k(5.0))), patch_s)
    wear = b.mul(b.custom(WEAR_HLSL, [("T", t_lat), ("Off", b.sp("LaneOffset", 0.25)), ("LaneW", b.sp("LaneWidth", 3.5)),
                                      ("Wd", b.sp("WheelPathWidth", 0.07)), ("Lanes", b.sp("LaneCount", 2.0))], "WheelPathWear"), wear_s)
    edge = b.custom(EDGE_HLSL, [("T", t_lat), ("T0", b.sp("EdgeT0", 0.0)), ("T1", b.sp("EdgeT1", 7.3)), ("DW", b.sp("EdgeDustWidth", 0.7))], "EdgeDust")
    eff_wet = b.sat(b.mul(b.mpc(mpc, "RoadWetness"), wet_resp))
    pud_i = b.mpc(mpc, "PuddleIntensity")
    pud = b.mul(b.mul(b.sat(b.mul(b.sub(b.lerp(b.k(0.16), b.k(0.68), pud_i), n_macro), b.k(14.0))), b.sat(b.mul(pud_i, b.k(2.2)))),
                b.sat(b.add(b.k(0.35), edge)))
    dust = b.mul(b.mul(b.sat(b.add(b.mul(edge, dust_s), dust_u)), b.add(b.k(0.6), b.mpc(mpc, "SurfaceDust"))), b.sub(b.k(1.0), eff_wet))
    # --- base colour
    bc = b.mul(b.mul(sw["bc"], tint), macro)
    des = b.node(unreal.MaterialExpressionDesaturation); b.c(bc, des); b.c(b.k(1.0), des, "Fraction")
    bc = b.lerp(bc, b.mul(des, age_l), age)
    bc = b.lerp(bc, b.mul(bc, b.k(0.78)), patch)
    bc = b.mul(bc, b.lerp(b.k(1.0), wear_d, wear))
    bc = b.lerp(bc, b.mask(b.mpc(mpc, "DustTintColor"), r=True, g=True, b=True), b.mul(dust, b.k(0.6)))
    bc = b.mul(bc, b.lerp(b.k(1.0), wet_d, eff_wet))
    bc = b.lerp(bc, b.mul(bc, b.k(0.55)), pud)
    # --- roughness
    r = b.lerp(rmin, rmax, b.mask(sw["o"], g=True))
    r = b.sub(r, b.mul(wear, b.k(0.12)))
    r = b.sat(b.add(r, b.mul(dust, b.k(0.15))))
    r = b.lerp(r, wet_r, eff_wet)
    r = b.lerp(r, b.k(0.03), pud)
    # --- normal / AO / specular
    nrm = b.lerp(b.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0, 0, 1, 1)), sw["n"],
                 b.mul(nstr, b.sub(b.k(1.0), pud)))
    ao = b.lerp(b.k(1.0), b.mask(sw["o"], r=True), b.sp("AOStrength", 0.8))
    spec = b.lerp(b.k(0.5), b.k(0.65), eff_wet)
    MP = unreal.MaterialProperty
    mel.connect_material_property(bc, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(r, "", MP.MP_ROUGHNESS)
    mel.connect_material_property(nrm, "", MP.MP_NORMAL)
    mel.connect_material_property(ao, "", MP.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(spec, "", MP.MP_SPECULAR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    st = mel.get_statistics(mat)
    log("master %s: PS=%d VS=%d samples=%d" % (name, st.num_pixel_shader_instructions, st.num_vertex_shader_instructions, st.num_pixel_texture_samples))
    return mat


def build_paint_master():
    name = "M_RoadV4_Paint"
    path = MATD + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset(name, MATD, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    b = MB(mat)
    mpc = unreal.load_asset(ENV + "/MPC_TricityEnvironment")
    uv0 = b.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    wpos = b.node(unreal.MaterialExpressionWorldPosition)
    across = b.mask(uv0, g=True)
    absn = b.node(unreal.MaterialExpressionAbs); b.c(b.sub(across, b.k(0.5)), absn)
    edge = b.mul(absn, b.k(2.0))                                           # 0 centre .. 1 edge of the line
    n_chip = b.noise(wpos, 0.09, 2)
    n_dirt = b.noise(wpos, 0.004, 2)
    chip = b.sp("ChipAmount", 0.18)
    opac = b.sat(b.mul(b.sub(n_chip, b.mul(chip, b.add(b.k(0.6), b.mul(edge, b.k(0.8))))), b.k(8.0)))
    col = b.mask(b.vp("PaintColor", (0.80, 0.80, 0.77, 1)), r=True, g=True, b=True)
    col = b.mul(col, b.lerp(b.k(1.0), b.sp("DirtDarken", 0.80), n_dirt))
    eff_wet = b.mpc(mpc, "RoadWetness")
    col = b.mul(col, b.lerp(b.k(1.0), b.k(0.75), eff_wet))
    rough = b.lerp(b.sp("PaintRoughness", 0.55), b.k(0.12), eff_wet)
    MP = unreal.MaterialProperty
    mel.connect_material_property(col, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", MP.MP_ROUGHNESS)
    mel.connect_material_property(opac, "", MP.MP_OPACITY_MASK)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


def make_mi(name, parent, scalars=None, vectors=None, textures=None, switches=None):
    path = MATD + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = tools.create_asset(name, MATD, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    for k, v in (textures or {}).items():
        mel.set_material_instance_texture_parameter_value(mi, k, v)
    for k, v in (switches or {}).items():
        mel.set_material_instance_static_switch_parameter_value(mi, k, bool(v))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def build_materials(sec):
    ensure_dir(MATD)
    T = lambda p: unreal.load_asset(p)
    sets = {
        "asphalt": (MEGA + "/Fine_Road_vgdlejpew/T_Fine_Road_vgdlejpew_2K_D", MEGA + "/Fine_Road_vgdlejpew/T_Fine_Road_vgdlejpew_2K_N",
                    MEGA + "/Fine_Road_vgdlejpew/T_FineRoad_vgdlejpew_2K_ORDp"),
        "gutter": (MEGA + "/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_D", MEGA + "/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_N",
                   MEGA + "/Concrete_Pavement_wfxjchj/T_ConcretePavement_wfxjchj_2K_ORDp"),
    }
    for key, aid in (("kerb", "mat_kerb_concrete_v01"), ("kerb_bw", "mat_kerb_painted_chd_v01"), ("footpath", "mat_footpath_concrete_worn_v01"),
                     ("soil", "mat_roadside_dirt_v01")):
        sets[key] = tuple("%s/%s/T_%s_%s" % (EXCH, aid, aid, ch) for ch in ("basecolor", "normal", "orm"))
    tex = {}
    for key, ps in sets.items():
        ts = [T(p) for p in ps]
        if any(t is None for t in ts):
            raise RuntimeError("texture missing for %s: %s" % (key, ps))
        tex[key] = ts
    masters = {}

    def master_for(key):
        bc, n, o = tex[key]
        sig = (sampler_type(bc), sampler_type(n), sampler_type(o))
        if sig not in masters:
            name = "M_RoadV4_Surface" if not masters else "M_RoadV4_Surface_V%d" % (len(masters) + 1)
            masters[sig] = build_surface_master(name, {"bc": (bc, sig[0]), "n": (n, sig[1]), "orm": (o, sig[2])})
        return masters[sig]

    def tx(key):
        bc, n, o = tex[key]
        return {"BaseColorTex": bc, "NormalTex": n, "ORMTex": o}
    lane0 = sec.lane_edges_t[0]
    mis = {
        "asphalt": make_mi("MI_RoadV4_Asphalt_ChdAged", master_for("asphalt"), {
            "WearStrength": 1.0, "WearDarken": 0.80, "LaneOffset": lane0, "LaneWidth": sec.lane_edges_t[1] - sec.lane_edges_t[0],
            "LaneCount": len(sec.lane_edges_t) - 1, "EdgeDustStrength": 1.0, "EdgeT0": 0.0, "EdgeT1": sec.gutter_t[0], "EdgeDustWidth": 0.7,
            "PatchStrength": 0.6, "PatchAmount": 0.12, "Age": 0.35, "AgeLighten": 1.30, "MacroStrength": 0.12,
            "RoughnessMin": 0.55, "RoughnessMax": 0.95}, {"AlbedoTint": (1.0, 0.98, 0.95, 1)}, tx("asphalt"), {"RemoveBakedPaint": True}),
        "gutter_concrete": make_mi("MI_RoadV4_Gutter", master_for("gutter"), {"UniformDust": 0.35, "Age": 0.3, "MacroStrength": 0.12},
                                   {"UVScale": (1.0, 1.0, 0, 0)}, tx("gutter")),
        "kerb_concrete": make_mi("MI_RoadV4_Kerb", master_for("kerb"), {"Age": 0.2, "MacroStrength": 0.08}, {"UVScale": (1.0, 1.0, 0, 0)}, tx("kerb")),
        # 2048x1024 texture holds 2 black + 2 white 500 mm blocks -> 2 m per tile along u (kerb tile = 1 m), ~0.4 m of kerb height per tile in v
        "kerb_painted": make_mi("MI_RoadV4_Kerb_BW", master_for("kerb_bw"), {"MacroStrength": 0.05}, {"UVScale": (0.5, 2.5, 0, 0)}, tx("kerb_bw")),
        "footpath": make_mi("MI_RoadV4_Footpath", master_for("footpath"), {"Age": 0.15, "MacroStrength": 0.10, "UniformDust": 0.1},
                            {"UVScale": (1.0, 1.0, 0, 0)}, tx("footpath")),
        "median_soil": make_mi("MI_RoadV4_MedianSoil", master_for("soil"), {"MacroStrength": 0.15}, {"UVScale": (1.0, 1.0, 0, 0), "AlbedoTint": (0.62, 0.60, 0.52, 1)}, tx("soil")),
        "marking_white": make_mi("MI_RoadV4_Paint_White", build_paint_master(), {"ChipAmount": 0.16}, None, None),
    }
    log("materials: %d masters, %d MIs" % (len(masters), len(mis)))
    return mis, [m.get_path_name() for m in masters.values()]


# =============================================================================================== meshes
def bufs_to_dm(sections, ox, oy):
    dm = unreal.DynamicMesh()
    for i, m in enumerate(sections):
        b = unreal.GeometryScriptSimpleMeshBuffers()
        b.vertices = [unreal.Vector((v[0] - ox) * M, -(v[1] - oy) * M, v[2] * M) for v in m["v"]]
        if m.get("n"):
            b.normals = [unreal.Vector(n[0], -n[1], n[2]) for n in m["n"]]
        b.uv0 = [unreal.Vector2D(u[0], u[1]) for u in (m.get("uv") or [[0, 0]] * len(m["v"]))]
        b.uv1 = [unreal.Vector2D(u[0], u[1]) for u in (m.get("uv1") or [[0, 0]] * len(m["v"]))]
        b.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in m["t"]]
        tmp = unreal.DynamicMesh()
        GS_E.append_buffers_to_mesh(tmp, b)
        GS_M.enable_material_i_ds(tmp)
        if i:
            GS_M.remap_material_i_ds(tmp, 0, i)
        GS_E.append_mesh(dm, tmp, unreal.Transform())
    return dm


def full_precision(sm):
    try:
        bs = ses.get_lod_build_settings(sm, 0)
        bs.set_editor_property("use_full_precision_u_vs", True)      # chainage UVs reach ~2.4k: half floats would quantise to metres
        bs.set_editor_property("generate_lightmap_u_vs", False)      # UV1 carries chainage/lateral metres, must not be overwritten
        bs.set_editor_property("recompute_normals", False)
        ses.set_lod_build_settings(sm, 0, bs)
        return True
    except Exception as exc:
        warn("build settings: %s" % exc); return False


def make_mesh(path, sections, slot_names, mats, ox, oy, collision=False):
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", not any(s.get("n") for s in sections))
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", collision)
    res = GS_NEW.create_new_static_mesh_asset_from_mesh(bufs_to_dm(sections, ox, oy), path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        raise RuntimeError("mesh creation failed " + path)
    full_precision(sm)
    sm.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=mats.get(n), material_slot_name=n) for n in slot_names])
    if collision:
        bs = sm.get_editor_property("body_setup")
        bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        bs.set_editor_property("double_sided_geometry", True)
        for s in range(len(slot_names)):
            ses.enable_section_collision(sm, True, 0, s)
    else:
        for s in range(len(slot_names)):
            ses.enable_section_collision(sm, False, 0, s)
    eal.save_loaded_asset(sm)
    return sm


def build_v4_segment(seg, mis, folder):
    d = V4 / seg
    man = json.loads((d / "manifest.json").read_text(encoding="utf-8"))
    out = {"segment": seg, "sha": man["content_sha256"], "chunks": []}
    md = MESHD + "/" + seg
    ensure_dir(md)
    for f in sorted(glob.glob(str(d / "chunks" / "*.json"))):
        c = json.loads(Path(f).read_text(encoding="utf-8"))
        cid = c["chunk_id"]
        v0 = c["visual"]["asphalt"]["v"][0]
        ox, oy = round(v0[0]), round(v0[1])
        names = [k for k in c["visual"] if c["visual"][k].get("t")]
        secs = [c["visual"][k] for k in names]
        if c.get("markings") and c["markings"].get("t"):
            names.append("marking_white"); secs.append(c["markings"])
        vis = make_mesh("%s/SM_V4Vis_%s" % (md, cid), secs, names, mis, ox, oy)
        col_secs = [s for s in (c.get("collision"), c.get("collision_median")) if s and s.get("t")]
        col = make_mesh("%s/SM_V4Col_%s" % (md, cid), [{"v": s["v"], "t": s["t"]} for s in col_secs], ["col%d" % i for i in range(len(col_secs))],
                        {}, ox, oy, collision=True)
        a = eas.spawn_actor_from_object(vis, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label("M36_RoadVis_" + cid); a.set_folder_path(folder + "/Visual")
        a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        b = eas.spawn_actor_from_object(col, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        b.set_actor_label("M36_RoadCol_" + cid); b.set_folder_path(folder + "/Collision")
        b.static_mesh_component.set_visibility(False, True); b.set_actor_hidden_in_game(True)
        b.static_mesh_component.set_collision_profile_name("BlockAll")
        out["chunks"].append({"chunk": cid, "sections": names, "tris_vis": sum(len(s["t"]) for s in secs),
                              "tris_col": sum(len(s["t"]) for s in col_secs), "origin": [ox, oy]})
    log("v4 %s: %d chunks" % (seg, len(out["chunks"])))
    return out


# =============================================================================================== roadside (v4 grammar anchors)
def norm_scale(sm, target_h):
    return target_h * M / max(1.0, sm.get_bounds().box_extent.z * 2.0)


def hism(world, label, folder, sm, xs, collision=False, cull=60000):
    holder, root = spawn_hism_container_actor(world, label, folder)
    if xs:
        cx = sum(t.translation.x for t in xs) / len(xs); cy = sum(t.translation.y for t in xs) / len(xs)
        holder.set_actor_location(unreal.Vector(cx, cy, min(t.translation.z for t in xs)), False, False)
    return add_hism_instances(holder, root, "HISM_0", sm, xs, enable_collision=collision, cast_shadow=True, start_cull_cm=0, end_cull_cm=cull)


def build_roadside(world, seg, folder):
    rs = json.loads((V4 / seg / "roadside.json").read_text(encoding="utf-8"))["layers"]
    out = {}
    hedge = load_first([SUK + "/Foliage/SM_Realism_MedianHedge_B", SUK + "/Foliage/SM_Realism_MedianHedge_A"])
    lamp = load_first([SUK + "/Props/SM_Realism_TwinArmLamp"])
    grate = load_first([SUK + "/Props/SM_Realism_DrainGrate"])
    trees = [t for t in (load_first(["/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01"]),
                         load_first(["/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree02/SM_green-tree02"])) if t]
    X = lambda p, yaw, s: unreal.Transform(unreal.Vector(p[0] * M, -p[1] * M, p[2] * M), unreal.Rotator(0.0, 0.0, -yaw), unreal.Vector(*s))
    if hedge:
        ex = hedge.get_bounds().box_extent
        xs = []
        for h in rs.get("median_hedge", []):
            sy = max(0.4, (h["median_width_m"] * 0.45) * M / max(1.0, 2 * ex.y))
            xs.append(X(h["pos"], h["yaw_deg"], (1.05 * 1.6 * M / max(1.0, 2 * ex.x), sy, 0.9)))
        out["median_hedge"] = hism(world, "M36_MedianHedge", folder, hedge, xs, cull=30000)
    if lamp:
        xs = [X(p["pos"], p["yaw_deg"], (1.0, 1.0, 1.05)) for p in rs.get("median_lights", [])]
        out["median_lights"] = hism(world, "M36_MedianLamps", folder, lamp, xs, collision=True, cull=80000)
        # night: the lamp mesh is emissive-free -> one downward spot per arm (placeholder photometry, not surveyed)
        ex = lamp.get_bounds().box_extent; org = lamp.get_bounds().origin
        arm = max(ex.x, ex.y) * 0.85; along_x = ex.x >= ex.y
        nl = 0
        for p in rs.get("median_lights", []):
            for sgn in (-1, 1):
                lx, ly = (arm * sgn, 0.0) if along_x else (0.0, arm * sgn)
                yaw = math.radians(-p["yaw_deg"])
                wx = p["pos"][0] * M + lx * math.cos(yaw) - ly * math.sin(yaw)
                wy = -p["pos"][1] * M + lx * math.sin(yaw) + ly * math.cos(yaw)
                wz = p["pos"][2] * M + (org.z + ex.z) * 1.05 - 40.0
                s = eas.spawn_actor_from_class(unreal.SpotLight, unreal.Vector(wx, wy, wz), unreal.Rotator(0.0, -90.0, 0.0))
                c = s.spot_light_component
                c.set_mobility(unreal.ComponentMobility.MOVABLE)
                c.set_editor_property("intensity_units", unreal.LightUnits.LUMENS)
                c.set_intensity(4500.0); c.set_attenuation_radius(2600.0); c.set_outer_cone_angle(68.0); c.set_inner_cone_angle(40.0)
                c.set_light_color(unreal.LinearColor(1.0, 0.86, 0.66, 1.0)); c.set_cast_shadows(False)
                s.set_actor_label("M36_LampLight_%02d" % nl); s.set_folder_path(folder + "/LampLights"); nl += 1
        out["lamp_lights"] = nl
    if grate:
        out["drain_grates"] = hism(world, "M36_DrainGrates", folder, grate,
                                   [X(p["pos"], p["yaw_deg"], (p.get("scale", 1.0),) * 3) for p in rs.get("drain_grates", [])], cull=12000)
    if trees:
        by = defaultdict(list)
        for i, p in enumerate(rs.get("avenue_trees", [])):
            sm = trees[i % len(trees)]
            s = norm_scale(sm, 11.0) * p.get("scale", 1.0)
            by[sm.get_path_name()].append((sm, X(p["pos"], p["yaw_deg"], (s, s, s))))
        n = 0
        for k, lst in by.items():
            n += hism(world, "M36_AvenueTrees_%d" % n, folder, lst[0][0], [x for _, x in lst], cull=90000)
        out["avenue_trees"] = n
    out["placeholder_quality"] = ("hedge/lamp/grate = SukhnaLakeRealism kit, trees = STF green trees (not neem/peepal/arjun); "
                                  "see M36_ASSET_MANIFEST.json for the requested replacements")
    log("roadside %s: %s" % (seg, out))
    return out


# =============================================================================================== legacy context (pilot only)
def build_context(world):
    import build_freeroam_ue as FR
    rm = {k: load_first(v) for k, v in {
        "asphalt": [ENV + "/MI_Env_Asphalt"], "marking": [ENV + "/MI_Env_RoadMarking"], "kerb": [ENV + "/MI_Env_Kerb"],
        "kerb_bw": [SUK + "/Materials/MI_Realism_Kerb_BW", ENV + "/MI_Env_Kerb"], "pave": [ENV + "/MI_Env_Pavement"],
        "foot": [ENV + "/MI_Env_Footpath"], "soil": [ENV + "/MI_Env_Soil"]}.items()}
    road_mats = {"asphalt": rm["asphalt"], "bridge_deck": rm["asphalt"], "marking": rm["marking"], "kerb": rm["kerb"],
                 "pavement": rm["pave"], "median_kerb": rm["kerb_bw"], "median_cap": rm["pave"], "footpath": rm["foot"],
                 "cycleway": rm["foot"], "visual_skirt": rm["soil"], "bridge_parapet": rm["kerb"], "bridge_pier": rm["pave"],
                 "retaining_wall": rm["pave"]}
    ld = MESHD + "/Legacy"
    ensure_dir(ld)
    out = {"visual": 0, "collision": 0}
    for f in sorted((M36W / "context").glob("visual_*.json")):
        cj = json.loads(f.read_text(encoding="utf-8"))
        path = "%s/SM_M36LegacyVis_%s" % (ld, cj["meta"]["chunk_id"])
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        sm = FR._build_visual_chunk(cj, path, road_mats)
        if sm is None:
            continue
        o = cj["meta"]["origin_enu_m"]
        a = eas.spawn_actor_from_object(sm, unreal.Vector(o[0] * M, -o[1] * M, 0.0), unreal.Rotator())
        a.set_actor_label("M36_LegacyVis_" + cj["meta"]["chunk_id"]); a.set_folder_path("M36/Legacy_v3/Visual")
        a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        out["visual"] += 1
    for f in sorted((M36W / "context").glob("collision_*.json")):
        cj = json.loads(f.read_text(encoding="utf-8"))
        path = "%s/SM_M36LegacyCol_%s" % (ld, cj["meta"]["chunk_id"])
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        sm = FR._build_collision_chunk(cj, path)
        if sm is None:
            continue
        o = cj["meta"]["origin_enu_m"]
        a = eas.spawn_actor_from_object(sm, unreal.Vector(o[0] * M, -o[1] * M, 0.0), unreal.Rotator())
        a.set_actor_label("M36_LegacyCol_" + cj["meta"]["chunk_id"]); a.set_folder_path("M36/Legacy_v3/Collision")
        a.static_mesh_component.set_visibility(False, True); a.set_actor_hidden_in_game(True)
        a.static_mesh_component.set_collision_profile_name("BlockAll")
        out["collision"] += 1
    props = json.loads((M36W / "context/props.json").read_text(encoding="utf-8"))
    by = defaultdict(list)
    for p in props:
        by[p["mesh"]].append(p)
    n = 0
    for mp, lst in sorted(by.items()):
        sm = load_first([mp])
        if sm is None:
            warn("legacy prop mesh missing " + mp); continue
        xs = [unreal.Transform(unreal.Vector(p["x"] * M, -p["y"] * M, p["z"] * M), unreal.Rotator(0.0, 0.0, -float(p.get("yaw_deg", 0.0))),
                               unreal.Vector(*p.get("scale", [1, 1, 1]))) for p in lst]
        n += hism(world, "M36_LegacyProps_" + mp.split("/")[-1], "M36/Legacy_v3/Props", sm, xs, cull=42000)
    out["props"] = n
    cube = load_first(["/Engine/BasicShapes/Cube"])
    bm = {"com": load_first([SUK + "/Materials/MI_Realism_ChandigarhBrick", ENV + "/MI_Env_BuildingPlaster"]),
          "res": load_first([SUK + "/Materials/MI_Realism_chandigarh_plaster", ENV + "/MI_Env_BuildingPlaster"])}
    per = defaultdict(list)
    for b in json.loads((M36W / "context/buildings.json").read_text(encoding="utf-8")):
        k = "com" if (b["cls"] or "").lower() in ("commercial", "retail", "institutional", "education") else "res"
        h = max(4.0, min(42.0, float(b["h"])))
        per[k].append(unreal.Transform(unreal.Vector(b["cx"] * M, -b["cy"] * M, (b["bz"] + h / 2) * M), unreal.Rotator(0.0, 0.0, -b["yaw_enu_deg"]),
                                       unreal.Vector(max(1.0, b["w"]), max(1.0, b["d"]), h)))
    nb = 0
    for k, xs in per.items():
        holder, root = spawn_hism_container_actor(world, "M36_CtxBuildings_" + k, "M36/Legacy_v3/Buildings")
        nb += add_hism_instances(holder, root, "HISM_0", cube, xs, enable_collision=True, cast_shadow=True, start_cull_cm=0, end_cull_cm=95000)
        for c in holder.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
            if bm.get(k):
                c.set_material(0, bm[k])
    out["buildings"] = nb
    log("legacy context: %s" % out)
    return out


# =============================================================================================== environment + gameplay
def setup_level():
    if eal.does_asset_exist(MAP):
        eal.delete_asset(MAP)
    if not les.new_level_from_template(MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("failed creating " + MAP)
    for a in list(eas.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            eas.destroy_actor(a)
        elif isinstance(a, unreal.DirectionalLight):
            a.set_actor_rotation(unreal.Rotator(0.0, -38.0, -125.0), False)
            a.set_editor_property("tags", [unreal.Name("TricityEnvironmentDirector")])   # activates tricity.time / tricity.weather / tricity.wetness
    ppv = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator())
    ppv.set_editor_property("unbound", True); ppv.set_actor_label("M36_PostProcess"); ppv.set_folder_path("M36/Environment")
    return ues.get_editor_world()


def landscape(world):
    tlib = unreal.TricityTerrainEditorLibrary
    mi_ls = load_first(["/Game/Tricity_UT/RoadLab/Materials/MI_RoadLabLandscape_4L", ENV + "/MI_TricityLandscape_Master"])
    by = {}
    ldir = "/Game/Tricity_UT/RoadLab/Materials/Layers"
    if eal.does_directory_exist(ldir):
        for ap in eal.list_assets(ldir, recursive=False):
            a = unreal.load_asset(ap)
            if isinstance(a, unreal.LandscapeLayerInfoObject):
                by[str(a.get_editor_property("layer_name"))] = a
    infos = [by[n] for n in ("Grass", "Soil", "UrbanGround", "RockShore") if n in by]
    ls = tlib.import_landscape_from_manifest(world, str(M36W / "terrain/terrain_manifest.json"), mi_ls, infos, "M36_Landscape", False)
    if not ls:
        raise RuntimeError("landscape import failed")
    ls.set_folder_path("M36/Terrain")
    return True


def lab_ground(segs):
    """Demo B: flat ground slab + embankment fill under raised synthetic roads (placeholder, untextured context)."""
    cube = load_first(["/Engine/BasicShapes/Cube"])
    soil = load_first([ENV + "/MI_Env_Soil"])
    g = eas.spawn_actor_from_object(cube, unreal.Vector(100 * M, -150 * M, -0.40 * M - 50.0), unreal.Rotator())
    g.set_actor_scale3d(unreal.Vector(700.0, 800.0, 1.0)); g.set_actor_label("M36Lab_Ground"); g.set_folder_path("M36Lab/Ground")
    if soil:
        g.static_mesh_component.set_material(0, soil)
    n = 0
    for seg in segs:
        for ln in json.loads((V4 / seg / "lanes.json").read_text(encoding="utf-8"))["lanes"]:
            if not ln["lane_id"].endswith("_K0"):
                continue
            cl = ln["centreline"]
            for a, b in zip(cl[::3], cl[3::3]):
                zt = min(a[2], b[2]) - 0.30
                if zt < 0.0:
                    continue
                L = math.hypot(b[0] - a[0], b[1] - a[1]); yaw = -math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
                cx, cy = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
                e = eas.spawn_actor_from_object(cube, unreal.Vector(cx * M, -cy * M, (zt - 0.40) / 2 * M), unreal.Rotator(0.0, 0.0, yaw))
                e.set_actor_scale3d(unreal.Vector(L + 0.2, 16.0, max(0.05, zt + 0.40))); e.set_folder_path("M36Lab/Embankment")
                if soil:
                    e.static_mesh_component.set_material(0, soil)
                n += 1
    return n


def game_mode(world, start_tag):
    path = BASE + "/BP_M36GameMode"
    if eal.does_asset_exist(path):
        gm = unreal.load_asset(path)
    else:
        f = unreal.BlueprintFactory(); f.set_editor_property("parent_class", unreal.TricityM35GameMode)
        gm = tools.create_asset("BP_M36GameMode", BASE, unreal.Blueprint, f)
    cdo = unreal.get_default_object(gm.generated_class())
    cdo.set_editor_property("default_pawn_class", unreal.load_asset("/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn").generated_class())
    cdo.set_editor_property("player_controller_class", unreal.TricityMultiplayerPlayerController)
    cdo.set_editor_property("default_start_tag", start_tag)
    imc = load_first(["/Game/VehicleTemplate/Input/IMC_Default"])
    if imc:
        cdo.set_editor_property("vehicle_input_context", imc)
    unreal.BlueprintEditorLibrary.compile_blueprint(gm)
    eal.save_loaded_asset(gm)
    world.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())


def player_start(tag, pos_cm, yaw):
    ps = eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(*pos_cm), unreal.Rotator(0.0, 0.0, yaw))
    ps.set_actor_label("M36_Start_" + tag); ps.set_folder_path("M36/Gameplay"); ps.set_editor_property("player_start_tag", tag)


# =============================================================================================== verification
def trace(world, a, b):
    hit = unreal.SystemLibrary.line_trace_single(world, a, b, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    t = hit.to_tuple()
    if not t or not t[0]:
        return None, None
    return t[4], (t[9].get_actor_label() if t[9] else None)


def verify(world, segs, paths):
    res = {"lane_points": 0, "lane_hits_v4": 0, "lane_max_dz_m": 0.0, "lane_failures": []}
    for seg in segs:
        for ln in json.loads((V4 / seg / "lanes.json").read_text(encoding="utf-8"))["lanes"]:
            cl = ln["centreline"]
            for a, b in zip(cl, cl[1:]):
                for k in range(4):
                    f = k / 4.0
                    x, y, z = a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f
                    p, who = trace(world, unreal.Vector(x * M, -y * M, (z + 3) * M), unreal.Vector(x * M, -y * M, (z - 3) * M))
                    res["lane_points"] += 1
                    if p is not None and who and who.startswith("M36_RoadCol_"):
                        res["lane_hits_v4"] += 1
                        res["lane_max_dz_m"] = max(res["lane_max_dz_m"], abs(p.z / M - z))
                    elif len(res["lane_failures"]) < 30:
                        res["lane_failures"].append([ln["lane_id"], round(x, 2), round(y, 2), who])
    res["lane_max_dz_m"] = round(res["lane_max_dz_m"], 4)
    # drive paths: 0.5 m sampling, largest step between consecutive collision hits (a seam bump detector)
    res["paths"] = {}
    for name, pts in paths.items():
        prev, maxstep, misses, owners, n, where = None, 0.0, 0, defaultdict(int), 0, None
        for a, b in zip(pts, pts[1:]):
            L = math.hypot(b[0] - a[0], b[1] - a[1]); k = max(1, int(L / 0.5))
            for i in range(k):
                f = i / k
                x, y, z = a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f
                p, who = trace(world, unreal.Vector(x * M, -y * M, (z + 4) * M), unreal.Vector(x * M, -y * M, (z - 4) * M))
                n += 1
                if p is None:
                    misses += 1; prev = None; continue
                owners[(who or "?").split("_C252")[0].split("_COR")[0].split("_LAB")[0]] += 1
                zz = p.z / M
                if prev is not None and abs(zz - prev) > maxstep:
                    maxstep = abs(zz - prev); where = [round(x, 1), round(y, 1), who]
                prev = zz
        res["paths"][name] = {"samples": n, "misses": misses, "max_step_m_per_0.5m": round(maxstep, 4), "max_step_at": where, "hit_owners": dict(owners)}
    log("verify: lanes %d/%d max dz %.4f; paths %s" % (res["lane_hits_v4"], res["lane_points"], res["lane_max_dz_m"],
                                                         {k: (v["misses"], v["max_step_m_per_0.5m"]) for k, v in res["paths"].items()}))
    return res


# =============================================================================================== main
def main():
    t0 = time.time()
    for d in (BASE, MATD, MESHD):
        ensure_dir(d)
    sec = build_section("CHD_V2_BOULEVARD", 2, 3.5, 2.5)
    mis, masters = build_materials(sec)
    world = setup_level()
    rep = {"schema": "tricity-m36-build-v1", "mode": MODE, "map": MAP, "materials": {k: v.get_path_name() for k, v in mis.items()},
           "masters": masters, "segments": [], "roadside": {}}
    if MODE == "pilot":
        plan = json.loads((M36W / "pilot_plan.json").read_text(encoding="utf-8"))
        landscape(world)
        segs = ["PURV_MARG_PILOT_A"]
        rep["context"] = build_context(world)
        for tag, s in plan["starts"].items():
            player_start(tag, s["pos"], s["yaw"])
        start_tag = "M36_Approach"
        paths = plan["drive_paths_local"]
    else:
        segs = ["LAB_STRAIGHT", "LAB_DIAGONAL", "LAB_CURVE"]
        rep["embankment_blocks"] = lab_ground(segs)
        paths = {}
        for seg in segs:
            for ln in json.loads((V4 / seg / "lanes.json").read_text(encoding="utf-8"))["lanes"]:
                if ln["lane_id"].endswith("_A_K0"):
                    cl = ln["centreline"]; a, b = cl[0], cl[1]
                    yaw = -math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
                    player_start("M36L_" + seg, [a[0] * M, -a[1] * M, (a[2] + 1.2) * M], yaw)
                    paths[seg + "_A_K0"] = cl
        start_tag = "M36L_LAB_STRAIGHT"
    for seg in segs:
        rep["segments"].append(build_v4_segment(seg, mis, "M36/RoadV4/" + seg))
        rep["roadside"][seg] = build_roadside(world, seg, "M36/Roadside/" + seg)
    game_mode(world, start_tag)
    les.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    rep["verify"] = verify(world, segs, paths)
    rep["warnings"] = WARN; rep["log"] = LOG; rep["elapsed_s"] = round(time.time() - t0, 1)
    REPORT.write_text(json.dumps(rep, indent=1), encoding="utf-8")
    log("DONE %s in %.1fs (warnings %d)" % (MAP, time.time() - t0, len(WARN)))


if les.is_in_play_in_editor():
    raise RuntimeError("refusing to build during PIE")
main()
