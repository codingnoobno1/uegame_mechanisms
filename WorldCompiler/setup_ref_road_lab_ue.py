"""Phase M3.4 UE 5.3.2 Builder — Reference Road Quality Laboratory (`/Game/Tricity_UT/RoadLab/Maps/Tricity_RefRoadLab`).

Builds all 4 priority Reference Road Kits (`RK05` PR-7 Airport Rd, `RK01` Chandigarh V2 Boulevard,
`RK07` Chandigarh Roundabout/Chowk, `RK10` Sukhna Lake Destination Parking & Promenade) using the
verified UE 5.3.2 GeometryScript API (`GeometryScript_MeshEdits`, `GeometryScript_Materials`,
`GeometryScript_NewAssetUtils`) and ONLY verified local UE 5.3.2 assets (Megascans, STF,
PN_OpenWorldFoliage, AutomotiveBridgeScene, Tricity_UT/Environment, SukhnaLakeRealismAssets).
"""
import json
import sys
import time
from collections import defaultdict
from pathlib import Path

import unreal

ROOT = Path(r"D:\uegame\amityhorror")
if str(ROOT / "WorldCompiler") not in sys.path:
    sys.path.insert(0, str(ROOT / "WorldCompiler"))
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor  # noqa: E402
LAB_DIR = ROOT / "WorldCompiler" / "WorldData" / "Compiled_v3_refkit_lab"
REPORT_OUT = ROOT / "WorldCompiler" / "design" / "RoadArchitecture" / "M3_Delivery" / "data" / "m34_refkit_lab_ue_build_report.json"

MAP_PKG = "/Game/Tricity_UT/RoadLab/Maps/Tricity_RefRoadLab"
MESH_ROOT = "/Game/Tricity_UT/RoadLab/RefKitMeshes"
M = 100.0

eal = unreal.EditorAssetLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
ses = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
GS_E = unreal.GeometryScript_MeshEdits
GS_M = unreal.GeometryScript_Materials
GS_NEW = unreal.GeometryScript_NewAssetUtils


def log(msg: str) -> None:
    unreal.log(f"[RefRoadLab_M34] {msg}")


def load_asset(path: str):
    if path and eal.does_asset_exist(path):
        return unreal.load_asset(path)
    return None


def enu_to_ue(x: float, y: float, z: float) -> unreal.Vector:
    return unreal.Vector(x * M, -y * M, z * M)


def create_static_mesh_from_layers(asset_path: str, layers_dict: dict, mat_paths: dict, base_origin: list, is_collision: bool):
    if eal.does_asset_exist(asset_path):
        eal.delete_asset(asset_path)

    ox, oy = float(base_origin[0]), float(base_origin[1])
    dm = unreal.DynamicMesh()
    used_layers = []

    for lname, ld in sorted(layers_dict.items()):
        v_list = ld.get("v") or []
        t_list = ld.get("t") or []
        if not v_list or not t_list:
            continue
        lox, loy = ld.get("origin", [ox, oy])
        dx_o, dy_o = float(lox) - ox, float(loy) - oy
        buf = unreal.GeometryScriptSimpleMeshBuffers()
        buf.vertices = [unreal.Vector((v[0] + dx_o) * M, -(v[1] + dy_o) * M, v[2] * M) for v in v_list]
        buf.uv0 = [unreal.Vector2D((v[0] + lox) / 4.0, -(v[1] + loy) / 4.0) for v in v_list]
        buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in t_list]
        tmp = unreal.DynamicMesh()
        GS_E.append_buffers_to_mesh(tmp, buf)
        if not is_collision:
            GS_M.enable_material_i_ds(tmp)
            mat_idx = len(used_layers)
            if mat_idx > 0:
                GS_M.remap_material_i_ds(tmp, 0, mat_idx)
        GS_E.append_mesh(dm, tmp, unreal.Transform())
        used_layers.append(lname)

    if not used_layers:
        return None

    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", True)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", is_collision)

    res = GS_NEW.create_new_static_mesh_asset_from_mesh(dm, asset_path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        return None

    if is_collision:
        bs = sm.get_editor_property("body_setup")
        if bs is not None:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            bs.set_editor_property("double_sided_geometry", True)
        ses.enable_section_collision(sm, True, 0, 0)
    else:
        fallback_mat = load_asset("/Game/Tricity_UT/Environment/Materials/MI_Env_Asphalt")
        static_mats = []
        for lname in used_layers:
            m = load_asset(mat_paths.get(lname, "")) or fallback_mat
            static_mats.append(unreal.StaticMaterial(material_interface=m, material_slot_name=unreal.Name(lname)))
        sm.set_editor_property("static_materials", static_mats)
        for sidx in range(len(used_layers)):
            ses.enable_section_collision(sm, False, 0, sidx)

    eal.save_loaded_asset(sm)
    return sm


def main():
    t0 = time.time()
    manifest = json.loads((LAB_DIR / "refkit_lab_manifest.json").read_text(encoding="utf-8"))
    ver_assets = manifest["verified_assets"]
    if not eal.does_directory_exist(MESH_ROOT):
        eal.make_directory(MESH_ROOT)
    if eal.does_asset_exist(MAP_PKG):
        eal.delete_asset(MAP_PKG)
    les.new_level_from_template(MAP_PKG, "/Engine/Maps/Templates/Template_Default")

    for a in list(eas.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            eas.destroy_actor(a)
        elif isinstance(a, unreal.DirectionalLight):
            a.set_actor_rotation(unreal.Rotator(0.0, -44.0, 145.0), False)
            a.light_component.set_editor_property("intensity", 10.5)

    plane_mesh = load_asset("/Engine/BasicShapes/Plane")
    ground_mat = load_asset(ver_assets["materials"]["grass_verge"])
    if plane_mesh:
        ga = eas.spawn_actor_from_class(unreal.StaticMeshActor, enu_to_ue(120.0, 220.0, -0.04))
        ga.set_actor_label("RefLab_GroundApron")
        ga.static_mesh_component.set_static_mesh(plane_mesh)
        ga.set_actor_scale3d(unreal.Vector(1400.0, 1600.0, 1.0))
        if ground_mat:
            ga.static_mesh_component.set_material(0, ground_mat)

    report_bays = []
    total_hism_instances = 0
    total_decals = 0

    for bay_meta in manifest["bays"]:
        rk = bay_meta["refkit_id"]
        bay = json.loads((LAB_DIR / bay_meta["file"]).read_text(encoding="utf-8"))
        spec_mats = bay["spec"]["surface_materials"]

        layer_mat_map = {
            "asphalt": spec_mats.get("asphalt", ver_assets["materials"]["asphalt_weather"]),
            "shoulder": spec_mats.get("shoulder", ver_assets["materials"]["shoulder_concrete"]),
            "kerb": spec_mats.get("kerb", ver_assets["materials"]["kerb_bw_chandigarh"]),
            "median_kerb": spec_mats.get("median_kerb", ver_assets["materials"]["kerb_bw_chandigarh"]),
            "median_cap": spec_mats.get("median_cap", ver_assets["materials"]["grass_verge"]),
            "footpath": spec_mats.get("footpath", ver_assets["materials"]["footpath_plaza"]),
            "cycleway": spec_mats.get("cycleway", ver_assets["materials"]["cycle_track_brick"]),
            "marking": spec_mats.get("marking", ver_assets["materials"]["marking_white"]),
            "water": spec_mats.get("water", ver_assets["materials"]["sukhna_water"]),
        }

        asp = bay["visual_layers"].get("asphalt", {})
        base_orig = asp.get("origin", [0.0, 0.0])
        bay_origin_ue = enu_to_ue(base_orig[0], base_orig[1], 0.0)

        vis_path = f"{MESH_ROOT}/SM_RefKit_{rk}_Visual"
        col_path = f"{MESH_ROOT}/SM_RefKit_{rk}_Collision"
        sm_vis = create_static_mesh_from_layers(vis_path, bay["visual_layers"], layer_mat_map, base_orig, is_collision=False)
        sm_col = create_static_mesh_from_layers(col_path, bay["collision_layers"], {}, base_orig, is_collision=True)

        if sm_vis:
            va = eas.spawn_actor_from_object(sm_vis, bay_origin_ue, unreal.Rotator())
            va.set_actor_label(f"RefKit_{rk}_Visual")
            va.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)

        if sm_col:
            ca = eas.spawn_actor_from_object(sm_col, bay_origin_ue, unreal.Rotator())
            ca.set_actor_label(f"RefKit_{rk}_Collision")
            ca.static_mesh_component.set_visibility(False, True)
            ca.static_mesh_component.set_hidden_in_game(True, True)
            ca.static_mesh_component.set_collision_profile_name("BlockAll")

        by_mesh = defaultdict(list)
        for p in bay.get("props", []):
            by_mesh[p["mesh"]].append(p)

        world = ues.get_editor_world()
        bay_hism_count = 0
        for mpath, plist in by_mesh.items():
            sm = load_asset(mpath)
            if sm is None or not plist:
                continue
            short_nm = mpath.split("/")[-1]
            holder, root_h = spawn_hism_container_actor(world, f"RefKit_{rk}_HISM_{short_nm}", f"RefKit/{rk}/Props")
            cx = sum(p["x"] for p in plist) / len(plist)
            cy = sum(p["y"] for p in plist) / len(plist)
            cz = sum(p["z"] for p in plist) / len(plist)
            holder.set_actor_location(enu_to_ue(cx, cy, cz), False, False)
            xforms = []
            for p in plist:
                sc = list(p.get("scale", [1.0, 1.0, 1.0]))
                if "SM_straightRoadBlocker" in mpath:
                    sc = [sc[0] * 0.95, sc[1] * 0.55, sc[2] * 0.28]
                xforms.append(unreal.Transform(
                    enu_to_ue(p["x"], p["y"], p["z"]),
                    unreal.Rotator(0.0, 0.0, -float(p.get("yaw_deg", 0.0))),
                    unreal.Vector(sc[0], sc[1], sc[2]),
                ))
            bay_hism_count += add_hism_instances(
                holder, root_h, f"HISM_{rk}_{short_nm}", sm, xforms,
                enable_collision=False, cast_shadow=True, start_cull_cm=0, end_cull_cm=60000,
            )
        total_hism_instances += bay_hism_count

        bay_decal_count = 0
        for d in bay.get("decals", []):
            dmat = load_asset(d["material"])
            if dmat is None:
                continue
            da = eas.spawn_actor_from_class(
                unreal.DecalActor,
                enu_to_ue(d["x"], d["y"], d["z"]),
                unreal.Rotator(0.0, -90.0, -float(d.get("yaw_deg", 0.0))),
            )
            da.set_actor_label(f"RefKit_{rk}_Decal_{d['channel']}_{bay_decal_count}")
            dc = da.get_component_by_class(unreal.DecalComponent)
            if dc:
                dc.set_decal_material(dmat)
                sz = d.get("size_m", [2.0, 1.0, 0.4])
                dc.set_editor_property("decal_size", unreal.Vector(sz[2] * 50.0, sz[1] * 50.0, sz[0] * 50.0))
                bay_decal_count += 1
        total_decals += bay_decal_count

        report_bays.append({
            "refkit_id": rk,
            "visual_mesh": vis_path,
            "collision_mesh": col_path,
            "hism_instances": bay_hism_count,
            "decals_spawned": bay_decal_count,
            "camera_poses": bay["camera_poses"],
        })
        log(f"Built {rk}: HISM={bay_hism_count}, Decals={bay_decal_count}")

    ps = eas.spawn_actor_from_class(unreal.PlayerStart, enu_to_ue(15.0, -5.5, 1.1))
    ps.set_actor_label("RefLab_PlayerStart_RK05")

    les.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)

    out = {
        "schema": "tricity-m34-refkit-ue-build-v1",
        "ue_version": "5.3.2",
        "map_path": MAP_PKG,
        "total_hism_instances": total_hism_instances,
        "total_decals": total_decals,
        "elapsed_seconds": round(time.time() - t0, 2),
        "bays": report_bays,
    }
    REPORT_OUT.parent.mkdir(parents=True, exist_ok=True)
    REPORT_OUT.write_text(json.dumps(out, indent=2) + "\n", encoding="utf-8")
    log(f"DONE: {MAP_PKG} built in {out['elapsed_seconds']}s")


if __name__ == "__main__":
    main()
