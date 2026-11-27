"""READ-ONLY Unreal inspection for the Spatial Mathematics audit (UE 5.3, editor Python).

Run headless (editor closed):
  UnrealEditor-Cmd.exe amityhorror.uproject -ExecutePythonScript=".../ue_readonly_dump.py" -unattended -nosplash -nullrhi

What it does
  1. Opens /Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGLab and lists actor transforms/bounds (PG_001 placement).
  2. Opens /Game/Tricity_UT/MasterWorld/Tricity_Master, loads every World Partition actor IN MEMORY,
     and records label, class, tags, transform, mesh-local bounds and world bounds of every actor.
  3. Measures PG_001 static meshes and the Manny/Quinn skeletal meshes (vertex-exact via GeometryScript).
  4. Creates an UNSAVED transient blank map and spawns the player pawn there to read capsule, camera,
     spring arm, movement and bone positions.
It NEVER saves any package. Output: ../raw/ue_dump.json and ../raw/ue_skeletal_vertices.json
"""
import json
import os
import traceback
from pathlib import Path

import unreal

OUT = Path(__file__).resolve().parent.parent / "raw"
OUT.mkdir(parents=True, exist_ok=True)
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
LOG = []


def log(m):
    LOG.append(str(m))
    unreal.log("[SpatialAudit] " + str(m))


def v3(v):
    return [round(v.x, 4), round(v.y, 4), round(v.z, 4)]


def rot(r):
    return {"pitch": round(r.pitch, 5), "yaw": round(r.yaw, 5), "roll": round(r.roll, 5)}


def safe(fn, default=None):
    try:
        return fn()
    except Exception as exc:  # noqa
        return default if default is not None else "ERR: {}".format(exc)


def prop(obj, name):
    return safe(lambda: obj.get_editor_property(name), None)


def bounds_of_mesh(sm):
    b = sm.get_bounds()
    return {"origin": v3(b.origin), "box_extent": v3(b.box_extent), "sphere_radius": round(b.sphere_radius, 4)}


def actor_record(a, with_mesh=True):
    rec = {"label": a.get_actor_label(), "name": a.get_name(), "class": a.get_class().get_name(),
           "tags": [str(t) for t in (prop(a, "tags") or [])],
           "location": v3(a.get_actor_location()), "rotation": rot(a.get_actor_rotation()),
           "scale": v3(a.get_actor_scale3d()), "folder": str(a.get_folder_path())}
    o, e = a.get_actor_bounds(False)
    rec["world_aabb"] = {"origin": v3(o), "extent": v3(e)}
    if with_mesh and isinstance(a, unreal.StaticMeshActor):
        c = a.static_mesh_component
        sm = c.static_mesh
        rec["mesh"] = sm.get_path_name() if sm else None
        rec["mesh_local_bounds"] = bounds_of_mesh(sm) if sm else None
        rec["component_rel_location"] = v3(c.get_editor_property("relative_location"))
        rec["component_rel_rotation"] = rot(c.get_editor_property("relative_rotation"))
        rec["component_rel_scale"] = v3(c.get_editor_property("relative_scale3d"))
        rec["component_world_scale"] = v3(c.get_world_scale())
        rec["collision"] = str(c.get_collision_enabled())
    return rec


# ------------------------------------------------------------------ geometry-script helpers
def dyn_from_static(sm):
    dm = unreal.DynamicMesh()
    opts = unreal.GeometryScriptCopyMeshFromAssetOptions()
    lod = unreal.GeometryScriptMeshReadLOD()
    res = unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(sm, dm, opts, lod)
    return res[0] if isinstance(res, (tuple, list)) else dm


def dyn_from_skeletal(sk):
    dm = unreal.DynamicMesh()
    opts = unreal.GeometryScriptCopyMeshFromAssetOptions()
    lod = unreal.GeometryScriptMeshReadLOD()
    res = unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(sk, dm, opts, lod)
    return res[0] if isinstance(res, (tuple, list)) else dm


def vertex_positions(dm):
    res = unreal.GeometryScript_MeshQueries.get_all_vertex_positions(dm, False)
    vl = res[0] if isinstance(res, (tuple, list)) else res
    arr = unreal.GeometryScript_ListUtilities.convert_vector_list_to_array(vl)
    if isinstance(arr, (tuple, list)) and arr and not isinstance(arr[0], unreal.Vector):
        arr = arr[0]
    return [(p.x, p.y, p.z) for p in arr]


def vert_bbox(pts):
    xs, ys, zs = zip(*pts)
    return {"min": [round(min(xs), 4), round(min(ys), 4), round(min(zs), 4)],
            "max": [round(max(xs), 4), round(max(ys), 4), round(max(zs), 4)], "count": len(pts)}


# ------------------------------------------------------------------ 1. PG lab
def dump_pg_lab(out):
    path = "/Game/Tricity_UT/Buildings/PG/Maps/Tricity_PGLab"
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        out["pg_lab"] = "missing"
        return
    level_sub.load_level(path)
    out["pg_lab"] = [actor_record(a) for a in actors_sub.get_all_level_actors()]
    log("PG lab actors: {}".format(len(out["pg_lab"])))


def dump_pg_meshes(out):
    res = {}
    for name in ("SM_PG001_Exterior", "SM_PG001_Site", "SM_PG001_Interior"):
        p = "/Game/Tricity_UT/Buildings/PG/PG_001/" + name
        sm = unreal.load_asset(p)
        if sm is None:
            res[name] = "missing"
            continue
        r = {"bounds": bounds_of_mesh(sm), "lods": safe(lambda: sm.get_num_lods())}
        try:
            pts = vertex_positions(dyn_from_static(sm))
            r["vertex_bbox_cm"] = vert_bbox(pts)
            # ground-level vertices (z < 60 cm) bbox, for footprint at plinth level
            low = [p for p in pts if p[2] < 60.0]
            if low:
                r["vertex_bbox_below_60cm"] = vert_bbox(low)
            # vertices between 100 cm and 900 cm (main walls, excludes ground site/terrace)
            mid = [p for p in pts if 100.0 < p[2] < 900.0]
            if mid:
                r["vertex_bbox_100_900cm"] = vert_bbox(mid)
        except Exception as exc:
            r["vertex_error"] = str(exc)
        res[name] = r
    out["pg_001_meshes"] = res


# ------------------------------------------------------------------ 2. Tricity_Master
def dump_master(out):
    path = "/Game/Tricity_UT/MasterWorld/Tricity_Master"
    level_sub.load_level(path)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    descs = []
    try:
        ds = unreal.WorldPartitionBlueprintLibrary.get_actor_descs()
        for d in ds:
            rec = {"label": str(d.label), "class": str(d.native_class) if hasattr(d, "native_class") else str(prop(d, "class"))}
            b = safe(lambda: d.bounds, None)
            if b is not None and not isinstance(b, str):
                rec["bounds_min"] = v3(b.min)
                rec["bounds_max"] = v3(b.max)
            rec["spatially_loaded"] = safe(lambda: bool(d.is_spatially_loaded), None)
            descs.append(rec)
        guids = [d.guid for d in ds]
        if guids:
            unreal.WorldPartitionBlueprintLibrary.load_actors(guids)
        log("WP actor descs: {}".format(len(descs)))
    except Exception as exc:
        log("WP load failed: {}".format(exc))
    out["master_actor_descs"] = descs
    ws = world.get_world_settings()
    out["master_world_settings"] = {
        "game_mode_override": str(prop(ws, "default_game_mode")),
        "world_to_meters": prop(ws, "world_to_meters"),
        "kill_z": prop(ws, "kill_z"),
        "enable_world_bounds_checks": prop(ws, "enable_world_bounds_checks"),
    }
    recs = []
    for a in actors_sub.get_all_level_actors():
        try:
            recs.append(actor_record(a))
        except Exception as exc:
            recs.append({"label": safe(lambda: a.get_actor_label()), "error": str(exc)})
    out["master_actors"] = recs
    log("master actors dumped: {}".format(len(recs)))


# ------------------------------------------------------------------ 3. player
def class_of(path):
    return unreal.EditorAssetLibrary.load_blueprint_class(path)


def game_modes(out):
    gm = {}
    for p in ("/Game/ThirdPerson/Blueprints/BP_ThirdPersonGameMode", "/Game/Tricity_UT/Simulation/BP_TricityLabGameMode",
              "/Game/FirstPerson/Blueprints/BP_FirstPersonGameMode"):
        try:
            cls = class_of(p)
            cdo = unreal.get_default_object(cls)
            gm[p] = {"default_pawn_class": str(prop(cdo, "default_pawn_class")),
                     "player_controller_class": str(prop(cdo, "player_controller_class"))}
        except Exception as exc:
            gm[p] = "ERR {}".format(exc)
    out["game_modes"] = gm


BONES = ["root", "pelvis", "spine_01", "spine_03", "spine_05", "neck_01", "neck_02", "head", "clavicle_l", "clavicle_r",
         "upperarm_l", "upperarm_r", "lowerarm_l", "lowerarm_r", "hand_l", "hand_r", "thigh_l", "thigh_r",
         "calf_l", "calf_r", "foot_l", "foot_r", "ball_l", "ball_r"]


def measure_character(cls_path, mesh_override=None):
    cls = class_of(cls_path)
    a = actors_sub.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator())
    r = {"class": cls_path, "actor_scale": v3(a.get_actor_scale3d()), "actor_location": v3(a.get_actor_location())}
    cap = a.capsule_component
    r["capsule"] = {"unscaled_radius": cap.get_unscaled_capsule_radius(),
                    "unscaled_half_height": cap.get_unscaled_capsule_half_height(),
                    "scaled_radius": cap.get_scaled_capsule_radius(),
                    "scaled_half_height": cap.get_scaled_capsule_half_height(),
                    "world_scale": v3(cap.get_world_scale())}
    r["base_eye_height"] = prop(a, "base_eye_height")
    r["crouched_eye_height"] = prop(a, "crouched_eye_height")
    mesh = a.mesh
    if mesh_override:
        mesh.set_skeletal_mesh_asset(unreal.load_asset(mesh_override)) if hasattr(mesh, "set_skeletal_mesh_asset") \
            else mesh.set_skeletal_mesh(unreal.load_asset(mesh_override))
    sk = prop(mesh, "skeletal_mesh_asset") or prop(mesh, "skinned_asset") or prop(mesh, "skeletal_mesh")
    r["mesh_asset"] = sk.get_path_name() if sk else None
    r["mesh_component"] = {"relative_location": v3(prop(mesh, "relative_location")),
                           "relative_rotation": rot(prop(mesh, "relative_rotation")),
                           "relative_scale": v3(prop(mesh, "relative_scale3d")),
                           "world_scale": v3(mesh.get_world_scale()),
                           "world_location": v3(mesh.get_world_location())}
    o, e = a.get_actor_bounds(False)
    r["actor_world_aabb"] = {"origin": v3(o), "extent": v3(e)}
    bones = {}
    for b in BONES:
        try:
            bones[b] = v3(mesh.get_socket_location(b))
        except Exception:
            pass
    r["bone_world_locations_ref_pose"] = bones
    r["num_bones"] = safe(lambda: mesh.get_num_bones())
    mv = a.character_movement
    keys = ["max_walk_speed", "max_walk_speed_crouched", "max_acceleration", "braking_deceleration_walking",
            "ground_friction", "max_step_height", "walkable_floor_angle", "walkable_floor_z", "jump_z_velocity",
            "air_control", "gravity_scale", "rotation_rate", "orient_rotation_to_movement",
            "use_controller_desired_rotation", "crouched_half_height", "perch_radius_threshold",
            "perch_additional_height", "can_walk_off_ledges", "min_analog_walk_speed", "max_swim_speed",
            "max_fly_speed", "braking_friction_factor", "use_separate_braking_friction"]
    r["movement"] = {}
    for k in keys:
        val = prop(mv, k)
        if isinstance(val, unreal.Rotator):
            val = rot(val)
        elif val is not None and not isinstance(val, (int, float, bool, str)):
            val = str(val)
        r["movement"][k] = val
    nav = prop(mv, "nav_agent_props")
    if nav is not None:
        r["movement"]["nav_agent_radius"] = prop(nav, "agent_radius")
        r["movement"]["nav_agent_height"] = prop(nav, "agent_height")
        r["movement"]["nav_agent_step_height"] = prop(nav, "agent_step_height")
    r["use_controller_rotation_yaw"] = prop(a, "use_controller_rotation_yaw")
    arms = []
    for c in a.get_components_by_class(unreal.SpringArmComponent):
        arms.append({"name": c.get_name(), "target_arm_length": prop(c, "target_arm_length"),
                     "socket_offset": v3(prop(c, "socket_offset")), "target_offset": v3(prop(c, "target_offset")),
                     "relative_location": v3(prop(c, "relative_location")),
                     "world_location": v3(c.get_world_location()),
                     "use_pawn_control_rotation": prop(c, "use_pawn_control_rotation"),
                     "do_collision_test": prop(c, "do_collision_test"), "probe_size": prop(c, "probe_size"),
                     "enable_camera_lag": prop(c, "enable_camera_lag")})
    r["spring_arms"] = arms
    cams = []
    for c in a.get_components_by_class(unreal.CameraComponent):
        cams.append({"name": c.get_name(), "field_of_view": prop(c, "field_of_view"),
                     "aspect_ratio": prop(c, "aspect_ratio"),
                     "constrain_aspect_ratio": prop(c, "constrain_aspect_ratio"),
                     "relative_location": v3(prop(c, "relative_location")),
                     "relative_rotation": rot(prop(c, "relative_rotation")),
                     "world_location_unextended": v3(c.get_world_location()),
                     "use_pawn_control_rotation": prop(c, "use_pawn_control_rotation"),
                     "attach_parent": safe(lambda: c.get_attach_parent().get_name())})
    r["cameras"] = cams
    actors_sub.destroy_actor(a)
    return r


def skeletal_meshes(out, verts_out):
    res = {}
    for name in ("SKM_Manny", "SKM_Quinn", "SKM_Manny_Simple", "SKM_Quinn_Simple"):
        p = "/Game/Characters/Mannequins/Meshes/" + name
        sk = unreal.load_asset(p)
        if sk is None:
            res[name] = "missing"
            continue
        r = {}
        b = sk.get_bounds()
        r["asset_bounds"] = {"origin": v3(b.origin), "box_extent": v3(b.box_extent)}
        ib = safe(lambda: sk.get_imported_bounds(), None)
        if ib is not None and not isinstance(ib, str):
            r["imported_bounds"] = {"origin": v3(ib.origin), "box_extent": v3(ib.box_extent)}
        r["physics_asset"] = safe(lambda: prop(sk, "physics_asset").get_path_name())
        try:
            pts = vertex_positions(dyn_from_skeletal(sk))
            r["vertex_bbox_cm"] = vert_bbox(pts)
            if name in ("SKM_Manny", "SKM_Quinn"):
                verts_out[name] = [[round(x, 2), round(y, 2), round(z, 2)] for x, y, z in pts]
        except Exception as exc:
            r["vertex_error"] = str(exc) + " " + traceback.format_exc()[-400:]
        res[name] = r
    out["skeletal_meshes"] = res


def dump_player(out):
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)      # transient, never saved
    game_modes(out)
    chars = {}
    for label, cls, mesh in (("BP_ThirdPersonCharacter_default", "/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter", None),
                             ("BP_ThirdPersonCharacter_as_Manny", "/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter",
                              "/Game/Characters/Mannequins/Meshes/SKM_Manny"),
                             ("BP_ThirdPersonCharacter_as_Quinn", "/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter",
                              "/Game/Characters/Mannequins/Meshes/SKM_Quinn"),
                             ("BP_FirstPersonCharacter_default", "/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter", None)):
        try:
            chars[label] = measure_character(cls, mesh)
        except Exception as exc:
            chars[label] = "ERR {} {}".format(exc, traceback.format_exc()[-600:])
    out["characters"] = chars


def main():
    out = {"engine": unreal.SystemLibrary.get_engine_version(), "saved_anything": False}
    verts = {}
    for step in (dump_pg_lab, dump_pg_meshes, dump_master, dump_player):
        try:
            step(out)
        except Exception as exc:
            log("STEP {} FAILED: {}\n{}".format(step.__name__, exc, traceback.format_exc()))
    try:
        skeletal_meshes(out, verts)
    except Exception as exc:
        log("skeletal FAILED {}".format(exc))
    out["log"] = LOG
    (OUT / "ue_dump.json").write_text(json.dumps(out, indent=1, default=str), encoding="utf-8")
    (OUT / "ue_skeletal_vertices.json").write_text(json.dumps(verts), encoding="utf-8")
    log("WROTE " + str(OUT / "ue_dump.json"))


if __name__ == "__main__":
    try:
        main()
    finally:
        unreal.SystemLibrary.quit_editor()
