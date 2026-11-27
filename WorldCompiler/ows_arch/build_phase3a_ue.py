"""Phase 3A Unreal builder (UE 5.3 editor Python). ISOLATED: writes only under /Game/Tricity_UT/OWS_Phase3A.

  UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript=".../build_phase3a_ue.py" -unattended -nosplash -noxgeshadercompile
  env OWS_STEPS = materials,pilot,construction,context,ground,maps   (default: all)

Reads WorldCompiler/design/OpenWorldStreaming/phase3a/{pilot,construction,context}_prepared.json.
References (read-only) existing production assets: RoadsV2 tile meshes + road MIs, MI_Env_Soil / MI_Env_Grass,
Megascans / ModularBuildingSet textures, Scene_RoadsideConstruction props, BP_TricityLabGameMode. Never saves them.
"""
import importlib
import json
import math
import os
import sys
import time

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
WC = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(WC, "pg_factory"))
import pg_geom  # noqa: E402
import arch_kit  # noqa: E402
import arch_far  # noqa: E402
importlib.reload(pg_geom)
importlib.reload(arch_kit)
importlib.reload(arch_far)

P3A = os.path.join(WC, "design", "OpenWorldStreaming", "phase3a")
ROOT = "/Game/Tricity_UT/OWS_Phase3A"
MATDIR, PILOTDIR, CONDIR, CTXDIR, GRDIR, MAPDIR = (ROOT + "/Materials", ROOT + "/Buildings/Pilot", ROOT + "/Buildings/Construction",
                                                   ROOT + "/Context", ROOT + "/Ground", ROOT + "/Maps")
ROADS_COMPILED = os.path.join(WC, "WorldData", "Compiled", "mohali_82a_amity", "roads_v2")
ROAD_ASSET_DIR = "/Game/Tricity_UT/Mohali/Sectors/Sector_82A/GeneratedAssets/RoadsV2"
ROAD_MI = "/Game/Tricity_UT/Shared/Materials/MI_Road_%s"
COLLIDES = {"asphalt", "kerb", "pavement", "footpath"}
STEPS = os.environ.get("OWS_STEPS", "materials,pilot,construction,context,ground,maps").split(",")
M = 100.0
PILOT_MAP, CON_MAP = MAPDIR + "/OWS_PilotSouth_Src", MAPDIR + "/OWS_ConstructionSW"
REPORT = {"steps": STEPS, "assets": {}, "maps": {}, "warnings": []}

eal = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
ses = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
GS_E, GS_M, GS_NEW = unreal.GeometryScript_MeshEdits, unreal.GeometryScript_Materials, unreal.GeometryScript_NewAssetUtils


def log(msg):
    unreal.log("[OWS3A] " + msg)


def J(name):
    return json.load(open(os.path.join(P3A, name)))


# ------------------------------------------------------------------ materials
PALETTES = {  # family -> 3 variants (linear rgb) + accent ; neighbourhood-coherent, FICTIONAL
    "warm_cream_plaster": [(0.78, 0.70, 0.55), (0.82, 0.74, 0.58), (0.74, 0.66, 0.52)],
    "off_white_with_terracotta_band": [(0.84, 0.82, 0.77), (0.80, 0.79, 0.74), (0.86, 0.84, 0.80)],
    "pale_grey_with_stone_cladding": [(0.62, 0.62, 0.60), (0.66, 0.66, 0.63), (0.58, 0.58, 0.57)],
    "sand_beige_exposed_brick_accent": [(0.72, 0.62, 0.47), (0.76, 0.66, 0.50), (0.69, 0.59, 0.45)],
    "white_with_dark_grey_frames": [(0.86, 0.86, 0.85), (0.83, 0.83, 0.82), (0.88, 0.88, 0.86)],
    "peach_plaster": [(0.86, 0.62, 0.48), (0.84, 0.66, 0.52), (0.88, 0.60, 0.46)],
    "light_yellow_lime": [(0.86, 0.80, 0.50), (0.84, 0.78, 0.54), (0.88, 0.83, 0.56)],
    "grey_stone_tile_cladding": [(0.50, 0.50, 0.49), (0.54, 0.53, 0.51), (0.47, 0.47, 0.46)],
}
ACCENT = {"warm_cream_plaster": (0.48, 0.32, 0.20), "off_white_with_terracotta_band": (0.55, 0.22, 0.12),
          "pale_grey_with_stone_cladding": (0.30, 0.30, 0.30), "sand_beige_exposed_brick_accent": (0.50, 0.20, 0.12),
          "white_with_dark_grey_frames": (0.16, 0.16, 0.17), "peach_plaster": (0.62, 0.40, 0.30),
          "light_yellow_lime": (0.45, 0.42, 0.30), "grey_stone_tile_cladding": (0.22, 0.22, 0.22)}
T_CONC_D = "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_Concrete_Pavement_wlrvaf3_2K_D"
T_CONC_N = "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_Concrete_Pavement_wlrvaf3_2K_N"
T_BRICK_D, T_BRICK_N = "/Game/ModularBuildingSet/textures/brick_wall_tiling_c_red", "/Game/ModularBuildingSet/textures/brick_wall_tiling_n"
T_SAND_D = "/Game/Megascans/Surfaces/Dry_Sand_xflsfcd/T_Dry_Sand_xflsfcd_2K_D"
GLOBAL = {  # slot: (rgb, roughness, metallic, detail strength, albedo tex, normal tex, uv scale)
    "Concrete": ((0.42, 0.41, 0.39), 0.9, 0.0, 0.6, T_CONC_D, T_CONC_N, 0.3),
    "Glass": ((0.025, 0.035, 0.04), 0.06, 0.4, 0.0, None, None, 1.0),
    "Frame": ((0.72, 0.72, 0.70), 0.35, 0.6, 0.0, None, None, 1.0),
    "Tank": ((0.015, 0.015, 0.016), 0.45, 0.0, 0.0, None, None, 1.0),
    "Solar": ((0.03, 0.05, 0.12), 0.15, 0.3, 0.0, None, None, 1.0),
    "Shutter": ((0.36, 0.40, 0.43), 0.45, 0.7, 0.2, T_CONC_D, None, 0.5),
    "Terrace": ((0.40, 0.24, 0.17), 0.85, 0.0, 0.5, T_CONC_D, T_CONC_N, 0.4),
    "Brick": ((1.0, 1.0, 1.0), 0.85, 0.0, 1.0, T_BRICK_D, T_BRICK_N, 0.5),
    "Interior": ((0.82, 0.81, 0.77), 0.9, 0.0, 0.15, T_CONC_D, None, 0.3),
    "Floor": ((0.42, 0.44, 0.40), 0.35, 0.0, 0.35, T_CONC_D, T_CONC_N, 0.5),
    "Stair": ((0.10, 0.10, 0.10), 0.3, 0.0, 0.2, T_CONC_D, None, 0.5),
    "Soil": ((0.9, 0.8, 0.7), 0.95, 0.0, 1.0, T_SAND_D, None, 0.25),
    "Formwork": ((0.45, 0.32, 0.18), 0.8, 0.0, 0.0, None, None, 1.0),
    "Context": ((0.68, 0.64, 0.57), 0.9, 0.0, 0.3, T_CONC_D, None, 0.25),
    # wall ownership v2: shell primer on interior-facing wall surfaces (never the exterior palette); interior finishing lines it
    "WallInner": ((0.80, 0.79, 0.76), 0.9, 0.0, 0.12, T_CONC_D, None, 0.3),
}
VARIANTS = {"Railing": [(0.02, 0.02, 0.02), (0.05, 0.16, 0.08), (0.25, 0.25, 0.26)],
            "Door": [(0.20, 0.09, 0.04), (0.30, 0.31, 0.33), (0.35, 0.16, 0.06)],
            "Signage": [(0.55, 0.04, 0.03), (0.03, 0.18, 0.50), (0.70, 0.45, 0.02), (0.05, 0.35, 0.12)]}
MI = {}


def ensure_master():
    path = MATDIR + "/M_OWS_Facade"
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    m = asset_tools.create_asset("M_OWS_Facade", MATDIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_instanced_static_meshes", True)        # HLOD Instancing / HISM safe (Sukhna lesson)
    tc = mel.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -1400, 0)
    uvs = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -1400, 150)
    uvs.set_editor_property("parameter_name", "UVScale"); uvs.set_editor_property("default_value", 0.3)
    mul_uv = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -1200, 50)
    mel.connect_material_expressions(tc, "", mul_uv, "A"); mel.connect_material_expressions(uvs, "", mul_uv, "B")
    alb = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -1000, -100)
    alb.set_editor_property("parameter_name", "DetailAlbedo"); alb.set_editor_property("texture", unreal.load_asset(T_CONC_D))
    mel.connect_material_expressions(mul_uv, "", alb, "UVs")
    nrm = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -1000, 300)
    nrm.set_editor_property("parameter_name", "DetailNormal"); nrm.set_editor_property("texture", unreal.load_asset(T_CONC_N))
    nrm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    mel.connect_material_expressions(mul_uv, "", nrm, "UVs")
    tint = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -1000, -350)
    tint.set_editor_property("parameter_name", "Tint"); tint.set_editor_property("default_value", unreal.LinearColor(0.7, 0.7, 0.7, 1))
    ds = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -1000, -500)
    ds.set_editor_property("parameter_name", "DetailStrength"); ds.set_editor_property("default_value", 0.3)
    two = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -800, -50); two.set_editor_property("r", 2.0)
    m1 = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -650, -150)
    mel.connect_material_expressions(alb, "RGB", m1, "A"); mel.connect_material_expressions(two, "", m1, "B")
    m2 = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -500, -250)
    mel.connect_material_expressions(tint, "", m2, "A"); mel.connect_material_expressions(m1, "", m2, "B")
    lerp = mel.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -300, -300)
    mel.connect_material_expressions(tint, "", lerp, "A"); mel.connect_material_expressions(m2, "", lerp, "B"); mel.connect_material_expressions(ds, "", lerp, "Alpha")
    mel.connect_material_property(lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)
    flat = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -650, 350)
    flat.set_editor_property("constant", unreal.LinearColor(0, 0, 1, 1))
    nl = mel.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -300, 300)
    mel.connect_material_expressions(flat, "", nl, "A"); mel.connect_material_expressions(nrm, "RGB", nl, "B"); mel.connect_material_expressions(ds, "", nl, "Alpha")
    mel.connect_material_property(nl, "", unreal.MaterialProperty.MP_NORMAL)
    for name, dv, prop in (("Roughness", 0.85, unreal.MaterialProperty.MP_ROUGHNESS), ("Metallic", 0.0, unreal.MaterialProperty.MP_METALLIC)):
        p = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -300, 500 if name == "Roughness" else 600)
        p.set_editor_property("parameter_name", name); p.set_editor_property("default_value", dv)
        mel.connect_material_property(p, "", prop)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def ensure_far_material():
    """Atlas texture + M_OWS_FacadeFar (atlas x vertex-colour tint where atlas alpha = 1) + MI_OWS_FacadeFar."""
    tex_path = MATDIR + "/T_OWS_FacadeAtlas"
    png = os.path.join(P3A, "OWS_FacadeAtlas.png")
    if not eal.does_asset_exist(tex_path):
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", png)
        task.set_editor_property("destination_path", MATDIR)
        task.set_editor_property("destination_name", "T_OWS_FacadeAtlas")
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", True)
        asset_tools.import_asset_tasks([task])
        # UE 5.3 imports through Interchange, which ignores destination_name -> asset lands as OWS_FacadeAtlas
        if not eal.does_asset_exist(tex_path) and eal.does_asset_exist(MATDIR + "/OWS_FacadeAtlas"):
            eal.rename_asset(MATDIR + "/OWS_FacadeAtlas", tex_path)
    tex = unreal.load_asset(tex_path)
    if tex is None:
        raise RuntimeError("facade atlas texture missing: " + tex_path)
    tex.set_editor_property("srgb", True)
    eal.save_loaded_asset(tex)
    # v2: the first M_OWS_FacadeFar was created while the texture was missing (no texture -> failed to compile)
    mpath = MATDIR + "/M_OWS_FacadeFar_v2"
    if not eal.does_asset_exist(mpath):
        m = asset_tools.create_asset("M_OWS_FacadeFar_v2", MATDIR, unreal.Material, unreal.MaterialFactoryNew())
        m.set_editor_property("used_with_instanced_static_meshes", True)
        t = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -900, 0)
        t.set_editor_property("parameter_name", "Atlas"); t.set_editor_property("texture", tex)
        vc = mel.create_material_expression(m, unreal.MaterialExpressionVertexColor, -900, 300)
        k = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -900, 450); k.set_editor_property("r", 1.15)
        m1 = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -650, 200)
        mel.connect_material_expressions(t, "RGB", m1, "A"); mel.connect_material_expressions(vc, "RGB", m1, "B")
        m2 = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -500, 250)
        mel.connect_material_expressions(m1, "", m2, "A"); mel.connect_material_expressions(k, "", m2, "B")
        lp = mel.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -300, 100)
        mel.connect_material_expressions(t, "RGB", lp, "A"); mel.connect_material_expressions(m2, "", lp, "B"); mel.connect_material_expressions(t, "A", lp, "Alpha")
        mel.connect_material_property(lp, "", unreal.MaterialProperty.MP_BASE_COLOR)
        r = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -300, 400)
        r.set_editor_property("parameter_name", "Roughness"); r.set_editor_property("default_value", 0.85)
        mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mel.recompile_material(m)
        eal.save_loaded_asset(m)
    m = unreal.load_asset(mpath)
    path = MATDIR + "/MI_OWS_FacadeFar"
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else \
        asset_tools.create_asset("MI_OWS_FacadeFar", MATDIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if mi.get_editor_property("parent") != m:       # same MI path, so meshes keep their reference
        mi.set_editor_property("parent", m)
        mel.set_material_instance_texture_parameter_value(mi, "Atlas", tex)
        eal.save_loaded_asset(mi)
    MI["FacadeFar"] = mi
    log("far material + atlas ready (%s)" % tex_path)


def make_mi(name, rgb, rough, metal, ds, alb=None, nrm=None, uvs=0.3):
    path = "%s/MI_OWS_%s" % (MATDIR, name)
    if eal.does_asset_exist(path):
        MI[name] = unreal.load_asset(path)
        return MI[name]
    mi = asset_tools.create_asset("MI_OWS_" + name, MATDIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", MASTER)
    mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metal)
    mel.set_material_instance_scalar_parameter_value(mi, "DetailStrength", ds)
    mel.set_material_instance_scalar_parameter_value(mi, "UVScale", uvs)
    if alb:
        mel.set_material_instance_texture_parameter_value(mi, "DetailAlbedo", unreal.load_asset(alb))
    if nrm:
        mel.set_material_instance_texture_parameter_value(mi, "DetailNormal", unreal.load_asset(nrm))
    eal.save_loaded_asset(mi)
    MI[name] = mi
    return mi


def ensure_materials():
    global MASTER
    MASTER = ensure_master()
    for fam, vs in PALETTES.items():
        for k, rgb in enumerate(vs):
            make_mi("Plaster_%s_%d" % (fam, k), rgb, 0.88, 0.0, 0.35, T_CONC_D, T_CONC_N, 0.25)
        make_mi("Accent_%s" % fam, ACCENT[fam], 0.8, 0.0, 0.3, T_CONC_D, T_CONC_N, 0.25)
    for slot, (rgb, r, mt, ds, a, n, uv) in GLOBAL.items():
        make_mi(slot, rgb, r, mt, ds, a, n, uv)
    for slot, cols in VARIANTS.items():
        for k, rgb in enumerate(cols):
            make_mi("%s_%d" % (slot, k), rgb, 0.4 if slot != "Signage" else 0.5, 0.5 if slot == "Railing" else 0.0, 0.0)
    ensure_far_material()
    ensure_glass_clear()
    log("materials: %d MIs" % len(MI))


def ensure_glass_clear():
    """Clear window glass for wall ownership v2 (doc PG_Streaming_V3/06): translucent, surface-lit, no opaque shadow, so the real
    world is visible through windows from inside and daylight enters. Separate master (one extra permutation family)."""
    mpath = MATDIR + "/M_OWS_GlassClear"
    if eal.does_asset_exist(mpath):
        m = unreal.load_asset(mpath)
    else:
        m = asset_tools.create_asset("M_OWS_GlassClear", MATDIR, unreal.Material, unreal.MaterialFactoryNew())
        m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
        m.set_editor_property("used_with_instanced_static_meshes", True)
        for name, val, prop in (("Opacity", 0.18, unreal.MaterialProperty.MP_OPACITY), ("Roughness", 0.04, unreal.MaterialProperty.MP_ROUGHNESS),
                                ("Specular", 0.6, unreal.MaterialProperty.MP_SPECULAR), ("Metallic", 0.0, unreal.MaterialProperty.MP_METALLIC)):
            p = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, 100 * len(name))
            p.set_editor_property("parameter_name", name); p.set_editor_property("default_value", val)
            mel.connect_material_property(p, "", prop)
        tint = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, -150)
        tint.set_editor_property("parameter_name", "Tint"); tint.set_editor_property("default_value", unreal.LinearColor(0.55, 0.62, 0.62, 1))
        mel.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.recompile_material(m)
        eal.save_loaded_asset(m)
    ipath = MATDIR + "/MI_OWS_GlassClear"
    if eal.does_asset_exist(ipath):
        MI["GlassClear"] = unreal.load_asset(ipath)
    else:
        mi = asset_tools.create_asset("MI_OWS_GlassClear", MATDIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", m)
        eal.save_loaded_asset(mi)
        MI["GlassClear"] = mi


def slot_material(slot, rec):
    if slot == "FacadeFar":
        return MI["FacadeFar"]
    fam = rec.get("palette_family") or "warm_cream_plaster"
    seed = rec.get("seed", 0)
    if slot == "Plaster":
        return MI["Plaster_%s_%d" % (fam, int(rec.get("palette_variant") or 0) % 3)]
    if slot == "Accent":
        return MI["Accent_%s" % fam]
    if slot in VARIANTS:
        return MI["%s_%d" % (slot, seed % len(VARIANTS[slot]))]
    return MI.get(slot) or MI["Concrete"]


# ------------------------------------------------------------------ meshes
def to_dynamic_mesh(geo, mats):
    dm = unreal.DynamicMesh()
    for i, m in enumerate(mats):
        V, N, UV, T = geo.buffers(m)
        buf = unreal.GeometryScriptSimpleMeshBuffers()
        buf.vertices = [unreal.Vector(v[0], v[1], v[2]) for v in V]
        buf.normals = [unreal.Vector(n[0], n[1], n[2]) for n in N]
        buf.uv0 = [unreal.Vector2D(u[0], u[1]) for u in UV]
        buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in T]
        tmp = unreal.DynamicMesh()
        GS_E.append_buffers_to_mesh(tmp, buf)
        GS_M.enable_material_i_ds(tmp)
        if i:
            GS_M.remap_material_i_ds(tmp, 0, i)
        GS_E.append_mesh(dm, tmp, unreal.Transform())
    return dm


def to_dynamic_mesh_atlas(geo):
    V, N, UV, Cc, T = geo.buffers_cm()
    buf = unreal.GeometryScriptSimpleMeshBuffers()
    buf.vertices = [unreal.Vector(v[0], v[1], v[2]) for v in V]
    buf.normals = [unreal.Vector(n[0], n[1], n[2]) for n in N]
    buf.uv0 = [unreal.Vector2D(u[0], u[1]) for u in UV]
    buf.vertex_colors = [unreal.LinearColor(c[0], c[1], c[2], 1.0) for c in Cc]
    buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in T]
    dm = unreal.DynamicMesh()
    GS_E.append_buffers_to_mesh(dm, buf)
    GS_M.enable_material_i_ds(dm)
    return dm


def ordered(geo, order):
    used = geo.materials()
    return [m for m in order if m in used] + [m for m in used if m not in order]


def make_mesh(geo, path, matfn, collision=True, lods=None, screen=None, order=arch_kit.MATERIALS):
    atlas = isinstance(geo, arch_far.AtlasGeo)
    mats = ["FacadeFar"] if atlas else ordered(geo, order)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", False)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", collision)
    res = GS_NEW.create_new_static_mesh_asset_from_mesh(to_dynamic_mesh_atlas(geo) if atlas else to_dynamic_mesh(geo, mats), path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        raise RuntimeError("mesh creation failed: " + path)
    sm.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=matfn(m), material_slot_name=m) for m in mats])
    for i, lg in enumerate(lods or [], start=1):
        if lg is None or lg.tris() == 0:
            continue
        src_path = path.rsplit("/", 1)[0] + "/LODSrc/" + path.rsplit("/", 1)[1] + "_LOD%dSrc" % i
        src = make_mesh(lg, src_path, matfn, collision=False, order=order)
        ses.set_lod_from_static_mesh(sm, i, src, 0, True)
    if screen:
        ses.set_lod_screen_sizes(sm, screen)
    if collision:
        bs = sm.get_editor_property("body_setup")
        if bs is not None:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        for s in range(len(mats)):
            ses.enable_section_collision(sm, True, 0, s)
    eal.save_loaded_asset(sm)
    return sm


def screen_sizes(geo):
    (x0, y0, z0), (x1, y1, z1) = geo.bounds()
    R = 0.5 * math.sqrt((x1 - x0) ** 2 + (y1 - y0) ** 2 + (z1 - z0) ** 2)
    s = [1.0] + [min(0.99, 1.43 * R / d) for d in (40.0, 110.0, 330.0)]
    for i in range(1, 4):
        s[i] = min(s[i], s[i - 1] * 0.9)
    return s, R


def short(bid):
    return bid.replace("ovt_", "").split("-")[0]


def build_building_assets(spec, folder, cls, prefix):
    out = {}
    for rec in spec["buildings"]:
        b = cls(rec)
        geos = [b.build(l) for l in range(4)]
        if geos[0].tris() == 0:
            REPORT["warnings"].append("empty geometry skipped: " + rec["id"])
            continue
        if rec.get("detail") == "neutral_massing":
            geos = [geos[0]]
        scr, R = screen_sizes(geos[0])
        path = "%s/SM_%s_%s" % (folder, prefix, short(rec["id"]))
        make_mesh(geos[0], path, lambda s, r=rec: slot_material(s, r), collision=True, lods=geos[1:], screen=scr[:len(geos)])
        out[rec["id"]] = {"asset": path, "tris": [g.tris() for g in geos], "screen_sizes": [round(x, 4) for x in scr[:len(geos)]], "bounds_radius_m": round(R, 2)}
    return out


def build_context():
    ctx = J("context_prepared.json")
    cells = {}
    for b in ctx["buildings"]:
        c = b["ring_enu"]
        cx, cy = sum(p[0] for p in c) / len(c), sum(p[1] for p in c) / len(c)
        key = (math.floor((cx + 1024) / 128), math.floor((cy + 1024) / 128))
        cells.setdefault(key, []).append(b)
    out = {}
    for (ix, iy), blds in sorted(cells.items()):
        ox, oy = -1024 + ix * 128 + 64, -1024 + iy * 128 + 64
        K = arch_kit.Kit()
        for b in blds:
            ring = [(p[0] - ox, p[1] - oy) for p in b["ring_enu"]]
            if not arch_kit.Building._ccw(ring):
                ring = ring[::-1]
            hgt = float(b["height_m"] or 3.2)
            for (A, B, L, u, n) in arch_kit.edge_frames(ring):
                if L > 1e-3:
                    K.quad("Context", (A[0], A[1], 0.0), (B[0], B[1], 0.0), (B[0], B[1], hgt), (A[0], A[1], hgt), (n[0], n[1], 0.0))
            K.cap("Context", b["roof_tris"], hgt, up=True, offset=(-ox, -oy))
        path = "%s/SM_OWSCtx_%02d_%02d" % (CTXDIR, ix, iy)
        make_mesh(K.g, path, lambda s: MI["Context"], collision=True, order=["Context"])
        out["%d_%d" % (ix, iy)] = {"asset": path, "center_enu": [ox, oy], "buildings": len(blds), "tris": K.g.tris()}
    return out


def build_ground():
    K = arch_kit.Kit()
    K.abox("Ground", -64.0, -64.0, -1.0, 64.0, 64.0, 0.0)
    make_mesh(K.g, GRDIR + "/SM_OWSGround_128", lambda s: unreal.load_asset("/Game/Tricity_UT/Environment/Materials/MI_Env_Soil"), collision=True, order=["Ground"])
    ctx = J("context_prepared.json")
    out = {"tile": GRDIR + "/SM_OWSGround_128", "parks": []}
    for k, p in enumerate(ctx["parks"]):
        if p["class"] == "scrub":
            continue
        v = p["tris"]["v"]
        cx, cy = sum(q[0] for q in v) / len(v), sum(q[1] for q in v) / len(v)
        K = arch_kit.Kit()
        K.cap("Park", p["tris"], 0.04, up=True, offset=(-cx, -cy))
        path = "%s/SM_OWSPark_%03d" % (GRDIR, k)
        make_mesh(K.g, path, lambda s: unreal.load_asset("/Game/Tricity_UT/Environment/Materials/MI_Env_Grass"), collision=False, order=["Park"])
        out["parks"].append({"asset": path, "center_enu": [cx, cy], "id": p["id"], "class": p["class"]})
    return out


# ------------------------------------------------------------------ maps
def spawn_mesh(path, x_m, y_m, z_m=0.0, label=None, folder=None, tags=(), collision=True, cast_shadow=True):
    sm = unreal.load_asset(path)
    a = actors.spawn_actor_from_object(sm, unreal.Vector(x_m * M, -y_m * M, z_m * M), unreal.Rotator())
    if label:
        a.set_actor_label(label)
    if folder:
        a.set_folder_path(folder)
    if tags:
        a.set_editor_property("tags", [unreal.Name(t) for t in tags])
    comp = a.static_mesh_component
    if not collision:
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("cast_shadow", cast_shadow)
    return a


def setup_template_level(game_mode=True):
    for a in list(actors.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            actors.destroy_actor(a)
    for a in actors.get_all_level_actors():
        try:
            a.set_editor_property("is_spatially_loaded", False)       # sky / light / fog stay loaded after WP conversion
        except Exception:
            pass
        if isinstance(a, unreal.DirectionalLight):
            a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-42.0, yaw=62.0), False)     # same fixed sun as the PG lab
            a.light_component.set_editor_property("dynamic_shadow_distance_movable_light", 20000.0)
    world = unreal.EditorLevelLibrary.get_editor_world()
    ws = world.get_world_settings()
    if game_mode:
        gm = unreal.load_class(None, "/Game/Tricity_UT/Simulation/BP_TricityLabGameMode.BP_TricityLabGameMode_C")
        ws.set_editor_property("default_game_mode", gm)
    # fixed exposure for all comparisons: bounded volume (the environment director only drives UNBOUND volumes)
    ppv = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0))
    ppv.set_actor_label("OWS_FixedExposure_PPV")
    ppv.set_editor_property("unbound", True)          # runs do NOT activate the environment director, so this is the only PPV
    ppv.set_editor_property("priority", 10.0)
    st = ppv.get_editor_property("settings")
    st.set_editor_property("override_auto_exposure_min_brightness", True)
    st.set_editor_property("override_auto_exposure_max_brightness", True)
    st.set_editor_property("auto_exposure_min_brightness", 1.0)
    st.set_editor_property("auto_exposure_max_brightness", 1.0)
    ppv.set_editor_property("settings", st)
    try:
        ppv.set_editor_property("is_spatially_loaded", False)
    except Exception:
        pass
    ws.set_editor_property("enable_world_bounds_checks", True)


def place_roads(win, folder, tags):
    n = 0
    for f in sorted(os.listdir(ROADS_COMPILED)):
        tile = json.load(open(os.path.join(ROADS_COMPILED, f)))
        stem = f[:-5]
        for layer, m in sorted(tile.items()):
            if not m.get("t"):
                continue
            ox, oy = m["origin"]
            if not (win[0] - 140 <= ox <= win[2] + 140 and win[1] - 140 <= oy <= win[3] + 140):
                continue
            path = "%s/SM_%s_%s" % (ROAD_ASSET_DIR, stem, layer)
            if not eal.does_asset_exist(path):
                continue
            a = spawn_mesh(path, ox, oy, 0.0, "OWSRoad_%s_%s" % (stem, layer), folder + "/" + layer, tags + ("roads_v2_reference", layer),
                           collision=layer in COLLIDES, cast_shadow=layer in ("kerb", "pavement"))
            a.static_mesh_component.set_material(0, unreal.load_asset(ROAD_MI % layer.capitalize()))
            if layer == "marking":
                a.set_editor_property("enable_auto_lod_generation", False)
            n += 1
    return n


def place_ground(win, folder):
    n = 0
    x = -1088 + 64
    while x < 1088:
        y = -1088 + 64
        while y < 1088:
            if win[0] - 128 <= x <= win[2] + 128 and win[1] - 128 <= y <= win[3] + 128:
                spawn_mesh(GRDIR + "/SM_OWSGround_128", x, y, 0.0, "OWSGround_%d_%d" % (x, y), folder, ("OWS_Phase3A", "ground"), cast_shadow=False)
                n += 1
            y += 128
        x += 128
    return n


def build_pilot_map(assets):
    level_sub.load_level("/Engine/Maps/Templates/Template_Default")
    if eal.does_asset_exist(PILOT_MAP):
        eal.delete_asset(PILOT_MAP)
    if not level_sub.new_level_from_template(PILOT_MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("cannot create " + PILOT_MAP)
    setup_template_level()
    win = (-1088, -1088, 1088, 1088)
    counts = {"ground_tiles": place_ground(win, "Ground"), "road_meshes": place_roads(win, "Roads", ("OWS_Phase3A",))}
    gr = assets["ground"]
    for p in gr["parks"]:
        a = spawn_mesh(p["asset"], p["center_enu"][0], p["center_enu"][1], 0.0, "OWSPark_" + p["id"], "Parks", ("OWS_Phase3A", "park", p["id"]),
                       collision=False, cast_shadow=False)
    counts["parks"] = len(gr["parks"])
    for key, c in assets["context"].items():
        a = spawn_mesh(c["asset"], c["center_enu"][0], c["center_enu"][1], 0.0, "OWSContext_" + key, "Context",
                       ("OWS_Phase3A", "context_massing_NON_PRODUCTION"))
    counts["context_cells"] = len(assets["context"])
    spec = J("pilot_prepared.json")
    lights = 0
    for rec in spec["buildings"]:
        info = assets["pilot"][rec["id"]]
        x, y = rec["centroid_enu"]
        a = spawn_mesh(info["asset"], x, y, 0.0, "OWS_%s_%s" % (rec["category"], short(rec["id"])), "Pilot/" + rec["category"],
                       ("OWS_Phase3A", "pilot_south", rec["id"], rec["category"], rec.get("enterable", "exterior_only"),
                        "FICTIONAL_USE" if "FICTIONAL" in str(rec.get("evidence_label")) else "EVIDENCE_USE"))
        if rec.get("detail") == "neutral_massing":
            a.set_editor_property("tags", list(a.get_editor_property("tags")) + [unreal.Name("quarantined_neutral_massing")])
        if rec.get("interior"):
            for (lx, ly, lz) in rec["interior"]["lights"]:
                L = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(lx * M + x * M, -(ly * M) - y * M, lz * M))
                L.set_folder_path("Pilot/InteriorLights")
                lc = L.point_light_component
                lc.set_mobility(unreal.ComponentMobility.MOVABLE)
                lc.set_editor_property("intensity_units", unreal.LightUnits.LUMENS)
                lc.set_editor_property("intensity", 1500.0)
                lc.set_editor_property("attenuation_radius", 700.0)
                lc.set_editor_property("source_length", 120.0)
                lc.set_editor_property("cast_shadows", True)
                lights += 1
    counts["pilot_buildings"] = len(spec["buildings"])
    con = J("construction_prepared.json")
    for rec in con["buildings"]:
        info = assets["construction"].get(rec["id"])
        if not info:
            continue
        x, y = rec["centroid_enu"]
        spawn_mesh(info["asset"], x, y, 0.0, "OWSC_%s_st%s" % (short(rec["id"]), rec.get("construction_stage")), "ConstructionWindow",
                   ("OWS_Phase3A", "construction_sw", rec["id"], "stage_%s" % rec.get("construction_stage"), "FICTIONAL_STAGE"))
    counts["construction_window_buildings"] = len(con["buildings"])
    dres = J("street_dressing.json")
    batches = {}
    for it in dres["items"]:
        key = (it["asset"], it["collision"], tuple(it["cull_m"]))
        tr = unreal.Transform(location=unreal.Vector(it["x"] * M, -it["y"] * M, 0.0), rotation=unreal.Rotator(roll=0, pitch=0, yaw=-float(it["yaw"])),
                              scale=unreal.Vector(1, 1, 1))
        batches.setdefault(key, []).append(tr)
    inst = actors.spawn_actor_from_class(unreal.TricityPropInstancer, unreal.Vector(0, 0, 0))
    out = []
    for (path, coll, cull), ts in batches.items():
        sm = unreal.load_asset(path)
        if sm is None:
            REPORT["warnings"].append("missing dressing asset " + path)
            continue
        b = unreal.TricityPropBatch()
        b.set_editor_property("mesh", sm)
        b.set_editor_property("instances", ts)
        b.set_editor_property("cull_start", int(cull[0] * 100 / 100))
        b.set_editor_property("cull_end", int(cull[1] * 100 / 100))
        b.set_editor_property("collision", coll)
        out.append(b)
    inst.set_editor_property("batches", out)
    inst.set_actor_label("OWS_RefStreet_Dressing")
    inst.set_folder_path("RefStreet")
    inst.set_editor_property("tags", [unreal.Name("OWS_Phase3A"), unreal.Name("reference_street"), unreal.Name("FICTIONAL_DRESSING")])
    counts["dressing_items"] = len(dres["items"])
    counts["dressing_batches"] = len(out)
    counts["interior_lights"] = lights
    # PlayerStart on a road next to the pilot (nearest asphalt to the pilot centre, verified offline in R1)
    ps = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(182.24 * M, 434.70 * M, 150.0), unreal.Rotator(roll=0, pitch=0, yaw=-36.8))
    ps.set_actor_label("OWS_PlayerStart")
    ps.set_editor_property("is_spatially_loaded", False)
    level_sub.save_current_level()
    REPORT["maps"]["pilot_src"] = {"path": PILOT_MAP, **counts}
    log("pilot map %s %s" % (PILOT_MAP, counts))


# Scene_RoadsideConstruction (458 assets) is saved with UE5 package version 1012 > 5.3.2 max 1009: NOT loadable in 5.3.2.
# Site props are therefore generated at real-world dimensions (uniform scale 1.0, never stretched) + Megascans debris.
DEBRIS = "/Game/Megascans/3D_Assets/Concrete_Debris_vlsqei0/S_Concrete_Debris_vlsqei0_lod3_Var1"
SITE_PROPS = {}


def build_site_props():
    def save(K, name, coll=True):
        path = CONDIR + "/Props/SM_OWS_" + name
        make_mesh(K.g, path, lambda s: MI.get(s) or MI["Concrete"], collision=coll)
        SITE_PROPS[name] = path
    K = arch_kit.Kit()                                   # brick stack 0.95 x 0.91 x 0.80 m (bricks 230 x 110 x 75 mm)
    K.abox("Brick", 0.0, 0.0, 0.0, 0.95, 0.91, 0.80)
    save(K, "BrickStack")
    K = arch_kit.Kit()
    K.g.cyl("Soil", (0.0, 0.0, 0.0), 1.6, 0.9, n=14, r_top=0.15)
    save(K, "SandPile")
    K = arch_kit.Kit()
    K.g.cyl("Gravel", (0.0, 0.0, 0.0), 1.4, 0.8, n=14, r_top=0.12)
    save(K, "GravelPile")
    K = arch_kit.Kit()                                   # cement bags 0.60 x 0.40 x 0.13 m, 3 x 2 x 5 stack on a pallet
    K.abox("Formwork", -0.1, -0.1, 0.0, 1.3, 0.9, 0.12)
    for i in range(2):
        for j in range(2):
            for k in range(5):
                K.abox("Cement", i * 0.61, j * 0.41, 0.12 + k * 0.131, i * 0.61 + 0.6, j * 0.41 + 0.4, 0.12 + k * 0.131 + 0.13)
    save(K, "CementBags")
    K = arch_kit.Kit()                                   # 12 mm rebar, 6 m bundle on two timber sleepers
    for x in (0.8, 5.2):
        K.abox("Formwork", x, -0.3, 0.0, x + 0.15, 0.3, 0.1)
    for r in range(14):
        y = -0.12 + (r % 7) * 0.035
        z = 0.11 + (r // 7) * 0.025
        K.obox("Railing", (0.0, y), (1.0, 0.0), (0.0, 1.0), 0.0, 6.0, -0.006, 0.006, z, z + 0.012)
    save(K, "RebarBundle")
    K = arch_kit.Kit()                                   # shuttering planks 3.0 x 0.2 x 0.05 m
    for k in range(6):
        for j in range(4):
            K.abox("Formwork", 0.0, j * 0.21, k * 0.051, 3.0, j * 0.21 + 0.2, k * 0.051 + 0.05)
    save(K, "PlankStack")
    K = arch_kit.Kit()                                   # steel barricade 2.0 x 1.0 m
    for x in (0.0, 1.95):
        K.abox("Railing", x, -0.25, 0.0, x + 0.05, 0.25, 0.04)
        K.abox("Railing", x, -0.02, 0.0, x + 0.05, 0.02, 1.0)
    for z in (0.3, 0.95):
        K.abox("Railing", 0.0, -0.02, z, 2.0, 0.02, z + 0.05)
    K.abox("Signage", 0.3, -0.01, 0.45, 1.7, 0.01, 0.85)
    save(K, "Barricade")
    K = arch_kit.Kit()                                   # GI corrugated sheet fence panel 2.4 m x 2.1 m + post
    for i in range(16):
        x = i * 0.15
        K.abox("GISheet", x, -0.01 if i % 2 else 0.0, 0.05, x + 0.15, 0.01 if i % 2 else 0.02, 2.1)
    K.abox("Formwork", -0.05, 0.02, 0.0, 0.05, 0.12, 2.2)
    save(K, "FencePanel")


def build_brick_and_sand_kit():
    for name, rgb, tex in (("Gravel", (0.8, 0.8, 0.8), "/Game/Megascans/Surfaces/Gravel_Ground_vmgmafun/T_Gravel_Ground_vmgmafun_2K_D"),
                           ("Cement", (0.55, 0.53, 0.50), None), ("GISheet", (0.55, 0.57, 0.58), None)):
        make_mi(name, rgb, 0.6 if name != "GISheet" else 0.35, 0.0 if name != "GISheet" else 0.7, 1.0 if tex else 0.0, tex, None, 0.4)
    build_site_props()


LOD_LAB = MAPDIR + "/OWS_LODLab"


def build_lod_lab(assets):
    """Isolated LOD verification lab: 6 representative buildings + 4 construction stages on flat ground, fixed sun + exposure.
    Every building is placed with its own yaw-0 mesh at a lab slot; the slot table is written for the view spec."""
    level_sub.load_level("/Engine/Maps/Templates/Template_Default")
    if eal.does_asset_exist(LOD_LAB):
        eal.delete_asset(LOD_LAB)
    if not level_sub.new_level_from_template(LOD_LAB, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("cannot create " + LOD_LAB)
    setup_template_level()
    for x in range(-3, 4):
        for y in range(-2, 4):
            spawn_mesh(GRDIR + "/SM_OWSGround_128", x * 128.0, y * 128.0, 0.0, "LabGround_%d_%d" % (x, y), "Ground", ("OWS_Phase3A", "ground"), cast_shadow=False)
    pil = J("pilot_prepared.json")
    con = J("construction_prepared.json")
    byp = {r["id"]: r for r in pil["buildings"]}
    slots = []
    for i, (label, bid) in enumerate(pil["representative_lod_set"].items()):
        slots.append({"label": label, "id": bid, "asset": assets["pilot"][bid]["asset"], "x": -150.0 + i * 60.0, "y": 0.0, "rec": "pilot"})
    stg = {}
    for r in con["buildings"]:
        st = r.get("construction_stage")
        if st in (5, 7, 8, 9) and st not in stg and r["id"] in assets["construction"]:
            stg[st] = r["id"]
    for j, (st, bid) in enumerate(sorted(stg.items())):
        slots.append({"label": "construction_stage_%d" % st, "id": bid, "asset": assets["construction"][bid]["asset"], "x": -120.0 + j * 60.0, "y": 120.0, "rec": "construction"})
    for sl in slots:
        spawn_mesh(sl["asset"], sl["x"], sl["y"], 0.0, "LOD_%s" % sl["label"], "Lab", ("OWS_Phase3A", "lod_lab", sl["id"]))
    ps = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, 6000, 150.0))
    ps.set_actor_label("OWS_PlayerStart")
    level_sub.save_current_level()
    json.dump({"slots": slots}, open(os.path.join(P3A, "lod_lab_slots.json"), "w"), indent=1)
    REPORT["maps"]["lod_lab"] = {"path": LOD_LAB, "slots": len(slots)}
    log("lod lab %s slots=%d" % (LOD_LAB, len(slots)))


def build_construction_map(assets):
    level_sub.load_level("/Engine/Maps/Templates/Template_Default")
    if eal.does_asset_exist(CON_MAP):
        eal.delete_asset(CON_MAP)
    if not level_sub.new_level_from_template(CON_MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("cannot create " + CON_MAP)
    setup_template_level()
    spec = J("construction_prepared.json")
    win = spec["window_enu"]
    counts = {"ground_tiles": place_ground(win, "Ground"), "road_meshes": place_roads(win, "Roads", ("OWS_Phase3A", "construction_sw"))}
    for rec in spec["buildings"]:
        info = assets["construction"][rec["id"]]
        x, y = rec["centroid_enu"]
        spawn_mesh(info["asset"], x, y, 0.0, "OWSC_%s_st%s" % (short(rec["id"]), rec.get("construction_stage")), "Construction/Buildings",
                   ("OWS_Phase3A", "construction_sw", rec["id"], "stage_%s" % rec.get("construction_stage"), "FICTIONAL_STAGE"))
    props_n = fence_n = 0
    fence_len = 2.4
    for site in spec["construction_sites"]:
        for (p0, p1) in site["fence_segments_enu"]:
            L = math.dist(p0, p1)
            ang = math.degrees(math.atan2(-(p1[1] - p0[1]), p1[0] - p0[0]))
            k = 0
            while (k + 1) * fence_len <= L + 0.05:
                t = k * fence_len / L
                x, y = p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t
                a = actors.spawn_actor_from_object(unreal.load_asset(SITE_PROPS["FencePanel"]), unreal.Vector(x * M, -y * M, 0), unreal.Rotator(roll=0, pitch=0, yaw=ang))
                a.set_folder_path("Construction/Fence")
                fence_n += 1
                k += 1
        keys = sorted(SITE_PROPS) + ["Debris"]
        keys.remove("FencePanel")
        for (x, y, hv) in site["prop_points_enu"]:
            key = keys[int(hv) % len(keys)]
            path = DEBRIS if key == "Debris" else SITE_PROPS[key]
            a = actors.spawn_actor_from_object(unreal.load_asset(path), unreal.Vector(x * M, -y * M, 0), unreal.Rotator(roll=0, pitch=0, yaw=float(hv % 360)))
            a.set_folder_path("Construction/Props")      # uniform scale 1.0: human-scale props are never stretched
            props_n += 1
    counts.update({"buildings": len(spec["buildings"]), "fence_panels": fence_n, "fence_panel_length_m": round(fence_len, 2), "props": props_n})
    cx, cy = (win[0] + win[2]) / 2, (win[1] + win[3]) / 2
    ps = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(cx * M, -cy * M, 200.0))
    ps.set_actor_label("OWS_PlayerStart")
    level_sub.save_current_level()
    REPORT["maps"]["construction"] = {"path": CON_MAP, **counts}
    log("construction map %s %s" % (CON_MAP, counts))


def main():
    t0 = time.time()
    ensure_materials()
    MI["Ground"] = unreal.load_asset("/Game/Tricity_UT/Environment/Materials/MI_Env_Soil")
    assets = {}
    cache = os.path.join(P3A, "ue_assets.json")
    if os.path.exists(cache):
        assets = json.load(open(cache))
    if "pilot" in STEPS:
        assets["pilot"] = build_building_assets(J("pilot_prepared.json"), PILOTDIR, arch_kit.Building, "OWS")
        log("pilot meshes %d (%.0f s)" % (len(assets["pilot"]), time.time() - t0))
    if "construction" in STEPS or "conmap" in STEPS:
        build_brick_and_sand_kit()
    if "construction" in STEPS:
        assets["construction"] = build_building_assets(J("construction_prepared.json"), CONDIR, arch_kit.Construction, "OWSC")
        log("construction meshes %d (%.0f s)" % (len(assets["construction"]), time.time() - t0))
    if "context" in STEPS:
        assets["context"] = build_context()
        log("context cells %d (%.0f s)" % (len(assets["context"]), time.time() - t0))
    if "ground" in STEPS:
        assets["ground"] = build_ground()
    json.dump(assets, open(cache, "w"), indent=1)
    if "maps" in STEPS:
        build_pilot_map(assets)
    if "lodlab" in STEPS:
        build_lod_lab(assets)
    if "maps" in STEPS or "conmap" in STEPS:
        build_construction_map(assets)
    REPORT["assets"] = {k: len(v) if isinstance(v, dict) else v for k, v in assets.items()}
    REPORT["seconds"] = round(time.time() - t0, 1)


if os.environ.get("OWS_LIB") == "1":      # imported as a library by ows_batch_ue.py: do not run main / quit
    pass
else:
  try:
    main()
    REPORT["status"] = "ok"
  except Exception:
      import traceback
      REPORT["status"] = "FAILED"
      REPORT["traceback"] = traceback.format_exc()
      unreal.log_error("[OWS3A] FAILED\n" + REPORT["traceback"])
  json.dump(REPORT, open(os.path.join(P3A, "ue_build_report.json"), "w"), indent=1)
  if os.environ.get("OWS_NO_QUIT") != "1":
      unreal.SystemLibrary.quit_editor()
