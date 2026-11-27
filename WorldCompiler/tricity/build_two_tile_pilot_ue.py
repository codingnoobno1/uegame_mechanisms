"""Milestone 12 & 19 — Isolated Two-Tile Streaming Pilot UE 5.3.2 Builder (`MT_m001_m001` + `MT_p000_m001`).

Builds strictly isolated map:
    /Game/Tricity_UT/Simulation/Tricity_TwoTilePilot_82A
    Assets: /Game/Tricity_UT/Simulation/TwoTilePilot82AAssets/

Covers two adjacent 1,008 m Sector 82A macro-tiles (2,016 x 1,008 m = 1009 x 505 vertices @ 2.0 m/quad,
8 x 4 UE Landscape components of 252 m, exact 0.0 cm u16 seam along X = 0.0 m):
  - MT_m001_m001: X in [-1008, 0], Y in [-1008, 0] (SW Construction Satellite)
  - MT_p000_m001: X in [0, +1008], Y in [-1008, 0] (Southern Sector 82A Pilot)

Integrates:
  - Continuous snapped terrain from WorldData/Compiled_v2/mohali_82a_amity/ (common 299.593 m EGM2008 datum)
  - Stabilized graded 3D roads & collision (ComplexAsSimple False->True cook; NO_COLLISION on markings/skirts)
  - New Phase 3B approved MI_Tricity_* road, kerb, pavement, brick, RCC, plaster & roof materials
  - Grounded representative M1 building prisms (0 buried floors, 0 floating plinths; ZERO mutation to Claude's OWS_Phase3A)
  - Lean STF vegetation (NO complex mesh tree collision -> eliminates Milestone 13 near-vertical tree launches!)
  - Tagged per-macro-tile actors (`tile:MT_m001_m001`, `tile:MT_p000_m001`, `TricityGenerated`, `Phase3BMat`, `Phase3BVeg`)
    enabling Benchmarks A-F and safe independent tile regeneration!
  - Built-in X=0.0 m cross-tile collision seam raycast verification!

MUST ONLY BE LAUNCHED AFTER ACQUIRING `D:/uegame/UNREAL_EXCLUSIVE.lock`!
"""
import json
import math
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np
import unreal

PROJECT_DIR = Path(unreal.Paths.project_dir()).resolve()
WC_DIR = PROJECT_DIR / "WorldCompiler"
sys.path.insert(0, str(WC_DIR))
from tricity.ue_hism_helper import add_hism_instances, spawn_hism_container_actor

V2_DIR = WC_DIR / "WorldData" / "Compiled_v2" / "mohali_82a_amity"
P3B_DIR = WC_DIR / "design" / "TricityPhase3B"
PILOT_TMP = WC_DIR / "WorldData" / "Compiled_v2" / "two_tile_pilot_82a_south"

MAP_PATH = "/Game/Tricity_UT/Simulation/Tricity_TwoTilePilot_82A"
ASSET_ROOT = "/Game/Tricity_UT/Simulation/TwoTilePilot82AAssets"
SHARED_INST = "/Game/Tricity_UT/SharedEnvironment/Materials/Instances"
SHARED_MAT = "/Game/Tricity_UT/SharedEnvironment/Materials"
ENV_MAT = "/Game/Tricity_UT/Environment/Materials"
GM_BP = "/Game/Tricity_UT/Simulation/BP_TricityLabGameMode"
M = 100.0

eal = unreal.EditorAssetLibrary
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
tlib = unreal.TricityTerrainEditorLibrary


def log(msg):
    unreal.log(f"[TwoTilePilot82A] {msg}")


def _prepare_two_tile_landscape_manifest():
    """Slice exact 1009 x 505 southern two-tile strip (MT_m001_m001 + MT_p000_m001) from Compiled_v2/mohali_82a_amity/."""
    PILOT_TMP.mkdir(parents=True, exist_ok=True)
    (PILOT_TMP / "weightmaps").mkdir(parents=True, exist_ok=True)

    tm = json.loads((V2_DIR / "terrain_manifest.json").read_text(encoding="utf-8"))
    # Full grid is 1009 x 1009: rows 0..504 = North (y in [0..1008]), rows 504..1008 = South (y in [-1008..0])!
    u16_full = np.fromfile(V2_DIR / "heightmap_u16.r16", dtype="<u2").reshape(1009, 1009)
    u16_south = u16_full[504:1009, 0:1009]  # exact 505 rows x 1009 cols -> 8 x 4 components of 126 quads!
    (PILOT_TMP / "heightmap_u16.r16").write_bytes(u16_south.astype("<u2").tobytes())

    wm_files = {}
    for lname in ("Grass", "Soil", "UrbanGround", "RockShore"):
        arr = np.fromfile(V2_DIR / "weightmaps" / f"{lname}.r8", dtype=np.uint8).reshape(1009, 1009)
        sub = arr[504:1009, 0:1009]
        rel = f"weightmaps/{lname}.r8"
        (PILOT_TMP / rel).write_bytes(sub.tobytes())
        wm_files[lname] = {"file": rel}

    two_tm = dict(tm)
    two_tm["region_id"] = "two_tile_pilot_82a_south"
    two_tm["bounds_local_m"] = {"x_min": -1008.0, "y_min": -1008.0, "x_max": 1008.0, "y_max": 0.0, "halo_m": 128.0}
    ls = dict(tm["landscape"])
    ls["vertices_x"] = 1009
    ls["vertices_y"] = 505
    ls["components_x"] = 8
    ls["components_y"] = 4
    ls["actor_origin_unreal_cm"] = [-100800.0, 0.0, 0.0]  # Y_MAX=0.0 -> -Y_MAX*100 = 0.0 cm!
    ls["enable_edit_layers"] = False
    two_tm["landscape"] = ls
    two_tm["files"] = {"heightmap_r16": "heightmap_u16.r16", "weightmaps": wm_files}
    mpath = PILOT_TMP / "terrain_manifest.json"
    mpath.write_text(json.dumps(two_tm, indent=2), encoding="utf-8")
    return mpath, u16_south


def _build_mesh(md, asset_path, collide: bool, uv_scale_m: float = 3.0):
    ox, oy = md["origin"]
    buf = unreal.GeometryScriptSimpleMeshBuffers()
    buf.vertices = [unreal.Vector(v[0] * M, -v[1] * M, v[2] * M) for v in md["v"]]
    if "uv" in md and len(md["uv"]) == len(md["v"]):
        buf.uv0 = [unreal.Vector2D(u[0], u[1]) for u in md["uv"]]
    else:
        buf.uv0 = [unreal.Vector2D((v[0] + ox) / uv_scale_m, -(v[1] + oy) / uv_scale_m) for v in md["v"]]
    buf.triangles = [unreal.IntVector(t[0], t[1], t[2]) for t in md["t"]]

    mesh = unreal.DynamicMesh()
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, buf)
    opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opts.set_editor_property("enable_recompute_normals", True)
    opts.set_editor_property("enable_recompute_tangents", True)
    opts.set_editor_property("enable_nanite", False)
    opts.set_editor_property("enable_collision", collide)
    if eal.does_asset_exist(asset_path):
        eal.delete_asset(asset_path)
    res = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, asset_path, opts)
    sm = res[0] if isinstance(res, (tuple, list)) else res
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if collide:
        bs = sm.get_editor_property("body_setup")
        if bs is not None:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            bs.set_editor_property("double_sided_geometry", True)
            # Mandatory UE 5.3 Chaos physics cook toggle (False -> True)
            sm_sub.enable_section_collision(sm, False, 0, 0)
            sm_sub.enable_section_collision(sm, True, 0, 0)
    else:
        sm_sub.enable_section_collision(sm, False, 0, 0)
    eal.save_loaded_asset(sm)
    return sm


def _load_mat(path, fallback=None):
    return unreal.load_asset(path) if eal.does_asset_exist(path) else fallback


def _ear_clip_2d(ring):
    pts = [(float(p[0]), float(p[1])) for p in ring]
    if len(pts) >= 2 and math.hypot(pts[0][0] - pts[-1][0], pts[0][1] - pts[-1][1]) < 0.05:
        pts.pop()
    if len(pts) < 3:
        return pts, []
    area = sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1] for i in range(len(pts)))
    if area < 0:
        pts.reverse()
    idx = list(range(len(pts)))
    tris = []
    guard = 0
    while len(idx) > 3 and guard < len(pts) * 4:
        guard += 1
        clipped = False
        m = len(idx)
        for i in range(m):
            i0, i1, i2 = idx[(i - 1) % m], idx[i], idx[(i + 1) % m]
            a, b, c = pts[i0], pts[i1], pts[i2]
            if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) <= 1e-6:
                continue
            ok = True
            for j in idx:
                if j in (i0, i1, i2):
                    continue
                p = pts[j]
                d1 = (p[0] - b[0]) * (a[1] - b[1]) - (a[0] - b[0]) * (p[1] - b[1])
                d2 = (p[0] - c[0]) * (b[1] - c[1]) - (b[0] - c[0]) * (p[1] - c[1])
                d3 = (p[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (p[1] - a[1])
                if not ((d1 < -1e-6 or d2 < -1e-6 or d3 < -1e-6) and (d1 > 1e-6 or d2 > 1e-6 or d3 > 1e-6)):
                    ok = False
                    break
            if ok:
                tris.append((i0, i1, i2))
                idx.pop(i)
                clipped = True
                break
        if not clipped:
            break
    if len(idx) == 3:
        tris.append((idx[0], idx[1], idx[2]))
    return pts, tris


def build_all():
    mpath, u16_south = _prepare_two_tile_landscape_manifest()
    if eal.does_asset_exist(MAP_PATH):
        eal.delete_asset(MAP_PATH)
    if not level_sub.new_level_from_template(MAP_PATH, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError(f"Failed creating {MAP_PATH}")

    for a in list(actors_sub.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            actors_sub.destroy_actor(a)

    # Lighting + Environment Director Anchor
    ppv = actors_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 50400, 2000))
    ppv.set_actor_label("TwoTilePilot_PostProcess")
    ppv.set_editor_property("unbound", True)
    anchor = actors_sub.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(0, 50400, 1000))
    anchor.set_actor_label("TricityEnvironmentDirector_Anchor")
    anchor.set_editor_property("tags", [unreal.Name("TricityEnvironmentDirector")])

    # 1. Single-Permutation 4-Layer Landscape covering MT_m001_m001 + MT_p000_m001 (0.0 cm u16 border at X=0!)
    li_dir = "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/LayerInfos"
    ls_mat = _load_mat(
        f"{SHARED_MAT}/M_Tricity_Landscape",
        _load_mat("/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/MI_SukhnaLandscape_Realism"),
    )
    layer_infos = [
        tlib.create_or_load_layer_info(li_dir, nm, False, unreal.load_asset(pm))
        for nm, pm in (
            ("Grass", "/Game/Tricity_UT/Shared/Physics/PM_Grass"),
            ("Soil", "/Game/Tricity_UT/Shared/Physics/PM_Soil_Dry"),
            ("UrbanGround", "/Game/Tricity_UT/Shared/Physics/PM_Gravel"),
            ("RockShore", "/Game/Tricity_UT/Shared/Physics/PM_Rock"),
        )
    ]
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    ls = tlib.import_landscape_from_manifest(world, str(mpath), ls_mat, layer_infos, "TwoTilePilot_Landscape_82A", False)
    if ls is None:
        raise RuntimeError("ImportLandscapeFromManifest failed for TwoTilePilot!")
    ls.set_folder_path("Terrain")
    ls.set_editor_property("tags", [unreal.Name("TricityGenerated"), unreal.Name("region:mohali_82a_amity")])

    # Load approved Phase 3B materials (with verified fallbacks)
    m_asph = _load_mat(f"{SHARED_INST}/MI_Tricity_road_asphalt_patched_urban", _load_mat(f"{ENV_MAT}/MI_Env_Asphalt"))
    m_kerb = _load_mat(f"{SHARED_INST}/MI_Tricity_pave_kerb_chandigarh_bw", _load_mat(f"{ENV_MAT}/MI_Env_Kerb"))
    m_pave = _load_mat(f"{SHARED_INST}/MI_Tricity_pave_concrete_slabs", _load_mat(f"{ENV_MAT}/MI_Env_Pavement"))
    m_mark = _load_mat(f"{ENV_MAT}/MI_Env_RoadMarking")
    m_pl_cream = _load_mat(f"{SHARED_INST}/MI_Tricity_ext_plaster_cream")
    m_pl_white = _load_mat(f"{SHARED_INST}/MI_Tricity_ext_plaster_white_painted", m_pl_cream)
    m_pl_beige = _load_mat(f"{SHARED_INST}/MI_Tricity_ext_plaster_weathered_beige", m_pl_cream)
    m_brick = _load_mat(f"{SHARED_INST}/MI_Tricity_brick_punjabi_red", m_pl_cream)
    m_rcc = _load_mat(f"{SHARED_INST}/MI_Tricity_brick_rcc_raw_concrete", m_pave)
    m_roof = _load_mat(f"{SHARED_INST}/MI_Tricity_roof_waterproofed_concrete", m_pave)

    # 2. Stabilized 3D Roads (grouped by macro-tile MT_m001_m001 vs MT_p000_m001 for independent tile ownership!)
    road_mats = {
        "asphalt": m_asph, "bridge_deck": m_asph, "kerb": m_kerb,
        "pavement": m_pave, "footpath": m_pave, "marking": m_mark, "visual_skirt": m_rcc,
    }
    colliding = {"asphalt", "bridge_deck", "kerb", "pavement"}
    road_buckets = defaultdict(lambda: {"v": [], "t": []})
    for rf in sorted((V2_DIR / "roads_v2_3d").glob("T_*.json")):
        rdata = json.loads(rf.read_text(encoding="utf-8"))
        for lname, md in rdata.items():
            if not md.get("t"):
                continue
            ox, oy = md["origin"]
            if oy > 64.0 or oy < -1072.0:
                continue
            mt = "MT_m001_m001" if ox < 0.0 else "MT_p000_m001"
            mx, my = (-504.0 if mt == "MT_m001_m001" else 504.0), -504.0
            b = road_buckets[(mt, lname)]
            bi = len(b["v"])
            dx, dy = ox - mx, oy - my
            for v in md["v"]:
                b["v"].append((v[0] + dx, v[1] + dy, v[2]))
            for t in md["t"]:
                b["t"].append((t[0] + bi, t[1] + bi, t[2] + bi))

    road_actors = 0
    for (mt, lname), b in sorted(road_buckets.items()):
        if not b["t"]:
            continue
        mx = -504.0 if mt == "MT_m001_m001" else 504.0
        col = lname in colliding
        sm = _build_mesh({"origin": [mx, -504.0], "v": b["v"], "t": b["t"]},
                         f"{ASSET_ROOT}/Roads/SM_2TP_{mt}_{lname}", collide=col, uv_scale_m=3.0)
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(mx * M, 504.0 * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"TwoTile_Road_{mt}_{lname}")
        a.set_folder_path(f"Roads/{mt}")
        a.set_editor_property("tags", [unreal.Name("TricityGenerated"), unreal.Name(f"tile:{mt}"), unreal.Name("Phase3BRoad")])
        if road_mats.get(lname):
            a.static_mesh_component.set_material(0, road_mats[lname])
        if not col:
            a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            a.static_mesh_component.set_cast_shadow(False)
        road_actors += 1

    # 3. Representative Grounded Buildings across MT_m001_m001 & MT_p000_m001 (from Compiled_v2 v1.2.0!)
    all_blds = json.loads((V2_DIR / "building_foundations_all.json").read_text(encoding="utf-8"))["buildings"]
    bld_buckets = defaultdict(lambda: {"v": [], "t": []})
    bld_count = 0
    for idx, b in enumerate(all_blds):
        mt = b["owner_macro_tile"]
        if mt not in ("MT_m001_m001", "MT_p000_m001"):
            continue
        if b["exclusion_and_quarantine"]["excluded"]:
            continue
        fp = b["footprint_enu_m"]
        ring, tris = _ear_clip_2d(fp)
        if len(ring) < 3 or not tris:
            continue
        zf = b["foundation"]["z_floor_m"]
        zb = b["foundation"]["z_plinth_bottom_m"]
        h_m = 6.5 if b["category"] in ("residential", "pg", "house") else 9.0
        zr = zf + h_m
        mx = -504.0 if mt == "MT_m001_m001" else 504.0
        my = -504.0
        # Cycle regional Mohali Sector 82A plaster & brick materials
        w_key = ["wall_cream", "wall_white", "wall_beige", "wall_brick"][idx % 4]
        for target_k, z0, z1, cap in (("plinth_rcc", zb, zf, False), (w_key, zf, zr, False), ("roof_conc", zr, zr + 0.15, True)):
            bk = bld_buckets[(mt, target_k)]
            if cap:
                bi = len(bk["v"])
                for px, py in ring:
                    bk["v"].append((px - mx, py - my, z1))
                for t0, t1, t2 in tris:
                    bk["t"].append((bi + t0, bi + t1, bi + t2))
            else:
                nr = len(ring)
                for i in range(nr):
                    p0, p1 = ring[i], ring[(i + 1) % nr]
                    bi = len(bk["v"])
                    bk["v"].extend([
                        (p0[0] - mx, p0[1] - my, z0),
                        (p1[0] - mx, p1[1] - my, z0),
                        (p1[0] - mx, p1[1] - my, z1),
                        (p0[0] - mx, p0[1] - my, z1),
                    ])
                    bk["t"].extend([(bi, bi + 1, bi + 2), (bi, bi + 2, bi + 3)])
        bld_count += 1

    bld_mats = {"plinth_rcc": m_rcc, "wall_cream": m_pl_cream, "wall_white": m_pl_white,
                "wall_beige": m_pl_beige, "wall_brick": m_brick, "roof_conc": m_roof}
    for (mt, bk_name), bk in sorted(bld_buckets.items()):
        if not bk["t"]:
            continue
        mx = -504.0 if mt == "MT_m001_m001" else 504.0
        sm = _build_mesh({"origin": [mx, -504.0], "v": bk["v"], "t": bk["t"]},
                         f"{ASSET_ROOT}/Buildings/SM_2TP_{mt}_{bk_name}", collide=True, uv_scale_m=2.5)
        a = actors_sub.spawn_actor_from_object(sm, unreal.Vector(mx * M, 504.0 * M, 0.0), unreal.Rotator())
        a.set_actor_label(f"TwoTile_Bld_{mt}_{bk_name}")
        a.set_folder_path(f"Buildings/{mt}")
        a.set_editor_property("tags", [unreal.Name("TricityGenerated"), unreal.Name(f"tile:{mt}"), unreal.Name("Phase3BBld")])
        if bld_mats.get(bk_name):
            a.static_mesh_component.set_material(0, bld_mats[bk_name])

    # 4. Safe Lean STF Vegetation (Milestone 13 lesson: NO complex tree collision -> zero vehicle tree-launch bugs!)
    sm_tree = unreal.load_asset("/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/SM_green-tree01")
    sm_bush = unreal.load_asset("/Game/STF/Pack03-LandscapePro/Environment/Foliage/Bush/SM_bush01")
    rng = np.random.default_rng(8201)
    veg_spawned = 0
    for mt, x_lo, x_hi in (("MT_m001_m001", -980.0, -20.0), ("MT_p000_m001", 20.0, 980.0)):
        t_tfs, b_tfs = [], []
        for gx in range(int(x_lo), int(x_hi), 36):
            for gy in range(-980, -20, 36):
                wx = gx + float(rng.uniform(-10, 10))
                wy = gy + float(rng.uniform(-10, 10))
                # Quick terrain height from u16_south
                c = max(0, min(1008, int(round((wx - (-1008.0)) / 2.0))))
                r = max(0, min(504, int(round((0.0 - wy) / 2.0))))
                wz = (float(u16_south[r, c]) - 32768.0) / 64.0
                # Skip road & building overlap check via fast raycast
                hit = tlib.trace_vertical_down(world, wx * M, -wy * M, (wz + 30.0) * M, (wz - 5.0) * M)
                if not hit or "Landscape" not in str(hit[2]):
                    continue
                if rng.random() < 0.45:
                    t_tfs.append(unreal.Transform(
                        location=unreal.Vector(wx * M, -wy * M, (wz - 0.25) * M),
                        rotation=unreal.Rotator(0.0, 0.0, float(rng.uniform(0, 360))),
                        scale=unreal.Vector(*([float(rng.uniform(0.95, 1.35))] * 3)),
                    ))
                else:
                    b_tfs.append(unreal.Transform(
                        location=unreal.Vector(wx * M, -wy * M, (wz - 0.08) * M),
                        rotation=unreal.Rotator(0.0, 0.0, float(rng.uniform(0, 360))),
                        scale=unreal.Vector(*([float(rng.uniform(0.75, 1.15))] * 3)),
                    ))
        act_v, root_v = spawn_hism_container_actor(world, f"TwoTile_Veg_{mt}", f"Vegetation/{mt}")
        act_v.set_editor_property("tags", [unreal.Name("TricityGenerated"), unreal.Name(f"tile:{mt}"), unreal.Name("Phase3BVeg")])
        if sm_tree and t_tfs:
            veg_spawned += add_hism_instances(act_v, root_v, "HISM_Trees", sm_tree, t_tfs, enable_collision=False, cast_shadow=True, start_cull_cm=0, end_cull_cm=150000)
        if sm_bush and b_tfs:
            veg_spawned += add_hism_instances(act_v, root_v, "HISM_Bushes", sm_bush, b_tfs, enable_collision=False, cast_shadow=False, start_cull_cm=0, end_cull_cm=22000)

    # 5. Pick drivable lane crossing X = 0.0 m (MT_m001_m001 <-> MT_p000_m001 seam!) for PlayerStart & seam test
    lanes = json.loads((V2_DIR / "lanes_3d.json").read_text(encoding="utf-8"))["lanes"]
    seam_lane = None
    for ln in lanes:
        pts = ln["points"]
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        if min(xs) < -20.0 and max(xs) > 20.0 and min(ys) > -950.0 and max(ys) < -50.0:
            if seam_lane is None or ln["length_m"] > seam_lane["length_m"]:
                seam_lane = ln
    if seam_lane is None:
        seam_lane = next(l for l in lanes if l["points"][0][1] < -50.0)
    sp0 = seam_lane["points"][0]
    sp1 = seam_lane["points"][min(2, len(seam_lane["points"]) - 1)]
    yaw_ue = -math.degrees(math.atan2(sp1[1] - sp0[1], sp1[0] - sp0[0]))

    ps = actors_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(sp0[0] * M, -sp0[1] * M, (sp0[2] + 0.9) * M), unreal.Rotator(0.0, 0.0, yaw_ue))
    ps.set_actor_label("TwoTilePilot_PlayerStart")
    gm = unreal.load_asset(GM_BP)
    if gm:
        world.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())

    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    return world, {
        "road_actors": road_actors,
        "buildings_grounded": bld_count,
        "veg_instances": veg_spawned,
        "seam_lane": seam_lane,
        "sp0": sp0,
    }


_tt_state = {"phase": 0, "busy": False, "t": 0.0, "frames": 0, "handle": None, "meta": None}


def _tt_tick(dt):
    if _tt_state["phase"] >= 99 or _tt_state["busy"]:
        return
    _tt_state["t"] += min(float(dt), 0.25)
    _tt_state["frames"] += 1
    if _tt_state["phase"] == 0:
        if _tt_state["frames"] < 5:
            return
        _tt_state["busy"] = True
        try:
            _tt_state["meta"] = build_all()
            _tt_state["phase"] = 1
            _tt_state["t"] = 0.0
            _tt_state["frames"] = 0
            log("Map built & saved -> waiting 8s for SM6 shader cache & Chaos physics registration...")
        except Exception as exc:
            import traceback
            unreal.log_error(f"[TwoTilePilot82A] BUILD FAILED: {exc}\n{traceback.format_exc()}")
            _tt_state["phase"] = 99
            unreal.unregister_slate_post_tick_callback(_tt_state["handle"])
            unreal.SystemLibrary.quit_editor()
        finally:
            _tt_state["busy"] = False
        return

    if _tt_state["phase"] == 1:
        if _tt_state["t"] < 8.0 or _tt_state["frames"] < 20:
            return
        _tt_state["busy"] = True
        try:
            world, meta = _tt_state["meta"]
            seam_diffs_cm = []
            for sy in range(-950, -40, 45):
                h_l = tlib.trace_vertical_down(world, -10.0, -sy * M, 5000.0, -5000.0)
                h_r = tlib.trace_vertical_down(world, 10.0, -sy * M, 5000.0, -5000.0)
                if h_l and h_r:
                    seam_diffs_cm.append(round(abs(float(h_r[0]) - float(h_l[0])), 3))
            rep = {
                "schema": "tricity-two-tile-pilot-report-v1",
                "map": MAP_PATH,
                "macro_tiles": ["MT_m001_m001", "MT_p000_m001"],
                "road_actors": meta["road_actors"],
                "buildings_grounded": meta["buildings_grounded"],
                "veg_instances": meta["veg_instances"],
                "seam_crossing_lane_id": meta["seam_lane"]["id"],
                "seam_crossing_start_m": meta["sp0"],
                "seam_crossing_points_m": meta["seam_lane"]["points"],
                "x0_border_collision_step_cm_p95": round(float(np.percentile(seam_diffs_cm, 95)), 2) if seam_diffs_cm else None,
                "x0_border_collision_step_cm_max": round(float(max(seam_diffs_cm)), 2) if seam_diffs_cm else None,
                "x0_border_samples": len(seam_diffs_cm),
            }
            P3B_DIR.mkdir(parents=True, exist_ok=True)
            (P3B_DIR / "ue_two_tile_pilot_build_report.json").write_text(json.dumps(rep, indent=2), encoding="utf-8")
            log(f"COMPLETE: {json.dumps({k: v for k, v in rep.items() if k != 'seam_crossing_points_m'})}")
        except Exception as exc:
            import traceback
            unreal.log_error(f"[TwoTilePilot82A] AUDIT FAILED: {exc}\n{traceback.format_exc()}")
        finally:
            _tt_state["phase"] = 99
            _tt_state["busy"] = False
            unreal.unregister_slate_post_tick_callback(_tt_state["handle"])
            unreal.SystemLibrary.quit_editor()


_tt_state["handle"] = unreal.register_slate_post_tick_callback(_tt_tick)
log("Armed Two-Tile Pilot builder via Slate post-tick callback...")
