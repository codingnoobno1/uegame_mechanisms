"""EXP-01 Phase 1 Unreal builder (UE 5.3.2, run with UnrealEditor-Cmd -ExecutePythonScript).

Builds /Game/Tricity_UT/GameplayLabs/EXP01/LV_EXP01_SectorStreaming_Src from WorldData/EXP01/exp01_layout.json:
  - cropped corridor Landscape (same coordinates/heights as LV_Tricity_FreeRoam_Arcade, sector levelled)
  - reused FreeRoam road chunk meshes (visual + collision) and roadside props around Tribune Chowk / Purv Marg
  - shared SectorKit modules  /Game/Tricity_UT/Shared/SectorKit/Modules  (reusable, not embedded in the map)
  - sector ground / markings meshes /Game/Tricity_UT/Chandigarh/Sectors/EXP01_TribuneMarket
  - market rows (coaching + electronics), houses, trees, lamps, simple-box collision, context buildings
  - collision verification by line traces -> WorldCompiler/exp01/EXP01_PHASE1_BUILD_REPORT.json
Never touches Tricity_Master or the FreeRoam map.
"""
import json
import math
import sys
import time
from collections import defaultdict
from pathlib import Path

import unreal

ROOT = Path(r"D:\uegame\amityhorror")
WC = ROOT / "WorldCompiler"
for p in (WC, WC / "exp01", WC / "pg_factory"):
    if str(p) not in sys.path:
        sys.path.insert(0, str(p))
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor  # noqa: E402
import exp01_modules as MOD  # noqa: E402

L = json.loads((WC / "WorldData/EXP01/exp01_layout.json").read_text(encoding="utf-8"))
CORR = WC / "WorldData/Compiled_v3_corridor/corridor_82a_sukhna"
REPORT = WC / "exp01/EXP01_PHASE1_BUILD_REPORT.json"

KIT = "/Game/Tricity_UT/Shared/SectorKit"
MODDIR = KIT + "/Modules"
SECDIR = "/Game/Tricity_UT/Chandigarh/Sectors/EXP01_TribuneMarket"
MAP_DIR = "/Game/Tricity_UT/GameplayLabs/EXP01"
MAP_SRC = MAP_DIR + "/LV_EXP01_SectorStreaming_Src"
FR_MESH = "/Game/Tricity_UT/Gameplay/FreeRoam/Meshes"
ENV = "/Game/Tricity_UT/Environment/Materials"
SUK = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials"
MLI = "/Game/Tricity_UT/MaterialLibrary_India"
M = 100.0

eal = unreal.EditorAssetLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
ses = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
tlib = unreal.TricityTerrainEditorLibrary
GS_E = unreal.GeometryScript_MeshEdits
GS_M = unreal.GeometryScript_Materials
GS_NEW = unreal.GeometryScript_NewAssetUtils
LOG = []
WARN = []


def log(msg):
    LOG.append(msg)
    unreal.log("[EXP01] " + msg)


def warn(msg):
    WARN.append(msg)
    unreal.log_warning("[EXP01] WARN " + msg)


def load_first(paths):
    for p in paths:
        if p and eal.does_asset_exist(p):
            a = unreal.load_asset(p)
            if a is not None:
                return a
    return None


def mi(paths, what):
    a = load_first(paths)
    if a is None:
        warn("material missing for %s: %s" % (what, paths))
    return a


# ------------------------------------------------------------------ materials (existing libraries; temporary until Antigravity assets)
MAT = {
    "Plaster": mi([SUK + "/MI_Realism_chandigarh_plaster", ENV + "/MI_Env_BuildingPlaster"], "plaster"),
    "Brick": mi([SUK + "/MI_Realism_ChandigarhBrick", ENV + "/MI_Env_BuildingPlaster"], "brick"),
    "Frame": mi([SUK + "/MI_Realism_ChandigarhConcrete", MLI + "/Instances/05_CommercialSCO/MI_IN_COM01"], "concrete"),
    "Glass": mi([MLI + "/Masters/M_IN_Glass", "/Game/blackishglass"], "glass"),
    "Roof": mi([MLI + "/Variants/MI_IN_VAR_ROOF_COATING_01"], "roof"),
    "Floor": mi([MLI + "/Variants/MI_IN_VAR_PAVER_01", ENV + "/MI_Env_Pavement"], "verandah floor"),
    "Paver": mi([MLI + "/Variants/MI_IN_VAR_PAVER_02", ENV + "/MI_Env_Footpath"], "footpath"),
    "Wood": mi([MLI + "/Variants/MI_IN_VAR_PAINTED_GATE_03", SUK + "/MI_Realism_ChandigarhConcrete"], "door"),
    "Tank": mi([MLI + "/Variants/MI_IN_VAR_PLASTIC_TANK_01"], "tank"),
    "Gate": mi([MLI + "/Variants/MI_IN_VAR_PAINTED_GATE_01"], "gate"),
    "Asphalt": mi([ENV + "/MI_Env_Asphalt"], "asphalt"),
    "Kerb": mi([SUK + "/MI_Realism_Kerb_BW", ENV + "/MI_Env_Kerb"], "kerb"),
    "Marking": mi([ENV + "/MI_Env_RoadMarking"], "marking"),
}
SHUTTERS = [mi([MLI + "/Variants/MI_IN_VAR_PAINTED_SHUTTER_%02d" % (i + 1)], "shutter") for i in range(8)]
SIGNS = [mi([MLI + "/Variants/MI_IN_VAR_SHOP_SIGN_%02d" % (i + 1)], "sign") for i in range(8)]
HOUSE_WALLS = [mi([MLI + "/Variants/MI_IN_VAR_EXTERIOR_PLASTER_%02d" % (i + 1)], "house plaster") for i in range(6)]
SLOT_DEFAULT = {"Wall": "Plaster", "Frame": "Frame", "Glass": "Glass", "Shutter": None, "Sign": None, "Roof": "Roof",
                "Floor": "Floor", "Wood": "Wood", "Tank": "Tank", "Gate": "Gate"}
VARIANT_WALL = {"coaching_market": "Brick", "electronics_market": "Plaster"}


def slot_mat(slot):
    if slot == "Shutter":
        return SHUTTERS[0]
    if slot == "Sign":
        return SIGNS[0]
    return MAT.get(SLOT_DEFAULT.get(slot) or "Frame")


# ------------------------------------------------------------------ mesh creation from Geo (PG-factory pattern, non-Nanite)
def geo_to_dm(geo, mats):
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


def make_mesh(geo, path, mat_for_slot, complex_collision=False):
    mats = geo.materials()
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", False)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)            # Android-safe; Phase 3 adds explicit LOD/HLOD stages
    opts.set_editor_property("enable_collision", complex_collision)
    res = GS_NEW.create_new_static_mesh_asset_from_mesh(geo_to_dm(geo, mats), path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        raise RuntimeError("mesh creation failed: " + path)
    sm.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=mat_for_slot(m), material_slot_name=m) for m in mats])
    if complex_collision:
        bs = sm.get_editor_property("body_setup")
        if bs is not None:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            bs.set_editor_property("double_sided_geometry", True)
        for s in range(len(mats)):
            ses.enable_section_collision(sm, True, 0, s)
    eal.save_loaded_asset(sm)
    return sm, mats


KITMESH = {}


def build_kit():
    for d in (KIT, MODDIR, SECDIR, MAP_DIR):
        if not eal.does_directory_exist(d):
            eal.make_directory(d)
    for name, fn in MOD.MODULES.items():
        sm, mats = make_mesh(fn(), "%s/SM_SK_%s" % (MODDIR, name), slot_mat)
        KITMESH[name] = (sm, mats)
    log("SectorKit: %d reusable modules in %s" % (len(KITMESH), MODDIR))


# ------------------------------------------------------------------ helpers
O = L["frame"]["origin_enu"]


def loc_enu(e, n, z):
    return unreal.Vector(e * M, -n * M, z * M)


def offset(yaw_deg, lx, ly):
    t = math.radians(yaw_deg)
    return (lx * math.cos(t) - ly * math.sin(t)) * M, (lx * math.sin(t) + ly * math.cos(t)) * M


def xf(e, n, z, yaw, lx=0.0, ly=0.0, lz=0.0, sx=1.0, sy=1.0, sz=1.0):
    ox, oy = offset(yaw, lx, ly)
    return unreal.Transform(unreal.Vector(e * M + ox, -n * M + oy, (z + lz) * M), unreal.Rotator(0.0, 0.0, yaw), unreal.Vector(sx, sy, sz))


def find_hism(actor, name):
    comps = list(actor.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent))
    for c in comps:
        if c.get_name() == name or str(c.get_name()).startswith(name):
            return c
    return comps[-1] if comps else None


def hism_group(world, label, folder, groups, collision=False, cull=60000, spatial=False, grid=None):
    """groups: {(mesh_name_or_obj, override_key): (static_mesh, {slot: material}, [transforms])}"""
    holder, root = spawn_hism_container_actor(world, label, folder)
    allx = [t for (_, _, xs) in groups.values() for t in xs]
    if allx:
        cx = sum(t.translation.x for t in allx) / len(allx); cy = sum(t.translation.y for t in allx) / len(allx)
        cz = min(t.translation.z for t in allx)
        holder.set_actor_location(unreal.Vector(cx, cy, cz), False, False)
    holder.set_editor_property("is_spatially_loaded", spatial)
    if grid:
        holder.set_editor_property("runtime_grid", grid)
    n = 0
    for i, (key, (sm, overrides, xs)) in enumerate(sorted(groups.items(), key=lambda kv: str(kv[0]))):
        if not xs or sm is None:
            continue
        cname = "HISM_%d" % i
        n += add_hism_instances(holder, root, cname, sm, xs, enable_collision=collision, cast_shadow=True, start_cull_cm=0, end_cull_cm=cull)
        comp = find_hism(holder, cname)
        if comp is not None:
            mats = KITMESH.get(key[0], (None, []))[1] if isinstance(key[0], str) else []
            for slot, mat in overrides.items():
                if mat is None:
                    continue
                if isinstance(slot, int):
                    comp.set_material(slot, mat)
                elif slot in mats:
                    comp.set_material(mats.index(slot), mat)
    return holder, n


# ------------------------------------------------------------------ sector ground mesh (roads, footpaths, verandahs, entrance) + markings
ROT_YAW = 0.0     # Unreal yaw (deg) of the ground mesh frame; v2 sets it to the sector's u axis so box-projected
                  # textures (pavers, kerb stripes) run along the roads instead of world X/Y (Phase 1 keeps 0)


def local(p):
    x, y = p[0] - O[0], -(p[1] - O[1])
    t = math.radians(-ROT_YAW)
    return (x * math.cos(t) - y * math.sin(t), x * math.sin(t) + y * math.cos(t), p[2])


def prism(g, top, bot, mtop, mside):
    t = [local(p) for p in top]; b = [local(p) for p in bot]
    g.quad(mtop, t[0], t[1], t[2], t[3], (0.0, 0.0, 1.0))
    for i in range(4):
        j = (i + 1) % 4
        a, bb, c, d = t[i], t[j], b[j], b[i]
        ex, ey = bb[0] - a[0], bb[1] - a[1]; ln = math.hypot(ex, ey) or 1.0
        nrm = (ey / ln, -ex / ln, 0.0)
        cxm = sum(q[0] for q in t) / 4; cym = sum(q[1] for q in t) / 4
        if (a[0] - cxm) * nrm[0] + (a[1] - cym) * nrm[1] < 0:
            nrm = (-nrm[0], -nrm[1], 0.0)
        g.quad(mside, a, bb, c, d, nrm)


def build_sector_ground(world):
    from pg_geom import Geo
    g = Geo()
    for q in L["road_quads"]:
        P = [local(p) for p in q]
        g.quad("Asphalt", P[0], P[1], P[2], P[3], (0.0, 0.0, 1.0))
    for fb in L["foot_boxes"]:
        prism(g, fb["top"], fb["bot"], "Paver", "Kerb")
    for vb in L["verandah_boxes"]:
        prism(g, vb["top"], vb["bot"], "Floor", "Frame")
    ent = L["entrance"]
    for a, b in zip(ent, ent[1:]):
        P = [local(a["l"] + [a["z"]]), local(a["r"] + [a["z"]]), local(b["r"] + [b["z"]]), local(b["l"] + [b["z"]])]
        g.quad("Asphalt", P[0], P[1], P[2], P[3], (0.0, 0.0, 1.0))
        mid = local([(a["l"][0] + a["r"][0]) / 2, (a["l"][1] + a["r"][1]) / 2, a["z"]])
        for side in ("l", "r"):                        # skirts so the raised ramp never shows a gap
            s0 = local(a[side] + [a["z"]]); s1 = local(b[side] + [b["z"]])
            dx, dy = s1[0] - s0[0], s1[1] - s0[1]; ln = math.hypot(dx, dy) or 1.0
            nrm = (dy / ln, -dx / ln, 0.0)
            if (s0[0] - mid[0]) * nrm[0] + (s0[1] - mid[1]) * nrm[1] < 0:
                nrm = (-nrm[0], -nrm[1], 0.0)
            g.quad("Kerb", s0, s1, (s1[0], s1[1], s1[2] - 0.6), (s0[0], s0[1], s0[2] - 0.6), nrm)
    mat_for = lambda s: MAT.get(s)
    sm, _ = make_mesh(g, SECDIR + "/SM_EXP01_SectorGround", mat_for, complex_collision=True)
    gm = Geo()
    for q in L["marking_quads"]:
        P = [local(p) for p in q]
        gm.quad("Marking", P[0], P[1], P[2], P[3], (0.0, 0.0, 1.0))
    smm, _ = make_mesh(gm, SECDIR + "/SM_EXP01_SectorMarkings", mat_for, complex_collision=False)
    for mesh, label, coll in ((sm, "EXP01_SectorGround", True), (smm, "EXP01_SectorMarkings", False)):
        a = eas.spawn_actor_from_object(mesh, unreal.Vector(O[0] * M, -O[1] * M, 0.0), unreal.Rotator(0.0, 0.0, ROT_YAW))
        a.set_actor_label(label)
        a.set_folder_path("EXP01/Sector/Ground")
        a.set_editor_property("is_spatially_loaded", False)      # essential collision stays persistent (Phase 4 streams the rest)
        smc = a.static_mesh_component
        if coll:
            smc.set_collision_profile_name("BlockAll")
        else:
            smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    log("sector ground: %d road strips, %d footpath boxes, %d verandahs, entrance %d m, %d markings"
        % (len(L["road_quads"]), len(L["foot_boxes"]), len(L["verandah_boxes"]), len(ent) - 1, len(L["marking_quads"])))


# ------------------------------------------------------------------ market rows, houses, trees, lamps, collision
def build_sector_buildings(world):
    cube = load_first(["/Engine/BasicShapes/Cube"])
    G_H, U_H = MOD.G_H, MOD.U_H
    col = []
    stats = defaultdict(int)
    for variant in ("coaching_market", "electronics_market"):
        groups = {}
        wall = MAT[VARIANT_WALL[variant]]

        def add(name, ovr_key, ovr, t):
            k = (name, ovr_key)
            if k not in groups:
                groups[k] = (KITMESH[name][0], dict(ovr, Wall=wall), [])
            groups[k][2].append(t)
            stats[name] += 1

        for b in [x for x in L["bays"] if x["variant"] == variant]:
            e, n = b["front_enu"]; z = b["z"]; yaw = b["yaw_unreal_deg"]
            g = b["modules"][0]
            add(g, "sh%d" % b["shutter_idx"] if g == "Ground_Shutter" else "", {"Shutter": SHUTTERS[b["shutter_idx"]]} if g == "Ground_Shutter" else {},
                xf(e, n, z, yaw))
            for i, up in enumerate(b["modules"][1:]):
                add(up, "", {}, xf(e, n, z, yaw, lz=G_H + i * U_H))
            roof_z = G_H + (b["floors"] - 1) * U_H
            add("Roof_Parapet", "", {}, xf(e, n, z, yaw, lz=roof_z))
            if b["sign"] == "Sign_Big":
                add("Sign_Big", "sg%d" % b["sign_idx"], {"Sign": SIGNS[b["sign_idx"]]}, xf(e, n, z, yaw, ly=-0.7, lz=G_H + 0.45))
            else:
                add("Sign_Band", "sg%d" % b["sign_idx"], {"Sign": SIGNS[b["sign_idx"]]}, xf(e, n, z, yaw, ly=-0.14, lz=G_H + 0.02))
            if b["stair"]:
                add("StairCore", "", {}, xf(e, n, z, yaw, lz=roof_z + 0.2))
            if b["tank"]:
                add("WaterTank", "", {}, xf(e, n, z, yaw, lx=-1.5, ly=4.0, lz=roof_z + 0.2))
            for side, lx in (("end_left", -3.0), ("end_right", 3.0)):
                if b[side]:
                    add("EndWall_G", "", {}, xf(e, n, z, yaw, lx=lx))
                    for i in range(b["floors"] - 1):
                        add("EndWall_U", "", {}, xf(e, n, z, yaw, lx=lx, lz=G_H + i * U_H))
            col.append(xf(e, n, z, yaw, lx=-2.85, ly=0.2, lz=G_H / 2, sx=0.3, sy=0.4, sz=G_H))       # verandah column
            if b["end_right"]:
                col.append(xf(e, n, z, yaw, lx=3.0, ly=0.2, lz=G_H / 2, sx=0.4, sy=0.4, sz=G_H))
        hism_group(world, "EXP01_Market_" + variant, "EXP01/Sector/Market", groups)
    for rb in L["row_collision_boxes"]:
        e, n = rb["center_enu"]; sx, sy, sz = rb["size"]
        col.append(xf(e, n, rb["z0"], rb["yaw_unreal_deg"], lz=sz / 2, sx=sx, sy=sy, sz=sz))
    # houses
    groups = {}
    for h in L["houses"]:
        e, n = h["front_enu"]; yaw = h["yaw_unreal_deg"]; wm = HOUSE_WALLS[h["wall_mat_idx"]]
        k = (h["type"], "w%d" % h["wall_mat_idx"])
        groups.setdefault(k, (KITMESH[h["type"]][0], {"Wall": wm}, []))[2].append(xf(e, n, h["z"], yaw))
        kb = ("BoundaryFront", "w%d" % h["wall_mat_idx"])
        we, wn = h["wall_enu"]
        groups.setdefault(kb, (KITMESH["BoundaryFront"][0], {"Wall": wm}, []))[2].append(xf(we, wn, h["zw"], yaw))
        hh = (2 if h["type"] == "House_G1" else 3) * 3.3 + 1.1
        col.append(xf(e, n, h["z"], yaw, ly=7.0, lz=hh / 2, sx=11.0, sy=14.0, sz=hh))
        col.append(xf(we, wn, h["zw"], yaw, lx=-5.0, ly=0.115, lz=0.6, sx=5.0, sy=0.23, sz=1.2))
        col.append(xf(we, wn, h["zw"], yaw, lx=4.5, ly=0.115, lz=0.6, sx=6.0, sy=0.23, sz=1.2))
        stats[h["type"]] += 1
    hism_group(world, "EXP01_Houses", "EXP01/Sector/Residential", groups)
    # trees + lamps (existing assets), trunks/posts get simple collision
    trees = [load_first(["/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01"]),
             load_first(["/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree02/SM_green-tree02",
                         "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Foliage/SM_Realism_Palm_01"])]
    tg = {}
    for k, sm in enumerate(trees):
        if sm is None:
            warn("tree mesh %d missing" % k); continue
        hcm = max(1.0, sm.get_bounds().box_extent.z * 2.0)
        base = 950.0 / hcm
        xs = [unreal.Transform(loc_enu(t["enu"][0], t["enu"][1], t["z"]), unreal.Rotator(0.0, 0.0, t["yaw"]),
                               unreal.Vector(base * t["scale"], base * t["scale"], base * t["scale"]))
              for t in L["trees"] if t["kind"] == k]
        tg[("tree%d" % k, "")] = (sm, {}, xs)
    hism_group(world, "EXP01_Trees", "EXP01/Sector/Green", tg, cull=80000)
    for t in L["trees"]:
        col.append(xf(t["enu"][0], t["enu"][1], t["z"], 0.0, lz=2.0, sx=0.45, sy=0.45, sz=4.0))
    lamp = load_first(["/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_TwinArmLamp"])
    if lamp:
        hism_group(world, "EXP01_Lamps", "EXP01/Sector/Street",
                   {("lamp", ""): (lamp, {}, [xf(p["enu"][0], p["enu"][1], p["z"], p["yaw_unreal_deg"]) for p in L["lamps"]])}, cull=60000)
        for p in L["lamps"]:
            col.append(xf(p["enu"][0], p["enu"][1], p["z"], 0.0, lz=3.0, sx=0.3, sy=0.3, sz=6.0))
    # one hidden simple-box collision HISM for every building / wall / column / trunk / post
    holder, _ = hism_group(world, "EXP01_SimpleCollision", "EXP01/Sector/Collision", {("cube", ""): (cube, {}, col)}, collision=True, cull=0)
    for c in holder.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
        c.set_visibility(False, True)
        c.set_hidden_in_game(True, True)
        c.set_editor_property("cast_shadow", False)
    stats["collision_boxes"] = len(col)
    log("sector buildings: %s" % dict(stats))
    return dict(stats)


# ------------------------------------------------------------------ reused corridor content around the sector
def chunk_origin(c):
    _, a, b = c.split("_"); ix = int(a[1:]) * (1 if a[0] == "p" else -1); iy = int(b[1:]) * (1 if b[0] == "p" else -1)
    return ix * 252.0 + 126.0, iy * 252.0 + 126.0


def build_context(world):
    out = {}
    n = 0
    U, V, V0 = L["frame"]["u"], L["frame"]["v"], L["frame"]["V0"]
    def in_sector(e, nn):
        u = (e - O[0]) * U[0] + (nn - O[1]) * U[1]; v = (e - O[0]) * V[0] + (nn - O[1]) * V[1]
        return -201.0 <= u <= 201.0 and V0 - 0.5 <= v <= V0 + 401.0
    # border road chunks: their verge/skirt layers follow the ORIGINAL terrain and poke through the levelled sector,
    # so they get a clipped copy (triangles inside the sector removed) in the sector folder; the FreeRoam assets are untouched
    if str(WC / "m35") not in sys.path:
        sys.path.insert(0, str(WC / "m35"))
    import build_freeroam_ue as FR
    rm = {k: load_first(v) for k, v in {
        "asphalt": [ENV + "/MI_Env_Asphalt"], "marking": [ENV + "/MI_Env_RoadMarking"], "kerb": [ENV + "/MI_Env_Kerb"],
        "kerb_bw": [SUK + "/MI_Realism_Kerb_BW", ENV + "/MI_Env_Kerb"], "pave": [ENV + "/MI_Env_Pavement"],
        "foot": [ENV + "/MI_Env_Footpath"], "soil": [ENV + "/MI_Env_Soil"]}.items()}
    road_mats = {"asphalt": rm["asphalt"], "bridge_deck": rm["asphalt"], "marking": rm["marking"], "kerb": rm["kerb"],
                 "pavement": rm["pave"], "median_kerb": rm["kerb_bw"], "median_cap": rm["pave"], "footpath": rm["foot"],
                 "cycleway": rm["foot"], "visual_skirt": rm["soil"], "bridge_parapet": rm["kerb"], "bridge_pier": rm["pave"],
                 "retaining_wall": rm["pave"]}
    clipped = []
    for c in L["chunks"]["visual"]:
        sm = None
        cj = json.loads((CORR / "visual_chunks" / (c + ".json")).read_text(encoding="utf-8"))
        hit = 0
        for ln, ld in cj["layers"].items():
            if not ld or not ld.get("t"):
                continue
            lox, loy = ld.get("origin", cj["meta"]["origin_enu_m"])
            keep_t = []
            for t in ld["t"]:
                ce = sum(ld["v"][k][0] for k in t) / 3 + lox; cn = sum(ld["v"][k][1] for k in t) / 3 + loy
                if in_sector(ce, cn):
                    hit += 1
                else:
                    keep_t.append(t)
            ld["t"] = keep_t
        if hit:
            path = "%s/ClippedRoads/SM_EXP01Vis_%s" % (SECDIR, c)
            if eal.does_asset_exist(path):
                eal.delete_asset(path)
            sm = FR._build_visual_chunk(cj, path, road_mats)
            clipped.append((c, hit))
        if sm is None:
            sm = load_first(["%s/Vis/SM_CorrVis_%s" % (FR_MESH, c)])
        if sm is None:
            warn("visual chunk mesh missing " + c); continue
        ox, oy = chunk_origin(c)
        a = eas.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label("EXP01_RoadVis_" + c); a.set_folder_path("EXP01/Highway/Visual")
        a.set_editor_property("is_spatially_loaded", True); a.set_editor_property("runtime_grid", "TerrainRoadGrid")
        a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        n += 1
    out["road_visual_chunks"] = n
    out["road_visual_chunks_clipped_at_sector"] = clipped
    n = 0
    for c in L["chunks"]["collision"]:
        sm = load_first(["%s/Col/SM_CorrCol_%s" % (FR_MESH, c)])
        if sm is None:
            warn("collision chunk mesh missing " + c); continue
        ox, oy = chunk_origin(c)
        a = eas.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label("EXP01_RoadCol_" + c); a.set_folder_path("EXP01/Highway/Collision")
        a.set_editor_property("is_spatially_loaded", False)      # main highway collision persistent (EXP-01 rule)
        a.static_mesh_component.set_visibility(False, True); a.static_mesh_component.set_hidden_in_game(True, True)
        a.static_mesh_component.set_collision_profile_name("BlockAll")
        n += 1
    out["road_collision_chunks"] = n
    # roadside props from the corridor, minus anything inside the sector or under the entrance ramp
    U, V, V0 = L["frame"]["u"], L["frame"]["v"], L["frame"]["V0"]
    def uv(e, nn): return ((e - O[0]) * U[0] + (nn - O[1]) * U[1], (e - O[0]) * V[0] + (nn - O[1]) * V[1])
    cache = {}; props_n = 0; dropped = 0
    for c in L["chunks"]["foliage"]:
        fd = json.loads((CORR / "foliage_chunks" / (c + ".json")).read_text(encoding="utf-8"))
        by = defaultdict(list)
        for p in fd.get("props") or []:
            u, v = uv(p["x"], p["y"])
            if (-201 <= u <= 201 and V0 - 1 <= v <= V0 + 401) or (-8 <= u <= 8 and -5 <= v <= V0 + 18):
                dropped += 1; continue
            by[p["mesh"]].append(p)
        if not by:
            continue
        groups = {}
        for mp, plist in by.items():
            if mp not in cache:
                cache[mp] = load_first([mp])
            if cache[mp] is None:
                continue
            xs = []
            for p in plist:
                sc = list(p.get("scale", [1.0, 1.0, 1.0]))
                if "SM_straightRoadBlocker" in mp:
                    sc = [sc[0] * 0.95, sc[1] * 0.55, sc[2] * 0.28]
                xs.append(unreal.Transform(unreal.Vector(p["x"] * M, -p["y"] * M, p["z"] * M), unreal.Rotator(0.0, 0.0, -float(p.get("yaw_deg", 0.0))),
                                           unreal.Vector(sc[0], sc[1], sc[2])))
            groups[(mp, "")] = (cache[mp], {}, xs)
        _, k = hism_group(world, "EXP01_Props_" + c, "EXP01/Highway/Props", groups, cull=42000, spatial=True, grid="FoliageGrid")
        props_n += k
    out["roadside_props"] = props_n; out["roadside_props_dropped_in_sector"] = dropped
    # real buildings around (oriented boxes, as in FreeRoam), grouped per 256 m chunk
    cube = load_first(["/Engine/BasicShapes/Cube"])
    bm = {"com": MAT["Brick"], "ind": MAT["Frame"], "res": MAT["Plaster"]}
    per = defaultdict(lambda: defaultdict(list))
    for b in L["context_buildings"]:
        cls = (b.get("cls") or "residential").lower()
        k = "com" if cls in ("commercial", "retail", "institutional", "education") else ("ind" if cls == "industrial" else "res")
        h = max(4.0, min(42.0, float(b.get("h", 10.0))))
        per[b.get("chunk", "x")][k].append(unreal.Transform(unreal.Vector(b["cx"] * M, -b["cy"] * M, (b["bz"] + h / 2) * M),
                                                            unreal.Rotator(0.0, 0.0, -float(b["yaw_enu_deg"])),
                                                            unreal.Vector(max(1.0, b["w"]), max(1.0, b["d"]), h)))
    nb = 0
    for ch, kinds in per.items():
        holder, k = hism_group(world, "EXP01_CtxBld_" + Path(ch).stem, "EXP01/Context/Buildings",
                               {(kk, ""): (cube, {0: bm.get(kk)}, xs) for kk, xs in kinds.items()}, collision=True, cull=95000, spatial=True, grid="BuildingMainGrid")
        nb += k
    out["context_buildings"] = nb
    log("context: %s" % out)
    return out


# ------------------------------------------------------------------ verification by line traces
def trace(world, a, b):
    hit = unreal.SystemLibrary.line_trace_single(world, a, b, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    t = hit.to_tuple() if hasattr(hit, "to_tuple") else None
    if not t or not t[0]:
        return None, None
    return t[4], (t[9].get_actor_label() if t[9] else None)


def verify(world):
    res = {"road_down": [0, 0], "entrance_down": [0, 0], "bay_body": [0, 0], "house_body": [0, 0], "start_down": [0, 0]}
    fails = []
    for q in L["road_quads"]:
        e = sum(p[0] for p in q) / 4; n = sum(p[1] for p in q) / 4; z = sum(p[2] for p in q) / 4
        p, who = trace(world, loc_enu(e, n, z + 3), loc_enu(e, n, z - 3))
        ok = p is not None and abs(p.z / M - z) < 0.12
        res["road_down"][0 if ok else 1] += 1
        if not ok: fails.append(("road", round(e, 1), round(n, 1), who))
    for s in L["entrance"]:
        e = (s["l"][0] + s["r"][0]) / 2; n = (s["l"][1] + s["r"][1]) / 2
        p, who = trace(world, loc_enu(e, n, s["z"] + 3), loc_enu(e, n, s["z"] - 3))
        ok = p is not None and abs(p.z / M - s["z"]) < 0.12
        res["entrance_down"][0 if ok else 1] += 1
        if not ok: fails.append(("entrance", round(e, 1), round(n, 1), who, p.z / M if p else None, s["z"]))
    for b in L["bays"]:
        e, n = b["front_enu"]; yaw = b["yaw_unreal_deg"]
        ox, oy = offset(yaw, 0.0, -8.0); ix, iy = offset(yaw, 0.0, 8.0)
        a = unreal.Vector(e * M + ox, -n * M + oy, (b["z"] + 6.0) * M); c = unreal.Vector(e * M + ix, -n * M + iy, (b["z"] + 6.0) * M)
        p, who = trace(world, a, c)
        ok = p is not None
        res["bay_body"][0 if ok else 1] += 1
        if not ok: fails.append(("bay", b["u"], b["variant"]))
    for h in L["houses"]:
        e, n = h["front_enu"]; yaw = h["yaw_unreal_deg"]
        ox, oy = offset(yaw, 0.0, -4.0); ix, iy = offset(yaw, 0.0, 7.0)
        p, who = trace(world, unreal.Vector(e * M + ox, -n * M + oy, (h["z"] + 2.0) * M), unreal.Vector(e * M + ix, -n * M + iy, (h["z"] + 2.0) * M))
        ok = p is not None
        res["house_body"][0 if ok else 1] += 1
        if not ok: fails.append(("house", e, n))
    for tag, s in L["player_starts"].items():
        p, who = trace(world, loc_enu(s["enu"][0], s["enu"][1], s["z"] + 3), loc_enu(s["enu"][0], s["enu"][1], s["z"] - 3))
        ok = p is not None
        res["start_down"][0 if ok else 1] += 1
        if not ok: fails.append(("start", tag))
    log("verify (ok, fail): %s" % res)
    return res, fails[:60]


# ------------------------------------------------------------------ main
def main():
    t0 = time.time()
    build_kit()
    if eal.does_asset_exist(MAP_SRC):
        eal.delete_asset(MAP_SRC)
    if not les.new_level_from_template(MAP_SRC, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("Failed creating " + MAP_SRC)
    for a in list(eas.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            eas.destroy_actor(a)
        else:
            try:
                a.set_editor_property("is_spatially_loaded", False)
            except Exception:
                pass
            if isinstance(a, unreal.DirectionalLight):
                a.set_actor_rotation(unreal.Rotator(0.0, -42.0, -110.0), False)   # sun from the SE: lights the highway-facing market row
                a.light_component.set_editor_property("intensity", 10.5)
    world = ues.get_editor_world()

    mi_ls = load_first(["/Game/Tricity_UT/RoadLab/Materials/MI_RoadLabLandscape_4L", ENV + "/MI_TricityLandscape_Master"])
    layer_infos = []
    ldir = "/Game/Tricity_UT/RoadLab/Materials/Layers"
    if eal.does_directory_exist(ldir):
        by = {}
        for ap in eal.list_assets(ldir, recursive=False):
            a = unreal.load_asset(ap)
            if isinstance(a, unreal.LandscapeLayerInfoObject):
                by[str(a.get_editor_property("layer_name"))] = a
        layer_infos = [by[n] for n in ("Grass", "Soil", "UrbanGround", "RockShore") if n in by]
    ls = tlib.import_landscape_from_manifest(world, str(WC / L["terrain"]["manifest"]), mi_ls, layer_infos, "EXP01_Landscape", False)
    if not ls:
        raise RuntimeError("landscape import failed")
    ls.set_folder_path("EXP01/Terrain"); ls.set_editor_property("is_spatially_loaded", True); ls.set_editor_property("runtime_grid", "TerrainRoadGrid")
    log("landscape: %d verts/side, crop %s" % (L["terrain"]["verts"], L["terrain"]["crop_enu"]))

    ctx = build_context(world)
    build_sector_ground(world)
    stats = build_sector_buildings(world)

    # player starts on Purv Marg, sector-side carriageway, heading NE towards the sector / Tribune Chowk
    for tag, s in L["player_starts"].items():
        ps = eas.spawn_actor_from_class(unreal.PlayerStart, loc_enu(s["enu"][0], s["enu"][1], s["z"] + 1.2), unreal.Rotator(0.0, 0.0, -s["heading_enu_deg"]))
        ps.set_actor_label("EXP01_Start_" + tag); ps.set_folder_path("EXP01/Gameplay")
        ps.set_editor_property("is_spatially_loaded", False); ps.set_editor_property("player_start_tag", tag)
    # boundary walls inside the crop so the car cannot leave the experiment area
    cube = load_first(["/Engine/BasicShapes/Cube"])
    e0, n0, e1, n1 = L["terrain"]["crop_enu"]
    e0 += 15; n0 += 15; e1 -= 15; n1 -= 15
    for nm, cx, cy, sx, sy in (("N", (e0 + e1) / 2, n1, e1 - e0, 4.0), ("S", (e0 + e1) / 2, n0, e1 - e0, 4.0),
                               ("E", e1, (n0 + n1) / 2, 4.0, n1 - n0), ("W", e0, (n0 + n1) / 2, 4.0, n1 - n0)):
        w = eas.spawn_actor_from_object(cube, unreal.Vector(cx * M, -cy * M, 100.0 * M), unreal.Rotator())
        w.set_actor_scale3d(unreal.Vector(sx, sy, 400.0)); w.set_actor_label("EXP01_BoundaryWall_" + nm)
        w.set_folder_path("EXP01/Gameplay"); w.set_editor_property("is_spatially_loaded", False)
        w.set_actor_hidden_in_game(True); w.static_mesh_component.set_collision_profile_name("BlockAll")

    # game mode: M35 arcade car + GPS controller, default start on the highway
    gm_path = MAP_DIR + "/BP_EXP01GameMode"
    if eal.does_asset_exist(gm_path):
        gm_bp = unreal.load_asset(gm_path)
    else:
        f = unreal.BlueprintFactory(); f.set_editor_property("parent_class", unreal.TricityM35GameMode)
        gm_bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset("BP_EXP01GameMode", MAP_DIR, unreal.Blueprint, f)
    cdo = unreal.get_default_object(gm_bp.generated_class())
    cdo.set_editor_property("default_pawn_class", unreal.load_asset("/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn").generated_class())
    cdo.set_editor_property("player_controller_class", unreal.TricityMultiplayerPlayerController)
    cdo.set_editor_property("default_start_tag", "EXP01_Highway")
    imc = load_first(["/Game/VehicleTemplate/Input/IMC_Default"])
    if imc:
        cdo.set_editor_property("vehicle_input_context", imc)
    unreal.BlueprintEditorLibrary.compile_blueprint(gm_bp)
    eal.save_loaded_asset(gm_bp)
    world.get_world_settings().set_editor_property("default_game_mode", gm_bp.generated_class())

    les.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    ver, fails = verify(world)
    out = {"schema": "tricity-exp01-phase1-build-v1", "ue_version": "5.3.2", "map_src": MAP_SRC, "kit_dir": MODDIR, "sector_dir": SECDIR,
           "kit_modules": sorted(KITMESH.keys()), "layout_counts": L["counts"], "context": ctx, "sector": stats,
           "verify_ok_fail": ver, "verify_failures": fails, "warnings": WARN, "log": LOG, "elapsed_s": round(time.time() - t0, 1)}
    REPORT.write_text(json.dumps(out, indent=1), encoding="utf-8")
    log("DONE: %s in %.1fs (warnings %d)" % (MAP_SRC, time.time() - t0, len(WARN)))


if __name__ == "__main__":
    if les.is_in_play_in_editor():
        raise RuntimeError("refusing to build during PIE")
    main()
