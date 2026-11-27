"""Milestones 9, 10 & 18 — UE 5.3.2 Shared Master Material Architecture, PBR Importer & MaterialLab Builder.

Strictly isolated content paths (ZERO modifications to Claude's OWS_Phase3A or protected production maps):
  - Master Materials:  /Game/Tricity_UT/SharedEnvironment/Materials/M_Tricity_* (9 masters)
  - Instances:         /Game/Tricity_UT/SharedEnvironment/Materials/Instances/MI_Tricity_*
  - Textures:          /Game/Tricity_UT/SharedEnvironment/Textures/T_*
  - Material Lab Map:  /Game/Tricity_UT/Simulation/Tricity_MaterialLab

MUST ONLY BE LAUNCHED AFTER ACQUIRING `D:/uegame/UNREAL_EXCLUSIVE.lock`!
"""
import json
import math
import time
from pathlib import Path

import unreal

PROJECT_DIR = Path(unreal.Paths.project_dir()).resolve()
WC_DIR = PROJECT_DIR / "WorldCompiler"
AP_DIR = WC_DIR / "AssetPipeline"
P3B_DIR = WC_DIR / "design" / "TricityPhase3B"

SHARED_ROOT = "/Game/Tricity_UT/SharedEnvironment"
MAT_DIR = SHARED_ROOT + "/Materials"
INST_DIR = MAT_DIR + "/Instances"
TEX_DIR = SHARED_ROOT + "/Textures"
LAB_MAP = "/Game/Tricity_UT/Simulation/Tricity_MaterialLab"
MPC_PATH = "/Game/Tricity_UT/Environment/Materials/MPC_TricityEnvironment"
GM_BP = "/Game/Tricity_UT/Simulation/BP_TricityLabGameMode"

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
tlib = unreal.TricityTerrainEditorLibrary


def log(msg):
    unreal.log(f"[TricityMaterialLab] {msg}")


def _recreate_material(name: str):
    path = f"{MAT_DIR}/{name}"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return tools.create_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())


def _node(mat, cls, x, y, **props):
    e = mel.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def _conn(src, dst, dst_pin="", src_pin=""):
    mel.connect_material_expressions(src, src_pin, dst, dst_pin)
    return dst


def _compile_and_measure(mat, name: str):
    t0 = time.perf_counter()
    if hasattr(tlib, "bind_material_mpc_parameter_guids"):
        tlib.bind_material_mpc_parameter_guids(mat)
    mel.recompile_material(mat)
    dt = round(time.perf_counter() - t0, 3)
    st = mel.get_statistics(mat)
    stats = {
        "name": name,
        "vs_instructions": int(st.get_editor_property("num_vertex_shader_instructions")),
        "ps_instructions": int(st.get_editor_property("num_pixel_shader_instructions")),
        "pixel_texture_samples": int(st.get_editor_property("num_pixel_texture_samples")),
        "compile_time_s": dt,
    }
    if stats["ps_instructions"] <= 0:
        raise RuntimeError(f"Master material {name} failed to compile (PS=0)!")
    eal.save_loaded_asset(mat)
    log(f"Compiled {name}: {stats}")
    return stats


def _build_standard_pbr_master(name: str, mpc, default_tex_d, default_tex_n, default_tex_orm,
                               include_wetness=True, include_macro=True, two_sided=False,
                               is_decal=False, is_mobile=False):
    """Build parameterized UE 5.3.2 master material with zero uncontrolled static switches."""
    mat = _recreate_material(name)
    if is_decal:
        mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    else:
        mat.set_editor_property("used_with_instanced_static_meshes", True)
    if two_sided:
        mat.set_editor_property("two_sided", True)

    # UV Tiling parameter
    tc = _node(mat, unreal.MaterialExpressionTextureCoordinate, -1500, -260)
    sp_tile = _node(mat, unreal.MaterialExpressionScalarParameter, -1500, -140, parameter_name=unreal.Name("UVTiling"), default_value=1.0)
    uv = _node(mat, unreal.MaterialExpressionMultiply, -1300, -220)
    _conn(tc, uv, "A")
    _conn(sp_tile, uv, "B")

    # BaseColor sample + Tint
    tp_d = _node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1040, -320,
                 parameter_name=unreal.Name("BaseColorTex"), texture=default_tex_d,
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    _conn(uv, tp_d, "UVs")
    vp_tint = _node(mat, unreal.MaterialExpressionVectorParameter, -1040, -120,
                    parameter_name=unreal.Name("BaseColorTint"), default_value=unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    col = _node(mat, unreal.MaterialExpressionMultiply, -760, -260)
    _conn(tp_d, col, "A")
    _conn(vp_tint, col, "B")

    if is_mobile:
        # Deliberately ultra-simple Mobile ES3.1 surface (1 texture fetch, scalar roughness/metallic!)
        sp_r = _node(mat, unreal.MaterialExpressionScalarParameter, -460, 40, parameter_name=unreal.Name("Roughness"), default_value=0.78)
        sp_m = _node(mat, unreal.MaterialExpressionScalarParameter, -460, 140, parameter_name=unreal.Name("Metallic"), default_value=0.0)
        mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(sp_r, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mel.connect_material_property(sp_m, "", unreal.MaterialProperty.MP_METALLIC)
        return mat, _compile_and_measure(mat, name)

    # Dirt / Weathering tint blend
    vp_dirt = _node(mat, unreal.MaterialExpressionVectorParameter, -760, -520,
                    parameter_name=unreal.Name("DirtColor"), default_value=unreal.LinearColor(0.36, 0.32, 0.26, 1.0))
    sp_dirt = _node(mat, unreal.MaterialExpressionScalarParameter, -760, -390,
                    parameter_name=unreal.Name("DirtAmount"), default_value=0.0)
    col_dirt = _node(mat, unreal.MaterialExpressionLinearInterpolate, -520, -320)
    _conn(col, col_dirt, "A")
    _conn(vp_dirt, col_dirt, "B")
    _conn(sp_dirt, col_dirt, "Alpha")
    col_cur = col_dirt

    # Macro world-aligned subtle organic colour variation (breaks repetition without extra texture!)
    if include_macro:
        wpos = _node(mat, unreal.MaterialExpressionWorldPosition, -1100, -760)
        mx = _node(mat, unreal.MaterialExpressionComponentMask, -900, -800, r=True, g=False, b=False, a=False)
        my = _node(mat, unreal.MaterialExpressionComponentMask, -900, -720, r=False, g=True, b=False, a=False)
        _conn(wpos, mx, ""); _conn(wpos, my, "")
        add_xy = _node(mat, unreal.MaterialExpressionAdd, -740, -760)
        _conn(mx, add_xy, "A"); _conn(my, add_xy, "B")
        mul_f = _node(mat, unreal.MaterialExpressionMultiply, -580, -760, const_b=0.00022)
        _conn(add_xy, mul_f, "A")
        sv = _node(mat, unreal.MaterialExpressionSine, -420, -760)
        _conn(mul_f, sv, "")
        sp_mvar = _node(mat, unreal.MaterialExpressionScalarParameter, -420, -650,
                        parameter_name=unreal.Name("MacroVariation"), default_value=0.07)
        mul_a = _node(mat, unreal.MaterialExpressionMultiply, -260, -720)
        _conn(sv, mul_a, "A"); _conn(sp_mvar, mul_a, "B")
        add_1 = _node(mat, unreal.MaterialExpressionAdd, -120, -720, const_b=1.0)
        _conn(mul_a, add_1, "A")
        col_mac = _node(mat, unreal.MaterialExpressionMultiply, -240, -320)
        _conn(col_cur, col_mac, "A"); _conn(add_1, col_mac, "B")
        col_cur = col_mac

    # DirectX Tangent-Space Normal + NormalStrength + Distance Fade
    tp_n = _node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1040, 140,
                 parameter_name=unreal.Name("NormalTex"), texture=default_tex_n,
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    _conn(uv, tp_n, "UVs")
    sp_ns = _node(mat, unreal.MaterialExpressionScalarParameter, -760, 260,
                  parameter_name=unreal.Name("NormalStrength"), default_value=1.0)
    c_flat = _node(mat, unreal.MaterialExpressionConstant3Vector, -760, 120,
                   constant=unreal.LinearColor(0.0, 0.0, 1.0, 1.0))
    n_lerp = _node(mat, unreal.MaterialExpressionLinearInterpolate, -520, 160)
    _conn(c_flat, n_lerp, "A")
    _conn(tp_n, n_lerp, "B")
    _conn(sp_ns, n_lerp, "Alpha")

    # Packed Linear ORM (R=AO, G=Roughness, B=Metallic)
    tp_orm = _node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1040, 440,
                   parameter_name=unreal.Name("ORMTex"), texture=default_tex_orm,
                   sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    _conn(uv, tp_orm, "UVs")
    sp_rmul = _node(mat, unreal.MaterialExpressionScalarParameter, -760, 520,
                    parameter_name=unreal.Name("RoughnessScale"), default_value=1.0)
    r_mul = _node(mat, unreal.MaterialExpressionMultiply, -520, 480)
    _conn(tp_orm, r_mul, "A", src_pin="G")
    _conn(sp_rmul, r_mul, "B")
    r_cl = _node(mat, unreal.MaterialExpressionClamp, -340, 480, min_default=0.04, max_default=0.99)
    _conn(r_mul, r_cl, "")

    sp_mmul = _node(mat, unreal.MaterialExpressionScalarParameter, -760, 660,
                    parameter_name=unreal.Name("MetallicScale"), default_value=1.0)
    m_mul = _node(mat, unreal.MaterialExpressionMultiply, -520, 640)
    _conn(tp_orm, m_mul, "A", src_pin="B")
    _conn(sp_mmul, m_mul, "B")

    # Live Monsoon Wetness (max of manual Wetness scalar & MPC RoadWetness!)
    r_final = r_cl
    if include_wetness and mpc is not None:
        mpc_w = _node(mat, unreal.MaterialExpressionCollectionParameter, -560, -560,
                      collection=mpc, parameter_name=unreal.Name("RoadWetness"))
        sp_w = _node(mat, unreal.MaterialExpressionScalarParameter, -560, -470,
                     parameter_name=unreal.Name("WetnessOverride"), default_value=0.0)
        w_max = _node(mat, unreal.MaterialExpressionMax, -340, -520)
        _conn(mpc_w, w_max, "A"); _conn(sp_w, w_max, "B")
        sp_wresp = _node(mat, unreal.MaterialExpressionScalarParameter, -340, -430,
                         parameter_name=unreal.Name("WetnessResponse"), default_value=0.65)
        w_eff = _node(mat, unreal.MaterialExpressionMultiply, -140, -480)
        _conn(w_max, w_eff, "A"); _conn(sp_wresp, w_eff, "B")

        # Wet darkening on BaseColor & wet gloss on Roughness
        c_1 = _node(mat, unreal.MaterialExpressionConstant, -80, -380, r=1.0)
        c_dk = _node(mat, unreal.MaterialExpressionConstant, -80, -320, r=0.52)
        w_col_s = _node(mat, unreal.MaterialExpressionLinearInterpolate, 80, -360)
        _conn(c_1, w_col_s, "A"); _conn(c_dk, w_col_s, "B"); _conn(w_eff, w_col_s, "Alpha")
        col_wet = _node(mat, unreal.MaterialExpressionMultiply, 240, -300)
        _conn(col_cur, col_wet, "A"); _conn(w_col_s, col_wet, "B")
        col_cur = col_wet

        c_wr = _node(mat, unreal.MaterialExpressionConstant, -80, 560, r=0.14)
        r_wet = _node(mat, unreal.MaterialExpressionLinearInterpolate, 160, 480)
        _conn(r_cl, r_wet, "A"); _conn(c_wr, r_wet, "B"); _conn(w_eff, r_wet, "Alpha")
        r_final = r_wet

    mel.connect_material_property(col_cur, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(n_lerp, "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(r_final, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(m_mul, "", unreal.MaterialProperty.MP_METALLIC)
    if not is_decal:
        mel.connect_material_property(tp_orm, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    else:
        sp_op = _node(mat, unreal.MaterialExpressionScalarParameter, -100, 740,
                      parameter_name=unreal.Name("DecalOpacity"), default_value=0.85)
        mel.connect_material_property(sp_op, "", unreal.MaterialProperty.MP_OPACITY)

    return mat, _compile_and_measure(mat, name)


def _build_water_master(default_ripple_n):
    """Build M_Tricity_Water — dual-panned inland calm lake water shader using SingleLayerWater."""
    mat = _recreate_material("M_Tricity_Water")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    vp_c = _node(mat, unreal.MaterialExpressionVectorParameter, -400, -260,
                 parameter_name=unreal.Name("WaterTint"), default_value=unreal.LinearColor(0.06, 0.16, 0.15, 1.0))
    sp_r = _node(mat, unreal.MaterialExpressionScalarParameter, -400, -100,
                 parameter_name=unreal.Name("WaterRoughness"), default_value=0.06)
    tc = _node(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 120)
    pan1 = _node(mat, unreal.MaterialExpressionPanner, -840, 60, speed_x=0.015, speed_y=0.008)
    _conn(tc, pan1, "Coordinate")
    pan2 = _node(mat, unreal.MaterialExpressionPanner, -840, 220, speed_x=-0.010, speed_y=0.014)
    _conn(tc, pan2, "Coordinate")
    n1 = _node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -560, 40,
               parameter_name=unreal.Name("RippleNormalA"), texture=default_ripple_n,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    _conn(pan1, n1, "UVs")
    n2 = _node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -560, 220,
               parameter_name=unreal.Name("RippleNormalB"), texture=default_ripple_n,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    _conn(pan2, n2, "UVs")
    n_mix = _node(mat, unreal.MaterialExpressionLinearInterpolate, -260, 120, const_alpha=0.5)
    _conn(n1, n_mix, "A"); _conn(n2, n_mix, "B")
    mel.connect_material_property(vp_c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(sp_r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(n_mix, "", unreal.MaterialProperty.MP_NORMAL)
    return mat, _compile_and_measure(mat, "M_Tricity_Water")


def import_approved_textures(pbr_reg):
    """Import all offline-approved PBR texture sets with strict UE 5.3.2 color-space & compression settings."""
    imported = {}
    tasks = []
    meta_records = []
    for m in pbr_reg["materials"]:
        mid = m["material_id"]
        amaps = m.get("approved_maps", {})
        for ch_key, src_str in amaps.items():
            src = Path(src_str)
            if not src.exists():
                continue
            tname = src.stem
            t = unreal.AssetImportTask()
            t.set_editor_property("filename", str(src))
            t.set_editor_property("destination_path", TEX_DIR)
            t.set_editor_property("destination_name", tname)
            t.set_editor_property("replace_existing", True)
            t.set_editor_property("automated", True)
            t.set_editor_property("save", True)
            tasks.append(t)
            meta_records.append((mid, ch_key, tname))

    if tasks:
        tools.import_asset_tasks(tasks)

    for mid, ch_key, tname in meta_records:
        tex = unreal.load_asset(f"{TEX_DIR}/{tname}")
        if tex is None:
            continue
        if ch_key == "BaseColor_sRGB":
            tex.set_editor_property("srgb", True)
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        elif ch_key == "Normal_DX":
            tex.set_editor_property("srgb", False)
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("flip_green_channel", False)
        elif ch_key == "ORM_Linear":
            tex.set_editor_property("srgb", False)
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        eal.save_loaded_asset(tex)
        imported.setdefault(mid, {})[ch_key] = tex

    log(f"Imported {len(meta_records)} approved PBR textures across {len(imported)} materials.")
    return imported


def build_all():
    pbr_reg = json.loads((AP_DIR / "Registries" / "pbr_material_registry.json").read_text(encoding="utf-8"))
    mpc = unreal.load_asset(MPC_PATH)
    imported = import_approved_textures(pbr_reg)

    # Pick verified default textures for master material parameter defaults
    def_m = imported.get("ext_plaster_cream") or next(iter(imported.values()))
    def_d = def_m["BaseColor_sRGB"]
    def_n = def_m["Normal_DX"]
    def_orm = def_m["ORM_Linear"]
    rip_n = imported.get("water_lake_ripple_normal", {}).get("Normal_DX", def_n)

    # 1. Build all 9 Milestone 9 Master Materials (note: M_Tricity_Landscape reuses Sukhna's proven 4-layer 1-permutation architecture!)
    masters = {}
    master_stats = []
    masters["M_Tricity_Surface"], st = _build_standard_pbr_master("M_Tricity_Surface", mpc, def_d, def_n, def_orm, include_wetness=True, include_macro=True)
    master_stats.append(st)
    masters["M_Tricity_Exterior"], st = _build_standard_pbr_master("M_Tricity_Exterior", mpc, def_d, def_n, def_orm, include_wetness=True, include_macro=True)
    master_stats.append(st)
    masters["M_Tricity_Road"], st = _build_standard_pbr_master("M_Tricity_Road", mpc, def_d, def_n, def_orm, include_wetness=True, include_macro=True)
    master_stats.append(st)
    masters["M_Tricity_Metal"], st = _build_standard_pbr_master("M_Tricity_Metal", mpc, def_d, def_n, def_orm, include_wetness=True, include_macro=False)
    master_stats.append(st)
    masters["M_Tricity_Foliage"], st = _build_standard_pbr_master("M_Tricity_Foliage", mpc, def_d, def_n, def_orm, include_wetness=True, include_macro=False, two_sided=True)
    master_stats.append(st)
    masters["M_Tricity_Decal"], st = _build_standard_pbr_master("M_Tricity_Decal", mpc, def_d, def_n, def_orm, include_wetness=False, include_macro=False, is_decal=True)
    master_stats.append(st)
    masters["M_Tricity_Water"], st = _build_water_master(rip_n)
    master_stats.append(st)
    masters["M_Tricity_MobileSurface"], st = _build_standard_pbr_master("M_Tricity_MobileSurface", None, def_d, def_n, def_orm, is_mobile=True)
    master_stats.append(st)

    # Verify existing 4-layer single-permutation Landscape Master (do NOT introduce an expensive multi-switch landscape shader!)
    ls_src = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/M_SukhnaLandscape_Realism"
    ls_dst = f"{MAT_DIR}/M_Tricity_Landscape"
    if eal.does_asset_exist(ls_src):
        if eal.does_asset_exist(ls_dst):
            eal.delete_asset(ls_dst)
        eal.duplicate_asset(ls_src, ls_dst)
        ls_mat = unreal.load_asset(ls_dst)
        if ls_mat:
            st_ls = mel.get_statistics(ls_mat)
            master_stats.append({
                "name": "M_Tricity_Landscape",
                "vs_instructions": int(st_ls.get_editor_property("num_vertex_shader_instructions")),
                "ps_instructions": int(st_ls.get_editor_property("num_pixel_shader_instructions")),
                "pixel_texture_samples": int(st_ls.get_editor_property("num_pixel_texture_samples")),
                "unique_layer_permutations": 1,
                "preserved_from": ls_src,
            })

    # 2. Create MaterialInstanceConstant for every approved material + Mobile variant
    instances = {}
    mobile_instances = {}
    for m in pbr_reg["materials"]:
        mid = m["material_id"]
        if mid not in imported:
            continue
        cat = m["category"]
        if mid == "water_lake_ripple_normal":
            parent = masters["M_Tricity_Water"]
        elif cat == "5.1_Roads" or cat == "5.2_Pavements_Stone":
            parent = masters["M_Tricity_Road"]
        elif cat in ("5.4_Plaster_Exteriors", "5.5_Brick_Construction", "5.7_Roofs_Rooftop"):
            parent = masters["M_Tricity_Exterior"]
        elif cat == "5.6_Wood_Metals":
            parent = masters["M_Tricity_Metal"]
        elif cat == "5.10_Vegetation":
            parent = masters["M_Tricity_Foliage"]
        else:
            parent = masters["M_Tricity_Surface"]

        mi_name = f"MI_Tricity_{mid}"
        mi_path = f"{INST_DIR}/{mi_name}"
        if eal.does_asset_exist(mi_path):
            eal.delete_asset(mi_path)
        mi = tools.create_asset(mi_name, INST_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", parent)
        tset = imported[mid]
        if mid == "water_lake_ripple_normal":
            mel.set_material_instance_texture_parameter_value(mi, unreal.Name("RippleNormalA"), tset["Normal_DX"])
            mel.set_material_instance_texture_parameter_value(mi, unreal.Name("RippleNormalB"), tset["Normal_DX"])
        else:
            mel.set_material_instance_texture_parameter_value(mi, unreal.Name("BaseColorTex"), tset["BaseColor_sRGB"])
            mel.set_material_instance_texture_parameter_value(mi, unreal.Name("NormalTex"), tset["Normal_DX"])
            mel.set_material_instance_texture_parameter_value(mi, unreal.Name("ORMTex"), tset["ORM_Linear"])
            mel.set_material_instance_scalar_parameter_value(mi, unreal.Name("UVTiling"), 1.0)
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        instances[mid] = mi

        # Lean Mobile ES3.1 instance
        if mid != "water_lake_ripple_normal":
            mm_name = f"MI_Tricity_Mobile_{mid}"
            mm_path = f"{INST_DIR}/{mm_name}"
            if eal.does_asset_exist(mm_path):
                eal.delete_asset(mm_path)
            mmi = tools.create_asset(mm_name, INST_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            mmi.set_editor_property("parent", masters["M_Tricity_MobileSurface"])
            mel.set_material_instance_texture_parameter_value(mmi, unreal.Name("BaseColorTex"), tset["BaseColor_sRGB"])
            mel.update_material_instance(mmi)
            eal.save_loaded_asset(mmi)
            mobile_instances[mid] = mmi

    # 3. Build Isolated /Game/Tricity_UT/Simulation/Tricity_MaterialLab Map (Milestone 18!)
    if eal.does_asset_exist(LAB_MAP):
        eal.delete_asset(LAB_MAP)
    if not level_sub.new_level_from_template(LAB_MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError(f"Failed creating {LAB_MAP}")
    for a in list(actors_sub.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            actors_sub.destroy_actor(a)

    # Consistent auto-exposure PostProcess + Environment Director Anchor
    ppv = actors_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 500))
    ppv.set_actor_label("MaterialLab_PostProcess")
    ppv.set_editor_property("unbound", True)
    pps = ppv.get_editor_property("settings")
    pps.set_editor_property("override_auto_exposure_method", True)
    pps.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM)
    pps.set_editor_property("override_auto_exposure_min_brightness", True)
    pps.set_editor_property("auto_exposure_min_brightness", 0.0)
    pps.set_editor_property("override_auto_exposure_max_brightness", True)
    pps.set_editor_property("auto_exposure_max_brightness", 1.2)
    ppv.set_editor_property("settings", pps)

    anchor = actors_sub.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(0, 0, 200))
    anchor.set_actor_label("TricityEnvironmentDirector_Anchor")
    anchor.set_editor_property("tags", [unreal.Name("TricityEnvironmentDirector")])

    sm_sphere = unreal.load_asset("/Engine/BasicShapes/Sphere")
    sm_cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    sm_plane = unreal.load_asset("/Engine/BasicShapes/Plane")

    # Neutral ground slab (120 x 120 m)
    gnd = actors_sub.spawn_actor_from_object(sm_plane, unreal.Vector(1200, 0, 0), unreal.Rotator())
    gnd.set_actor_scale3d(unreal.Vector(120, 120, 1))
    gnd.set_actor_label("Lab_Ground")
    if "pave_concrete_slabs" in instances:
        gnd.static_mesh_component.set_material(0, instances["pave_concrete_slabs"])

    # Row 1 & Row 2: 20 Material Spheres + 20 Flat 2x2m Wall Panels
    mat_ids = sorted(instances.keys())
    for idx, mid in enumerate(mat_ids):
        col = idx % 10
        row = idx // 10
        x = col * 320.0
        y = row * 700.0
        # Sphere (1.2 m dia at Z = 120 cm)
        sp = actors_sub.spawn_actor_from_object(sm_sphere, unreal.Vector(x, y, 120.0), unreal.Rotator())
        sp.set_actor_scale3d(unreal.Vector(1.2, 1.2, 1.2))
        sp.set_actor_label(f"LabSphere_{mid}")
        sp.set_folder_path("MaterialLab/Spheres")
        sp.static_mesh_component.set_material(0, instances[mid])
        # Flat wall panel (2.2m x 2.2m behind sphere)
        wp = actors_sub.spawn_actor_from_object(sm_cube, unreal.Vector(x, y - 220.0, 130.0), unreal.Rotator())
        wp.set_actor_scale3d(unreal.Vector(2.2, 0.12, 2.2))
        wp.set_actor_label(f"LabWall_{mid}")
        wp.set_folder_path("MaterialLab/WallPanels")
        wp.static_mesh_component.set_material(0, instances[mid])

    # Row 3: A/B Comparison Bay (Legacy Greybox / Existing vs Improved MI_Tricity_*)
    ab_pairs = [
        ("Asphalt",    "/Game/Tricity_UT/Shared/Materials/MI_Greybox_Road",          "road_asphalt_patched_urban"),
        ("Plaster",    "/Game/Tricity_UT/Shared/Materials/MI_Greybox_Residential",   "ext_plaster_cream"),
        ("Brick",      "/Game/Tricity_UT/Shared/Materials/MI_Greybox_Construction",  "brick_punjabi_red"),
        ("Kerb",       "/Game/Tricity_UT/Shared/Materials/MI_Road_Kerb",             "pave_kerb_chandigarh_bw"),
        ("Cobble",     "/Game/Tricity_UT/Shared/Materials/MI_Greybox_Ground",        "pave_sukhna_cobblestone"),
        ("Shutter",    "/Game/Tricity_UT/Shared/Materials/MI_Greybox_Commercial",    "mat_metal_corrugated_shutter"),
    ]
    for i, (lbl, old_p, new_id) in enumerate(ab_pairs):
        bx = i * 420.0
        by = 1550.0
        old_m = unreal.load_asset(old_p) if eal.does_asset_exist(old_p) else None
        new_m = instances.get(new_id)
        # Left = BEFORE (A), Right = AFTER (B)
        a_old = actors_sub.spawn_actor_from_object(sm_cube, unreal.Vector(bx - 95.0, by, 140.0), unreal.Rotator())
        a_old.set_actor_scale3d(unreal.Vector(1.8, 0.2, 2.4))
        a_old.set_actor_label(f"AB_Before_{lbl}")
        a_old.set_folder_path("MaterialLab/AB_Comparison")
        if old_m:
            a_old.static_mesh_component.set_material(0, old_m)
        a_new = actors_sub.spawn_actor_from_object(sm_cube, unreal.Vector(bx + 95.0, by, 140.0), unreal.Rotator())
        a_new.set_actor_scale3d(unreal.Vector(1.8, 0.2, 2.4))
        a_new.set_actor_label(f"AB_After_{lbl}")
        a_new.set_folder_path("MaterialLab/AB_Comparison")
        if new_m:
            a_new.static_mesh_component.set_material(0, new_m)

    # Road test strip + Water test basin + Representative STF tree & bush
    rd_strip = actors_sub.spawn_actor_from_object(sm_cube, unreal.Vector(1400.0, 2150.0, 4.0), unreal.Rotator())
    rd_strip.set_actor_scale3d(unreal.Vector(32.0, 7.0, 0.08))
    rd_strip.set_actor_label("Lab_RoadSection")
    if "road_asphalt_weathered_grey" in instances:
        rd_strip.static_mesh_component.set_material(0, instances["road_asphalt_weathered_grey"])

    w_pool = actors_sub.spawn_actor_from_object(sm_plane, unreal.Vector(2800.0, 1550.0, 20.0), unreal.Rotator())
    w_pool.set_actor_scale3d(unreal.Vector(8.0, 8.0, 1.0))
    w_pool.set_actor_label("Lab_WaterBasin")
    if "water_lake_ripple_normal" in instances:
        w_pool.static_mesh_component.set_material(0, instances["water_lake_ripple_normal"])

    # PlayerStart + GameMode
    ps = actors_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(1400.0, 2150.0, 120.0), unreal.Rotator())
    ps.set_actor_label("MaterialLab_PlayerStart")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    gm = unreal.load_asset(GM_BP)
    if gm:
        world.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())

    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)

    rep = {
        "schema": "tricity-ue-material-lab-report-v1",
        "map": LAB_MAP,
        "master_materials": master_stats,
        "desktop_instances_created": len(instances),
        "mobile_instances_created": len(mobile_instances),
        "textures_imported": sum(len(v) for v in imported.values()),
        "total_lab_actors": len(actors_sub.get_all_level_actors()),
    }
    P3B_DIR.mkdir(parents=True, exist_ok=True)
    (P3B_DIR / "ue_material_lab_build_report.json").write_text(json.dumps(rep, indent=2), encoding="utf-8")
    log(f"COMPLETE: {json.dumps(rep)}")


_ml_state = {"done": False, "frames": 0, "handle": None}


def _ml_tick(dt):
    if _ml_state["done"]:
        return
    _ml_state["frames"] += 1
    if _ml_state["frames"] < 5:
        return
    _ml_state["done"] = True
    try:
        build_all()
    except Exception as exc:
        import traceback
        unreal.log_error(f"[TricityMaterialLab] FAILED: {exc}\n{traceback.format_exc()}")
    finally:
        if _ml_state["handle"] is not None:
            unreal.unregister_slate_post_tick_callback(_ml_state["handle"])
        unreal.SystemLibrary.quit_editor()


_ml_state["handle"] = unreal.register_slate_post_tick_callback(_ml_tick)
log("Armed MaterialLab builder via Slate post-tick callback...")
