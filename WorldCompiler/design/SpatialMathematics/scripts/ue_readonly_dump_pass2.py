"""READ-ONLY Unreal inspection, pass 2 (vertex-exact human and PG_001 measurements). Never saves.

  UnrealEditor-Cmd.exe amityhorror.uproject -ExecutePythonScript=".../ue_readonly_dump_pass2.py" -unattended -nosplash -nullrhi
Output: ../raw/ue_dump_pass2.json, ../raw/ue_skeletal_vertices.json
"""
import json
import traceback
from pathlib import Path

import unreal

OUT = Path(__file__).resolve().parent.parent / "raw"
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LOG = []


def log(m):
    LOG.append(str(m))
    unreal.log("[SpatialAudit2] " + str(m))


def v3(v):
    return [round(v.x, 4), round(v.y, 4), round(v.z, 4)]


def list_util_candidates():
    return [n for n in dir(unreal) if n.startswith("GeometryScript") and "List" in n]


def vertex_positions(dm):
    q = unreal.GeometryScript_MeshQueries
    res = q.get_all_vertex_positions(dm, False)
    vl = res[0] if isinstance(res, (tuple, list)) else res
    for name in list_util_candidates():
        cls = getattr(unreal, name)
        fn = getattr(cls, "convert_vector_list_to_array", None)
        if fn is None:
            continue
        try:
            arr = fn(vl)
            if isinstance(arr, tuple):
                arr = arr[0] if arr and isinstance(arr[0], (list, unreal.Array)) else arr
            pts = [(p.x, p.y, p.z) for p in arr]
            if pts:
                log("vertex list via {}.convert_vector_list_to_array".format(name))
                return pts
        except Exception as exc:
            log("list util {} failed: {}".format(name, exc))
    # fallback: per-vertex query
    n = q.get_vertex_count(dm)
    pts = []
    for i in range(n * 2 + 10):
        r = q.get_vertex_position(dm, i)
        pos, ok = (r[0], r[1]) if isinstance(r, (tuple, list)) else (r, True)
        if ok:
            pts.append((pos.x, pos.y, pos.z))
        if len(pts) >= n:
            break
    log("vertex list via per-vertex fallback ({})".format(len(pts)))
    return pts


def dyn_static(sm):
    dm = unreal.DynamicMesh()
    res = unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(
        sm, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    return res[0] if isinstance(res, (tuple, list)) else dm


def dyn_skel(sk):
    dm = unreal.DynamicMesh()
    res = unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(
        sk, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    return res[0] if isinstance(res, (tuple, list)) else dm


def bbox(pts):
    if not pts:
        return None
    xs, ys, zs = zip(*pts)
    return {"min": [round(min(xs), 3), round(min(ys), 3), round(min(zs), 3)],
            "max": [round(max(xs), 3), round(max(ys), 3), round(max(zs), 3)], "count": len(pts)}


def pg_meshes(out):
    res = {}
    for name in ("SM_PG001_Exterior", "SM_PG001_Site", "SM_PG001_Interior"):
        sm = unreal.load_asset("/Game/Tricity_UT/Buildings/PG/PG_001/" + name)
        r = {}
        try:
            dm = dyn_static(sm)
            bb = unreal.GeometryScript_MeshQueries.get_mesh_bounding_box(dm)
            r["geometryscript_bbox"] = {"min": v3(bb.min), "max": v3(bb.max)}
            pts = vertex_positions(dm)
            r["vertex_bbox"] = bbox(pts)
            bands = {}
            for lo, hi in ((0, 60), (60, 120), (100, 345), (345, 655), (655, 965), (965, 1080), (1080, 1300), (1300, 1500)):
                bands["{}-{}cm".format(lo, hi)] = bbox([p for p in pts if lo <= p[2] < hi])
            r["z_band_bboxes"] = bands
        except Exception as exc:
            r["error"] = "{} {}".format(exc, traceback.format_exc()[-500:])
        res[name] = r
    out["pg_001_meshes"] = res


def skeletal(out, verts):
    res = {}
    for path in ("/Game/Characters/Mannequin_UE4/Meshes/SK_Mannequin", "/Game/Characters/Mannequins/Meshes/SKM_Manny",
                 "/Game/Characters/Mannequins/Meshes/SKM_Quinn"):
        name = path.rsplit("/", 1)[1]
        sk = unreal.load_asset(path)
        r = {}
        if sk is None:
            res[name] = "missing"
            continue
        b = sk.get_bounds()
        r["asset_bounds"] = {"origin": v3(b.origin), "box_extent": v3(b.box_extent)}
        try:
            pts = vertex_positions(dyn_skel(sk))
            r["vertex_bbox"] = bbox(pts)
            verts[name] = [[round(x, 2), round(y, 2), round(z, 2)] for x, y, z in pts]
        except Exception as exc:
            r["error"] = "{} {}".format(exc, traceback.format_exc()[-500:])
        res[name] = r
    out["skeletal_meshes"] = res


def bones(out):
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)      # transient, never saved
    cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter")
    res = {}
    for label, mesh_path in (("SK_Mannequin_default", None), ("SKM_Manny", "/Game/Characters/Mannequins/Meshes/SKM_Manny"),
                             ("SKM_Quinn", "/Game/Characters/Mannequins/Meshes/SKM_Quinn")):
        a = actors_sub.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator())
        m = a.mesh
        if mesh_path:
            m.set_skeletal_mesh_asset(unreal.load_asset(mesh_path))
        r = {"mesh": str(m.get_editor_property("skeletal_mesh_asset").get_path_name()),
             "capsule_bottom_z": -a.capsule_component.get_scaled_capsule_half_height(),
             "mesh_world_location": v3(m.get_world_location()), "bones": {}}
        n = m.get_num_bones()
        for i in range(n):
            bn = m.get_bone_name(i)
            r["bones"][str(bn)] = v3(m.get_socket_location(bn))
        res[label] = r
        actors_sub.destroy_actor(a)
    out["character_bones_world"] = res


def main():
    out, verts = {"list_util_candidates": list_util_candidates()}, {}
    for step in (pg_meshes, lambda o: skeletal(o, verts), bones):
        try:
            step(out)
        except Exception as exc:
            log("STEP FAILED {} {}".format(exc, traceback.format_exc()))
    out["log"] = LOG
    (OUT / "ue_dump_pass2.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    (OUT / "ue_skeletal_vertices.json").write_text(json.dumps(verts), encoding="utf-8")
    log("WROTE pass2")


if __name__ == "__main__":
    try:
        main()
    finally:
        unreal.SystemLibrary.quit_editor()
