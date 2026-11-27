"""M3.7 Unreal builder (UE 5.3.2; UnrealEditor-Cmd -ExecutePythonScript via run_m37_ue.ps1, under the Unreal lock).

    M37_CONFIG=slice     -> /Game/Tricity_UT/Experiments/M37/LV_PurvMarg_CalibrationSlice
    M37_CONFIG=corridor  -> /Game/Tricity_UT/Experiments/M37/LV_PurvMarg_ProductionCorridor

Everything is generated from the offline outputs in WorldData/M37/<config>/ and WorldData/M37/Compiled_v4/ (no hand placement).
All assets are created under /Game/Tricity_UT/Experiments/M37/ (versioned M3.7 materials/MIs/meshes); shared and M3.6 assets are
only READ. The M3.6 builder functions are reused through an isolated namespace whose output folders are redirected to M3.7.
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
CFG_NAME = os.environ.get("M37_CONFIG", "slice")
CFGS = json.loads((WC / "m37/profiles/build_configs_m37.json").read_text(encoding="utf-8"))["configs"]
CFG = CFGS[CFG_NAME]
WD = WC / CFG["workdir"]
V4 = WC / "WorldData/M37/Compiled_v4"
BASE = "/Game/Tricity_UT/Experiments/M37"
MATD = BASE + "/Materials"
TEXD = BASE + "/Textures"
LAYD = BASE + "/Landscape"
MESHD = BASE + "/Meshes"
MAP = CFG["map"]
REPORT = WC / ("m37/data/M37_%s_BUILD_REPORT.json" % CFG_NAME.upper())
LPROF = json.loads((WC / "m37/profiles" / CFG["profiles"]["landscape"]).read_text(encoding="utf-8"))
VPROF = json.loads((WC / "m37/profiles" / CFG["profiles"]["vegetation"]).read_text(encoding="utf-8"))
BPROF = json.loads((WC / "m37/profiles" / CFG["profiles"]["buildings"]).read_text(encoding="utf-8"))
M = 100.0
SKIP_MATERIALS = os.environ.get("M37_SKIP_MATERIALS") == "1"

# ---------------------------------------------------------------------------------------------- reuse the M3.6 builder (isolated)
_src = (WC / "m36/build_m36_pilot_ue.py").read_text(encoding="utf-8")
_src = _src[:_src.index("if les.is_in_play_in_editor():")]
B36 = {"__name__": "m36_lib", "__file__": str(WC / "m36/build_m36_pilot_ue.py")}
exec(compile(_src, "build_m36_pilot_ue.py", "exec"), B36)
B36["MATD"] = MATD                     # M3.7 copies of the road masters/MIs live in the M3.7 folder
B36["MESHD"] = MESHD
B36["V4"] = V4
B36["BASE"] = BASE

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
tools = unreal.AssetToolsHelpers.get_asset_tools()
tlib = unreal.TricityTerrainEditorLibrary
MB = B36["MB"]
LOG, WARN = [], []
ENV = "/Game/Tricity_UT/Environment/Materials"


def log(m):
    LOG.append(m); unreal.log("[M37] " + m)


def warn(m):
    WARN.append(m); unreal.log_warning("[M37] WARN " + m)


def ensure_dir(d):
    if not eal.does_directory_exist(d):
        eal.make_directory(d)


def load(p):
    return unreal.load_asset(p) if p and eal.does_asset_exist(p) else None


def new_material(name, folder=MATD):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())


def finish(mat, label):
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    st = mel.get_statistics(mat)
    log("material %s: PS=%d VS=%d samples=%d" % (label, st.num_pixel_shader_instructions, st.num_vertex_shader_instructions, st.num_pixel_texture_samples))
    return {"ps": st.num_pixel_shader_instructions, "vs": st.num_vertex_shader_instructions, "samples": st.num_pixel_texture_samples}


def mi(name, parent, scalars=None, vectors=None, textures=None, switches=None):
    return B36["make_mi"](name, parent, scalars, vectors, textures, switches)


# ---------------------------------------------------------------------------------------------- textures
def import_textures():
    ensure_dir(TEXD)
    src = Path(r"D:/uegame/amityhorror_build/M37/textures")
    out = {}
    for nm, kind in (("T_M37_AsphaltClean_D", "color"), ("T_M37_AsphaltClean_N", "normal"), ("T_M37_AsphaltClean_ORM", "masks")):
        path = TEXD + "/" + nm
        if not eal.does_asset_exist(path):
            t = unreal.AssetImportTask()
            t.filename = str(src / (nm + ".png")); t.destination_path = TEXD; t.destination_name = nm
            t.automated = True; t.save = False; t.replace_existing = True
            tools.import_asset_tasks([t])
        tex = unreal.load_asset(path)
        if kind == "normal":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP); tex.set_editor_property("srgb", False)
        elif kind == "masks":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS); tex.set_editor_property("srgb", False)
        eal.save_loaded_asset(tex)
        out[kind] = tex
    log("clean asphalt textures imported")
    return out


# ---------------------------------------------------------------------------------------------- road materials (M3.7 versions)
def road_materials(sec, clean):
    ensure_dir(MATD)
    stats = {}
    T = lambda p: unreal.load_asset(p)
    MEGA = "/Game/Megascans/Surfaces"; EXCH = "/Game/Tricity_UT/Shared/Exchange/material_set"
    sets = {"gutter": (MEGA + "/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_D", MEGA + "/Concrete_Pavement_wfxjchj/T_Concrete_Pavement_wfxjchj_2K_N",
                       MEGA + "/Concrete_Pavement_wfxjchj/T_ConcretePavement_wfxjchj_2K_ORDp")}
    for key, aid in (("kerb", "mat_kerb_concrete_v01"), ("kerb_bw", "mat_kerb_painted_chd_v01"), ("footpath", "mat_footpath_concrete_worn_v01"),
                     ("soil", "mat_roadside_dirt_v01")):
        sets[key] = tuple("%s/%s/T_%s_%s" % (EXCH, aid, aid, ch) for ch in ("basecolor", "normal", "orm"))
    tex = {k: [T(p) for p in v] for k, v in sets.items()}
    tex["asphalt"] = [clean["color"], clean["normal"], clean["masks"]]
    # median surface: maintained turf (Chandigarh medians are grassed; slice review showed the dirt texture reading orange)
    g = LPROF["material_layers"][0]["textures"]
    tex["turf"] = [unreal.load_asset(g["base_color"]), unreal.load_asset(g["normal"]), unreal.load_asset(g["roughness"])]
    masters = {}

    def master_for(key):
        bc, n, o = tex[key]
        sig = (B36["sampler_type"](bc), B36["sampler_type"](n), B36["sampler_type"](o))
        if sig not in masters:
            name = "M_M37_RoadSurface" if not masters else "M_M37_RoadSurface_V%d" % (len(masters) + 1)
            masters[sig] = B36["build_surface_master"](name, {"bc": (bc, sig[0]), "n": (n, sig[1]), "orm": (o, sig[2])})
            st = mel.get_statistics(masters[sig]); stats[name] = {"ps": st.num_pixel_shader_instructions, "samples": st.num_pixel_texture_samples}
        return masters[sig]

    def tx(key):
        bc, n, o = tex[key]
        return {"BaseColorTex": bc, "NormalTex": n, "ORMTex": o}
    lane0 = sec.lane_edges_t[0]
    base_asph = {"WearStrength": 0.8, "WearDarken": 0.86, "LaneOffset": lane0, "LaneWidth": sec.lane_edges_t[1] - sec.lane_edges_t[0],
                 "LaneCount": len(sec.lane_edges_t) - 1, "EdgeDustStrength": 1.0, "EdgeT0": 0.0, "EdgeT1": sec.gutter_t[0], "EdgeDustWidth": 0.8,
                 "PatchStrength": 0.45, "PatchAmount": 0.10, "Age": 0.25, "AgeLighten": 1.22, "MacroStrength": 0.10,
                 "RoughnessMin": 0.62, "RoughnessMax": 0.92, "NormalStrength": 0.9}
    # clean scan is ~2.5x finer than the Fine Road scan per tile: UVScale 3.0 on the 8 m profile tile -> ~2.7 m texture repeat
    variants = {
        "asphalt": ("MI_M37_Asphalt_ChdAged", dict(base_asph), {"AlbedoTint": (0.95, 0.98, 1.03, 1), "UVScale": (3.0, 3.0, 0, 0)}),
        "asphalt_new": ("MI_M37_Asphalt_New", dict(base_asph, Age=0.0, WearStrength=0.25, PatchStrength=0.0, EdgeDustStrength=0.4, RoughnessMin=0.55),
                        {"AlbedoTint": (0.80, 0.80, 0.80, 1), "UVScale": (3.0, 3.0, 0, 0)}),
        "asphalt_highway": ("MI_M37_Asphalt_Highway", dict(base_asph, WearStrength=1.0, Age=0.35), {"AlbedoTint": (1.0, 1.0, 1.0, 1), "UVScale": (3.0, 3.0, 0, 0)}),
        "asphalt_residential": ("MI_M37_Asphalt_Residential", dict(base_asph, Age=0.45, PatchStrength=0.7, PatchAmount=0.18, WearStrength=0.4),
                                {"AlbedoTint": (1.10, 1.07, 1.02, 1), "UVScale": (3.0, 3.0, 0, 0)}),
        "asphalt_dusty": ("MI_M37_Asphalt_DustyEdges", dict(base_asph, EdgeDustStrength=1.6, EdgeDustWidth=1.3, UniformDust=0.15),
                          {"AlbedoTint": (1.06, 1.04, 1.0, 1), "UVScale": (3.0, 3.0, 0, 0)}),
    }
    mis = {}
    for key, (name, sc, vec) in variants.items():
        mis[key] = mi(name, master_for("asphalt"), sc, vec, tx("asphalt"), {"RemoveBakedPaint": False})
    mis["gutter_concrete"] = mi("MI_M37_Gutter", master_for("gutter"), {"UniformDust": 0.35, "Age": 0.3, "MacroStrength": 0.12}, {"UVScale": (1.0, 1.0, 0, 0)}, tx("gutter"))
    mis["kerb_concrete"] = mi("MI_M37_Kerb", master_for("kerb"), {"Age": 0.2, "MacroStrength": 0.08}, {"UVScale": (1.0, 1.0, 0, 0)}, tx("kerb"))
    mis["kerb_painted"] = mi("MI_M37_Kerb_BW", master_for("kerb_bw"), {"MacroStrength": 0.05}, {"UVScale": (0.5, 2.5, 0, 0)}, tx("kerb_bw"))
    mis["footpath"] = mi("MI_M37_Footpath", master_for("footpath"), {"Age": 0.15, "MacroStrength": 0.10, "UniformDust": 0.1}, {"UVScale": (1.0, 1.0, 0, 0)}, tx("footpath"))
    mis["median_soil"] = mi("MI_M37_MedianTurf", master_for("turf"), {"MacroStrength": 0.18, "AOStrength": 0.0, "RoughnessMin": 0.75, "RoughnessMax": 0.95},
                            {"UVScale": (0.33, 0.33, 0, 0), "AlbedoTint": (0.80, 0.82, 0.70, 1)}, tx("turf"))
    B36["MATD"] = MATD
    paint = B36["build_paint_master"]()          # creates M_RoadV4_Paint inside the M3.7 folder (name kept by the M3.6 function)
    mis["marking_white"] = mi("MI_M37_Paint_White", paint, {"ChipAmount": 0.12}, None, None)
    log("road materials: %d masters, %d MIs" % (len(masters), len(mis)))
    return mis, stats


# ---------------------------------------------------------------------------------------------- landscape master V2
def landscape_material():
    ensure_dir(LAYD)
    mpc = unreal.load_asset(ENV + "/MPC_TricityEnvironment")
    mat = new_material("M_M37_Landscape_V2")
    b = MB(mat)
    names = [l["name"] for l in LPROF["material_layers"]]
    lnames = [unreal.Name(n) for n in names]
    blends = {}
    for k in ("c", "n", "r"):
        blends[k] = b.node(unreal.MaterialExpressionLandscapeLayerBlend)
        tlib.configure_landscape_layer_blend(blends[k], lnames, False)
    depth = b.node(unreal.MaterialExpressionPixelDepth)
    far_a = b.sat(b.mul(b.sub(depth, b.k(1500.0)), b.k(1.0 / 6000.0)))
    wpos = b.node(unreal.MaterialExpressionWorldPosition)
    macro = b.noise(wpos, 0.0009, 3)
    macro2 = b.noise(wpos, 0.006, 2)
    dry = b.sp("SeasonDryness", LPROF["weight_rules"]["season"]["dryness"])
    for L in LPROF["material_layers"]:
        tx = L["textures"]
        tc, tn, tr = load(tx["base_color"]), load(tx["normal"]), load(tx["roughness"])
        if not (tc and tn and tr):
            raise RuntimeError("landscape texture missing for " + L["name"])
        uvn = b.node(unreal.MaterialExpressionLandscapeLayerCoords, mapping_scale=float(L["tile_near_m"] * 100.0 / 100.0))
        uvf = b.node(unreal.MaterialExpressionLandscapeLayerCoords, mapping_scale=float(L["tile_far_m"]))
        uvn.set_editor_property("mapping_scale", float(L["tile_near_m"]))
        cn = b.node(unreal.MaterialExpressionTextureSample, texture=tc, sampler_type=B36["sampler_type"](tc)); b.c(uvn, cn, "UVs")
        cf = b.node(unreal.MaterialExpressionTextureSample, texture=tc, sampler_type=B36["sampler_type"](tc)); b.c(uvf, cf, "UVs")
        col = b.lerp(b.mask(cn, r=True, g=True, b=True), b.mask(cf, r=True, g=True, b=True), far_a)
        if L["name"] in ("GrassGreen",):
            des = b.node(unreal.MaterialExpressionDesaturation); b.c(col, des); b.c(b.k(0.6), des, "Fraction")
            warm = b.mul(des, b.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(1.12, 1.0, 0.72, 1)))
            col = b.lerp(col, warm, b.mul(dry, b.k(0.55)))
        nn = b.node(unreal.MaterialExpressionTextureSample, texture=tn, sampler_type=B36["sampler_type"](tn)); b.c(uvn, nn, "UVs")
        rr = b.node(unreal.MaterialExpressionTextureSample, texture=tr, sampler_type=B36["sampler_type"](tr)); b.c(uvn, rr, "UVs")
        rch = b.mask(rr, g=True) if tx["roughness_channel"] == "G" else b.mask(rr, r=True)
        pin = "Layer " + L["name"]
        b.c(col, blends["c"], pin); b.c(b.mask(nn, r=True, g=True, b=True), blends["n"], pin); b.c(rch, blends["r"], pin)
    # macro variation (coherent tone patches at 10-100 m) + flattened normals in the distance
    tone = b.lerp(b.k(0.84), b.k(1.14), macro)
    tone = b.mul(tone, b.lerp(b.k(0.94), b.k(1.05), macro2))
    col = b.mul(blends["c"], tone)
    nrm = b.lerp(blends["n"], b.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0, 0, 1, 1)), b.mul(far_a, b.k(0.6)))
    wet = b.mpc(mpc, "RoadWetness")
    col = b.mul(col, b.lerp(b.k(1.0), b.k(0.55), wet))
    col = b.lerp(col, b.mask(b.mpc(mpc, "DustTintColor"), r=True, g=True, b=True), b.mul(b.mpc(mpc, "SurfaceDust"), b.k(0.18)))
    rough = b.lerp(blends["r"], b.k(0.25), wet)
    MP = unreal.MaterialProperty
    mel.connect_material_property(col, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(nrm, "", MP.MP_NORMAL)
    mel.connect_material_property(rough, "", MP.MP_ROUGHNESS)
    tlib.set_material_sampler_source_shared_wrap(mat)
    tlib.bind_material_mpc_parameter_guids(mat)
    st = finish(mat, "M_M37_Landscape_V2")
    m_i = mi("MI_M37_Landscape_V2", mat, {"SeasonDryness": LPROF["weight_rules"]["season"]["dryness"]})
    infos = []
    for n in names:
        li = tlib.create_or_load_layer_info(LAYD + "/Layers", n, False, None)
        infos.append(li)
    return m_i, infos, st


# ---------------------------------------------------------------------------------------------- facade / simple / emissive masters
FACADE_HLSL = r"""
float u = UV0.x; float v = UV0.y; float h = UV1.x; float rnd = UV1.y; float hl = UV2.x; float st = max(UV2.y, 2.0);
float bu = frac(u / Bay + 0.5) * Bay - Bay * 0.5;
float inU = step(abs(bu), WinW * 0.5);
float edgeOk = step(abs(u) + WinW * 0.5 + 0.45, hl);
float fl = floor(v / st); float vv = v - fl * st;
float inV = step(Sill, vv) * step(vv, Sill + WinH);
float below = step(v + 0.35, h);
float win = inU * inV * edgeOk * below * step(0.0, v) * step(Bay, 50.0);
float shop = ShopGF * step(0.35, v) * step(v, st - 0.55) * step(abs(u) + 0.9, hl);
win = max(win * (1.0 - ShopGF * step(v, st)), shop);
float frameU = step(abs(bu), WinW * 0.5 + 0.07) * (1.0 - inU);
float frameV = (step(Sill - 0.07, vv) * step(vv, Sill + WinH + 0.07)) * (1.0 - inV);
float frame = saturate(frameU * step(Sill - 0.07, vv) * step(vv, Sill + WinH + 0.07) + frameV * step(abs(bu), WinW * 0.5 + 0.07)) * edgeOk * below * step(0.0, v) * step(Bay, 50.0);
float slab = SlabLine * step(vv, 0.22) * step(st, v) * below;
float fin = Fins * step(WinW * 0.5 + 0.12, abs(bu)) * step(abs(bu), WinW * 0.5 + 0.42) * below * step(0.0, v);
float plinth = step(v, PlinthH);
float cell = floor(u / Bay + 0.5) * 7.13 + fl * 3.71 + rnd * 91.7;
float lit = step(frac(sin(cell) * 43758.5453), LitFraction) * (1.0 - shop);
return float(0) + win * 1.0;
"""


def facade_master():
    mpc = unreal.load_asset(ENV + "/MPC_TricityEnvironment")
    mat = new_material("M_M37_Facade")
    b = MB(mat)
    uv0 = b.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv1 = b.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    uv2 = b.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=2)
    P = {n: b.sp(n, v) for n, v in (("Bay", 3.2), ("WinW", 1.3), ("WinH", 1.4), ("Sill", 0.9), ("ShopGF", 0.0), ("Fins", 0.0), ("SlabLine", 1.0),
                                    ("PlinthH", 0.45), ("LitFraction", 0.35), ("TexScale", 0.4))}
    ins = [("UV0", uv0), ("UV1", uv1), ("UV2", uv2)] + list(P.items())
    common = FACADE_HLSL.split("return")[0]

    def cust(expr, desc):
        return b.custom(common + "return " + expr + ";", ins, desc)
    m_win = cust("win", "WindowMask"); m_frame = cust("frame", "FrameMask"); m_slab = cust("max(slab, fin)", "SlabFinMask")
    m_plinth = cust("plinth", "PlinthMask"); m_lit = cust("win * lit", "LitWindows")
    tuv = b.mul(b.mask(uv0, r=True, g=True), P["TexScale"])
    tb = b.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=unreal.Name("WallBaseColor")); b.c(tuv, tb, "UVs")
    tn = b.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=unreal.Name("WallNormal"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL); b.c(tuv, tn, "UVs")
    to = b.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=unreal.Name("WallORM"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS); b.c(tuv, to, "UVs")
    tb.set_editor_property("texture", unreal.load_asset("/Game/Tricity_UT/Shared/Exchange/material_set/mat_plaster_cream_v01/T_mat_plaster_cream_v01_basecolor"))
    tn.set_editor_property("texture", unreal.load_asset("/Game/Tricity_UT/Shared/Exchange/material_set/mat_plaster_cream_v01/T_mat_plaster_cream_v01_normal"))
    to.set_editor_property("texture", unreal.load_asset("/Game/Tricity_UT/Shared/Exchange/material_set/mat_plaster_cream_v01/T_mat_plaster_cream_v01_orm"))
    rnd = b.mask(uv1, g=True)
    tint = b.lerp(b.mask(b.vp("TintA", (0.93, 0.88, 0.76, 1)), r=True, g=True, b=True), b.mask(b.vp("TintB", (0.86, 0.80, 0.66, 1)), r=True, g=True, b=True), rnd)
    wall = b.mul(b.mask(tb, r=True, g=True, b=True), tint)
    wall = b.lerp(wall, b.mul(wall, b.k(0.62)), m_plinth)
    wall = b.lerp(wall, b.mask(b.vp("SlabColor", (0.62, 0.60, 0.56, 1)), r=True, g=True, b=True), m_slab)
    wall = b.lerp(wall, b.mask(b.vp("FrameColor", (0.20, 0.19, 0.18, 1)), r=True, g=True, b=True), m_frame)
    glass = b.mask(b.vp("GlassColor", (0.035, 0.045, 0.055, 1)), r=True, g=True, b=True)
    col = b.lerp(wall, glass, m_win)
    wet = b.mpc(mpc, "RoadWetness")
    col = b.mul(col, b.lerp(b.k(1.0), b.k(0.8), wet))
    rough = b.lerp(b.lerp(b.k(0.88), b.mask(to, g=True), b.k(0.5)), b.k(0.08), m_win)
    spec = b.lerp(b.k(0.45), b.k(0.9), m_win)
    nrm = b.lerp(b.mask(tn, r=True, g=True, b=True), b.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0, 0, 1, 1)), m_win)
    tod = b.mpc(mpc, "TimeOfDayNormalized")
    absn = b.node(unreal.MaterialExpressionAbs); b.c(b.sub(tod, b.k(0.5)), absn)
    night = b.sat(b.mul(b.sub(b.mul(absn, b.k(24.0)), b.k(6.3)), b.k(1.2)))
    emis = b.mul(b.mul(m_lit, night), b.mask(b.vp("LitColor", (2.2, 1.55, 0.85, 1)), r=True, g=True, b=True))
    MP = unreal.MaterialProperty
    mel.connect_material_property(col, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", MP.MP_ROUGHNESS)
    mel.connect_material_property(spec, "", MP.MP_SPECULAR)
    mel.connect_material_property(nrm, "", MP.MP_NORMAL)
    mel.connect_material_property(emis, "", MP.MP_EMISSIVE_COLOR)
    tlib.bind_material_mpc_parameter_guids(mat)
    st = finish(mat, "M_M37_Facade")
    return mat, st


def simple_master(name, emissive=False):
    mpc = unreal.load_asset(ENV + "/MPC_TricityEnvironment")
    mat = new_material(name)
    b = MB(mat)
    MP = unreal.MaterialProperty
    if emissive:
        tod = b.mpc(mpc, "TimeOfDayNormalized")
        absn = b.node(unreal.MaterialExpressionAbs); b.c(b.sub(tod, b.k(0.5)), absn)
        night = b.sat(b.mul(b.sub(b.mul(absn, b.k(24.0)), b.k(6.2)), b.k(1.2)))
        col = b.mask(b.vp("LampColor", (1.0, 0.85, 0.62, 1)), r=True, g=True, b=True)
        mel.connect_material_property(b.mul(col, b.k(0.25)), "", MP.MP_BASE_COLOR)
        mel.connect_material_property(b.mul(b.mul(col, b.sp("EmissiveStrength", 40.0)), b.add(b.mul(night, b.k(0.97)), b.k(0.03))), "", MP.MP_EMISSIVE_COLOR)
        tlib.bind_material_mpc_parameter_guids(mat)
        return mat, finish(mat, name)
    uv = b.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    tuv = b.mul(b.mask(uv, r=True, g=True), b.sp("TexScale", 0.5))
    tb = b.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=unreal.Name("BaseColorTex")); b.c(tuv, tb, "UVs")
    tn = b.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=unreal.Name("NormalTex"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL); b.c(tuv, tn, "UVs")
    tb.set_editor_property("texture", unreal.load_asset("/Game/Tricity_UT/Shared/Exchange/material_set/mat_concrete_parapet_aged_v01/T_mat_concrete_parapet_aged_v01_basecolor"))
    tn.set_editor_property("texture", unreal.load_asset("/Game/Tricity_UT/Shared/Exchange/material_set/mat_concrete_parapet_aged_v01/T_mat_concrete_parapet_aged_v01_normal"))
    col = b.mul(b.mask(tb, r=True, g=True, b=True), b.mask(b.vp("Tint", (1, 1, 1, 1)), r=True, g=True, b=True))
    wpos = b.node(unreal.MaterialExpressionWorldPosition)
    col = b.mul(col, b.lerp(b.k(0.85), b.k(1.12), b.noise(wpos, 0.01, 2)))
    mel.connect_material_property(col, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(b.mask(tn, r=True, g=True, b=True), "", MP.MP_NORMAL)
    mel.connect_material_property(b.sp("Roughness", 0.85), "", MP.MP_ROUGHNESS)
    return mat, finish(mat, name)


def building_materials():
    fm, fst = facade_master()
    sm, sst = simple_master("M_M37_SimpleSurface")
    em, est = simple_master("M_M37_LampEmissive", emissive=True)
    EX = "/Game/Tricity_UT/Shared/Exchange/material_set/"
    wall_tex = {"plaster": "mat_plaster_cream_v01", "brick": "mat_brick_aged_v01", "concrete": "mat_render_grey_cement_v01"}
    out = {}
    for gid, G in BPROF["grammars"].items():
        w = wall_tex[G["wall"]]
        texs = {"WallBaseColor": load(EX + w + "/T_" + w + "_basecolor"), "WallNormal": load(EX + w + "/T_" + w + "_normal"), "WallORM": load(EX + w + "/T_" + w + "_orm")}
        tA = G["tints"][0]; tB = G["tints"][-1]
        out["wall_" + gid] = mi("MI_M37_Facade_" + gid, fm, {"Bay": G["bay_m"], "WinW": G["window_w_m"], "WinH": G["window_h_m"], "Sill": G["sill_m"],
                                                             "ShopGF": 1.0 if G["shop_ground_floor"] else 0.0, "Fins": 1.0 if G["fins"] else 0.0,
                                                             "TexScale": 0.5 if G["wall"] == "brick" else 0.35},
                                {"TintA": tuple(tA) + (1,), "TintB": tuple(tB) + (1,)}, {k: v for k, v in texs.items() if v})
    out["roof"] = mi("MI_M37_Roof", sm, {"TexScale": 0.25, "Roughness": 0.9}, {"Tint": (0.78, 0.76, 0.72, 1)})
    pl = "mat_plaster_offwhite_v01"
    out["compound_wall"] = mi("MI_M37_CompoundWall", sm, {"TexScale": 0.5, "Roughness": 0.85}, {"Tint": (0.92, 0.88, 0.80, 1)},
                              {"BaseColorTex": load(EX + pl + "/T_" + pl + "_basecolor"), "NormalTex": load(EX + pl + "/T_" + pl + "_normal")})
    gg = LPROF["material_layers"][0]["textures"]
    out["hedge_core"] = mi("MI_M37_HedgeCore", sm, {"TexScale": 1.2, "Roughness": 0.9}, {"Tint": tuple(VPROF["median"]["hedge"]["core_material_tint"]) + (1,)},
                           {"BaseColorTex": load(gg["base_color"]), "NormalTex": load(gg["normal"])})
    out["lamp_head"] = mi("MI_M37_LampHead", em, {"EmissiveStrength": 30.0})
    return out, {"M_M37_Facade": fst, "M_M37_SimpleSurface": sst, "M_M37_LampEmissive": est}


# ---------------------------------------------------------------------------------------------- level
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
            a.set_editor_property("tags", [unreal.Name("TricityEnvironmentDirector")])
    ppv = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator())
    ppv.set_editor_property("unbound", True); ppv.set_actor_label("M37_PostProcess_EnvDirector"); ppv.set_folder_path("M37/Environment")
    # M3.7-local exposure floor: a BOUND volume (the environment subsystem drives the first UNBOUND volume only) with higher priority that
    # overrides only the minimum auto-exposure EV100. Daytime metering sits at the subsystem's max clamp, so only dark scenes change.
    ex = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator())
    ex.set_actor_label("M37_ExposureFloor"); ex.set_folder_path("M37/Environment")
    ex.set_editor_property("unbound", False); ex.set_editor_property("priority", 50.0); ex.set_editor_property("blend_weight", 1.0)
    ex.set_actor_scale3d(unreal.Vector(400.0, 400.0, 40.0))            # brush 200 uu -> 800 x 800 x 80 m, centred later on the corridor
    s = ex.get_editor_property("settings")
    s.set_editor_property("override_auto_exposure_min_brightness", True)
    s.set_editor_property("auto_exposure_min_brightness", float(os.environ.get("M37_NIGHT_EV_FLOOR", "0.6")))
    ex.set_editor_property("settings", s)
    return ues.get_editor_world(), ex


def import_landscape(world, mat, infos):
    man = WD / "terrain/terrain_manifest.json"
    ls = tlib.import_landscape_from_manifest(world, str(man), mat, infos, "M37_Landscape_V2", False)
    if not ls:
        raise RuntimeError("landscape import failed")
    ls.set_folder_path("M37/Terrain")
    return ls


# ---------------------------------------------------------------------------------------------- meshes from offline buffers
def bufs_to_dm_uv(sections, ox, oy):
    GS_E, GS_M = unreal.GeometryScript_MeshEdits, unreal.GeometryScript_Materials
    dm = unreal.DynamicMesh()
    for i, m in enumerate(sections):
        bb = unreal.GeometryScriptSimpleMeshBuffers()
        bb.vertices = [unreal.Vector((v[0] - ox) * M, -(v[1] - oy) * M, v[2] * M) for v in m["v"]]
        bb.uv0 = [unreal.Vector2D(u[0], u[1]) for u in m["uv"]]
        bb.uv1 = [unreal.Vector2D(u[0], u[1]) for u in m.get("uv1") or [[0, 0]] * len(m["v"])]
        bb.uv2 = [unreal.Vector2D(u[0], u[1]) for u in m.get("uv2") or [[0, 0]] * len(m["v"])]
        bb.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in m["t"]]       # same convention as the M3.6 sweep (ENU CCW + explicit normals)
        nrm = [[0.0, 0.0, 1.0] for _ in m["v"]]
        V = m["v"]
        for a, b_, c in m["t"]:
            ux, uy, uz = V[b_][0] - V[a][0], V[b_][1] - V[a][1], V[b_][2] - V[a][2]
            vx, vy, vz = V[c][0] - V[a][0], V[c][1] - V[a][1], V[c][2] - V[a][2]
            nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
            L = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
            for k in (a, b_, c):
                nrm[k] = [nx / L, ny / L, nz / L]
        bb.normals = [unreal.Vector(n[0], -n[1], n[2]) for n in nrm]
        tmp = unreal.DynamicMesh()
        GS_E.append_buffers_to_mesh(tmp, bb)
        GS_M.enable_material_i_ds(tmp)
        if i:
            GS_M.remap_material_i_ds(tmp, 0, i)
        GS_E.append_mesh(dm, tmp, unreal.Transform())
    return dm


def mesh_from_sections(path, names, secs, mats, ox, oy, collision=False):
    ses = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", False)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", collision)
    res = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(bufs_to_dm_uv(secs, ox, oy), path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    B36["full_precision"](sm)
    sm.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=mats.get(n), material_slot_name=n) for n in names])
    if collision:
        bs = sm.get_editor_property("body_setup")
        bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    eal.save_loaded_asset(sm)
    return sm


def build_buildings(mats):
    idx = json.loads((WD / "buildings/buildings_index.json").read_text(encoding="utf-8"))
    md = MESHD + "/Buildings_" + CFG_NAME
    ensure_dir(md)
    n, tris = 0, 0
    for cid, meta in idx["chunks"].items():
        doc = json.loads((WD / "buildings/chunks" / (cid + ".json")).read_text(encoding="utf-8"))
        names = list(doc)
        v0 = doc[names[0]]["v"][0]
        ox, oy = round(v0[0]), round(v0[1])
        sm = mesh_from_sections("%s/SM_M37Bld_%s" % (md, cid), names, [doc[k] for k in names], mats, ox, oy, collision=True)
        a = eas.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label("M37_Buildings_" + cid); a.set_folder_path("M37/Buildings")
        a.static_mesh_component.set_editor_property("ld_max_draw_distance", 120000.0)
        n += 1; tris += meta["tris"]
    log("buildings: %d chunk meshes, %d tris, %d buildings" % (n, tris, len(idx["buildings"])))
    return {"chunk_meshes": n, "tris": tris, "buildings": len(idx["buildings"]), "by_grammar": idx["by_grammar"]}


# ---------------------------------------------------------------------------------------------- legacy context (kept v3 junctions etc.)
def build_legacy(world):
    import build_freeroam_ue as FR
    SUK = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets"
    rm = {k: B36["load_first"](v) for k, v in {
        "asphalt": [ENV + "/MI_Env_Asphalt"], "marking": [ENV + "/MI_Env_RoadMarking"], "kerb": [ENV + "/MI_Env_Kerb"],
        "kerb_bw": [SUK + "/Materials/MI_Realism_Kerb_BW", ENV + "/MI_Env_Kerb"], "pave": [ENV + "/MI_Env_Pavement"],
        "foot": [ENV + "/MI_Env_Footpath"], "soil": [ENV + "/MI_Env_Soil"]}.items()}
    road_mats = {"asphalt": rm["asphalt"], "bridge_deck": rm["asphalt"], "marking": rm["marking"], "kerb": rm["kerb"], "pavement": rm["pave"],
                 "median_kerb": rm["kerb_bw"], "median_cap": rm["pave"], "footpath": rm["foot"], "cycleway": rm["foot"], "visual_skirt": rm["soil"],
                 "bridge_parapet": rm["kerb"], "bridge_pier": rm["pave"], "retaining_wall": rm["pave"]}
    ld = MESHD + "/Legacy_" + CFG_NAME
    ensure_dir(ld)
    out = {"visual": 0, "collision": 0}
    for f in sorted((WD / "context").glob("visual_*.json")):
        cj = json.loads(f.read_text(encoding="utf-8"))
        path = "%s/SM_M37LegacyVis_%s" % (ld, cj["meta"]["chunk_id"])
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        sm = FR._build_visual_chunk(cj, path, road_mats)
        if sm is None:
            continue
        o = cj["meta"]["origin_enu_m"]
        a = eas.spawn_actor_from_object(sm, unreal.Vector(o[0] * M, -o[1] * M, 0.0), unreal.Rotator())
        a.set_actor_label("M37_LegacyVis_" + cj["meta"]["chunk_id"]); a.set_folder_path("M37/Legacy_v3/Visual")
        a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        out["visual"] += 1
    for f in sorted((WD / "context").glob("collision_*.json")):
        cj = json.loads(f.read_text(encoding="utf-8"))
        path = "%s/SM_M37LegacyCol_%s" % (ld, cj["meta"]["chunk_id"])
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        sm = FR._build_collision_chunk(cj, path)
        if sm is None:
            continue
        o = cj["meta"]["origin_enu_m"]
        a = eas.spawn_actor_from_object(sm, unreal.Vector(o[0] * M, -o[1] * M, 0.0), unreal.Rotator())
        a.set_actor_label("M37_LegacyCol_" + cj["meta"]["chunk_id"]); a.set_folder_path("M37/Legacy_v3/Collision")
        a.static_mesh_component.set_visibility(False, True); a.set_actor_hidden_in_game(True)
        a.static_mesh_component.set_collision_profile_name("BlockAll")
        out["collision"] += 1
    props = json.loads((WD / "context/props.json").read_text(encoding="utf-8"))
    by = defaultdict(list)
    for p in props:
        by[p["mesh"]].append(p)
    n = 0
    for mp, lst in sorted(by.items()):
        sm = B36["load_first"]([mp])
        if sm is None:
            warn("legacy prop mesh missing " + mp); continue
        xs = [unreal.Transform(unreal.Vector(p["x"] * M, -p["y"] * M, p["z"] * M), unreal.Rotator(0.0, 0.0, -float(p.get("yaw_deg", 0.0))),
                               unreal.Vector(*p.get("scale", [1, 1, 1]))) for p in lst]
        n += B36["hism"](world, "M37_LegacyProps_" + mp.split("/")[-1], "M37/Legacy_v3/Props", sm, xs, cull=42000)
    out["props"] = n
    log("legacy context: %s" % out)
    return out


# ---------------------------------------------------------------------------------------------- vegetation
def hism_set(world, label, folder, groups, shadow_of, cull_of, mat_override=None):
    """groups: {(mesh_path, variant): [transforms]} -> one actor with one HISM component per group."""
    holder, root = B36["spawn_hism_container_actor"](world, label, folder)
    total = 0
    for k, ((mp, var), xs) in enumerate(sorted(groups.items())):
        sm = MESH_CACHE.get(mp)
        if sm is None:
            sm = MESH_CACHE[mp] = unreal.load_asset(mp)
        if sm is None:
            warn("veg mesh missing " + mp); continue
        c = add_hism(holder, root, "H%02d" % k, sm, xs, shadow_of(mp), cull_of(mp))
        if not c:
            continue
        total += int(c.get_instance_count())
        if mat_override and var in mat_override:
            for si in range(max(1, len(sm.get_editor_property("static_materials")))):
                c.set_material(si, mat_override[var])
    return holder, total


MESH_CACHE = {}
GRASS_PARAMS = {}


def grass_variant_mis():
    """green = the pack's own MI (unchanged look, slice review showed the ColorExamples MIs render dark on these meshes);
    dry = M3.7 child MI: colour-gradient textures that live in PN ColorExamples are swapped to 'weathered', colour/tint vectors are
    pulled toward straw. Every parameter found is logged in the build report (GRASS_PARAMS)."""
    parent = load("/Game/PN_OpenWorldFoliage/Materials/MI_OpenWorldFoliage")
    if parent is None:
        warn("PN MI_OpenWorldFoliage missing"); return {}
    GRASS_PARAMS["textures"] = {str(n): (lambda t: t.get_path_name() if t else None)(mel.get_material_instance_texture_parameter_value(parent, n))
                                for n in mel.get_texture_parameter_names(parent)}
    GRASS_PARAMS["vectors"] = {str(n): str(mel.get_material_instance_vector_parameter_value(parent, n)) for n in mel.get_vector_parameter_names(parent)}
    GRASS_PARAMS["scalars"] = {str(n): mel.get_material_instance_scalar_parameter_value(parent, n) for n in mel.get_scalar_parameter_names(parent)}
    tex, vec, changed = {}, {}, []
    weathered = load("/Game/PN_OpenWorldFoliage/ColorExamples/weathered")
    for n, path in GRASS_PARAMS["textures"].items():
        if path and "ColorExamples" in path and weathered:
            tex[n] = weathered; changed.append(n)
    for n in mel.get_vector_parameter_names(parent):
        if any(k in str(n).lower() for k in ("color", "colour", "tint", "albedo")):
            v = mel.get_material_instance_vector_parameter_value(parent, n)
            vec[str(n)] = (v.r * 0.5 + 0.78 * 0.5, v.g * 0.5 + 0.66 * 0.5, v.b * 0.5 + 0.40 * 0.5, v.a); changed.append(str(n))
    GRASS_PARAMS["dry_changed"] = changed
    if not changed:
        warn("no colour parameter found on the PN grass MI: dry variant = native material (dryness carried by the landscape only)")
        return {}
    dry = mi("MI_M37_Grass_Dry", parent, None, vec, tex)
    log("grass dry MI from %s" % changed)
    return {"dry": dry}


def add_hism(actor, parent_handle, comp_name, sm, xs, cast_shadow, cull_cm, collision=False):
    """M3.7 HISM adder (same SubobjectData path as tricity/ue_hism_helper.py, WITHOUT its forced-LOD fallback, so foliage keeps
    its authored LOD chain; the shared helper is left unchanged for the maps that use it)."""
    if not xs or sm is None:
        return 0
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    bpl = unreal.SubobjectDataBlueprintFunctionLibrary
    if parent_handle is None:
        hs = sds.k2_gather_subobject_data_for_instance(actor)
        parent_handle = hs[1] if len(hs) > 1 else hs[0]
    prm = unreal.AddNewSubobjectParams()
    prm.set_editor_property("parent_handle", parent_handle)
    prm.set_editor_property("new_class", unreal.HierarchicalInstancedStaticMeshComponent)
    h, fail = sds.add_new_subobject(prm)
    c = bpl.get_object(bpl.get_data(h))
    if c is None:
        raise RuntimeError("HISM create failed %s: %s" % (comp_name, fail))
    c.set_static_mesh(sm)
    c.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    c.set_editor_property("cast_shadow", bool(cast_shadow))
    c.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS if collision else unreal.CollisionEnabled.NO_COLLISION)
    if collision:
        c.set_collision_profile_name("BlockAll")
    c.set_cull_distances(0, int(cull_cm))
    c.add_instances(xs, False, True)
    return c


def build_vegetation(world):
    lib = VPROF["asset_library"]
    arch = {a["id"]: a for a in VPROF["archetypes"]}
    vi = json.loads((WD / "vegetation/vegetation_index.json").read_text(encoding="utf-8"))
    over = grass_variant_mis()
    path_cull, path_shadow = {}, {}

    def X(p):
        return unreal.Transform(unreal.Vector(p[0] * M, -p[1] * M, p[2] * M), unreal.Rotator(0.0, 0.0, -p[3]), unreal.Vector(p[4], p[5], p[6]))
    counts = defaultdict(int)
    cells = 0
    for cid in sorted(vi["cells"]):
        doc = json.loads((WD / "vegetation/cells" / (cid + ".json")).read_text(encoding="utf-8"))
        groups = defaultdict(list)
        for aid, meshes in doc.items():
            A = arch.get(aid)
            cull = (A["cull_cm"][1] if A else VPROF["avenue_trees"]["cull_cm"][1])
            shadow = (A["shadow"] if A else True)
            for key, lst in meshes.items():
                mk, _, var = key.partition("|")
                ent = lib[mk]
                paths = [ent["path"]] + ent.get("extra_paths", [])
                for mp in paths:
                    path_cull[mp] = max(path_cull.get(mp, 0), cull); path_shadow[mp] = shadow
                    groups[(mp, var or "native")] += [X(p) for p in lst]
                counts[aid] += len(lst)
        hism_set(world, "M37_Veg_" + cid, "M37/Vegetation/" + cid, groups, lambda mp: path_shadow[mp], lambda mp: path_cull[mp], over)
        cells += 1
    # median hedge
    hed = json.loads((WD / "vegetation/hedge.json").read_text(encoding="utf-8"))
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    core = [unreal.Transform(unreal.Vector(c["c"][0] * M, -c["c"][1] * M, (c["c"][2] + c["h"] / 2) * M), unreal.Rotator(0.0, 0.0, -c["yaw"]),
                             unreal.Vector(c["len"] * 1.02, c["w"], c["h"])) for c in hed["core"]]
    holder, _ = hism_set(world, "M37_MedianHedge_Core", "M37/Median", {("/Engine/BasicShapes/Cube", "core"): core}, lambda mp: True, lambda mp: 40000,
                         {"core": MATS_B["hedge_core"]})
    shell_path = lib[VPROF["median"]["hedge"]["shell_mesh"]]["path"]
    hism_set(world, "M37_MedianHedge_Shell", "M37/Median", {(shell_path, "native"): [X(p) for p in hed["shell"]]}, lambda mp: True, lambda mp: 30000)
    fl_path = lib[VPROF["median"]["flowering_groups"]["mesh"]]["path"]
    hism_set(world, "M37_MedianFlowering", "M37/Median", {(fl_path, "native"): [X(p) for p in hed["flowering"]]}, lambda mp: True, lambda mp: 20000)
    counts["MEDIAN_HEDGE_CORE"] = len(core); counts["MEDIAN_HEDGE_SHELL"] = len(hed["shell"]); counts["MEDIAN_FLOWERING"] = len(hed["flowering"])
    log("vegetation: %d cells, %s" % (cells, dict(counts)))
    return {"cells": cells, "instances": dict(counts), "total": sum(counts.values())}


# ---------------------------------------------------------------------------------------------- street furniture (V4 grammar anchors)
def build_furniture(world, seg):
    rs = json.loads((V4 / seg / "roadside.json").read_text(encoding="utf-8"))["layers"]
    SUK = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets"
    lamp = load(SUK + "/Props/SM_Realism_TwinArmLamp"); grate = load(SUK + "/Props/SM_Realism_DrainGrate")
    X = lambda p, yaw, s: unreal.Transform(unreal.Vector(p[0] * M, -p[1] * M, p[2] * M), unreal.Rotator(0.0, 0.0, -yaw), unreal.Vector(*s))
    out = {}
    if lamp:
        xs = [X(p["pos"], p["yaw_deg"], (1.0, 1.0, 1.05)) for p in rs.get("median_lights", [])]
        out["median_lamps"] = B36["hism"](world, "M37_MedianLamps_" + seg, "M37/Furniture/" + seg, lamp, xs, collision=True, cull=90000)
        ex = lamp.get_bounds().box_extent; org = lamp.get_bounds().origin
        arm = max(ex.x, ex.y) * 0.85; along_x = ex.x >= ex.y
        heads, nl = [], 0
        cube = unreal.load_asset("/Engine/BasicShapes/Cube")
        for p in rs.get("median_lights", []):
            for sgn in (-1, 1):
                lx, ly = (arm * sgn, 0.0) if along_x else (0.0, arm * sgn)
                yaw = math.radians(-p["yaw_deg"])
                wx = p["pos"][0] * M + lx * math.cos(yaw) - ly * math.sin(yaw)
                wy = -p["pos"][1] * M + lx * math.sin(yaw) + ly * math.cos(yaw)
                wz = p["pos"][2] * M + (org.z + ex.z) * 1.05 - 40.0
                heads.append(unreal.Transform(unreal.Vector(wx, wy, wz - 8.0), unreal.Rotator(0.0, 0.0, -p["yaw_deg"]), unreal.Vector(0.55, 0.22, 0.04)))
                s = eas.spawn_actor_from_class(unreal.SpotLight, unreal.Vector(wx, wy, wz), unreal.Rotator(0.0, -90.0, 0.0))
                c = s.spot_light_component
                c.set_mobility(unreal.ComponentMobility.MOVABLE)
                c.set_editor_property("intensity_units", unreal.LightUnits.LUMENS)
                c.set_intensity(5200.0); c.set_attenuation_radius(2400.0); c.set_outer_cone_angle(70.0); c.set_inner_cone_angle(38.0)
                c.set_light_color(unreal.LinearColor(1.0, 0.84, 0.62, 1.0)); c.set_cast_shadows(False)
                c.set_editor_property("max_draw_distance", 30000.0); c.set_editor_property("max_distance_fade_range", 5000.0)
                s.set_actor_label("M37_LampLight_%s_%02d" % (seg, nl)); s.set_folder_path("M37/Furniture/%s/LampLights" % seg); nl += 1
        holder, root = B36["spawn_hism_container_actor"](world, "M37_LampHeads_" + seg, "M37/Furniture/" + seg)
        c = add_hism(holder, root, "HISM_0", cube, heads, False, 60000)
        if c:
            c.set_material(0, MATS_B["lamp_head"])
        out["lamp_lights"] = nl; out["lamp_heads"] = len(heads)
    if grate:
        out["drain_grates"] = B36["hism"](world, "M37_DrainGrates_" + seg, "M37/Furniture/" + seg, grate,
                                          [X(p["pos"], p["yaw_deg"], (1.0, 1.0, 1.0)) for p in rs.get("drain_grates", [])], cull=12000)
    return out


# ---------------------------------------------------------------------------------------------- main
MATS_B = {}


def main():
    t0 = time.time()
    for d in (BASE, MATD, TEXD, LAYD, MESHD):
        ensure_dir(d)
    rep = {"schema": "tricity-m37-build-v1", "config": CFG_NAME, "map": MAP, "segments": CFG["segments"]}
    clean = import_textures()
    sec = B36["build_section"]("CHD_V2_BOULEVARD", 2, 3.5, 2.5)
    road_mis, rstats = road_materials(sec, clean)
    ls_mi, infos, lst = landscape_material()
    bm, bst = building_materials()
    MATS_B.update(bm)
    rep["material_stats"] = dict(rstats, M_M37_Landscape_V2=lst, **bst)
    world, expo = setup_level()
    ls = import_landscape(world, ls_mi, infos)
    _tm = json.loads((WD / "terrain/terrain_manifest.json").read_text(encoding="utf-8"))["landscape"]
    rep["landscape"] = {"components": _tm["components_x"] * _tm["components_y"], "vertices": [_tm["vertices_x"], _tm["vertices_y"]], "actor": ls.get_actor_label()}
    rep["legacy"] = build_legacy(world)
    rep["segments_built"] = []
    for seg in CFG["segments"]:
        rep["segments_built"].append(B36["build_v4_segment"](seg, road_mis, "M37/RoadV4/" + seg))
        rep.setdefault("furniture", {})[seg] = build_furniture(world, seg)
    rep["buildings"] = build_buildings(bm)
    rep["vegetation"] = build_vegetation(world)
    rep["grass_material_params"] = GRASS_PARAMS
    # exposure floor volume centred on the corridor
    tm = json.loads((WD / "terrain/terrain_manifest.json").read_text(encoding="utf-8"))
    bb = tm["bounds_local_m"]
    cx, cy = (bb["x_min"] + bb["x_max"]) / 2, (bb["y_min"] + bb["y_max"]) / 2
    expo.set_actor_location(unreal.Vector(cx * M, -cy * M, 3000.0), False, False)
    expo.set_actor_scale3d(unreal.Vector((bb["x_max"] - bb["x_min"]) / 2.0 + 10, (bb["y_max"] - bb["y_min"]) / 2.0 + 10, 60.0))
    # gameplay: starts on the kerbside lanes of each window (both directions)
    starts = {}
    for seg in CFG["segments"]:
        for ln in json.loads((V4 / seg / "lanes.json").read_text(encoding="utf-8"))["lanes"]:
            if ln["lane_id"].endswith("_K0"):
                cl = ln["centreline"]; a, b = cl[2], cl[3]
                yaw = -math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
                tag = "M37_%s_%s" % (seg.replace("PURV_M37_", ""), ln["carriageway"][-1])
                B36["player_start"](tag, [a[0] * M, -a[1] * M, (a[2] + 1.2) * M], yaw)
                starts[tag] = [a[0], a[1], a[2], yaw]
    rep["player_starts"] = starts
    B36["BASE"] = BASE
    gm_tag = sorted(starts)[0]
    _game_mode(world, gm_tag)
    les.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    paths = {}
    for seg in CFG["segments"]:
        for ln in json.loads((V4 / seg / "lanes.json").read_text(encoding="utf-8"))["lanes"]:
            if ln["lane_id"].endswith("_K0"):
                paths[seg + "_" + ln["lane_id"][-4:]] = ln["centreline"]
    v = B36["verify"](world, CFG["segments"], paths)
    rep["verify"] = v
    rep["warnings"] = WARN; rep["log"] = LOG; rep["elapsed_s"] = round(time.time() - t0, 1)
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    REPORT.write_text(json.dumps(rep, indent=1, default=str), encoding="utf-8")
    log("DONE %s in %.1fs (warnings %d)" % (MAP, time.time() - t0, len(WARN)))


def _game_mode(world, start_tag):
    path = BASE + "/BP_M37GameMode"
    if eal.does_asset_exist(path):
        gm = unreal.load_asset(path)
    else:
        f = unreal.BlueprintFactory(); f.set_editor_property("parent_class", unreal.TricityM35GameMode)
        gm = tools.create_asset("BP_M37GameMode", BASE, unreal.Blueprint, f)
    cdo = unreal.get_default_object(gm.generated_class())
    cdo.set_editor_property("default_pawn_class", unreal.load_asset("/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn").generated_class())
    cdo.set_editor_property("player_controller_class", unreal.TricityMultiplayerPlayerController)
    cdo.set_editor_property("default_start_tag", start_tag)
    imc = B36["load_first"](["/Game/VehicleTemplate/Input/IMC_Default"])
    if imc:
        cdo.set_editor_property("vehicle_input_context", imc)
    unreal.BlueprintEditorLibrary.compile_blueprint(gm)
    eal.save_loaded_asset(gm)
    world.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())


if les.is_in_play_in_editor():
    raise RuntimeError("refusing to build during PIE")
try:
    main()
except Exception as exc:
    import traceback
    unreal.log_error("[M37] FAILED: %s\n%s" % (exc, traceback.format_exc()))
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    REPORT.write_text(json.dumps({"failed": str(exc), "trace": traceback.format_exc(), "log": LOG, "warnings": WARN}, indent=1), encoding="utf-8")
