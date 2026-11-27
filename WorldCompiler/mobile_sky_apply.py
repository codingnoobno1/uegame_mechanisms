"""Mobile sky dome for Tricity_VehicleLab (and any map passed in MOBILE_SKY_MAPS).

On the mobile renderer, SkyAtmosphere is only drawn on a mesh whose material has "Is Sky" set and samples the
SkyAtmosphere nodes; without it the phone shows the red "SkyAtmosphere component needs a mesh with a material tagged
as IsSky" warning and a flat sky. This creates:
  /Game/Tricity_UT/Simulation/Sky/M_Tricity_MobileSkyDome  unlit, Is Sky, two-sided,
      emissive = SkyAtmosphereViewLuminance + SkyAtmosphereLightDiskLuminance (so it matches the desktop atmosphere)
and places one StaticMeshActor "MobileSkyDome" (/Engine/EngineSky/SM_SkySphere, scale 400 = 16.4 km radius) in each
map, with no collision / shadows / distance-field contribution. Idempotent: an existing MobileSkyDome is updated.
Backup of the map before the first run: Saved/TricityBackups/2026-11-25_mobilesky/.
"""
import os

import unreal

MAPS = [m for m in os.environ.get("MOBILE_SKY_MAPS", "/Game/Tricity_UT/Simulation/Tricity_VehicleLab").split(",") if m]
MAT_DIR, MAT_NAME = "/Game/Tricity_UT/Simulation/Sky", "M_Tricity_MobileSkyDome"
DOME_MESH = "/Engine/EngineSky/SM_SkySphere"
DOME_SCALE = 400.0
LABEL = "MobileSkyDome"

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
log = []


def note(msg):
    log.append(msg)
    unreal.log("[MobileSky] " + msg)


def ensure_material():
    path = MAT_DIR + "/" + MAT_NAME
    if eal.does_asset_exist(path):
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(MAT_NAME, MAT_DIR, unreal.Material,
                                                                      unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("is_sky", True)
    mat.set_editor_property("two_sided", True)
    lum = mel.create_material_expression(mat, unreal.MaterialExpressionSkyAtmosphereViewLuminance, -500, 0)
    disk = mel.create_material_expression(mat, unreal.MaterialExpressionSkyAtmosphereLightDiskLuminance, -500, 200)
    add = mel.create_material_expression(mat, unreal.MaterialExpressionAdd, -250, 100)
    mel.connect_material_expressions(lum, "", add, "A")
    mel.connect_material_expressions(disk, "", add, "B")
    mel.connect_material_property(add, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    note("material %s (unlit, is_sky=%s, two_sided)" % (path, mat.get_editor_property("is_sky")))
    return mat


def place_dome(map_path, mat):
    level_sub.load_level(map_path)
    dome = None
    for a in actors.get_all_level_actors():
        if a.get_actor_label() == LABEL:
            dome = a
    if dome is None:
        dome = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
        dome.set_actor_label(LABEL)
    dome.set_actor_scale3d(unreal.Vector(DOME_SCALE, DOME_SCALE, DOME_SCALE))
    dome.set_folder_path("Lighting")
    c = dome.static_mesh_component
    c.set_static_mesh(unreal.load_asset(DOME_MESH))
    c.set_material(0, mat)
    c.set_mobility(unreal.ComponentMobility.STATIC)
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    for prop, val in (("cast_shadow", False), ("affect_distance_field_lighting", False),
                      ("visible_in_ray_tracing", False), ("affect_dynamic_indirect_lighting", False)):
        try:
            c.set_editor_property(prop, val)
        except Exception as exc:
            note("could not set %s: %s" % (prop, exc))
    level_sub.save_current_level()
    note("%s: %s placed (%s x%.0f, radius %.1f km)" % (map_path, LABEL, DOME_MESH, DOME_SCALE, 40.96 * DOME_SCALE / 1000))


mat = ensure_material()
for m in MAPS:
    place_dome(m, mat)
out = os.path.join(unreal.Paths.project_saved_dir(), "TricityCaptures", "MobileSky", "apply_log.txt")
os.makedirs(os.path.dirname(out), exist_ok=True)
open(out, "w").write("\n".join(log) + "\n")
