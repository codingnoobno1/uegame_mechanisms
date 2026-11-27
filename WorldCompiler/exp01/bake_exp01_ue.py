"""EXP-01 Stage A/B generation by baking the validated Unreal buildings (run with -ExecCmds="py <this>" so shaders can finish).
Loads LV_EXP01_SectorStreaming_Src (v2), waits, then:
  1. orthographic BASE-COLOUR captures of each market row (show-only: the row's building + sign actors -> no trees/lamps/cars baked in)
     and of one sample house per residential archetype -> static textures in /Game/Tricity_UT/Chandigarh/Sectors/EXP01_TribuneMarket/Baked
  2. Stage B mid proxies per row: recessed ground-floor card + upper card, verandah soffit, columns, per-bay rooflines, stair cores
     Stage B houses: per-house box + baked archetype elevation card + roof parapet (same footprint/height/colour as the near house)
  3. Stage A far shells: per-bay boxes with the same baked row image; houses: coloured boxes
  4. registers the stage actors on the site's ATricitySectorAnchor (MidActors / FarActors) and saves the map.
Footprints, heights, rooflines and colours come from the same layout/build report, so all three stages share identity.
"""
import json
import math
import os
import sys
import time
from collections import defaultdict
from pathlib import Path

import unreal

WC = Path(r"D:\uegame\amityhorror\WorldCompiler")
for p in (WC / "exp01", WC / "pg_factory"):
    if str(p) not in sys.path:
        sys.path.insert(0, str(p))
import exp01_modules_v2 as M2  # noqa: E402

L = json.loads((WC / "WorldData/EXP01/exp01_layout_v2.json").read_text(encoding="utf-8"))
REP = json.loads((WC / "exp01/EXP01_V2_BUILD_REPORT.json").read_text(encoding="utf-8"))
MAP = "/Game/Tricity_UT/GameplayLabs/EXP01/LV_EXP01_SectorStreaming_Src"
BAKED = "/Game/Tricity_UT/Chandigarh/Sectors/EXP01_TribuneMarket/Baked"
MATDIR = "/Game/Tricity_UT/Shared/SectorKit/Materials"
WAIT = float(os.environ.get("EXP01_BAKE_WAIT", "150"))
OUTREP = WC / "exp01/EXP01_BAKE_REPORT.json"
M = 100.0
G_H, U_H, VER, DEPTH = M2.G_H, M2.U_H, M2.VER, M2.DEPTH
eal = unreal.EditorAssetLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
GS_E, GS_M, GS_NEW = unreal.GeometryScript_MeshEdits, unreal.GeometryScript_Materials, unreal.GeometryScript_NewAssetUtils
LOG = []


def log(m):
    LOG.append(m); unreal.log("[EXP01Bake] " + m)


def actor(label):
    for a in eas.get_all_level_actors():
        if a.get_actor_label() == label:
            return a
    return None


def offset(yaw, lx, ly):
    t = math.radians(yaw)
    return lx * math.cos(t) - ly * math.sin(t), lx * math.sin(t) + ly * math.cos(t)


def ensure_baked_master():
    path = MATDIR + "/M_SK_Baked"
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    m = at.create_asset("M_SK_Baked", MATDIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_instanced_static_meshes", True)
    t = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -700, 0)
    t.set_editor_property("parameter_name", "BaseColor")
    t.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
    tint = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -700, -250)
    tint.set_editor_property("parameter_name", "Tint"); tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -400, -100)
    mel.connect_material_expressions(t, "RGB", mul, "A"); mel.connect_material_expressions(tint, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    r = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, 200)
    r.set_editor_property("parameter_name", "Roughness"); r.set_editor_property("default_value", 0.85)
    mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m); eal.save_loaded_asset(m)
    return m


def baked_mi(name, tex, tint=None):
    path = "%s/%s" % (BAKED, name)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = at.create_asset(name, BAKED, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", ensure_baked_master())
    mel.set_material_instance_texture_parameter_value(mi, "BaseColor", tex)
    if tint:
        mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
    eal.save_loaded_asset(mi)
    return mi


def capture(world, name, cam_loc, cam_yaw, ortho_w_m, rt_w, rt_h, show_only):
    rt = unreal.RenderingLibrary.create_render_target2d(world, rt_w, rt_h, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, cam_loc, unreal.Rotator(0.0, 0.0, cam_yaw))
    c = cap.capture_component2d
    c.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
    c.set_editor_property("ortho_width", ortho_w_m * M)
    c.set_editor_property("texture_target", rt)
    c.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_BASE_COLOR)
    c.set_editor_property("capture_every_frame", False)
    c.set_editor_property("primitive_render_mode", unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST)
    for a in show_only:
        c.show_only_actor_components(a, True)
    c.capture_scene(); c.capture_scene()
    path = "%s/T_Bake_%s" % (BAKED, name)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    tex = unreal.RenderingLibrary.render_target_create_static_texture2d_editor_only(rt, path, unreal.TextureCompressionSettings.TC_DEFAULT,
                                                                                   unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    try:
        unreal.RenderingLibrary.export_render_target(world, rt, os.path.join(unreal.Paths.project_saved_dir(), "TricityCaptures", "EXP01", "bakes"), name + ".png")
    except Exception:
        pass
    eas.destroy_actor(cap)
    if tex is None:
        raise RuntimeError("bake texture failed " + name)
    tex.set_editor_property("srgb", False)          # SCS_BASE_COLOR into an RGBA8 target is linear
    eal.save_loaded_asset(tex)
    return tex


def make_mesh(geo, path, mats_for):
    from pg_geom import Geo  # noqa
    names = geo.materials()
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    dm = unreal.DynamicMesh()
    for i, mname in enumerate(names):
        Vv, N, UV, T = geo.buffers(mname)
        buf = unreal.GeometryScriptSimpleMeshBuffers()
        buf.vertices = [unreal.Vector(v[0], v[1], v[2]) for v in Vv]
        buf.normals = [unreal.Vector(n[0], n[1], n[2]) for n in N]
        buf.uv0 = [unreal.Vector2D(u[0], u[1]) for u in UV]
        buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in T]
        tmp = unreal.DynamicMesh(); GS_E.append_buffers_to_mesh(tmp, buf); GS_M.enable_material_i_ds(tmp)
        if i:
            GS_M.remap_material_i_ds(tmp, 0, i)
        GS_E.append_mesh(dm, tmp, unreal.Transform())
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", False); opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False); opts.set_editor_property("enable_collision", False)
    res = GS_NEW.create_new_static_mesh_asset_from_mesh(dm, path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    sm.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=mats_for(n), material_slot_name=n) for n in names])
    eal.save_loaded_asset(sm)
    return sm


def place(sm, loc, yaw, label, folder):
    a = eas.spawn_actor_from_object(sm, loc, unreal.Rotator(0.0, 0.0, yaw))
    a.set_actor_label(label); a.set_folder_path(folder)
    a.set_editor_property("is_spatially_loaded", False)
    smc = a.static_mesh_component
    smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return a


def rows_of(bays):
    g = defaultdict(list)
    for b in bays:
        g[(b["variant"], b.get("s_front"), b.get("site", 1), b["u"] < 0)].append(b)
    return [sorted(v, key=lambda b: b["u"]) for v in g.values()]


def bake_rows(world, site, bays, show_only, concrete, wall):
    mids, fars = [], []
    for ri, row in enumerate(rows_of(bays)):
        yaw = row[0]["yaw_unreal_deg"]
        ax = (math.cos(math.radians(yaw)), math.sin(math.radians(yaw)))          # Unreal XY of the bay local +X
        pts = [(b["front_enu"][0] * M, -b["front_enu"][1] * M) for b in row]
        cx = sum(p[0] for p in pts) / len(pts); cy = sum(p[1] for p in pts) / len(pts)
        xs = [((p[0] - cx) * ax[0] + (p[1] - cy) * ax[1]) / M for p in pts]     # bay centres along the row (m)
        z0 = sum(b["z"] for b in row) / len(row)
        W = (max(xs) - min(xs)) + 6.0
        Wc = W + 1.0; Hc = Wc * 512.0 / 4096.0
        ztop = z0 + Hc - 0.8
        fx, fy = offset(yaw, 0.0, -40.0)
        name = "%s_row%d" % (site, ri)
        tex = capture(world, name, unreal.Vector(cx + fx * M, cy + fy * M, (ztop - Hc / 2) * M), yaw + 90.0, Wc, 4096, 512, show_only)
        mi = baked_mi("MI_Bake_" + name, tex)
        U = lambda x: 0.5 - x / Wc                                                 # image u along the row (camera right = -local X)
        Vz = lambda z: (ztop - (z0 + z)) / Hc
        mid = M2.KGeo(); far = M2.KGeo()
        x0, x1 = -W / 2, W / 2
        mid.card("Baked", x0, x1, 0.0, G_H - 0.25, VER + 0.28, U(x0), U(x1), Vz(G_H - 0.25), Vz(0.0))
        mid.box("Frame", x0, 0.0, G_H - 0.25, x1, VER, G_H)
        for k in range(len(row) + 1):
            xx = x0 + k * 6.0
            mid.box("Frame", xx - 0.22, 0.0, 0.0, xx + 0.22, 0.45, G_H - 0.25)
        for b, xc in zip(row, xs):
            top = G_H + (b["floors"] - 1) * U_H
            bx0, bx1 = xc - 3.0, xc + 3.0
            mid.card("Baked", bx0, bx1, G_H, top + 1.1, 0.16, U(bx0), U(bx1), Vz(top + 1.1), Vz(G_H))
            mid.box("Wall", bx0, VER + 0.3, 0.0, bx1, DEPTH, G_H, skip=("s0",))
            mid.box("Wall", bx0, 0.2, G_H, bx1, DEPTH, top, skip=("s0",))
            mid.box("Roof", bx0, 0.2, top, bx1, DEPTH, top + 0.2)
            mid.box("Wall", bx0, DEPTH - 0.22, top + 0.2, bx1, DEPTH, top + 1.1)
            if b.get("stair"):
                mid.box("Wall", xc - 1.5, 8.0, top + 0.2, xc + 1.5, 13.0, top + 3.0)
            far.card("Baked", bx0, bx1, 0.0, top + 1.1, 0.16, U(bx0), U(bx1), Vz(top + 1.1), Vz(0.0))
            far.box("Wall", bx0, 0.2, 0.0, bx1, DEPTH, top + 1.1, skip=("s0",))
        mats = {"Baked": mi, "Frame": concrete, "Wall": wall, "Roof": concrete}
        loc = unreal.Vector(cx, cy, z0 * M)
        smm = make_mesh(mid, "%s/SM_Mid_%s" % (BAKED, name), lambda s, m=mats: m[s])
        smf = make_mesh(far, "%s/SM_Far_%s" % (BAKED, name), lambda s, m=mats: m[s])
        mids.append(place(smm, loc, yaw, "EXP01_Mid_" + name, "EXP01/Persistent/StageB"))
        fars.append(place(smf, loc, yaw, "EXP01_Far_" + name, "EXP01/Persistent/StageA"))
        log("row %s: %d bays, %.0f m, bake %s" % (name, len(row), W, tex.get_name()))
    return mids, fars


def bake_houses(world, show_only, roof, walls):
    meta = REP.get("houses_meta") or []
    if not meta:
        return [], []
    by_arch = {}
    for h in meta:
        cur = by_arch.get(h["arch"])
        if cur is None or (h["wall_idx"] == 0 and cur["wall_idx"] != 0):
            by_arch[h["arch"]] = h
    arch_mi = {}
    Wc, Hc = 11.6, 23.2
    for arch, h in by_arch.items():
        e, n = h["front_enu"]; yaw = h["yaw"]
        fx, fy = offset(yaw, 0.0, h["setback"] - 12.0)
        loc = unreal.Vector(e * M + fx * M, -n * M + fy * M, (h["z"] + Hc / 2 - 0.8) * M)
        tex = capture(world, "house_" + arch, loc, yaw + 90.0, Wc, 1024, 2048, show_only)
        arch_mi[arch] = (tex, h["z"] + Hc - 0.8)
    mid = M2.KGeo(); far = M2.KGeo()
    O = REP["houses_meta"][0]["front_enu"]
    ox, oy = O[0] * M, -O[1] * M; oz = REP["houses_meta"][0]["z"]
    cards = {}
    for h in meta:
        e, n = h["front_enu"]; yaw = h["yaw"]; t = math.radians(yaw)
        def P(lx, ly, lz, e=e, n=n, t=t, h=h):
            ly += h["setback"]
            return ((e * M + (lx * math.cos(t) - ly * math.sin(t)) * M - ox) / M, (-n * M + (lx * math.sin(t) + ly * math.cos(t)) * M - oy) / M, h["z"] + lz - oz)
        H = h["height_m"]; wslot = "Wall_%d" % h["wall_idx"]; cslot = "Card_%s_%d" % (h["arch"], h["wall_idx"])
        cards[cslot] = (h["arch"], h["wall_idx"])
        tex, ztop = arch_mi[h["arch"]]
        for g, with_card in ((mid, True), (far, False)):
            b = [P(-5.5, 0.25, 0.0), P(5.5, 0.25, 0.0), P(5.5, 14.0, 0.0), P(-5.5, 14.0, 0.0),
                 P(-5.5, 0.25, H), P(5.5, 0.25, H), P(5.5, 14.0, H), P(-5.5, 14.0, H)]
            g.hexa(wslot, b, skip=("s0",) if with_card else ())
            g.hexa("Roof", [P(-5.5, 0.25, H - 1.1), P(5.5, 0.25, H - 1.1), P(5.5, 14.0, H - 1.1), P(-5.5, 14.0, H - 1.1),
                            P(-5.5, 0.25, H - 0.9), P(5.5, 0.25, H - 0.9), P(5.5, 14.0, H - 0.9), P(-5.5, 14.0, H - 0.9)])
            if with_card:
                a0, a1, a2, a3 = P(-5.5, 0.2, 0.0), P(5.5, 0.2, 0.0), P(5.5, 0.2, H), P(-5.5, 0.2, H)
                Vv, N, T = g._p(cslot); uv = g.explicit.setdefault(cslot, [])
                i0 = len(Vv)
                nrm = (math.sin(t), -math.cos(t), 0.0)   # local -Y in world
                Vv.extend((a0, a1, a2, a3)); N.extend((nrm,) * 4)
                u0, u1 = 0.5 + 5.5 / Wc, 0.5 - 5.5 / Wc
                vb, vt = (ztop - h["z"]) / Hc, (ztop - (h["z"] + H)) / Hc
                uv.extend(((u0, vb), (u1, vb), (u1, vt), (u0, vt)))
                T.append((i0, i0 + 2, i0 + 1)); T.append((i0, i0 + 3, i0 + 2))
    wall_mis = [unreal.load_asset(p.split(".")[0]) for p in REP["wall_variants"]]
    tints = [(1, 1, 1), (1.0, 0.86, 0.74), (0.86, 0.95, 0.82), (1.0, 0.95, 0.72), (0.88, 0.88, 0.9), (1, 1, 1)]
    card_mis = {}
    for cslot, (arch, wi) in cards.items():
        card_mis[cslot] = baked_mi("MI_Bake_house_%s_w%d" % (arch, wi), arch_mi[arch][0])
    def mats_for(s):
        if s.startswith("Wall_"):
            return wall_mis[int(s[5:])]
        if s.startswith("Card_"):
            return card_mis[s]
        return roof
    smm = make_mesh(mid, BAKED + "/SM_Mid_houses", mats_for)
    smf = make_mesh(far, BAKED + "/SM_Far_houses", mats_for)
    loc = unreal.Vector(ox, oy, oz * M)
    log("houses: %d archetype bakes, %d houses in stage A/B meshes" % (len(arch_mi), len(meta)))
    return [place(smm, loc, 0.0, "EXP01_Mid_houses", "EXP01/Persistent/StageB")], [place(smf, loc, 0.0, "EXP01_Far_houses", "EXP01/Persistent/StageA")]


def run():
    t0 = time.time()
    world = ues.get_editor_world()
    if not eal.does_directory_exist(BAKED):
        eal.make_directory(BAKED)
    concrete = unreal.load_asset("/Game/Tricity_UT/Shared/SectorKit/Materials/Variants/MIV_Concrete_Frame")
    brick = unreal.load_asset("/Game/Tricity_UT/Shared/SectorKit/Materials/Variants/MIV_Brick_Market")
    roof = unreal.load_asset("/Game/Tricity_UT/Shared/SectorKit/Materials/Variants/MIV_Roof_Cement")
    res = {}
    for sid, bays, holders in (("EXP01_TribuneMarket", L["bays"], ["EXP01_Market_Buildings", "EXP01_Market_Signs"]),
                               ("EXP01_Site2", L["site2"]["bays"], ["EXP01_Site2_Market_Buildings", "EXP01_Site2_Market_Signs"])):
        show = [a for a in (actor(h) for h in holders) if a]
        mids, fars = bake_rows(world, sid, bays, show, concrete, brick)
        if sid == "EXP01_TribuneMarket":
            hm, hf = bake_houses(world, [a for a in (actor("EXP01_Houses_v2"),) if a], roof, None)
            mids += hm; fars += hf
        an = actor("EXP01_Anchor_" + sid)
        an.set_editor_property("mid_actors", mids)
        an.set_editor_property("far_actors", fars)
        for a in fars:
            a.set_actor_hidden_in_game(True)          # the subsystem shows far shells beyond FarSwitchM; mid visible at start
        res[sid] = {"mid": [a.get_actor_label() for a in mids], "far": [a.get_actor_label() for a in fars]}
    les.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    OUTREP.write_text(json.dumps({"schema": "exp01-bake-v1", "stages": res, "log": LOG, "elapsed_s": round(time.time() - t0, 1)}, indent=1), encoding="utf-8")
    log("DONE bake in %.0fs" % (time.time() - t0))


state = {"t": 0.0, "done": False}
LES = les


def tick(dt):
    state["t"] += dt
    if state["done"] or state["t"] < WAIT:
        return
    if LES.is_in_play_in_editor():
        LES.editor_request_end_play(); state["t"] = WAIT - 5.0
        return
    if not state.get("prestreamed"):
        # force full-resolution textures on everything that will be baked (signs/cards were captured at low mips otherwise)
        n = 0
        for a in eas.get_all_level_actors():
            if a.get_actor_label().startswith(("EXP01_Market", "EXP01_Site2_Market", "EXP01_Houses")):
                for c in a.get_components_by_class(unreal.MeshComponent):
                    c.prestream_textures(60.0, False, 0); n += 1
        unreal.SystemLibrary.execute_console_command(ues.get_editor_world(), "r.Streaming.PoolSize 4000")
        log("prestreaming textures on %d components" % n)
        state["prestreamed"] = True
        state["t"] = WAIT - 25.0
        return
    state["done"] = True
    try:
        run()
    except Exception as exc:
        import traceback
        unreal.log_error("[EXP01Bake] FAILED: %s\n%s" % (exc, traceback.format_exc()))
    finally:
        unreal.unregister_slate_post_tick_callback(state["h"])
        unreal.SystemLibrary.quit_editor()


les.load_level(MAP)
state["h"] = unreal.register_slate_post_tick_callback(tick)
log("waiting %.0f s for shaders" % WAIT)
