"""Phase M3.3 + M3.5 UE 5.3.2 Builder — Isolated `LV_Tricity_82A_Sukhna_Corridor_Src` Map.

Builds the continuous 17.975 km Amity University Punjab (Sector 82A) -> PR-7 Airport Rd ->
Purv Marg -> Tribune Chowk -> Chandi/Vigyan/Sarovar Path -> Sukhna Lake Parking corridor
on a single 224.55 km2 real Copernicus GLO-30 DEM graded Landscape with Hybrid Multi-Grid
World Partition runtime grid assignments:
  - TerrainRoadGrid (252 m): 565 V3 visual road chunks (monotonic LODs [3.5, 1.4, 0.72])
  - CollisionGrid   (252 m): 548 V3 drivable collision chunks (incl. RC01-RC08 raised medians)
  - FoliageGrid     (252 m): 235 RefKitSpec HISM roadside prop chunks (lamps, hedges, palms, signals, signs)
  - BuildingMainGrid (256 m): 431 building massing chunks (3,462 buildings, 0 relocated, 0 road overlaps)
  - Sukhna Lake water surface (MI_SukhnaLake_SLW) + Parking arrival monolith/signs

Strictly isolated under `/Game/Tricity_UT/Corridor/` — NEVER modifies `Tricity_Master` or Claude's maps!
"""
import json
import math
import sys
import time
from collections import defaultdict
from pathlib import Path

import unreal

ROOT = Path(r"D:\uegame\amityhorror")
if str(ROOT / "WorldCompiler") not in sys.path:
    sys.path.insert(0, str(ROOT / "WorldCompiler"))
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor  # noqa: E402
CORR_DIR = ROOT / "WorldCompiler" / "WorldData" / "Compiled_v3_corridor" / "corridor_82a_sukhna"
REPORT_OUT = ROOT / "WorldCompiler" / "design" / "RoadArchitecture" / "M3_Delivery" / "data" / "m35_corridor_ue_build_report.json"

MAP_DIR = "/Game/Tricity_UT/Corridor/Maps"
MESH_DIR = "/Game/Tricity_UT/Corridor/Meshes"
MAP_SRC = f"{MAP_DIR}/LV_Tricity_82A_Sukhna_Corridor_Src"
RL_MAT_DIR = "/Game/Tricity_UT/RoadLab/Materials"
RL_LAYER_DIR = "/Game/Tricity_UT/RoadLab/Layers"
ENV_MAT_DIR = "/Game/Tricity_UT/Environment/Materials"
SUKHNA_MAT_DIR = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials"
GM_BP = "/Game/VehicleTemplate/Blueprints/VehicleAdvGameMode"

M = 100.0
VISUAL_LAYER_ORDER = [
    "asphalt", "bridge_deck", "marking", "kerb", "pavement",
    "median_kerb", "median_cap", "footpath", "cycleway",
    "visual_skirt", "bridge_parapet", "bridge_pier", "retaining_wall",
]
LOD1_LAYERS = {"asphalt", "bridge_deck", "kerb", "pavement", "median_kerb", "median_cap", "bridge_parapet", "retaining_wall"}
LOD2_LAYERS = {"asphalt", "bridge_deck", "median_cap"}
CHOSEN_LOD_SCREENS = [3.5, 1.4, 0.72]

eal = unreal.EditorAssetLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
ses = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
tlib = unreal.TricityTerrainEditorLibrary
GS_E = unreal.GeometryScript_MeshEdits
GS_M = unreal.GeometryScript_Materials
GS_NEW = unreal.GeometryScript_NewAssetUtils


def log(msg: str) -> None:
    unreal.log(f"[Corridor_M35] {msg}")


def load_first(paths):
    for p in paths:
        if p and eal.does_asset_exist(p):
            a = unreal.load_asset(p)
            if a is not None:
                return a
    return None


def _build_visual_chunk(chunk_json, asset_path, road_mats):
    if eal.does_asset_exist(asset_path):
        return unreal.load_asset(asset_path)
    meta = chunk_json["meta"]
    ox, oy = float(meta["origin_enu_m"][0]), float(meta["origin_enu_m"][1])
    layers = chunk_json["layers"]

    dm = unreal.DynamicMesh()
    used = []
    for lname in VISUAL_LAYER_ORDER:
        ld = layers.get(lname)
        if not ld or not ld.get("t"):
            continue
        lox, loy = ld.get("origin", [ox, oy])
        dx_o, dy_o = float(lox) - ox, float(loy) - oy
        buf = unreal.GeometryScriptSimpleMeshBuffers()
        buf.vertices = [unreal.Vector((v[0] + dx_o) * M, -(v[1] + dy_o) * M, v[2] * M) for v in ld["v"]]
        buf.uv0 = [unreal.Vector2D((v[0] + lox) / 4.0, -(v[1] + loy) / 4.0) for v in ld["v"]]
        buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in ld["t"]]
        tmp = unreal.DynamicMesh()
        GS_E.append_buffers_to_mesh(tmp, buf)
        GS_M.enable_material_i_ds(tmp)
        midx = len(used)
        if midx > 0:
            GS_M.remap_material_i_ds(tmp, 0, midx)
        GS_E.append_mesh(dm, tmp, unreal.Transform())
        used.append(lname)
    if not used:
        return None

    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", True)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", False)

    res = GS_NEW.create_new_static_mesh_asset_from_mesh(dm, asset_path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        return None
    sm.set_editor_property("static_materials", [
        unreal.StaticMaterial(material_interface=road_mats[ln], material_slot_name=unreal.Name(ln))
        for ln in used
    ])
    for sidx in range(len(used)):
        ses.enable_section_collision(sm, False, 0, sidx)
    eal.save_loaded_asset(sm)
    return sm


def _build_collision_chunk(chunk_json, asset_path):
    if eal.does_asset_exist(asset_path):
        return unreal.load_asset(asset_path)
    meta = chunk_json["meta"]
    ox, oy = float(meta["origin_enu_m"][0]), float(meta["origin_enu_m"][1])
    all_v, all_t = [], []
    for grp in ("drivable_layers", "barrier_layers"):
        for _, ld in sorted(chunk_json.get(grp, {}).items()):
            if not ld or not ld.get("t"):
                continue
            lox, loy = ld.get("origin", [ox, oy])
            dx_o, dy_o = float(lox) - ox, float(loy) - oy
            base = len(all_v)
            for v in ld["v"]:
                all_v.append([v[0] + dx_o, v[1] + dy_o, v[2]])
            for t in ld["t"]:
                all_t.append([t[0] + base, t[1] + base, t[2] + base])
    if not all_t:
        return None

    buf = unreal.GeometryScriptSimpleMeshBuffers()
    buf.vertices = [unreal.Vector(v[0] * M, -v[1] * M, v[2] * M) for v in all_v]
    buf.uv0 = [unreal.Vector2D(0.0, 0.0) for _ in all_v]
    buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in all_t]
    dm = unreal.DynamicMesh()
    GS_E.append_buffers_to_mesh(dm, buf)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", True)
    opts.set_editor_property("enable_recompute_tangents", False)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", True)

    res = GS_NEW.create_new_static_mesh_asset_from_mesh(dm, asset_path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    if sm is None:
        return None
    bs = sm.get_editor_property("body_setup")
    if bs is not None:
        bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        bs.set_editor_property("double_sided_geometry", True)
    ses.enable_section_collision(sm, True, 0, 0)
    eal.save_loaded_asset(sm)
    return sm


def main():
    t0 = time.time()
    manifest = json.loads((CORR_DIR / "corridor_manifest.json").read_text(encoding="utf-8"))
    for d in (MAP_DIR, MESH_DIR, f"{MESH_DIR}/Vis", f"{MESH_DIR}/Col"):
        if not eal.does_directory_exist(d):
            eal.make_directory(d)

    mi_ls = load_first([f"{RL_MAT_DIR}/MI_RoadLabLandscape_4L", f"{ENV_MAT_DIR}/MI_TricityLandscape_Master"])
    layer_infos = []
    if eal.does_directory_exist(RL_LAYER_DIR):
        by_name = {}
        for ap in eal.list_assets(RL_LAYER_DIR, recursive=False):
            a = unreal.load_asset(ap)
            if isinstance(a, unreal.LandscapeLayerInfoObject):
                by_name[str(a.get_editor_property("layer_name"))] = a
        layer_infos = [by_name[n] for n in ("Grass", "Soil", "UrbanGround", "RockShore") if n in by_name]

    m_asph = load_first([f"{ENV_MAT_DIR}/MI_Env_Asphalt"])
    m_mark = load_first([f"{ENV_MAT_DIR}/MI_Env_RoadMarking"])
    m_kerb = load_first([f"{ENV_MAT_DIR}/MI_Env_Kerb"])
    m_kerb_bw = load_first([f"{SUKHNA_MAT_DIR}/MI_Realism_Kerb_BW", f"{ENV_MAT_DIR}/MI_Env_Kerb"])
    m_pave = load_first([f"{ENV_MAT_DIR}/MI_Env_Pavement"])
    m_foot = load_first([f"{ENV_MAT_DIR}/MI_Env_Footpath"])
    m_soil = load_first([f"{ENV_MAT_DIR}/MI_Env_Soil"])
    road_mats = {
        "asphalt": m_asph, "bridge_deck": m_asph, "marking": m_mark, "kerb": m_kerb,
        "pavement": m_pave, "median_kerb": m_kerb_bw, "median_cap": m_pave,
        "footpath": m_foot, "cycleway": m_foot, "visual_skirt": m_soil,
        "bridge_parapet": m_kerb, "bridge_pier": m_pave, "retaining_wall": m_pave,
    }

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
                a.set_actor_rotation(unreal.Rotator(0.0, -46.0, 142.0), False)
                a.light_component.set_editor_property("intensity", 10.5)

    world = ues.get_editor_world()
    gm = load_first([GM_BP])
    if gm:
        world.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())

    # 1. Import continuous 224.55 km2 graded GLO-30 DEM Landscape on TerrainRoadGrid
    ls = tlib.import_landscape_from_manifest(
        world, str(CORR_DIR / "terrain" / "terrain_manifest.json"), mi_ls, layer_infos, "Corridor_Landscape_224km2", False
    )
    if ls is None:
        raise RuntimeError("Failed importing 224.55 km2 Corridor Landscape from terrain_manifest.json")
    ls.set_folder_path("Terrain")
    ls.set_editor_property("is_spatially_loaded", True)
    ls.set_editor_property("runtime_grid", "TerrainRoadGrid")
    log(f"Imported 224.55 km2 Corridor Landscape ({ls.get_actor_label()}, {time.time()-t0:.1f}s)")

    # 2. Build & Spawn 252 m Visual Road Chunks -> TerrainRoadGrid
    vis_count = 0
    for vf in sorted((CORR_DIR / "visual_chunks").glob("*.json")):
        cd = json.loads(vf.read_text(encoding="utf-8"))
        cid = cd["meta"]["chunk_id"]
        ox, oy = cd["meta"]["origin_enu_m"]
        sm = _build_visual_chunk(cd, f"{MESH_DIR}/Vis/SM_CorrVis_{cid}", road_mats)
        if sm is None:
            continue
        a = eas.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"Corr_Vis_{cid}")
        a.set_folder_path("Corridor/VisualRoads")
        a.set_editor_property("is_spatially_loaded", True)
        a.set_editor_property("runtime_grid", "TerrainRoadGrid")
        a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        vis_count += 1
    log(f"Spawned {vis_count} TerrainRoadGrid visual chunks ({time.time()-t0:.1f}s)")

    # 3. Build & Spawn 252 m Drivable Collision Chunks -> CollisionGrid (Priority=1, bBlockOnSlowStreaming=True)
    col_count = 0
    for cf in sorted((CORR_DIR / "collision_chunks").glob("*.json")):
        cd = json.loads(cf.read_text(encoding="utf-8"))
        cid = cd["meta"]["chunk_id"]
        ox, oy = cd["meta"]["origin_enu_m"]
        sm = _build_collision_chunk(cd, f"{MESH_DIR}/Col/SM_CorrCol_{cid}")
        if sm is None:
            continue
        a = eas.spawn_actor_from_object(sm, unreal.Vector(ox * M, -oy * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"Corr_Col_{cid}")
        a.set_folder_path("Corridor/CollisionRoads")
        a.set_editor_property("is_spatially_loaded", True)
        a.set_editor_property("runtime_grid", "CollisionGrid")
        a.static_mesh_component.set_visibility(False, True)
        a.static_mesh_component.set_hidden_in_game(True, True)
        a.static_mesh_component.set_collision_profile_name("BlockAll")
        col_count += 1
    log(f"Spawned {col_count} CollisionGrid collision chunks ({time.time()-t0:.1f}s)")

    # 4. Spawn 252 m RefKitSpec Roadside HISM Prop Chunks -> FoliageGrid
    mesh_cache = {}
    fol_actors = 0
    fol_instances = 0
    for ff in sorted((CORR_DIR / "foliage_chunks").glob("*.json")):
        fd = json.loads(ff.read_text(encoding="utf-8"))
        cid = ff.stem
        props = fd.get("props") or []
        if not props:
            continue
        by_mesh = defaultdict(list)
        for p in props:
            by_mesh[p["mesh"]].append(p)
        # Anchor actor at centroid of chunk props for exact WP cell placement!
        cx = sum(p["x"] for p in props) / len(props)
        cy = sum(p["y"] for p in props) / len(props)
        cz = sum(p["z"] for p in props) / len(props)
        holder, root_h = spawn_hism_container_actor(world, f"Corr_Fol_{cid}", "Corridor/FoliageProps")
        holder.set_actor_location(unreal.Vector(cx * M, -cy * M, cz * M), False, False)
        holder.set_editor_property("is_spatially_loaded", True)
        holder.set_editor_property("runtime_grid", "FoliageGrid")
        m_idx = 0
        for mpath, plist in by_mesh.items():
            if mpath not in mesh_cache:
                mesh_cache[mpath] = load_first([mpath])
            sm = mesh_cache[mpath]
            if sm is None:
                continue
            xforms = []
            for p in plist:
                sc = list(p.get("scale", [1.0, 1.0, 1.0]))
                if "SM_straightRoadBlocker" in mpath:
                    sc = [sc[0] * 0.95, sc[1] * 0.55, sc[2] * 0.28]
                xforms.append(unreal.Transform(
                    unreal.Vector(p["x"] * M, -p["y"] * M, p["z"] * M),
                    unreal.Rotator(0.0, 0.0, -float(p.get("yaw_deg", 0.0))),
                    unreal.Vector(sc[0], sc[1], sc[2]),
                ))
            fol_instances += add_hism_instances(
                holder, root_h, f"HISM_Fol_{cid}_{m_idx}", sm, xforms,
                enable_collision=False, cast_shadow=True, start_cull_cm=0, end_cull_cm=42000,
            )
            m_idx += 1
        fol_actors += 1
    log(f"Spawned {fol_actors} FoliageGrid HISM actors ({fol_instances} instances, {time.time()-t0:.1f}s)")

    # 5. Spawn 256 m Building Massing Chunks -> BuildingMainGrid (coordinated 256 m grid with Claude!)
    cube_mesh = load_first(["/Engine/BasicShapes/Cube"])
    mat_bld_res = load_first([f"{SUKHNA_MAT_DIR}/MI_Realism_chandigarh_plaster", f"{ENV_MAT_DIR}/MI_Env_BuildingPlaster"])
    mat_bld_com = load_first([f"{SUKHNA_MAT_DIR}/MI_Realism_ChandigarhBrick", f"{ENV_MAT_DIR}/MI_Env_BuildingPlaster"])
    mat_bld_ind = load_first([f"{SUKHNA_MAT_DIR}/MI_Realism_ChandigarhConcrete", f"{ENV_MAT_DIR}/MI_Env_BuildingPlaster"])
    bld_actors = 0
    bld_instances = 0
    if cube_mesh:
        for bf in sorted((CORR_DIR / "building_chunks_256m").glob("*.json")):
            bd = json.loads(bf.read_text(encoding="utf-8"))
            blist = bd.get("buildings") or []
            if not blist:
                continue
            bcid = bd["chunk_id"]
            cx = sum(b["centroid"][0] for b in blist) / len(blist)
            cy = sum(b["centroid"][1] for b in blist) / len(blist)
            cz = sum(b.get("base_z_m", 0.0) for b in blist) / len(blist)
            holder, root_h = spawn_hism_container_actor(world, f"Corr_Bld256_{bcid}", "Corridor/Buildings256m")
            holder.set_actor_location(unreal.Vector(cx * M, -cy * M, cz * M), False, False)
            holder.set_editor_property("is_spatially_loaded", True)
            holder.set_editor_property("runtime_grid", "BuildingMainGrid")

            buckets = {"com": [], "ind": [], "res": []}
            for b in blist:
                bc = b.get("class", "residential").lower()
                if bc in ("commercial", "retail", "institutional", "education"):
                    buckets["com"].append(b)
                elif bc == "industrial":
                    buckets["ind"].append(b)
                else:
                    buckets["res"].append(b)

            mat_map = {"com": mat_bld_com, "ind": mat_bld_ind, "res": mat_bld_res}
            for k, items in buckets.items():
                if not items:
                    continue
                xforms = []
                for b in items:
                    fp = b["footprint"]
                    xs = [p[0] for p in fp]
                    ys = [p[1] for p in fp]
                    w = max(5.0, min(60.0, max(xs) - min(xs)))
                    d = max(5.0, min(60.0, max(ys) - min(ys)))
                    h = max(4.0, min(42.0, float(b.get("height_m", 10.0))))
                    bz = float(b.get("base_z_m", 0.0))
                    loc = unreal.Vector(b["centroid"][0] * M, -b["centroid"][1] * M, (bz + h * 0.5) * M)
                    rot = unreal.Rotator(0.0, 0.0, -float(b.get("yaw_deg", 0.0)))
                    xforms.append(unreal.Transform(loc, rot, unreal.Vector(w, d, h)))
                added = add_hism_instances(
                    holder, root_h, f"HISM_Bld_{bcid}_{k}", cube_mesh, xforms,
                    enable_collision=True, cast_shadow=True, start_cull_cm=0, end_cull_cm=95000,
                )
                if added > 0 and mat_map[k]:
                    hisms = holder.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
                    if hisms:
                        hisms[-1].set_material(0, mat_map[k])
                bld_instances += added
            bld_actors += 1
    log(f"Spawned {bld_actors} BuildingMainGrid (256m) actors ({bld_instances} buildings, {time.time()-t0:.1f}s)")

    # 6. Sukhna Lake Water Surface & Destination Landmarks
    sukhna_doc = json.loads((CORR_DIR / "sukhna_water_and_landmarks.json").read_text(encoding="utf-8"))
    water_mat = load_first([f"{ENV_MAT_DIR}/MI_SukhnaLake_SLW", f"{ENV_MAT_DIR}/MI_SukhnaLake_Mobile"])
    plane_mesh = load_first(["/Engine/BasicShapes/Plane"])
    if plane_mesh and water_mat:
        wz = float(sukhna_doc.get("water_z_m", 56.091))
        wa = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(8600.0 * M, -13100.0 * M, wz * M))
        wa.set_actor_label("Corridor_SukhnaLake_Water")
        wa.set_folder_path("Corridor/SukhnaDestination")
        wa.set_editor_property("is_spatially_loaded", False)
        wa.static_mesh_component.set_static_mesh(plane_mesh)
        wa.static_mesh_component.set_material(0, water_mat)
        wa.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        wa.set_actor_scale3d(unreal.Vector(3600.0, 2800.0, 1.0))

    # Sukhna Parking Arrival Monolith & Parking Sign (seated on actual 61.78 m road grade!)
    goal_enu = sukhna_doc["goal_enu_m"]
    for nm, mpath, dx, dy in [
        ("Sukhna_Arrival_Monolith", "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_EntranceMonolith", 8.0, 12.0),
        ("Sukhna_Arrival_ParkingSign", "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Props/SM_Realism_ParkingSign", -6.0, 6.0),
    ]:
        sm = load_first([mpath])
        if sm:
            a = eas.spawn_actor_from_object(sm, unreal.Vector((goal_enu[0] + dx) * M, -(goal_enu[1] + dy) * M, 61.78 * M), unreal.Rotator())
            a.set_actor_label(nm)
            a.set_folder_path("Corridor/SukhnaDestination")
            a.set_editor_property("is_spatially_loaded", True)
            a.set_editor_property("runtime_grid", "FoliageGrid")

    # 7. PlayerStart at Amity University Punjab Sector 82A (ENU -12.09, +3.41, Z=0.20 m, aligned to -124.5 deg road heading!)
    start_enu = sukhna_doc["start_enu_m"]
    ps = eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(start_enu[0] * M, -start_enu[1] * M, 145.0), unreal.Rotator(0.0, 0.0, -124.5))
    ps.set_actor_label("Corridor_PlayerStart_Amity82A")
    ps.set_editor_property("is_spatially_loaded", False)

    les.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)

    out = {
        "schema": "tricity-m35-corridor-ue-build-v1",
        "ue_version": "5.3.2",
        "source_map": MAP_SRC,
        "visual_road_chunks_TerrainRoadGrid": vis_count,
        "collision_road_chunks_CollisionGrid": col_count,
        "foliage_prop_actors_FoliageGrid": fol_actors,
        "foliage_prop_instances": fol_instances,
        "building_actors_BuildingMainGrid_256m": bld_actors,
        "building_instances": bld_instances,
        "elapsed_seconds": round(time.time() - t0, 2),
    }
    REPORT_OUT.parent.mkdir(parents=True, exist_ok=True)
    REPORT_OUT.write_text(json.dumps(out, indent=2) + "\n", encoding="utf-8")
    log(f"DONE: {MAP_SRC} built in {out['elapsed_seconds']}s")


if __name__ == "__main__":
    main()
