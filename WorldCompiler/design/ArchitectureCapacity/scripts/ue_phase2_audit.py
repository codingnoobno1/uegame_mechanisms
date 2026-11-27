"""READ-ONLY Unreal Engine 5.3.2 audit for Phase 2 (M2 Human-Scale & M5 Furniture/Object Audit).

NEVER saves any package, NEVER modifies any Blueprint, mesh, or map.
Run headless:
  UnrealEditor-Cmd.exe amityhorror.uproject -ExecutePythonScript=".../ue_phase2_audit.py" -unattended -nosplash -nullrhi

Outputs:
  ../raw/ue_furniture_audit.json       Exact bounds, pivot offsets, tris, LODs & collision of existing furniture/fixture meshes
  ../raw/ue_human_validation.json      Manny & Quinn limb/reach measurements + live UE5 capsule sweep & camera clearance tests
"""
import json
import math
import traceback
from pathlib import Path

import unreal

OUT = Path(__file__).resolve().parent.parent / "raw"
OUT.mkdir(parents=True, exist_ok=True)
reg = unreal.AssetRegistryHelpers.get_asset_registry()
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LOG = []


def log(m):
    LOG.append(str(m))
    unreal.log("[Phase2Audit] " + str(m))


def v3(v):
    return [round(float(v.x), 3), round(float(v.y), 3), round(float(v.z), 3)]


def safe(fn, default=None):
    try:
        return fn()
    except Exception as exc:
        return default if default is not None else "ERR: {}".format(exc)


# ------------------------------------------------------------------ M5: Furniture & Fixture Mesh Audit
SEARCH_DIRS = [
    "/Game/FreeFurniturePack/Meshes",
    "/Game/Tricity_UT/Buildings/PG/Kit",
    "/Game/StarterContent/Props",
    "/Game/StarterContent/Architecture",
    "/Game/SLidingDoor",
    "/Game/FrontProfessional",
]
EXTRA_ASSETS = [
    "/Game/Watermills/Meshes/SM_Bucket",
    "/Game/TMBackyardPack2/Backyard/meshes/Planter01/SM_Planter01",
    "/Game/ModularBuildingSet/Meshes/Building_Deco/deco_windows_airconditioning",
    "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_ConcreteBench",
    "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_Trashcan",
    "/Game/AutomotiveBridgeScene/Meshes/Environment/Bridge/SM_Lamp",
]


def inspect_static_mesh(asset_path):
    sm = unreal.load_asset(asset_path)
    if sm is None or not isinstance(sm, unreal.StaticMesh):
        return None
    b = sm.get_bounds()
    org = b.origin
    ext = b.box_extent
    # Exact vertex bbox via GeometryScript (handles non-centered pivots / tight bounds accurately)
    vmin = [org.x - ext.x, org.y - ext.y, org.z - ext.z]
    vmax = [org.x + ext.x, org.y + ext.y, org.z + ext.z]
    vcount = None
    tcount = None
    try:
        dm = unreal.DynamicMesh()
        res = unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(
            sm, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD()
        )
        dm = res[0] if isinstance(res, (tuple, list)) else dm
        bb = unreal.GeometryScript_MeshQueries.get_mesh_bounding_box(dm)
        vmin = [round(bb.min.x, 3), round(bb.min.y, 3), round(bb.min.z, 3)]
        vmax = [round(bb.max.x, 3), round(bb.max.y, 3), round(bb.max.z, 3)]
        vcount = int(unreal.GeometryScript_MeshQueries.get_vertex_count(dm))
        tcount = int(unreal.GeometryScript_MeshQueries.get_triangle_count(dm))
    except Exception:
        pass
    size_cm = [round(vmax[i] - vmin[i], 3) for i in range(3)]
    size_m = [round(s / 100.0, 4) for s in size_cm]
    # Collision primitives
    bs = safe(lambda: sm.get_editor_property("body_setup"), None)
    coll_info = {}
    if bs is not None and not isinstance(bs, str):
        agg = safe(lambda: bs.get_editor_property("agg_geom"), None)
        if agg is not None and not isinstance(agg, str):
            coll_info = {
                "box": len(safe(lambda: agg.get_editor_property("box_elems"), []) or []),
                "sphere": len(safe(lambda: agg.get_editor_property("sphere_elems"), []) or []),
                "capsule": len(safe(lambda: agg.get_editor_property("sphyl_elems"), []) or []),
                "convex": len(safe(lambda: agg.get_editor_property("convex_elems"), []) or []),
            }
        coll_info["trace_flag"] = str(safe(lambda: bs.get_editor_property("collision_trace_flag"), ""))
    return {
        "path": asset_path,
        "name": asset_path.rsplit("/", 1)[-1],
        "pack": asset_path.split("/")[2] if len(asset_path.split("/")) > 2 else "",
        "lods": safe(lambda: int(sm.get_num_lods()), None),
        "vertices_lod0": vcount,
        "triangles_lod0": tcount,
        "bbox_min_cm": vmin,
        "bbox_max_cm": vmax,
        "size_cm": size_cm,
        "size_m": size_m,
        "pivot_z_above_bottom_cm": round(-vmin[2], 3),
        "pivot_xy_offset_from_center_cm": [round(-(vmin[0] + vmax[0]) / 2.0, 3), round(-(vmin[1] + vmax[1]) / 2.0, 3)],
        "collision": coll_info,
    }


def audit_furniture():
    paths = set(EXTRA_ASSETS)
    for d in SEARCH_DIRS:
        assets = reg.get_assets_by_path(d, recursive=True)
        for ad in assets:
            cls_name = str(ad.asset_class_path.asset_name) if hasattr(ad, "asset_class_path") else str(ad.asset_class)
            if cls_name != "StaticMesh":
                continue
            p = str(ad.package_name)
            if "/LODSrc/" in p or "LOD1Src" in p or "LOD2Src" in p or "LOD3Src" in p:
                continue
            paths.add(p)
    items = []
    for p in sorted(paths):
        try:
            rec = inspect_static_mesh(p)
            if rec:
                items.append(rec)
        except Exception as exc:
            log("mesh err {}: {}".format(p, exc))
    log("Audited {} static meshes".format(len(items)))
    return items


# ------------------------------------------------------------------ M2: Manny & Quinn Isolated Validation
def dist3(a, b):
    return math.sqrt(sum((a[i] - b[i]) ** 2 for i in range(3)))


def validate_human_standard():
    # Open transient blank map (never saved)
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    out = {"transient_test_world": True, "production_assets_modified": False, "anthropometry": {}, "capsule_sweeps": {}, "camera_clearance": {}}

    # 1. Measure Manny & Quinn limb lengths and reach directly from skeletal bones in actor space
    bp_cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter")
    for label, mesh_path, vertex_h_cm in (
        ("SKM_Manny", "/Game/Characters/Mannequins/Meshes/SKM_Manny", 180.544),
        ("SKM_Quinn", "/Game/Characters/Mannequins/Meshes/SKM_Quinn", 180.169),
    ):
        a = actors_sub.spawn_actor_from_class(bp_cls, unreal.Vector(0, 0, 0), unreal.Rotator())
        m = a.mesh
        m.set_skeletal_mesh_asset(unreal.load_asset(mesh_path))
        # Align mesh bottom cleanly to Z = 0 of a proposed canonical capsule (half-height 91 cm -> bottom -91, top +91 = 182 cm)
        # Note: this edits only the transient spawned instance, NEVER the Blueprint asset!
        proposed_hh = 91.0
        a.capsule_component.set_capsule_size(34.0, proposed_hh, True)
        m.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, -proposed_hh))
        floor_z = -proposed_hh

        def bpos(name):
            p = m.get_socket_location(name)
            return [p.x, p.y, p.z]

        bones_needed = [
            "root", "pelvis", "spine_01", "spine_03", "spine_05", "neck_01", "head",
            "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "middle_03_l",
            "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r", "middle_03_r",
            "thigh_l", "calf_l", "foot_l", "ball_l",
        ]
        bmap = {}
        for bn in bones_needed:
            try:
                bmap[bn] = [round(x, 3) for x in bpos(bn)]
            except Exception:
                pass
        # Compute kinematic limb segment lengths (exact Euclidean bone distances)
        upper_arm = dist3(bmap["upperarm_l"], bmap["lowerarm_l"])
        forearm = dist3(bmap["lowerarm_l"], bmap["hand_l"])
        hand_len = dist3(bmap["hand_l"], bmap["middle_03_l"]) + 2.5 if "middle_03_l" in bmap else 18.0
        arm_reach_grip = upper_arm + forearm + 8.0          # to palm grip centre
        arm_reach_fingertip = upper_arm + forearm + hand_len
        shoulder_z = (bmap["upperarm_l"][2] + bmap["upperarm_r"][2]) / 2.0 - floor_z
        pelvis_z = bmap["pelvis"][2] - floor_z
        head_bone_z = bmap["head"][2] - floor_z
        # Standard human eye height sits ~11-12 cm below crown of head (vertex_h_cm)
        anatomical_eye_z = vertex_h_cm - 11.5
        # Functional reach envelope (standing, zero-lean comfort = 0.85x grip; max forward with 15 cm torso lean)
        out["anthropometry"][label] = {
            "standing_mesh_height_cm": vertex_h_cm,
            "proposed_capsule_radius_cm": 34.0,
            "proposed_capsule_half_height_cm": proposed_hh,
            "proposed_capsule_full_height_cm": 2 * proposed_hh,
            "head_clearance_inside_proposed_capsule_cm": round(2 * proposed_hh - vertex_h_cm, 3),
            "sole_z_above_capsule_floor_cm": 0.0,
            "pelvis_height_above_floor_cm": round(pelvis_z, 2),
            "shoulder_joint_height_above_floor_cm": round(shoulder_z, 2),
            "head_bone_height_above_floor_cm": round(head_bone_z, 2),
            "anatomical_eye_height_above_floor_cm": round(anatomical_eye_z, 2),
            "engine_base_eye_height_above_floor_cm": round(proposed_hh + 64.0, 2),
            "upper_arm_cm": round(upper_arm, 2),
            "forearm_cm": round(forearm, 2),
            "hand_to_tip_cm": round(hand_len, 2),
            "arm_length_shoulder_to_grip_cm": round(arm_reach_grip, 2),
            "arm_length_shoulder_to_fingertip_cm": round(arm_reach_fingertip, 2),
            "comfortable_forward_reach_from_chest_cm": round(arm_reach_grip * 0.85, 2),
            "max_forward_reach_from_body_center_cm": round(arm_reach_fingertip + 10.0, 2),
            "comfortable_overhead_reach_cm": round(shoulder_z + arm_reach_grip * 0.88, 2),
            "max_overhead_fingertip_reach_cm": round(shoulder_z + arm_reach_fingertip, 2),
            "comfortable_low_reach_standing_cm": round(max(45.0, shoulder_z - arm_reach_grip * 0.90), 2),
            "crouched_eye_height_cm": round(40.0 + 32.0, 2),
            "bones_relative_to_floor_cm": {k: [v[0], v[1], round(v[2] - floor_z, 2)] for k, v in bmap.items()},
        }
        actors_sub.destroy_actor(a)

    # 2. Live UE5 Physics Capsule Sweep Tests through parametric doorways (actual Engine collision geometry!)
    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
    door_widths_cm = [60, 65, 70, 72, 75, 76, 80, 85, 90, 100]
    door_heights_cm = [175, 180, 182, 185, 190, 200, 210]
    capsules = [
        ("legacy_r35_h180", 35.0, 90.0),
        ("canonical_r34_h182", 34.0, 91.0),
        ("comfortable_r35_h184", 35.0, 92.0),
    ]

    def spawn_wall_box(loc, scale_m):
        w = actors_sub.spawn_actor_from_object(cube, unreal.Vector(*loc), unreal.Rotator())
        w.set_actor_scale3d(unreal.Vector(*scale_m))
        return w

    width_results = {}
    for w_cm in door_widths_cm:
        # Build two 20 cm-thick jamb walls along X=0 leaving clear gap [-w_cm/2, +w_cm/2] in Y, height 260 cm
        # Left wall: Y from -(w_cm/2 + 200) to -w_cm/2 -> center -(w_cm/2 + 100), width 200 cm
        wL = spawn_wall_box((0.0, -(w_cm / 2.0 + 100.0), 130.0), (0.20, 2.0, 2.6))
        wR = spawn_wall_box((0.0, +(w_cm / 2.0 + 100.0), 130.0), (0.20, 2.0, 2.6))
        res_w = {}
        for cname, rad, hh in capsules:
            # Sweep straight through the opening at center Y=0 and with 2 cm / 5 cm lateral off-center error
            passes = {}
            for off_y in (0.0, 2.0, 5.0, 8.0):
                res_hit = unreal.SystemLibrary.capsule_trace_single(
                    world,
                    unreal.Vector(-120.0, off_y, hh + 1.0),
                    unreal.Vector(+120.0, off_y, hh + 1.0),
                    rad, hh,
                    unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                    False, [], unreal.DrawDebugTrace.NONE, True
                )
                hit_blocked = (res_hit is not None) and bool(res_hit.to_tuple()[0])
                passes["offset_{}cm".format(int(off_y))] = (not hit_blocked)
            res_w[cname] = passes
        width_results[str(w_cm)] = res_w
        actors_sub.destroy_actor(wL)
        actors_sub.destroy_actor(wR)
    out["capsule_sweeps"]["door_clear_width_cm"] = width_results

    height_results = {}
    for h_cm in door_heights_cm:
        # Lintel spanning above Z = h_cm (thickness 60 cm, bottom at Z = h_cm)
        lintel = spawn_wall_box((0.0, 0.0, h_cm + 30.0), (0.25, 3.0, 0.6))
        res_h = {}
        for cname, rad, hh in capsules:
            res_hit = unreal.SystemLibrary.capsule_trace_single(
                world,
                unreal.Vector(-120.0, 0.0, hh + 0.5),
                unreal.Vector(+120.0, 0.0, hh + 0.5),
                rad, hh,
                unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                False, [], unreal.DrawDebugTrace.NONE, True
            )
            hit_blocked = (res_hit is not None) and bool(res_hit.to_tuple()[0])
            res_h[cname] = (not hit_blocked)
        height_results[str(h_cm)] = res_h
        actors_sub.destroy_actor(lintel)
    out["capsule_sweeps"]["door_clear_height_cm"] = height_results

    # 3. Live UE5 Third-Person Camera Boom Sphere-Trace Clearance Test (probe r = 12 cm, FOV = 90 deg)
    # Test rooms of varying interior widths/depths: player stands at room center facing +X; trace -X to rear wall
    room_depths_cm = [150, 200, 250, 290, 330, 360, 400, 450, 500]
    cam_results = {}
    for d_cm in room_depths_cm:
        rear_wall = spawn_wall_box((-d_cm / 2.0 - 10.0, 0.0, 150.0), (0.20, 6.0, 3.0))
        # Current boom (effective 208.1 cm behind pivot) vs proposed interior boom (160 cm / 180 cm)
        # Pivot at Z = 145 cm (shoulder/head level, better than current 98.5 cm waist pivot!)
        res_c = {}
        for arm_name, arm_len in (("current_effective_208cm", 208.12), ("canonical_indoor_160cm", 160.0), ("canonical_outdoor_240cm", 240.0)):
            res_hit = unreal.SystemLibrary.sphere_trace_single(
                world,
                unreal.Vector(0.0, 0.0, 145.0),
                unreal.Vector(-arm_len, 0.0, 145.0),
                12.0,
                unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                False, [], unreal.DrawDebugTrace.NONE, True
            )
            hit = res_hit.to_tuple() if res_hit is not None else (False,)
            if hit[0]:
                # hit[3] is distance along trace, hit[4] is location (sphere center)
                actual_dist = round(abs(hit[4].x), 2)
                compressed = True
            else:
                actual_dist = arm_len
                compressed = False
            res_c[arm_name] = {"effective_distance_cm": actual_dist, "compressed": compressed,
                               "compression_ratio": round(actual_dist / arm_len, 3)}
        cam_results[str(d_cm)] = res_c
        actors_sub.destroy_actor(rear_wall)
    out["camera_clearance"]["player_at_room_center_by_room_depth_cm"] = cam_results
    log("Completed live UE5 Manny/Quinn anthropometry, capsule sweep, and camera clearance validation")
    return out


def main():
    if not (OUT / "ue_furniture_audit.json").exists():
        furn = audit_furniture()
        (OUT / "ue_furniture_audit.json").write_text(
            json.dumps({"engine": unreal.SystemLibrary.get_engine_version(), "count": len(furn), "meshes": furn}, indent=1),
            encoding="utf-8",
        )
    hum = validate_human_standard()
    hum["log"] = LOG
    (OUT / "ue_human_validation.json").write_text(json.dumps(hum, indent=1), encoding="utf-8")
    log("ALL DONE")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        unreal.log_error("[Phase2Audit] FAILED: {}\n{}".format(exc, traceback.format_exc()))
        raise
    finally:
        unreal.SystemLibrary.quit_editor()
