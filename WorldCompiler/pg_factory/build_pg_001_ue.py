"""Build PG_001 inside Unreal (UE 5.3, editor Python). Non-destructive: touches only /Game/Tricity_UT/Buildings/PG.

  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "D:/uegame/amityhorror/amityhorror.uproject"
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/pg_factory/build_pg_001_ue.py" -unattended -nosplash -noxgeshadercompile

Steps (env PG_STEPS, default "materials,kit,groups,maps,manifest"):
  materials  temporary colour material instances (one per PBR slot, swapped for real PBR later, geometry untouched)
  kit        reusable kit meshes /Kit/<Category>/SM_PG_* (with LODs where defined) + door / gate leaf meshes
  groups     SM_PG001_Exterior (LOD0..LOD3, screen-size transitions), SM_PG001_Site (LOD0..2), SM_PG001_Interior
  maps       PG001_Interior (streamed interior level) and Tricity_PGLab (hero lab); scale labs when PG_SCALE=1
  manifest   machine-readable registries in WorldCompiler/design/PGFactory/manifests
Requires the amityhorror C++ classes TricityBuildingInterior / TricityPropInstancer for streaming + instancing;
without them it falls back to plain actors and says so in the log (rerun after compiling).
"""
import importlib
import json
import math
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pg_geom  # noqa: E402
import pg_001  # noqa: E402
importlib.reload(pg_geom)
importlib.reload(pg_001)
P = pg_001

ROOT = "/Game/Tricity_UT/Buildings/PG"
MATDIR, KITDIR, GRPDIR, MAPDIR = ROOT + "/Materials", ROOT + "/Kit", ROOT + "/PG_001", ROOT + "/Maps"
LAB, INTERIOR = MAPDIR + "/Tricity_PGLab", MAPDIR + "/PG001_Interior"
MANIFESTS = os.path.normpath(os.path.join(HERE, "..", "design", "PGFactory", "manifests"))
STEPS = os.environ.get("PG_STEPS", "materials,kit,groups,maps,manifest").split(",")
EXT_SCREEN = [1.0, 0.41, 0.15, 0.05]       # LOD0 < ~40 m, LOD1 < ~110 m, LOD2 < ~330 m, LOD3 beyond (70 deg FOV)
SITE_SCREEN = [1.0, 0.3, 0.08]

eal = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
ses = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
GS_E, GS_M, GS_NEW = unreal.GeometryScript_MeshEdits, unreal.GeometryScript_Materials, unreal.GeometryScript_NewAssetUtils
HAS_CPP = hasattr(unreal, "TricityPropInstancer") and hasattr(unreal, "TricityBuildingInterior")
# interior streaming (run_01: 45/60 m loaded 5-8 interiors at street level, ~150 draw calls each; 25/35 m keeps it
# to the plot you stand at plus at most one neighbour per side on 10 m plots)
INTERIOR_LOAD_CM, INTERIOR_UNLOAD_CM = 2500.0, 3500.0
FURNITURE_CULL_CM = (2000, 3000)


def set_streamer_radii(s):
    s.set_editor_property("load_radius", INTERIOR_LOAD_CM)
    s.set_editor_property("unload_radius", INTERIOR_UNLOAD_CM)
LOG = []


def log(msg):
    LOG.append(msg)
    unreal.log("[PGFactory] " + msg)


# --------------------------------------------------------------------------------------------- materials
TEMP = {  # slot: (linear rgb, roughness, metallic) -- temporary clay colours, NOT final PBR
    P.EXT: ((0.80, 0.78, 0.72), 0.85, 0.0), P.ACC: ((0.52, 0.42, 0.31), 0.85, 0.0), P.INT: ((0.86, 0.86, 0.83), 0.9, 0.0),
    P.CONC: ((0.33, 0.33, 0.31), 0.9, 0.0), P.GRAN: ((0.05, 0.045, 0.045), 0.3, 0.0), P.FLOOR: ((0.56, 0.52, 0.46), 0.3, 0.0),
    P.BATH: ((0.42, 0.58, 0.68), 0.2, 0.0), P.TERR: ((0.36, 0.32, 0.27), 0.9, 0.0), P.MSB: ((0.015, 0.015, 0.016), 0.45, 0.6),
    P.STEEL: ((0.55, 0.56, 0.58), 0.35, 1.0), P.ALU: ((0.7, 0.7, 0.72), 0.3, 1.0), P.GLASS: ((0.03, 0.045, 0.055), 0.05, 0.4),
    P.WOOD: ((0.22, 0.10, 0.04), 0.5, 0.0), P.PLB: ((0.012, 0.012, 0.012), 0.45, 0.0), P.PLW: ((0.74, 0.74, 0.72), 0.4, 0.0),
    P.CER: ((0.9, 0.9, 0.9), 0.1, 0.0), P.PAVER: ((0.28, 0.24, 0.21), 0.9, 0.0), P.SIGN: ((0.55, 0.04, 0.03), 0.5, 0.0),
    P.TIN: ((0.22, 0.29, 0.33), 0.45, 0.6), P.RUB: ((0.02, 0.02, 0.02), 0.9, 0.0), P.FAB: ((0.1, 0.15, 0.32), 0.95, 0.0),
    P.RED: ((0.6, 0.03, 0.03), 0.4, 0.0), P.MARK: ((0.85, 0.85, 0.8), 0.6, 0.0),
    "Asphalt": ((0.03, 0.03, 0.033), 0.92, 0.0), "Ground": ((0.17, 0.2, 0.12), 0.95, 0.0),
    "Footpath": ((0.4, 0.37, 0.33), 0.9, 0.0),
}
MI = {}


def ensure_materials():
    master_path = MATDIR + "/M_PG_Temp"
    if eal.does_asset_exist(master_path):
        master = unreal.load_asset(master_path)
    else:
        master = asset_tools.create_asset("M_PG_Temp", MATDIR, unreal.Material, unreal.MaterialFactoryNew())
        col = mel.create_material_expression(master, unreal.MaterialExpressionVectorParameter, -400, 0)
        col.set_editor_property("parameter_name", "Color")
        col.set_editor_property("default_value", unreal.LinearColor(0.7, 0.7, 0.7, 1))
        rough = mel.create_material_expression(master, unreal.MaterialExpressionScalarParameter, -400, 200)
        rough.set_editor_property("parameter_name", "Roughness")
        rough.set_editor_property("default_value", 0.8)
        metal = mel.create_material_expression(master, unreal.MaterialExpressionScalarParameter, -400, 320)
        metal.set_editor_property("parameter_name", "Metallic")
        metal.set_editor_property("default_value", 0.0)
        mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
        mel.recompile_material(master)
        eal.save_loaded_asset(master)
    for name, (rgb, r, m) in TEMP.items():
        path = "%s/MI_PG_%s" % (MATDIR, name)
        if eal.does_asset_exist(path):
            mi = unreal.load_asset(path)
        else:
            mi = asset_tools.create_asset("MI_PG_" + name, MATDIR, unreal.MaterialInstanceConstant,
                                          unreal.MaterialInstanceConstantFactoryNew())
            mi.set_editor_property("parent", master)
            mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
            mel.set_material_instance_scalar_parameter_value(mi, "Roughness", r)
            mel.set_material_instance_scalar_parameter_value(mi, "Metallic", m)
            eal.save_loaded_asset(mi)
        MI[name] = mi
    log("materials: %d temporary instances" % len(MI))


# --------------------------------------------------------------------------------------------- meshes
def ordered_mats(geo):
    used = geo.materials()
    return [m for m in P.MATERIALS + ["Asphalt", "Ground", "Footpath"] if m in used] + \
           [m for m in used if m not in P.MATERIALS and m not in ("Asphalt", "Ground", "Footpath")]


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


def make_mesh(geo, path, collision=True, lods=None, screen=None):
    mats = ordered_mats(geo)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", False)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)              # Android-compatible; explicit LOD chain instead
    opts.set_editor_property("enable_collision", collision)
    res = GS_NEW.create_new_static_mesh_asset_from_mesh(to_dynamic_mesh(geo, mats), path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        raise RuntimeError("mesh creation failed: " + path)
    sm.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=MI[m], material_slot_name=m) for m in mats])
    for i, lg in enumerate(lods or [], start=1):
        src_path = path.rsplit("/", 1)[0] + "/LODSrc/" + path.rsplit("/", 1)[1] + "_LOD%dSrc" % i
        src = make_mesh(lg, src_path, collision=False)
        ses.set_lod_from_static_mesh(sm, i, src, 0, True)
    if screen:
        ses.set_lod_screen_sizes(sm, screen)
    if collision:
        bs = sm.get_editor_property("body_setup")
        if bs is not None:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            bs.set_editor_property("double_sided_geometry", True)
        for s in range(len(mats)):
            ses.enable_section_collision(sm, True, 0, s)
    eal.save_loaded_asset(sm)
    return sm


KIT_LODS = {"Window_Alu": (0, 1, 2), "Railing_MS": (0, 1, 2), "WaterTank_1000L": (0, 1, 2), "AC_Outdoor": (0, 1, 2),
            "SolarHeater": (0, 1), "Gate_Sliding": (0, 1), "DownPipe": (0, 1), "Canopy": (0, 1), "GatePillar": (0, 1),
            "Ventilator": (0, 1), "DishAntenna": (0, 1), "ElectricPole": (0, 1)}
KIT_SCREEN = {2: [1.0, 0.25], 3: [1.0, 0.25, 0.08]}
KIT_PATHS = {}


def build_kit():
    n = 0
    for name, k in P.KIT.items():
        lods = KIT_LODS.get(name, (0,))
        geos = [P.kit_geo(name, l) for l in lods]
        path = "%s/%s/SM_PG_%s" % (KITDIR, k["category"], name)
        KIT_PATHS[name] = path
        make_mesh(geos[0], path, lods=geos[1:], screen=KIT_SCREEN.get(len(lods)))
        n += 1
    log("kit: %d reusable meshes" % n)


def leaf_mesh(d):
    p = d["params"]
    if d["kit"] == "DoorLeaf":
        name = "SM_PG_DoorLeaf_%s_%03dx%03d" % (p["style"], round(p["w"] * 100), round(p["h"] * 100))
        cat = "Doors"
    else:
        name = "SM_PG_%s_%03dx%03d" % (d["kit"], round(p["w"] * 100), round(p["h"] * 100))
        cat = "Gates"
    path = "%s/%s/Leaves/%s" % (KITDIR, cat, name)
    if path not in KIT_PATHS.values() and not eal.does_asset_exist(path):
        make_mesh(P.kit_geo(d["kit"], 0, **p), path)
    KIT_PATHS[name] = path
    return unreal.load_asset(path)


def build_groups():
    ext = [P.exterior_in_plot(l) for l in range(4)]
    make_mesh(ext[0], GRPDIR + "/SM_PG001_Exterior", lods=ext[1:], screen=EXT_SCREEN)
    site = [P.build_site(l) for l in range(3)]
    make_mesh(site[0], GRPDIR + "/SM_PG001_Site", lods=site[1:], screen=SITE_SCREEN)
    make_mesh(P.interior_in_plot(), GRPDIR + "/SM_PG001_Interior")
    g = pg_geom.Geo()
    g.box("Ground", -2000, -2000, -0.6, 2000, 2000, -0.02)
    g.box("Asphalt", -2000, -11.0, -0.4, 2000, -2.0, 0.0)
    g.box("Footpath", -2000, -2.0, -0.4, 2000, 0.0, 0.12)
    g.box("Footpath", -2000, 20.0, -0.4, 2000, 22.0, 0.12)
    for x in range(-200, 200):
        g.box(P.MARK, x * 10.0, -6.6, 0.0, x * 10.0 + 4.0, -6.4, 0.004)
    make_mesh(g, ROOT + "/Lab/SM_PG_LabGround")
    log("groups: exterior tris/LOD %s, site %s, interior %d" % ([x.tris() for x in ext], [x.tris() for x in site],
                                                                    P.interior_in_plot().tris()))


# --------------------------------------------------------------------------------------------- placement helpers
CM = 100.0


def place_mesh(sm, x, y, z, yaw=0.0, label=None, folder=None):
    a = actors.spawn_actor_from_object(sm, unreal.Vector(x * CM, y * CM, z * CM), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    if label:
        a.set_actor_label(label)
    if folder:
        a.set_folder_path(folder)
    return a


def fit_transform(sm, fit, long_mode, x, y, z, yaw):
    """Bottom-centre of the asset's bounds at (x, y, z) metres, scaled to a real-world size."""
    bb = sm.get_bounding_box()
    mn, mx = bb.min, bb.max
    sx, sy, sz = mx.x - mn.x, mx.y - mn.y, mx.z - mn.z
    kind, val = fit
    s = (val * CM / max(sx, sy, 1e-3)) if kind == "len" else (val * CM / max(sz, 1e-3))
    if long_mode == "long_y" and sx > sy:
        yaw += 90.0
    c = ((mn.x + mx.x) / 2 * s, (mn.y + mx.y) / 2 * s, mn.z * s)
    cy, syw = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    rc = (c[0] * cy - c[1] * syw, c[0] * syw + c[1] * cy, c[2])
    loc = unreal.Vector(x * CM - rc[0], y * CM - rc[1], z * CM - rc[2])
    return unreal.Transform(location=loc, rotation=unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), scale=unreal.Vector(s, s, s)), s


def find_idle_anim():
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    for a in reg.get_assets_by_path("/Game/Characters/Mannequins/Animations", recursive=True):
        n = str(a.asset_name)
        if "Idle" in n and str(a.asset_class_path.asset_name) == "AnimSequence":
            return unreal.load_asset(str(a.package_name))
    return None


def place_figure(name, x, y, z, yaw, folder, female=False, anim=None):
    mesh = unreal.load_asset("/Game/Characters/Mannequins/Meshes/" + ("SKM_Quinn" if female else "SKM_Manny"))
    a = actors.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(x * CM, y * CM, z * CM),
                                      unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    comp = a.skeletal_mesh_component
    try:
        comp.set_skeletal_mesh_asset(mesh)
    except Exception:
        comp.set_editor_property("skeletal_mesh", mesh)
    if anim:
        comp.set_editor_property("animation_mode", unreal.AnimationMode.ANIMATION_SINGLE_NODE)
        comp.set_editor_property("animation_data", unreal.SingleAnimationPlayData(anim_to_play=anim, saved_looping=True,
                                                                                    saved_playing=True))
    a.set_actor_label("PG_Scale_" + name)
    a.set_folder_path(folder)
    return a


def furniture_batches():
    """Group existing-asset furniture into instancer batches (one HISM per mesh)."""
    batches = {}
    for (key, x, y, z, yaw) in P.furniture():
        path, fit, long_mode = P.EXISTING[key]
        sm = unreal.load_asset(path)
        if sm is None:
            log("WARNING missing existing asset " + path)
            continue
        t, s = fit_transform(sm, fit, long_mode, x, y, z, yaw)
        batches.setdefault(path, (sm, []))[1].append(t)
    return batches


def spawn_instancer(batches, label, folder, cull=(0, 0)):
    if HAS_CPP:
        inst = actors.spawn_actor_from_class(unreal.TricityPropInstancer, unreal.Vector(0, 0, 0))
        out = []
        for path, (sm, ts) in batches.items():
            b = unreal.TricityPropBatch()
            b.set_editor_property("mesh", sm)
            b.set_editor_property("instances", ts)
            b.set_editor_property("cull_start", cull[0])
            b.set_editor_property("cull_end", cull[1])
            out.append(b)
        inst.set_editor_property("batches", out)
        inst.set_actor_label(label)
        inst.set_folder_path(folder)
        return 1
    n = 0
    for path, (sm, ts) in batches.items():   # fallback: plain actors (rerun after compiling the C++ classes)
        for t in ts:
            a = actors.spawn_actor_from_object(sm, t.translation, t.rotation.rotator())
            a.set_actor_scale3d(t.scale3d)
            a.set_folder_path(folder + "/Fallback")
            n += 1
    return n


def spawn_leaves(leaves, folder):
    for d in leaves:
        sm = leaf_mesh(d)
        x, y, z = d["pos"]
        place_mesh(sm, x, y, z, d["yaw"], "PG_Leaf_%s_%s" % (d["level"], d["wall"]), folder)


def spawn_lights(folder):
    # 4 ft LED batten = capsule point light (SourceLength along the light's X axis), 10 cm below the ceiling.
    # run_01: downward rect lights 5 cm under the slab left every ceiling black (no direct light, Lumen bounce
    # weak inside one merged mesh). Shadows on so 115 mm partitions do not leak light into the next room/outside.
    for i, (x, y, z) in enumerate(P.lights()):
        a = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x * CM, y * CM, z * CM - 5.0),
                                          unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
        c = a.get_component_by_class(unreal.PointLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)     # Lumen project: no baked lighting (stationary => "lighting needs rebuild")
        c.set_editor_property("intensity_units", unreal.LightUnits.LUMENS)
        c.set_editor_property("intensity", 1800.0)
        c.set_editor_property("attenuation_radius", 450.0)
        c.set_editor_property("source_radius", 2.0)
        c.set_editor_property("source_length", 120.0)
        c.set_editor_property("cast_shadows", True)
        c.set_editor_property("use_temperature", True)
        c.set_editor_property("temperature", 5600.0)
        a.set_actor_label("PG_TubeLight_%02d" % i)
        a.set_folder_path(folder)


def interior_content(folder, anim):
    """Everything that lives in the streamed interior level (plot space)."""
    place_mesh(unreal.load_asset(GRPDIR + "/SM_PG001_Interior"), 0, 0, 0, 0.0, "PG001_Interior_Shell", folder)
    n = spawn_instancer(furniture_batches(), "PG001_Furniture", folder, cull=FURNITURE_CULL_CM)
    leaves = [d for d in P.door_leaves() if d["level"] not in ("site",)]
    spawn_leaves(leaves, folder + "/Doors")
    spawn_lights(folder + "/Lights")
    for (nm, x, y, z, yaw, grp) in P.mannequins():
        if grp == "interior":
            place_figure(nm, x, y, z, yaw, folder + "/ScaleFigures", female=(nm in ("dining", "corridor_f1")), anim=anim)
    return n


def clear_template_level():
    for a in list(actors.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            actors.destroy_actor(a)
    for a in actors.get_all_level_actors():
        if isinstance(a, unreal.DirectionalLight):
            a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-42.0, yaw=62.0), False)
            c = a.light_component
            c.set_editor_property("intensity", 10.0)
            c.set_editor_property("dynamic_shadow_distance_movable_light", 25000.0)


def build_maps():
    anim = find_idle_anim()
    log("idle anim: %s" % (anim.get_path_name() if anim else "none (reference pose)"))
    level_sub.load_level("/Engine/Maps/Templates/Template_Default")   # none of our maps open while recreating them
    for m in (LAB, INTERIOR):
        if eal.does_asset_exist(m):
            eal.delete_asset(m)
    # interior level (streamed in by ATricityBuildingInterior at the building's transform)
    if not level_sub.new_level(INTERIOR):
        raise RuntimeError("cannot create " + INTERIOR)
    interior_content("PG_001/Interior", anim)
    level_sub.save_current_level()
    log("map: %s" % INTERIOR)
    # hero lab
    if not level_sub.new_level_from_template(LAB, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError("cannot create " + LAB)
    clear_template_level()
    place_mesh(unreal.load_asset(ROOT + "/Lab/SM_PG_LabGround"), 0, 0, 0, 0.0, "PG_Lab_Ground", "Lab")
    place_mesh(unreal.load_asset(GRPDIR + "/SM_PG001_Exterior"), 0, 0, 0, 0.0, "PG001_Exterior", "PG_001")
    place_mesh(unreal.load_asset(GRPDIR + "/SM_PG001_Site"), 0, 0, 0, 0.0, "PG001_Site", "PG_001")
    spawn_leaves([d for d in P.door_leaves() if d["level"] == "site"], "PG_001/Gates")
    car = actors.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(1.75 * CM, 2.75 * CM, 0.05 * CM),
                                        unreal.Rotator(roll=0.0, pitch=0.0, yaw=90.0))
    car_mesh = unreal.load_asset("/Game/Vehicles/SportsCar/SKM_SportsCar")
    try:
        car.skeletal_mesh_component.set_skeletal_mesh_asset(car_mesh)
    except Exception:
        car.skeletal_mesh_component.set_editor_property("skeletal_mesh", car_mesh)
    car.set_actor_label("PG001_ParkedCar")
    car.set_folder_path("PG_001/Parking")
    for i, (kit, x, y) in enumerate((("Scooter", 6.4, 2.6), ("Motorcycle", 7.4, 2.5), ("Scooter", 8.4, 2.6))):
        place_mesh(unreal.load_asset(KIT_PATHS.get(kit) or "%s/Vehicles/SM_PG_%s" % (KITDIR, kit)), x, y, 0.05, 8.0 * (i - 1),
                   "PG001_%s_%d" % (kit, i), "PG_001/Parking")
    for (x, y) in ((4.9, 0.55), (9.3, 4.6)):
        sm = unreal.load_asset(P.EXISTING["planter"][0])
        t, s = fit_transform(sm, P.EXISTING["planter"][1], None, x, y, 0.05, 0.0)
        a = actors.spawn_actor_from_object(sm, t.translation, t.rotation.rotator())
        a.set_actor_scale3d(t.scale3d)
        a.set_folder_path("PG_001/Site")
    for (nm, x, y, z, yaw, grp) in P.mannequins():
        if grp == "exterior":
            place_figure(nm, x, y, z, yaw, "PG_001/ScaleFigures", female=(nm == "balcony_f1"), anim=anim)
    if HAS_CPP:
        s = actors.spawn_actor_from_class(unreal.TricityBuildingInterior, unreal.Vector(0, 0, 0))
        try:
            s.set_editor_property("interior_level", unreal.load_asset(INTERIOR))
        except Exception:
            s.set_editor_property("interior_level", unreal.SoftObjectPath(INTERIOR + "." + INTERIOR.rsplit("/", 1)[1]))
        s.set_editor_property("focus_point", unreal.Vector(5.0 * CM, 12.0 * CM, 5.0 * CM))
        set_streamer_radii(s)
        s.set_actor_label("PG001_InteriorStreamer")
        s.set_folder_path("PG_001")
        log("interior streamer placed (load %.0f m / unload %.0f m)" % (INTERIOR_LOAD_CM / CM, INTERIOR_UNLOAD_CM / CM))
    else:
        log("WARNING: C++ classes not compiled yet: no interior streamer in the lab (interior only in the editor capture)")
    ps = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(5.0 * CM, -1.0 * CM, 1.2 * CM),
                                       unreal.Rotator(roll=0.0, pitch=0.0, yaw=90.0))
    ps.set_actor_label("PG_Lab_PlayerStart")
    level_sub.save_current_level()
    log("map: %s" % LAB)


SCALE_COUNTS = (10, 50, 100)


def scale_layout(n):
    """Plot transforms for n PGs: rows of 10 plots, back-to-back rows sharing a block, 12 m roads between blocks."""
    out = []
    for i in range(n):
        row, col = divmod(i, 10)
        block = row // 2
        if row % 2 == 0:
            out.append((col * 10.0, block * 52.0, 0.0))
        else:
            out.append((col * 10.0 + 10.0, block * 52.0 + 40.0, 180.0))
    return out


def build_scale_maps():
    if not HAS_CPP:
        log("WARNING: scale maps need the TricityPropInstancer / TricityBuildingInterior classes; skipped")
        return
    ext = unreal.load_asset(GRPDIR + "/SM_PG001_Exterior")
    site = unreal.load_asset(GRPDIR + "/SM_PG001_Site")
    for n in SCALE_COUNTS:
        path = "%s/Tricity_PGScale_%03d" % (MAPDIR, n)
        level_sub.load_level("/Engine/Maps/Templates/Template_Default")
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        if not level_sub.new_level_from_template(path, "/Engine/Maps/Templates/Template_Default"):
            raise RuntimeError("cannot create " + path)
        clear_template_level()
        place_mesh(unreal.load_asset(ROOT + "/Lab/SM_PG_LabGround"), 0, 0, 0, 0.0, "PG_Lab_Ground", "Lab")
        rows = (n + 9) // 10
        g = pg_geom.Geo()
        for b in range((rows + 1) // 2 + 1):
            y0 = b * 52.0 - 12.0 if b else -11.0
            if b:
                g.box("Asphalt", -20, y0, -0.4, 120, y0 + 12.0, 0.0)
        if g.parts:
            make_mesh(g, "%s/Lab/SM_PG_ScaleRoads_%03d" % (ROOT, n))
            place_mesh(unreal.load_asset("%s/Lab/SM_PG_ScaleRoads_%03d" % (ROOT, n)), 0, 0, 0, 0.0, "PG_Scale_Roads", "Lab")
        ts = [unreal.Transform(location=unreal.Vector(x * CM, y * CM, 0), rotation=unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw),
                               scale=unreal.Vector(1, 1, 1)) for (x, y, yaw) in scale_layout(n)]
        spawn_instancer({"ext": (ext, ts), "site": (site, ts)}, "PG001_x%03d_Instances" % n, "PG_Scale")
        interior = unreal.load_asset(INTERIOR)
        for i, (x, y, yaw) in enumerate(scale_layout(n)):
            s = actors.spawn_actor_from_class(unreal.TricityBuildingInterior, unreal.Vector(x * CM, y * CM, 0),
                                              unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
            s.set_editor_property("interior_level", interior)
            s.set_editor_property("focus_point", unreal.Vector(5.0 * CM, 12.0 * CM, 5.0 * CM))
            set_streamer_radii(s)
            s.set_actor_label("PG001_Interior_%03d" % i)
            s.set_folder_path("PG_Scale/Interiors")
        ps = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(5.0 * CM, -6.0 * CM, 1.2 * CM),
                                           unreal.Rotator(roll=0.0, pitch=0.0, yaw=90.0))
        ps.set_actor_label("PG_Scale_PlayerStart")
        level_sub.save_current_level()
        log("map: %s (%d PGs, HISM exterior + site, %d interior streamers)" % (path, n, n))


def write_manifests():
    os.makedirs(MANIFESTS, exist_ok=True)
    reg = P.registry()
    for r in reg:
        r["unreal_path"] = KIT_PATHS.get(r["name"][len("SM_PG_"):], "")
    groups = []
    for name, geos, screens in (("SM_PG001_Exterior", [P.exterior_in_plot(l) for l in range(4)], EXT_SCREEN),
                                ("SM_PG001_Site", [P.build_site(l) for l in range(3)], SITE_SCREEN),
                                ("SM_PG001_Interior", [P.interior_in_plot()], [1.0])):
        groups.append({"name": name, "unreal_path": GRPDIR + "/" + name, "lod_triangles": [g.tris() for g in geos],
                       "lod_screen_sizes": screens, "material_slots": ordered_mats(geos[0]),
                       "lod_material_slots": [ordered_mats(g) for g in geos]})
    leaves = P.door_leaves()
    with open(os.path.join(MANIFESTS, "pg_001_mesh_manifest.json"), "w", encoding="utf-8") as f:
        json.dump({"building": "PG_001", "units": "metres (plot space), Unreal = x100 cm", "kit": reg, "groups": groups,
                   "interactive_leaves": [{"mesh": leaf_name(d), "pos_m": d["pos"], "yaw": round(d["yaw"], 2),
                                           "level": d["level"], "wall": d["wall"]} for d in leaves],
                   "existing_asset_furniture": [{"key": k, "asset": P.EXISTING[k][0], "pos_m": (round(x, 3), round(y, 3), z),
                                                 "yaw": yaw} for (k, x, y, z, yaw) in P.furniture()],
                   "interior_lights_m": P.lights(), "scale_figures": P.mannequins()}, f, indent=1)
    with open(os.path.join(MANIFESTS, "pg_001_material_manifest.json"), "w", encoding="utf-8") as f:
        json.dump({"master": MATDIR + "/M_PG_Temp",
                   "slots": [{"slot": k, "temporary_instance": "%s/MI_PG_%s" % (MATDIR, k), "temp_linear_rgb": v[0],
                              "roughness": v[1], "metallic": v[2]} for k, v in TEMP.items()]}, f, indent=1)
    log("manifests written to " + MANIFESTS)


def leaf_name(d):
    p = d["params"]
    if d["kit"] == "DoorLeaf":
        return "SM_PG_DoorLeaf_%s_%03dx%03d" % (p["style"], round(p["w"] * 100), round(p["h"] * 100))
    return "SM_PG_%s_%03dx%03d" % (d["kit"], round(p["w"] * 100), round(p["h"] * 100))


def main():
    log("steps=%s cpp_classes=%s" % (STEPS, HAS_CPP))
    ensure_materials()
    if "kit" in STEPS:
        build_kit()
    else:
        for name, k in P.KIT.items():
            KIT_PATHS[name] = "%s/%s/SM_PG_%s" % (KITDIR, k["category"], name)
    if "groups" in STEPS:
        build_groups()
    if "maps" in STEPS:
        build_maps()
    if "scale" in STEPS:
        build_scale_maps()
    if "manifest" in STEPS:
        write_manifests()
    with open(os.path.join(MANIFESTS, "last_build_log.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(LOG))


try:
    main()
except Exception:
    import traceback
    log("FAILED\n" + traceback.format_exc())
    os.makedirs(MANIFESTS, exist_ok=True)
    with open(os.path.join(MANIFESTS, "last_build_log.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(LOG))
if os.environ.get("PG_NO_QUIT") != "1":
    unreal.SystemLibrary.quit_editor()
