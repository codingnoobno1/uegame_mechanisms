"""G1 (PG_Streaming_V4 — Hardened Runtime Validation):
One small exterior + one extremely large expanded interior (30,000 m2, 3 floors, 187.5x exterior) + live mapped window
(+ 3 benchmark-only mapped windows for 0/1/4-window scaling benchmarks) + real persistent Chaos vehicle traffic on the street,
all in one persistent UWorld.

Called from ows_batch_ue.run() for BATCH == "g1lab" (B = build_phase3a_ue, REP = batch report).
Isolated assets/maps: /Game/Tricity_UT/GameplayLabs/{G1,Materials,Maps}.
Nothing in production maps (Tricity_Master) or pilot/PG in-place interior systems is modified.
Registry written: design/EvolvableOpenWorld/registry/portals/EXP_PG_001.json.
"""
import json
import math
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "pg_factory"))
import arch_kit  # noqa: E402

ROOT = "/Game/Tricity_UT/GameplayLabs"
G1 = ROOT + "/G1"
MAP = ROOT + "/Maps/LV_ExpandedInterior_G1"
INT_LEVEL = G1 + "/L_INT_EXP_PG_001"
BID = "EXP_PG_001"
REG = os.path.join(os.path.dirname(HERE), "design", "EvolvableOpenWorld", "registry")
RESERVED_OFFSET_M = (2000.0, 0.0)       # interior instance 2 km east of exterior (2.6x beyond 768 m WP loading range)
EXT_W, EXT_D, EXT_FL, EXT_H = 8.0, 10.0, 2, 3.2   # exterior: 8 m wide front, 10 m deep, 2 storeys (160 m2)
WIN_W, WIN_H, WIN_SILL = 2.0, 1.5, 0.85            # mapped window aperture (2.0 x 1.5 m, matched inside & outside)
INT_SIZE, INT_FLOORS, INT_FTF = 100.0, 3, 4.0      # expanded interior 100 x 100 m x 3 floors (30,000 m2)
VEHICLE_BP = "/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn"
T = 0.2                                            # wall thickness


def ue(x, y, z):
    return unreal.Vector(x * 100.0, -y * 100.0, z * 100.0)


def yaw_ue(yaw_enu_deg):
    return -yaw_enu_deg


class Frame:
    """Building-local frame: origin (ox, oy) ENU, local +a = front outward normal yaw (ENU deg), local +b = left of it."""
    def __init__(self, ox, oy, yaw):
        self.ox, self.oy, self.yaw = ox, oy, yaw
        self.c, self.s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))

    def p(self, a, b):
        return (self.ox + a * self.c - b * self.s, self.oy + a * self.s + b * self.c)


def box(K, F, mat, a0, b0, a1, b1, z0, z1):
    """Axis-aligned box in frame F (a along front normal, b sideways), emitted with arch_kit.Kit.obox in ENU."""
    if a1 <= a0 or b1 <= b0 or z1 <= z0:
        return
    A = F.p(a0, b0)
    u = (-F.s, F.c)            # +b direction
    n = (F.c, F.s)             # +a direction
    K.obox(mat, A, u, n, 0.0, b1 - b0, 0.0, a1 - a0, z0, z1)


def wall_with_opening(K, F, mat, a0, a1, b0, b1, z0, z1, ob0, ob1, oz0, oz1):
    """Wall slab spanning b0..b1 (thickness a0..a1) with one rectangular opening ob0..ob1 x oz0..oz1."""
    box(K, F, mat, a0, b0, a1, ob0, z0, z1)
    box(K, F, mat, a0, ob1, a1, b1, z0, z1)
    box(K, F, mat, a0, ob0, a1, ob1, z0, oz0)
    box(K, F, mat, a0, ob0, a1, ob1, oz1, z1)


def wall_with_openings(K, F, mat, a0, a1, b0, b1, z0, z1, openings):
    """Wall slab spanning b0..b1 with multiple non-overlapping openings [(ob0, ob1, oz0, oz1), ...] sorted by ob0."""
    cur = b0
    for ob0, ob1, oz0, oz1 in sorted(openings, key=lambda r: r[0]):
        box(K, F, mat, a0, cur, a1, ob0, z0, z1)
        box(K, F, mat, a0, ob0, a1, ob1, z0, oz0)
        box(K, F, mat, a0, ob0, a1, ob1, oz1, z1)
        cur = ob1
    box(K, F, mat, a0, cur, a1, b1, z0, z1)


def add_window_frame(K, F, a0, a1, ob0, ob1, oz0, oz1, bar=0.06):
    """Crisp architectural dark frame + sill around a window aperture."""
    box(K, F, "Frame", a0 - 0.03, ob0 - bar, a1 + 0.03, ob1 + bar, oz0 - bar, oz0)
    box(K, F, "Frame", a0 - 0.03, ob0 - bar, a1 + 0.03, ob1 + bar, oz1, oz1 + bar)
    box(K, F, "Frame", a0 - 0.03, ob0 - bar, a1 + 0.03, ob0, oz0, oz1)
    box(K, F, "Frame", a0 - 0.03, ob1, a1 + 0.03, ob1 + bar, oz0, oz1)


def find_site(B, cx, cy):
    """Free 12 x 14 m spot within 30-140 m of (cx, cy) whose front faces a road within 6-25 m."""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    ot = [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2]

    def hits(x, y, hx, hy, z=3.0, hz=2.5):
        return unreal.SystemLibrary.box_overlap_actors(world, ue(x, y, z), unreal.Vector(hx * 100, hy * 100, hz * 100), ot, unreal.Actor, []) or []

    for r in (40, 60, 80, 100, 120, 140):
        for k in range(16):
            ang = k * 22.5
            x, y = cx + r * math.cos(math.radians(ang)), cy + r * math.sin(math.radians(ang))
            blocked = [h for h in hits(x, y, 7.0, 7.0) if not str(h.get_folder_path()).startswith(("Ground", "Roads"))]
            if blocked:
                continue
            for yaw in (0, 90, 180, 270):
                F = Frame(x, y, yaw)
                fx, fy = F.p(EXT_D / 2 + 10.0, 0.0)
                road = [h for h in hits(fx, fy, 4.0, 4.0, z=0.2, hz=0.6) if str(h.get_folder_path()).startswith("Roads")]
                if road:
                    return F
    raise RuntimeError("no free site with road frontage found")


def portal_material(B):
    """Screen-space HDR portal material: ScreenPosition(ViewportUV) -> PortalRT -> ExposureScale -> EyeAdaptationInverse -> Emissive.
    Eliminates double tonemapping (capture outputs SCS_FinalColorHDR linear HDR before tone curve; main view tonemaps ONCE)
    and cancels interior room auto-exposure so exterior daylight renders accurately from inside a darker room."""
    path = ROOT + "/Materials/M_TricityPortal"
    if B.eal.does_asset_exist(path):
        B.eal.delete_asset(path)
    m = B.asset_tools.create_asset("M_TricityPortal", ROOT + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    sp = B.mel.create_material_expression(m, unreal.MaterialExpressionScreenPosition, -900, 0)
    tx = B.mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -620, 0)
    tx.set_editor_property("parameter_name", "PortalRT")
    ok_uv = B.mel.connect_material_expressions(sp, "ViewportUV", tx, "UVs")
    if not ok_uv:
        B.mel.connect_material_expressions(sp, "", tx, "UVs")

    exp_scale = B.mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -620, 220)
    exp_scale.set_editor_property("parameter_name", "ExposureScale")
    exp_scale.set_editor_property("default_value", 1.0)

    mul = B.mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -380, 40)
    B.mel.connect_material_expressions(tx, "RGB", mul, "A")
    B.mel.connect_material_expressions(exp_scale, "", mul, "B")

    inv_alpha = B.mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -380, 220)
    inv_alpha.set_editor_property("parameter_name", "EyeAdaptationInverseAlpha")
    inv_alpha.set_editor_property("default_value", 1.0)

    eye_inv_cls = getattr(unreal, "MaterialExpressionEyeAdaptationInverse", None)
    if eye_inv_cls is not None:
        eai = B.mel.create_material_expression(m, eye_inv_cls, -140, 60)
        ok_lv = B.mel.connect_material_expressions(mul, "", eai, "LightValue")
        if not ok_lv:
            ok_lv = B.mel.connect_material_expressions(mul, "", eai, "LightValueInput")
        ok_al = B.mel.connect_material_expressions(inv_alpha, "", eai, "Alpha")
        if not ok_al:
            ok_al = B.mel.connect_material_expressions(inv_alpha, "", eai, "AlphaInput")
        unreal.log("[G1] M_TricityPortal EyeAdaptationInverse connected: lv=%s alpha=%s" % (ok_lv, ok_al))
        if ok_lv:
            B.mel.connect_material_property(eai, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        else:
            B.mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        unreal.log_warning("[G1] MaterialExpressionEyeAdaptationInverse unavailable; falling back to direct Emissive")
        B.mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    B.mel.recompile_material(m)
    B.eal.save_loaded_asset(m)
    return m


def build_exterior_mesh(B):
    """Small exterior (8 m wide x 10 m deep x 2 storeys = 160 m2). Front wall: wide door + mapped window + upper window."""
    K = arch_kit.Kit()
    L = Frame(0.0, 0.0, 0.0)
    H = EXT_FL * EXT_H
    hw, hd = EXT_W / 2.0, EXT_D / 2.0
    # Front wall (a = +hd): door at b in [-3.0, -1.6] (1.4 m wide x 2.4 m tall), mapped window at b in [0.25, 2.25] (2.0 x 1.5 m)
    wb0, wb1 = 0.25, 0.25 + WIN_W
    # Lower floor + upper floor front wall with clean openings
    box(K, L, "Plaster", hd - T, -hw, hd, -3.0, 0.0, H)
    box(K, L, "Plaster", hd - T, -1.6, hd, wb0, 0.0, H)
    box(K, L, "Plaster", hd - T, wb1, hd, hw, 0.0, H)
    box(K, L, "Plaster", hd - T, -3.0, hd, -1.6, 2.4, H)                             # above door
    box(K, L, "Plaster", hd - T, wb0, hd, wb1, 0.0, WIN_SILL)                        # below mapped window
    box(K, L, "Plaster", hd - T, wb0, hd, wb1, WIN_SILL + WIN_H, EXT_H + WIN_SILL)   # spandrel between ground & upper window
    box(K, L, "Plaster", hd - T, wb0, hd, wb1, EXT_H + WIN_SILL + WIN_H, H)          # above upper window
    # Architectural window frames & door trim + accent band
    add_window_frame(K, L, hd - T, hd, wb0, wb1, WIN_SILL, WIN_SILL + WIN_H)
    add_window_frame(K, L, hd - T, hd, wb0, wb1, EXT_H + WIN_SILL, EXT_H + WIN_SILL + WIN_H)
    add_window_frame(K, L, hd - T, hd, -3.0, -1.6, 0.0, 2.4)
    box(K, L, "Accent", hd - 0.02, -hw, hd + 0.04, hw, EXT_H - 0.12, EXT_H + 0.12)   # crisp horizontal trim band
    # Back and side walls
    wall_with_opening(K, L, "Plaster", -hd, -hd + T, -hw, hw, 0.0, H, -0.75, 0.75, EXT_H + 1.0, EXT_H + 2.2)
    for sgn in (-1, 1):
        b0 = -hw if sgn < 0 else hw - T
        K.obox("Plaster", L.p(-hd, b0), (L.c, L.s), (-L.s, L.c), 0.0, EXT_D, 0.0, T, 0.0, H)
    # Glass: mapped window (clear translucent, behind ExteriorAnchor) + upper/back opaque glass
    box(K, L, "GlassClear", hd - 0.11, wb0, hd - 0.10, wb1, WIN_SILL, WIN_SILL + WIN_H)
    box(K, L, "Glass", hd - 0.11, wb0, hd - 0.10, wb1, EXT_H + WIN_SILL, EXT_H + WIN_SILL + WIN_H)
    box(K, L, "Glass", -hd + 0.09, -0.75, -hd + 0.10, 0.75, EXT_H + 1.0, EXT_H + 2.2)
    # Floor slab, upper slab, roof + parapet
    box(K, L, "Floor", -hd, -hw, hd, hw, -0.05, 0.05)
    box(K, L, "Concrete", -hd, -hw, hd, hw, EXT_H - 0.15, EXT_H)
    box(K, L, "Terrace", -hd, -hw, hd, hw, H, H + 0.25)
    # Parapet rim around roof
    box(K, L, "Plaster", hd - 0.2, -hw, hd, hw, H + 0.25, H + 0.85)
    box(K, L, "Plaster", -hd, -hw, -hd + 0.2, hw, H + 0.25, H + 0.85)
    box(K, L, "Plaster", -hd, -hw, hd, -hw + 0.2, H + 0.25, H + 0.85)
    box(K, L, "Plaster", -hd, hw - 0.2, hd, hw, H + 0.25, H + 0.85)
    # Exterior vestibule behind the door (1.6 m wide, 2.8 m deep; closed inner door ahead; portal trigger sits inside)
    box(K, L, "Interior", hd - 2.9, -3.15, hd - T, -3.0, 0.0, 2.7)
    box(K, L, "Interior", hd - 2.9, -1.6, hd - T, -1.45, 0.0, 2.7)
    box(K, L, "Door", hd - 3.0, -3.15, hd - 2.9, -1.45, 0.0, 2.4)
    box(K, L, "Interior", hd - 3.0, -3.15, hd - 2.9, -1.45, 2.4, 2.7)
    box(K, L, "Interior", hd - 3.0, -3.15, hd - T, -1.45, 2.7, 2.85)
    return K.g


def build_interior_mesh(B):
    """Massive 100 x 100 m x 3 floors (30,000 m2) expanded interior with triple-height entry atrium,
    unobstructed central gallery leading straight to the mapped window bay at a = 20 m, tall columns,
    upper mezzanine balconies, side reception desk, staircases, and 50 bedroom suites."""
    L = Frame(0.0, 0.0, 0.0)
    S = INT_SIZE
    geos, rooms = [], []
    for f in range(INT_FLOORS):
        K = arch_kit.Kit()
        z0 = f * INT_FTF
        if f == 0:
            # Solid ground floor slab across full 100 x 100 m
            box(K, L, "Floor", 0.0, -S / 2, S, S / 2, z0 - 0.25, z0)
        else:
            # Upper floors have a grand central atrium cutout (a in [3, 19], b in [-14, 14]) so entering on floor 0
            # immediately reveals the colossal 3-storey vertical volume!
            box(K, L, "Floor", 0.0, -S / 2, 3.0, S / 2, z0 - 0.2, z0)
            box(K, L, "Floor", 19.0, -S / 2, S, S / 2, z0 - 0.2, z0)
            box(K, L, "Floor", 3.0, -S / 2, 19.0, -14.0, z0 - 0.2, z0)
            box(K, L, "Floor", 3.0, 14.0, 19.0, S / 2, z0 - 0.2, z0)
            # Balcony railings overlooking the triple-height atrium
            box(K, L, "Railing", 3.0, -14.0, 3.15, 14.0, z0, z0 + 1.05)
            box(K, L, "Railing", 18.85, -14.0, 19.0, 14.0, z0, z0 + 1.05)
            box(K, L, "Railing", 3.0, -14.0, 19.0, -13.85, z0, z0 + 1.05)
            box(K, L, "Railing", 3.0, 13.85, 19.0, 14.0, z0, z0 + 1.05)

        # Roof ceiling only on top floor (or non-atrium ceiling on lower floors)
        if f == INT_FLOORS - 1:
            box(K, L, "Interior", 0.0, -S / 2, S, S / 2, z0 + INT_FTF - 0.2, z0 + INT_FTF)
        else:
            # Ceiling slabs outside atrium cutout
            box(K, L, "Interior", 0.0, -S / 2, 3.0, S / 2, z0 + INT_FTF - 0.22, z0 + INT_FTF - 0.2)
            box(K, L, "Interior", 19.0, -S / 2, S, S / 2, z0 + INT_FTF - 0.22, z0 + INT_FTF - 0.2)
            box(K, L, "Interior", 3.0, -S / 2, 19.0, -14.0, z0 + INT_FTF - 0.22, z0 + INT_FTF - 0.2)
            box(K, L, "Interior", 3.0, 14.0, 19.0, S / 2, z0 + INT_FTF - 0.22, z0 + INT_FTF - 0.2)

        # Perimeter outer walls
        box(K, L, "Interior", S - T, -S / 2, S, S / 2, z0, z0 + INT_FTF)
        box(K, L, "Interior", 0.0, -S / 2, S, -S / 2 + T, z0, z0 + INT_FTF)
        box(K, L, "Interior", 0.0, S / 2 - T, S, S / 2, z0, z0 + INT_FTF)
        if f == 0:
            # Wide 1.8 m x 2.6 m entrance opening at a = 0, b in [-0.9, 0.9]
            box(K, L, "Interior", 0.0, -S / 2, T, -0.9, z0, z0 + INT_FTF)
            box(K, L, "Interior", 0.0, 0.9, T, S / 2, z0, z0 + INT_FTF)
            box(K, L, "Interior", 0.0, -0.9, T, 0.9, z0 + 2.6, z0 + INT_FTF)
            add_window_frame(K, L, 0.0, T, -0.9, 0.9, 0.0, 2.6)
        else:
            box(K, L, "Interior", 0.0, -S / 2, T, S / 2, z0, z0 + INT_FTF)

        # Architectural colonnade framing the grand central nave (never blocks b in [-5.5, +5.5]!)
        for col_a in (6.0, 12.0, 18.0, 28.0, 36.0):
            for col_b in (-7.5, 7.5):
                box(K, L, "Accent", col_a - 0.35, col_b - 0.35, col_a + 0.35, col_b + 0.35, z0, z0 + INT_FTF)

        # Floor 0 reception counter OFFSET TO THE LEFT (b in [-13, -7]) so central path b = 0 -> window is 100% open!
        if f == 0:
            box(K, L, "Accent", 8.0, -13.0, 9.2, -7.2, z0, z0 + 1.1)
            box(K, L, "Accent", 8.0, 7.2, 9.2, 13.0, z0, z0 + 1.1)
            # Wing dividers beyond the window gallery (wide open central passage b in [-12, 12] into the massive 100 m hall)
            box(K, L, "Interior", 32.0, -S / 2 + T, 32.2, -14.0, z0, z0 + 3.6)
            box(K, L, "Interior", 32.0, 14.0, 32.2, S / 2 - T, z0, z0 + 3.6)

        # Central spine corridor (4 m wide) with bedroom blocks on both sides from a = 40 to 96
        for side in (-1, 1):
            for i in range(9 if f else 7):
                a0 = 40.0 + i * 6.2
                b_in, b_out = (2.5, 10.5) if side > 0 else (-10.5, -2.5)
                box(K, L, "Interior", a0, b_in if side > 0 else b_out, a0 + 0.15, b_out if side > 0 else b_in, z0, z0 + 3.2)
                cw_b = 2.5 if side > 0 else -2.65
                box(K, L, "Interior", a0, cw_b, a0 + 4.6, cw_b + 0.15, z0, z0 + 3.2)
                box(K, L, "Interior", a0 + 5.6, cw_b, a0 + 6.2, cw_b + 0.15, z0, z0 + 3.2)
                box(K, L, "Interior", a0 + 4.6, cw_b, a0 + 5.6, cw_b + 0.15, z0 + 2.2, z0 + 3.2)
                rooms.append((f, a0 + 3.1, (b_in + b_out) / 2.0))

        # Grand staircase ramp to upper floors (visible on right side of atrium & rear)
        if f < INT_FLOORS - 1:
            n = 24
            for k in range(n):
                box(K, L, "Stair", 22.0 + k * 0.8, 16.0, 22.8 + k * 0.8, 19.5, z0, z0 + (k + 1) * INT_FTF / n)
        geos.append(K.g)
    return geos, rooms


def build(B, REP, pil):
    unreal.EditorAssetLibrary.make_directory(G1)
    unreal.EditorAssetLibrary.make_directory(ROOT + "/Maps")
    unreal.EditorAssetLibrary.make_directory(ROOT + "/Materials")
    pmat = portal_material(B)
    rec = {"palette_family": "white_with_dark_grey_frames", "palette_variant": 0, "seed": 7}
    matfn = lambda s: B.slot_material(s, rec)  # noqa: E731

    # ---------------------------------------------------------------- meshes
    ext_geo = build_exterior_mesh(B)
    B.make_mesh(ext_geo, G1 + "/SM_EXP_PG_001_Exterior", matfn, True)
    int_geos, rooms = build_interior_mesh(B)
    for f, g in enumerate(int_geos):
        B.make_mesh(g, G1 + "/SM_EXP_PG_001_Interior_F%02d" % f, matfn, True)

    # ---------------------------------------------------------------- persistent map (exterior world)
    bid_pg = pil["enterable"]["attached_pg"]
    pg = next(r for r in pil["buildings"] if r["id"] == bid_pg)
    cx, cy = pg["centroid_enu"]
    B.level_sub.load_level("/Engine/Maps/Templates/Template_Default")
    if B.eal.does_asset_exist(MAP):
        B.eal.delete_asset(MAP)
    if not B.level_sub.new_level_from_template(MAP, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("cannot create " + MAP)
    B.setup_template_level()
    for a in B.actors.get_all_level_actors():           # normal gameplay auto-exposure (no fixed-exposure PPV)
        if isinstance(a, unreal.PostProcessVolume) and a.get_actor_label() == "OWS_FixedExposure_PPV":
            B.actors.destroy_actor(a)

    win = (cx - 150, cy - 150, cx + 150, cy + 150)
    n_ground = B.place_ground(win, "Ground")
    n_roads = B.place_roads(win, "Roads", ("GameplayLabs", "g1"))
    placed = 0
    for r in pil["buildings"]:
        x, y = r["centroid_enu"]
        a = "%s/SM_OWS_%s" % (B.PILOTDIR, B.short(r["id"]))
        if win[0] <= x <= win[2] and win[1] <= y <= win[3] and B.eal.does_asset_exist(a):
            B.spawn_mesh(a, x, y, 0.0, "NB_%s" % B.short(r["id"]), "Neighbours", ("GameplayLabs", "g1", r["id"]))
            placed += 1

    F = find_site(B, cx, cy)
    ext = B.actors.spawn_actor_from_object(
        unreal.load_asset(G1 + "/SM_EXP_PG_001_Exterior"),
        ue(F.ox, F.oy, 0.0),
        unreal.Rotator(roll=0, pitch=0, yaw=yaw_ue(F.yaw)),
    )
    ext.set_actor_label("EXP_PG_001_Exterior")
    ext.set_folder_path("G1")

    # Exterior window anchors: +X points outward from building facade toward the street
    hd = EXT_D / 2.0
    win_center_b = 0.25 + WIN_W / 2.0   # 1.25 m
    wx, wy = F.p(hd, win_center_b)
    ext_anchor_1 = unreal.Transform(
        location=ue(wx, wy, WIN_SILL + WIN_H / 2.0),
        rotation=unreal.Rotator(roll=0, pitch=0, yaw=yaw_ue(F.yaw)),
    )
    # Additional benchmark-only exterior anchors along the facade (for 4-window scaling benchmark)
    bench_ext_anchors = []
    for b_off, z_off in ((-0.2, WIN_SILL + WIN_H / 2.0), (2.4, WIN_SILL + WIN_H / 2.0), (1.25, EXT_H + WIN_SILL + WIN_H / 2.0)):
        bx, by = F.p(hd, b_off)
        bench_ext_anchors.append(unreal.Transform(
            location=ue(bx, by, z_off),
            rotation=unreal.Rotator(roll=0, pitch=0, yaw=yaw_ue(F.yaw)),
        ))

    # Exterior entrance trigger in the vestibule, +X pointing INTO the building (walking-in direction)
    ex_, ey_ = F.p(hd - 1.4, -2.3)
    ent_ext_loc = ue(ex_, ey_, 1.1)
    ent_yaw = yaw_ue(F.yaw + 180.0)

    # Reserved remote interior location (2 km east — well outside 768 m WP loading range)
    rx, ry = F.ox + RESERVED_OFFSET_M[0], F.oy + RESERVED_OFFSET_M[1]

    # Exterior WP streaming source (O(1) registry + direct ExteriorBuildingActor link for defense-in-depth hiding)
    src = B.actors.spawn_actor_from_class(unreal.TricityExteriorStreamingSource, ue(F.ox, F.oy, 2.0))
    src.set_editor_property("building_id", BID)
    src.set_editor_property("exterior_building_actor", ext)
    src.set_actor_label("EXP_PG_001_ExteriorStreamingSource")

    # Interior async level streamer at reserved location (demand focus = exterior doorway)
    s = B.actors.spawn_actor_from_class(unreal.TricityBuildingInterior, ue(rx, ry, 0.0))
    s.set_editor_property("building_id", BID)
    s.set_editor_property("use_legacy_radii", False)
    pol = json.load(open(os.path.join(REG, "streaming", "interior_policy_v1.json"), encoding="utf-8-sig"))
    p = s.get_editor_property("policy")
    p.set_editor_property("preload_distance_cm", float(pol["preloadDistanceCm"]))
    p.set_editor_property("unload_distance_cm", float(pol["unloadDistanceCm"]))
    p.set_editor_property("unload_delay_seconds", float(pol["unloadDelaySeconds"]))
    p.set_editor_property("policy_version", pol["schemaVersion"])
    s.set_editor_property("policy", p)
    s.set_editor_property("focus_point", unreal.Vector((ex_ - rx) * 100.0, -(ey_ - ry) * 100.0, 100.0))
    s.set_editor_property(
        "occupancy_bounds_local",
        unreal.Box(
            min=unreal.Vector(-500.0, -INT_SIZE * 50.0, -100.0),
            max=unreal.Vector(INT_SIZE * 100.0, INT_SIZE * 50.0, INT_FLOORS * INT_FTF * 100.0),
        ),
    )
    s.set_actor_label("INTSTREAM_EXP_PG_001")

    # Exterior portal entrance (pedestrian-only by default: rejects vehicle pawns)
    e = B.actors.spawn_actor_from_class(unreal.TricityPortalEntrance, ent_ext_loc, unreal.Rotator(roll=0, pitch=0, yaw=ent_yaw))
    for k, v in (
        ("building_id", BID),
        ("entrance_id", BID + "/ENT_EXT"),
        ("pair_id", BID + "/ENT_INT"),
        ("leads_into_interior", True),
        ("allow_vehicles", False),
        ("require_character_pawn", True),
    ):
        e.set_editor_property(k, v)
    e.set_actor_label("EXP_PG_001_Entrance_Exterior")

    # Real persistent Chaos vehicle traffic driver on the road directly in front of the mapped window (replaces TrafficShuttle!)
    veh_bp_cls = unreal.load_class(None, VEHICLE_BP + ".SportsCar_Pawn_C")
    tx, ty = F.p(hd + 8.5, 0.0)
    driver = B.actors.spawn_actor_from_class(
        unreal.TricityPersistentTrafficDriver,
        ue(tx, ty, 0.1),
        unreal.Rotator(roll=0, pitch=0, yaw=yaw_ue(F.yaw + 90.0)),
    )
    if veh_bp_cls:
        driver.set_editor_property("vehicle_class", veh_bp_cls)
    driver.set_editor_property("half_length_cm", 2600.0)
    driver.set_editor_property("return_lane_offset_cm", 320.0)
    driver.set_editor_property("target_speed_kph", 22.0)
    driver.set_actor_label("G1_PersistentTrafficDriver")
    REP.setdefault("notes", []).append({"persistent_traffic_vehicle": VEHICLE_BP, "driver_spawned": bool(driver)})

    # Player's vehicle PlayerStart: parked neatly on the verge off to the left of the doorway (never blocks traffic lane!)
    px, py = F.p(hd + 3.5, -6.5)
    ps = B.actors.spawn_actor_from_class(
        unreal.PlayerStart,
        ue(px, py, 1.5),
        unreal.Rotator(roll=0, pitch=0, yaw=yaw_ue(F.yaw + 180.0)),
    )
    ps.set_actor_label("G1_PlayerStart_vehicle")

    for a in (src, s, e, ps, driver):
        try:
            a.set_editor_property("is_spatially_loaded", False)
        except Exception:
            pass
    for a in B.actors.get_all_level_actors():
        if isinstance(a, unreal.StaticMeshActor) and str(a.get_folder_path()).split("/")[0] in ("Ground", "Roads"):
            a.static_mesh_component.set_editor_property("enable_auto_lod_generation", False)
    B.level_sub.save_current_level()

    # ---------------------------------------------------------------- interior level (authored in interior-local coordinates)
    B.level_sub.load_level("/Engine/Maps/Templates/Template_Default")
    if B.eal.does_asset_exist(INT_LEVEL):
        B.eal.delete_asset(INT_LEVEL)
    if not B.level_sub.new_level(INT_LEVEL):
        raise RuntimeError("new_level failed " + INT_LEVEL)

    for f in range(INT_FLOORS):
        B.spawn_mesh(G1 + "/SM_EXP_PG_001_Interior_F%02d" % f, 0.0, 0.0, 0.0, "EXP_INT_F%02d" % f, "Interior", ("GameplayLabs", "g1", "interior"))

    # Balanced warm interior lighting across all 3 floors + grand atrium
    nl = 0
    for f in range(INT_FLOORS):
        for a in range(5, 100, 15):
            for b in (-30, 0, 30):
                L = B.actors.spawn_actor_from_class(unreal.PointLight, ue(a, b, f * INT_FTF + 3.4))
                lc = L.point_light_component
                lc.set_mobility(unreal.ComponentMobility.MOVABLE)
                lc.set_editor_property("intensity_units", unreal.LightUnits.LUMENS)
                lc.set_editor_property("intensity", 5500.0 if (f == 0 and a <= 25 and b == 0) else 3800.0)
                lc.set_editor_property("attenuation_radius", 2200.0)
                lc.set_editor_property("cast_shadows", False)
                L.set_folder_path("Lights")
                nl += 1

    # Beds (HISM) in every bedroom across all 3 floors
    bed = "/Game/FreeFurniturePack/Meshes/SM_Modern_Bed_1"
    inst = B.actors.spawn_actor_from_class(unreal.TricityPropInstancer, unreal.Vector(0, 0, 0))
    bt = unreal.TricityPropBatch()
    bt.set_editor_property("mesh", unreal.load_asset(bed))
    bt.set_editor_property(
        "instances",
        [unreal.Transform(location=ue(a, b + (2.0 if b > 0 else -2.0), f * INT_FTF), rotation=unreal.Rotator()) for (f, a, b) in rooms],
    )
    inst.set_editor_property("batches", [bt])
    inst.set_actor_label("EXP_BEDS")

    # Interior entrance portal in the entry vestibule (+X points into the hall)
    ie = B.actors.spawn_actor_from_class(unreal.TricityPortalEntrance, ue(-1.4, 0.0, 1.1), unreal.Rotator(roll=0, pitch=0, yaw=0.0))
    for k, v in (
        ("building_id", BID),
        ("entrance_id", BID + "/ENT_INT"),
        ("pair_id", BID + "/ENT_EXT"),
        ("leads_into_interior", False),
        ("allow_vehicles", False),
        ("require_character_pawn", True),
    ):
        ie.set_editor_property(k, v)
    ie.set_actor_label("EXP_PG_001_Entrance_Interior")

    # Interior vestibule shell matching the exterior vestibule
    K = arch_kit.Kit()
    Lf = Frame(0.0, 0.0, 0.0)
    box(K, Lf, "Interior", -2.9, -1.05, 0.0, -0.9, 0.0, 2.7)
    box(K, Lf, "Interior", -2.9, 0.9, 0.0, 1.05, 0.0, 2.7)
    box(K, Lf, "Door", -3.0, -1.05, -2.9, 1.05, 0.0, 2.4)
    box(K, Lf, "Interior", -3.0, -1.05, -2.9, 1.05, 2.4, 2.7)
    box(K, Lf, "Interior", -3.0, -1.05, 0.0, 1.05, 2.7, 2.85)
    box(K, Lf, "Floor", -3.0, -1.05, 0.0, 1.05, -0.25, 0.0)
    B.make_mesh(K.g, G1 + "/SM_EXP_PG_001_Vestibule", matfn, True)
    B.spawn_mesh(G1 + "/SM_EXP_PG_001_Vestibule", 0.0, 0.0, 0.0, "EXP_VESTIBULE", "Interior", ("GameplayLabs", "g1"))

    # Mapped window gallery wall at a = 20.0 m (spanning b in [-6.8, +6.8], leaving open grand walkways around both sides into the 100 m hall!)
    # WIN_001 is centered at b = 0.0 m (live mapped window).
    # WIN_002 (b = -3.6), WIN_003 (b = +3.6), WIN_004 (b = +0.0, upper? No — b = -6.2? Let's space evenly at b = -4.8, -2.4, 0.0, +2.4?):
    # Let's center WIN_001 at b = 0.0 (primary window, 2.0 x 1.5 m), and place WIN_002 (-3.2), WIN_003 (+3.2), WIN_004 (+5.8 -> wall -5.6..+7.6)
    # Wait: even more symmetrical! Wall b in [-6.5, +6.5]:
    #   WIN_001 (primary): b = 0.0 ([-1.0, +1.0])
    #   WIN_002 (bench):   b = -3.4 ([-4.4, -2.4])
    #   WIN_003 (bench):   b = +3.4 ([+2.4, +4.4])
    #   WIN_004 (bench):   b = 0.0, upper bay z in [2.6, 3.8]? Wait: at a=20, wall height is 3.8 m! Or b = -5.8?
    # Putting WIN_001 at b = 0.0, WIN_002 at b = -2.8, WIN_003 at b = +2.8, WIN_004 at b = +5.6 (all eye-level z in [0.85, 2.35],
    # wall spanning b in [-4.5, +7.2]) means ALL 4 windows sit right inside a single camera frustum from a = 11 m!!
    wa = 20.0
    win_specs = [
        ("WIN_001", 0.0, WIN_SILL, WIN_W, WIN_H, ext_anchor_1, False),
        ("WIN_002", -2.8, WIN_SILL, WIN_W, WIN_H, bench_ext_anchors[0], True),
        ("WIN_003", 2.8, WIN_SILL, WIN_W, WIN_H, bench_ext_anchors[1], True),
        ("WIN_004", 5.6, WIN_SILL, WIN_W, WIN_H, bench_ext_anchors[2], True),
    ]
    Kw = arch_kit.Kit()
    openings = [(b_c - w / 2.0, b_c + w / 2.0, sill, sill + h) for (_, b_c, sill, w, h, _, _) in win_specs]
    wall_with_openings(Kw, Lf, "Interior", wa, wa + 0.2, -4.6, 7.2, 0.0, 3.8, openings)
    for wid, b_c, sill, w, h, _, is_bench in win_specs:
        add_window_frame(Kw, Lf, wa, wa + 0.2, b_c - w / 2.0, b_c + w / 2.0, sill, sill + h)
        if is_bench:
            # Matte backing behind benchmark-only slots so they look like architectural recessed panels when disabled
            box(Kw, Lf, "Interior", wa + 0.14, b_c - w / 2.0, wa + 0.2, b_c + w / 2.0, sill, sill + h)
    # Dark backing behind the entire gallery wall at a = wa + 0.20..0.24 ONLY outside WIN_001 (so WIN_001 cutout is clean, zero back-bleed)
    B.make_mesh(Kw.g, G1 + "/SM_EXP_PG_001_WindowWall", matfn, True)
    B.spawn_mesh(G1 + "/SM_EXP_PG_001_WindowWall", 0.0, 0.0, 0.0, "EXP_WINDOW_WALL", "Interior", ("GameplayLabs", "g1"))

    win_reg = []
    for idx, (wid, b_c, sill, w, h, e_anc, is_bench) in enumerate(win_specs, start=1):
        pw = B.actors.spawn_actor_from_class(
            unreal.TricityPortalWindow,
            ue(wa + 0.06, b_c, sill + h / 2.0),
            unreal.Rotator(roll=0, pitch=0, yaw=0.0),
        )
        for k, v in (
            ("building_id", BID),
            ("window_id", wid),
            ("exterior_anchor", e_anc),
            ("portal_material", pmat),
            ("aperture_cm", unreal.Vector2D(w * 100.0, h * 100.0)),
            ("clip_plane_offset_cm", 4.0),
            ("benchmark_only", is_bench),
        ):
            pw.set_editor_property(k, v)
        pw.set_actor_label("EXP_PG_001_PortalWindow_" + wid)
        win_reg.append({
            "windowId": wid,
            "exteriorAnchorId": "EXT_WIN_%03d" % idx,
            "interiorAnchorId": "INT_WIN_%03d" % idx,
            "benchmarkOnly": is_bench,
            "captureProfile": "adaptive_medium",
            "retainExteriorStreaming": True,
            "enablePerspectiveMapping": True,
            "aperture_m": [w, h],
            "exterior_anchor_ue": {"loc": [e_anc.translation.x, e_anc.translation.y, e_anc.translation.z], "yaw": yaw_ue(F.yaw)},
            "interior_anchor_local_cm": [(wa + 0.06) * 100.0, -b_c * 100.0, (sill + h / 2.0) * 100.0],
        })
    B.level_sub.save_current_level()

    # Point the streamer at the interior level in the persistent map
    B.level_sub.load_level(MAP)
    for a in B.actors.get_all_level_actors():
        if a.get_actor_label() == "INTSTREAM_EXP_PG_001":
            a.set_editor_property("interior_level", unreal.load_asset(INT_LEVEL))
    B.level_sub.save_current_level()

    # ---------------------------------------------------------------- registry
    reg = {
        "schema": "tricity-portal-building-v2",
        "building_id": BID,
        "interior_mode": "expanded_portal",
        "map": MAP,
        "interior_level": INT_LEVEL,
        "exterior": {
            "centre_enu_m": [F.ox, F.oy],
            "front_yaw_enu_deg": F.yaw,
            "footprint_m": [EXT_W, EXT_D],
            "storeys": EXT_FL,
            "floor_area_m2": EXT_W * EXT_D * EXT_FL,
        },
        "reserved_interior_location_enu_m": [rx, ry],
        "reserved_offset_m": list(RESERVED_OFFSET_M),
        "interior": {
            "footprint_m": [INT_SIZE, INT_SIZE],
            "floors": INT_FLOORS,
            "floor_area_m2": INT_SIZE * INT_SIZE * INT_FLOORS,
            "bedrooms": len(rooms),
            "lights": nl,
        },
        "area_ratio": INT_SIZE * INT_SIZE * INT_FLOORS / (EXT_W * EXT_D * EXT_FL),
        "entrances": [
            {"id": BID + "/ENT_EXT", "pair": BID + "/ENT_INT", "world_ue_cm": [ent_ext_loc.x, ent_ext_loc.y, ent_ext_loc.z], "yaw_ue": ent_yaw},
            {"id": BID + "/ENT_INT", "pair": BID + "/ENT_EXT", "interior_local_cm": [-140.0, 0.0, 110.0], "yaw_ue": 0.0},
        ],
        "windows": win_reg,
        "persistent_traffic": {
            "driver_loc_ue_cm": [ue(tx, ty, 0.1).x, ue(tx, ty, 0.1).y, ue(tx, ty, 0.1).z],
            "yaw_ue": yaw_ue(F.yaw + 90.0),
            "vehicle_bp": VEHICLE_BP,
            "half_length_cm": 2600.0,
            "return_lane_offset_cm": 320.0,
            "target_speed_kph": 22.0,
        },
        "player_start_ue_cm": [ue(px, py, 1.5).x, ue(px, py, 1.5).y, ue(px, py, 1.5).z],
        "spatial_note": "non-Euclidean by design: interior is 2 km away and 187.5x larger; window mapping is a rigid camera mapping with exact player projection and clip plane",
    }
    os.makedirs(os.path.join(REG, "portals"), exist_ok=True)
    json.dump(reg, open(os.path.join(REG, "portals", BID + ".json"), "w"), indent=1)
    REP["map"] = {
        "path": MAP,
        "interior_level": INT_LEVEL,
        "ground": n_ground,
        "roads": n_roads,
        "neighbours": placed,
        "bedrooms": len(rooms),
        "interior_lights": nl,
        "site_enu": [F.ox, F.oy],
        "front_yaw": F.yaw,
        "reserved_enu": [rx, ry],
        "persistent_traffic_driver": bool(driver),
        "windows_total": len(win_reg),
        "area_ratio": reg["area_ratio"],
    }
