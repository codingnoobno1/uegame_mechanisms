"""EXP-01 shared asset importer (UE 5.3 editor Python). Run after exp01_validate_exchange.py.
Reads WorldCompiler/exp01/EXP01_IMPORT_PLAN.json and:
  1. imports every validated texture to /Game/Tricity_UT/Shared/Exchange/<category>/<asset_id>/T_<asset_id>_<ch>
     with contract settings (sRGB, compression, LOD group, mips, DirectX normals)
  2. builds 5 shared master materials in /Game/Tricity_UT/Shared/SectorKit/Materials (tiled surface, facade card,
     signboard atlas with per-instance index, masked cut-out, deferred decal)
  3. creates one material instance per asset (MI_<asset_id>) next to its textures
  4. writes D:/uegame/TricityAssetExchange/imported_log/<batch>.json (asset_id -> Unreal paths) and an import report
Textures are referenced, never duplicated per building: every building uses these MIs (or child MIs that only change params).
"""
import json
import os
import time
from pathlib import Path

import unreal

PLAN = json.loads((Path(__file__).resolve().parent / "EXP01_IMPORT_PLAN.json").read_text(encoding="utf-8")) if "__file__" in globals() else None
if PLAN is None:
    PLAN = json.loads(Path(r"D:\uegame\amityhorror\WorldCompiler\exp01\EXP01_IMPORT_PLAN.json").read_text(encoding="utf-8"))
EXDIR = "/Game/Tricity_UT/Shared/Exchange"
MATDIR = "/Game/Tricity_UT/Shared/SectorKit/Materials"
LOGDIR = Path(r"D:\uegame\TricityAssetExchange\imported_log")
REPORT = Path(r"D:\uegame\amityhorror\WorldCompiler\exp01\EXP01_IMPORT_REPORT.json")
eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
LOG, WARN = [], []


def log(m):
    LOG.append(m); unreal.log("[EXP01Import] " + m)


def warn(m):
    WARN.append(m); unreal.log_warning("[EXP01Import] WARN " + m)


def ensure_dir(d):
    if not eal.does_directory_exist(d):
        eal.make_directory(d)


# ------------------------------------------------------------------ textures
def import_texture(src, dest_dir, name, st):
    path = "%s/%s" % (dest_dir, name)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", dest_dir)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    at.import_asset_tasks([task])
    # UE 5.3 Interchange ignores destination_name: the asset is named after the file -> rename to T_<asset>_<ch>
    got = list(task.get_editor_property("imported_object_paths") or [])
    stem_path = "%s/%s" % (dest_dir, Path(src).stem)
    src_path = got[0].split(".")[0] if got else stem_path
    if src_path != path and eal.does_asset_exist(src_path):
        if not eal.rename_asset(src_path, path):
            raise RuntimeError("rename failed %s -> %s" % (src_path, path))
    t = unreal.load_asset(path)
    if t is None:
        raise RuntimeError("texture import failed: %s (imported %s)" % (src, got))
    t.set_editor_property("srgb", st["srgb"])
    t.set_editor_property("compression_settings", getattr(unreal.TextureCompressionSettings, st["compression"]))
    t.set_editor_property("lod_group", getattr(unreal.TextureGroup, st["lod_group"]))
    t.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    if "flip_green" in st:
        t.set_editor_property("flip_green_channel", st["flip_green"])
    eal.save_loaded_asset(t)
    return t


# ------------------------------------------------------------------ master materials
def new_material(name):
    path = "%s/%s" % (MATDIR, name)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    m = at.create_asset(name, MATDIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_instanced_static_meshes", True)
    return m


def tparam(m, name, tex, stype, x, y, uv=None):
    e = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("texture", tex)
    e.set_editor_property("sampler_type", stype)
    if uv is not None:
        mel.connect_material_expressions(uv, "", e, "UVs")
    return e


def sparam(m, name, val, x, y):
    e = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property("parameter_name", name); e.set_editor_property("default_value", val)
    return e


def vparam(m, name, rgb, x, y):
    e = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property("parameter_name", name); e.set_editor_property("default_value", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    return e


def op(m, cls, a, b, x, y, ain="A", bin_="B", aout="", bout=""):
    e = mel.create_material_expression(m, cls, x, y)
    mel.connect_material_expressions(a, aout, e, ain)
    if b is not None:
        mel.connect_material_expressions(b, bout, e, bin_)
    return e


ST = unreal.MaterialSamplerType
MP = unreal.MaterialProperty


def build_surface(defaults):
    """tiled PBR surface: UV0 (1 UV / metre on SectorKit meshes) * UVScale; Tint; RoughnessScale; dust weathering overlay."""
    m = new_material("M_SK_Surface")
    tc = mel.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -1400, 0)
    uvs = sparam(m, "UVScale", 0.5, -1400, 120)
    uv = op(m, unreal.MaterialExpressionMultiply, tc, uvs, -1200, 40)
    bc = tparam(m, "BaseColor", defaults["basecolor"], ST.SAMPLERTYPE_COLOR, -900, -200, uv)
    nm = tparam(m, "Normal", defaults["normal"], ST.SAMPLERTYPE_NORMAL, -900, 100, uv)
    orm = tparam(m, "ORM", defaults["orm"], ST.SAMPLERTYPE_MASKS, -900, 400, uv)
    tint = vparam(m, "Tint", (1, 1, 1), -900, -420)
    bct = op(m, unreal.MaterialExpressionMultiply, bc, tint, -600, -260, aout="RGB")
    wuvs = sparam(m, "WeatherUVScale", 0.35, -1400, 700)
    wuv = op(m, unreal.MaterialExpressionMultiply, tc, wuvs, -1200, 700)
    wtex = tparam(m, "WeatherColor", defaults["weather_bc"], ST.SAMPLERTYPE_COLOR, -900, 700, wuv)
    wmask = tparam(m, "WeatherMask", defaults["weather_op"], ST.SAMPLERTYPE_LINEAR_GRAYSCALE, -900, 950, wuv)
    wamt = sparam(m, "WeatherAmount", 0.0, -900, 1180)
    wa = op(m, unreal.MaterialExpressionMultiply, wmask, wamt, -600, 1000, aout="R")
    lerp = mel.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -350, -200)
    mel.connect_material_expressions(bct, "", lerp, "A"); mel.connect_material_expressions(wtex, "RGB", lerp, "B"); mel.connect_material_expressions(wa, "", lerp, "Alpha")
    mel.connect_material_property(lerp, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(nm, "RGB", MP.MP_NORMAL)
    rs = sparam(m, "RoughnessScale", 1.0, -600, 560)
    rough = op(m, unreal.MaterialExpressionMultiply, orm, rs, -400, 480, aout="G")
    mel.connect_material_property(rough, "", MP.MP_ROUGHNESS)
    mel.connect_material_property(orm, "B", MP.MP_METALLIC)
    mel.connect_material_property(orm, "R", MP.MP_AMBIENT_OCCLUSION)
    mel.recompile_material(m); eal.save_loaded_asset(m)
    return m


def build_card(defaults):
    """facade card / prop panel: UV0 0..1 over the whole card; Tint; emissive (night) strength."""
    m = new_material("M_SK_FacadeCard")
    bc = tparam(m, "BaseColor", defaults["basecolor"], ST.SAMPLERTYPE_COLOR, -900, -200)
    nm = tparam(m, "Normal", defaults["normal"], ST.SAMPLERTYPE_NORMAL, -900, 100)
    orm = tparam(m, "ORM", defaults["orm"], ST.SAMPLERTYPE_MASKS, -900, 400)
    em = tparam(m, "Emissive", defaults["emissive"], ST.SAMPLERTYPE_COLOR, -900, 700)
    tint = vparam(m, "Tint", (1, 1, 1), -900, -420)
    mel.connect_material_property(op(m, unreal.MaterialExpressionMultiply, bc, tint, -500, -260, aout="RGB"), "", MP.MP_BASE_COLOR)
    mel.connect_material_property(nm, "RGB", MP.MP_NORMAL)
    rs = sparam(m, "RoughnessScale", 1.0, -600, 560)
    mel.connect_material_property(op(m, unreal.MaterialExpressionMultiply, orm, rs, -400, 480, aout="G"), "", MP.MP_ROUGHNESS)
    mel.connect_material_property(orm, "B", MP.MP_METALLIC)
    mel.connect_material_property(orm, "R", MP.MP_AMBIENT_OCCLUSION)
    es = sparam(m, "EmissiveStrength", 0.0, -600, 820)
    mel.connect_material_property(op(m, unreal.MaterialExpressionMultiply, em, es, -400, 760, aout="RGB"), "", MP.MP_EMISSIVE_COLOR)
    mel.recompile_material(m); eal.save_loaded_asset(m)
    return m


def build_sign_atlas(defaults, atlas):
    """one material for all 26 atlas boards; HISM PerInstanceCustomData[0] = slot index (0..25)."""
    m = new_material("M_SK_SignAtlas")
    cols, rows = atlas["cols"], atlas["rows"]; W, H = atlas["resolution_px"]; cw, ch = atlas["cell_px"]; px, py = atlas["padding_px"]
    tc = mel.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -1500, 0)
    idx = mel.create_material_expression(m, unreal.MaterialExpressionPerInstanceCustomData, -1500, 200)
    idx.set_editor_property("data_index", 0)
    cu = mel.create_material_expression(m, unreal.MaterialExpressionCustom, -1200, 100)
    cu.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    cu.set_editor_property("code", (
        "float i = floor(Idx + 0.5); float c = fmod(i, %d.0); float r = floor(i / %d.0);"
        "float2 o = float2((c * %d.0 + %d.0) / %d.0, (r * %d.0 + %d.0) / %d.0);"
        "float2 s = float2(%d.0 / %d.0, %d.0 / %d.0);"
        "return o + saturate(UV) * s;") % (cols, cols, cw, px, W, ch, py, H, cw - 2 * px, W, ch - 2 * py, H))
    ci = []
    for n in ("UV", "Idx"):
        x = unreal.CustomInput(); x.set_editor_property("input_name", n); ci.append(x)
    cu.set_editor_property("inputs", ci)
    mel.connect_material_expressions(tc, "", cu, "UV"); mel.connect_material_expressions(idx, "", cu, "Idx")
    bc = tparam(m, "BaseColor", defaults["basecolor"], ST.SAMPLERTYPE_COLOR, -900, -200, cu)
    nm = tparam(m, "Normal", defaults["normal"], ST.SAMPLERTYPE_NORMAL, -900, 100, cu)
    orm = tparam(m, "ORM", defaults["orm"], ST.SAMPLERTYPE_MASKS, -900, 400, cu)
    em = tparam(m, "Emissive", defaults["emissive"], ST.SAMPLERTYPE_COLOR, -900, 700, cu)
    mel.connect_material_property(bc, "RGB", MP.MP_BASE_COLOR)
    mel.connect_material_property(nm, "RGB", MP.MP_NORMAL)
    mel.connect_material_property(orm, "G", MP.MP_ROUGHNESS)
    mel.connect_material_property(orm, "B", MP.MP_METALLIC)
    es = sparam(m, "EmissiveStrength", 0.0, -600, 820)
    mel.connect_material_property(op(m, unreal.MaterialExpressionMultiply, em, es, -400, 760, aout="RGB"), "", MP.MP_EMISSIVE_COLOR)
    mel.recompile_material(m); eal.save_loaded_asset(m)
    return m


def build_masked(defaults):
    """alpha cut-out panels (security grill, AC unit): masked, two-sided."""
    m = new_material("M_SK_Masked")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("two_sided", True)
    bc = tparam(m, "BaseColor", defaults["basecolor"], ST.SAMPLERTYPE_COLOR, -900, -200)
    nm = tparam(m, "Normal", defaults["normal"], ST.SAMPLERTYPE_NORMAL, -900, 100)
    orm = tparam(m, "ORM", defaults["orm"], ST.SAMPLERTYPE_MASKS, -900, 400)
    opm = tparam(m, "Opacity", defaults["opacity"], ST.SAMPLERTYPE_LINEAR_GRAYSCALE, -900, 700)
    mel.connect_material_property(bc, "RGB", MP.MP_BASE_COLOR)
    mel.connect_material_property(nm, "RGB", MP.MP_NORMAL)
    mel.connect_material_property(orm, "G", MP.MP_ROUGHNESS)
    mel.connect_material_property(orm, "B", MP.MP_METALLIC)
    mel.connect_material_property(opm, "R", MP.MP_OPACITY_MASK)
    mel.recompile_material(m); eal.save_loaded_asset(m)
    return m


def build_masked_simple(defaults):
    """cut-out cards with only basecolor + opacity (+ optional emissive): tree silhouettes, skyline cards."""
    m = new_material("M_SK_MaskedSimple")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("two_sided", True)
    bc = tparam(m, "BaseColor", defaults["basecolor"], ST.SAMPLERTYPE_COLOR, -900, -200)
    opm = tparam(m, "Opacity", defaults["opacity"], ST.SAMPLERTYPE_LINEAR_GRAYSCALE, -900, 100)
    em = tparam(m, "Emissive", defaults["basecolor"], ST.SAMPLERTYPE_COLOR, -900, 400)
    tint = vparam(m, "Tint", (1, 1, 1), -900, -420)
    mel.connect_material_property(op(m, unreal.MaterialExpressionMultiply, bc, tint, -500, -260, aout="RGB"), "", MP.MP_BASE_COLOR)
    mel.connect_material_property(opm, "R", MP.MP_OPACITY_MASK)
    mel.connect_material_property(sparam(m, "Roughness", 0.85, -500, 200), "", MP.MP_ROUGHNESS)
    es = sparam(m, "EmissiveStrength", 0.0, -600, 600)
    mel.connect_material_property(op(m, unreal.MaterialExpressionMultiply, em, es, -400, 500, aout="RGB"), "", MP.MP_EMISSIVE_COLOR)
    mel.recompile_material(m); eal.save_loaded_asset(m)
    return m


def build_decal(defaults):
    m = new_material("M_SK_Decal")
    m.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    bc = tparam(m, "BaseColor", defaults["basecolor"], ST.SAMPLERTYPE_COLOR, -900, -200)
    nm = tparam(m, "Normal", defaults["normal"], ST.SAMPLERTYPE_NORMAL, -900, 100)
    orm = tparam(m, "ORM", defaults["orm"], ST.SAMPLERTYPE_MASKS, -900, 400)
    opm = tparam(m, "Opacity", defaults["opacity"], ST.SAMPLERTYPE_LINEAR_GRAYSCALE, -900, 700)
    stv = sparam(m, "Strength", 0.8, -900, 950)
    mel.connect_material_property(bc, "RGB", MP.MP_BASE_COLOR)
    mel.connect_material_property(nm, "RGB", MP.MP_NORMAL)
    mel.connect_material_property(orm, "G", MP.MP_ROUGHNESS)
    mel.connect_material_property(op(m, unreal.MaterialExpressionMultiply, opm, stv, -500, 760, aout="R"), "", MP.MP_OPACITY)
    mel.recompile_material(m); eal.save_loaded_asset(m)
    return m


def make_mi(parent, dest_dir, name, textures, scalars):
    path = "%s/%s" % (dest_dir, name)
    if eal.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = at.create_asset(name, dest_dir, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    for k, t in textures.items():
        mel.set_material_instance_texture_parameter_value(mi, k, t)
    for k, v in scalars.items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    eal.save_loaded_asset(mi)
    return mi


def main():
    t0 = time.time()
    ensure_dir(EXDIR); ensure_dir(MATDIR)
    TEX = {}            # asset_id -> {ch: texture}
    paths = {}
    n = 0
    for bid, assets in PLAN["batches"].items():
        for a in assets:
            d = "%s/%s/%s" % (EXDIR, a["category"], a["asset_id"]); ensure_dir(d)
            TEX[a["asset_id"]] = {}
            for ch, t in a["textures"].items():
                tp = "%s/T_%s_%s" % (d, a["asset_id"], ch)
                if os.environ.get("EXP01_IMPORT_TEXTURES", "1") == "0" and eal.does_asset_exist(tp):
                    TEX[a["asset_id"]][ch] = unreal.load_asset(tp)            # masters/MIs-only rebuild: reuse imported textures
                else:
                    TEX[a["asset_id"]][ch] = import_texture(t["file"], d, "T_%s_%s" % (a["asset_id"], ch), t["settings"])
                n += 1
    log("textures imported: %d" % n)
    A = {a["asset_id"]: (bid, a) for bid, assets in PLAN["batches"].items() for a in assets}
    dflt = lambda aid: TEX[aid]
    surf = build_surface({"basecolor": dflt("mat_brick_aged_v01")["basecolor"], "normal": dflt("mat_brick_aged_v01")["normal"],
                          "orm": dflt("mat_brick_aged_v01")["orm"], "weather_bc": dflt("mat_decal_dust_v01")["basecolor"],
                          "weather_op": dflt("mat_decal_dust_v01")["opacity"]})
    card = build_card({k: dflt("fac_shop_glass_electronics_v01")[k] for k in ("basecolor", "normal", "orm", "emissive")})
    atlas = build_sign_atlas({k: dflt("sgn_tricity_market_atlas_v01")[k] for k in ("basecolor", "normal", "orm", "emissive")}, PLAN["sign_atlas"])
    masked = build_masked({k: dflt("prop_security_grill_v01")[k] for k in ("basecolor", "normal", "orm", "opacity")})
    decal = build_decal({k: dflt("mat_decal_dust_v01")[k] for k in ("basecolor", "normal", "orm", "opacity")})
    simple_src = next((aid for aid in TEX if "opacity" in TEX[aid] and "normal" not in TEX[aid]), "prop_security_grill_v01")
    msimple = build_masked_simple({"basecolor": TEX[simple_src]["basecolor"], "opacity": TEX[simple_src]["opacity"]})
    log("masters: M_SK_Surface, M_SK_FacadeCard, M_SK_SignAtlas, M_SK_Masked, M_SK_Decal")
    per_batch = {}
    for aid, (bid, a) in A.items():
        tx = TEX[aid]; d = "%s/%s/%s" % (EXDIR, a["category"], aid)
        dims = a["dimensions_m"]
        if "normal" not in tx or "orm" not in tx:
            parent = msimple
            texs = {"BaseColor": tx["basecolor"]}
            if "opacity" in tx:
                texs["Opacity"] = tx["opacity"]
            if "emissive" in tx:
                texs["Emissive"] = tx["emissive"]
            sc = {}
        elif a["category"] == "material_set" and "opacity" in tx:
            parent, texs, sc = decal, {"BaseColor": tx["basecolor"], "Normal": tx["normal"], "ORM": tx["orm"], "Opacity": tx["opacity"]}, {}
        elif a["category"] == "material_set":
            parent = surf
            texs = {"BaseColor": tx["basecolor"], "Normal": tx["normal"], "ORM": tx["orm"]}
            sc = {"UVScale": 1.0 / float(dims.get("tile_repeat_m") or dims.get("width") or 2.0)}
        elif aid == "sgn_tricity_market_atlas_v01":
            parent, texs, sc = atlas, {"BaseColor": tx["basecolor"], "Normal": tx["normal"], "ORM": tx["orm"], "Emissive": tx["emissive"]}, {}
        elif "opacity" in tx:
            parent, texs, sc = masked, {"BaseColor": tx["basecolor"], "Normal": tx["normal"], "ORM": tx["orm"], "Opacity": tx["opacity"]}, {}
        else:
            parent = card
            texs = {"BaseColor": tx["basecolor"], "Normal": tx["normal"], "ORM": tx["orm"]}
            if "emissive" in tx:
                texs["Emissive"] = tx["emissive"]
            sc = {}
        mi = make_mi(parent, d, "MI_" + aid, texs, sc)
        per_batch.setdefault(bid, {})[aid] = {"material_instance": mi.get_path_name().split(".")[0], "parent": parent.get_name(),
                                              "textures": {ch: t.get_path_name().split(".")[0] for ch, t in tx.items()}}
    LOGDIR.mkdir(parents=True, exist_ok=True)
    stamp = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    for bid, assets in per_batch.items():
        (LOGDIR / (bid + ".json")).write_text(json.dumps({"batch_id": bid, "imported_utc": stamp, "importer": "claude exp01_import_ue.py",
                                                          "contract": "1.0.0", "assets": assets}, indent=1), encoding="utf-8")
    REPORT.write_text(json.dumps({"schema": "exp01-import-report-v1", "textures": n, "material_instances": sum(len(v) for v in per_batch.values()),
                                  "masters": [m.get_path_name() for m in (surf, card, atlas, masked, decal, msimple)], "batches": per_batch,
                                  "skipped_channels": PLAN["skipped_channels"], "warnings": WARN, "elapsed_s": round(time.time() - t0, 1)}, indent=1), encoding="utf-8")
    log("DONE: %d textures, %d MIs in %.0fs" % (n, sum(len(v) for v in per_batch.values()), time.time() - t0))


main()
