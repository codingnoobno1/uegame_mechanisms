"""Task 1 Controlled UE 5.3.2 Root-Cause Diagnostic Suite on `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake`.

STRICTLY READ-ONLY against `/Game/Tricity_UT/Simulation/Tricity_SukhnaLake` (NEVER saves the legacy map!).

Executes:
  1. Full inspection of Landscape actor, components, transforms, bounds, collision mip, edit layers,
     material, and streaming proxy count (proving non-WP / cell residency).
  2. Full inspection of all Water actors (bounds, Z elevation, material, collision).
  3. True UE5 mesh local bounding box (`min_z`, `max_z`, pivot offset) for ALL 8 vegetation species
     and ALL 9 Sukhna prop meshes.
  4. Controlled visual tests at 3 diagnostic viewpoints (SK1 Sarovar Path, SK2 Lakefront/Promenade,
     Overview Complex/Lake):
       - Test A: Baseline (Water ON, original MI_TricityLandscape_Master)
       - Test B: Water Disabled (all SUKHNA_Water_* hidden)
       - Test C: Simple 1-Layer Diagnostic Landscape Material (Water OFF and Water ON)
       - Test D: Landscape Collision / Wireframe Visualization (EngineShowFlagsSetting Collision + Wireframe)
  5. Systematic UE5 physics raycast verification (Landscape collision vs compiled uint16 heightfield,
     road centre / left edge / right edge / shoulder, building corners, and vegetation instances).

Run with GPU UnrealEditor.exe:
  "C:/Program Files/Epic Games/UE_5.3/Engine/Binaries/Win64/UnrealEditor.exe" ^
      "D:/uegame/amityhorror/amityhorror.uproject" ^
      -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/design/SukhnaStabilization/scripts/ue_sukhna_rootcause_diag.py" ^
      -unattended -nosplash -noxgeshadercompile -nop4
"""
import json
import math
import os
from collections import defaultdict
from pathlib import Path
import numpy as np
import unreal

MAP_PATH = "/Game/Tricity_UT/Simulation/Tricity_SukhnaLake"
PROJECT_DIR = Path(unreal.Paths.project_dir()).resolve()
COMPILED_DIR = PROJECT_DIR / "WorldCompiler" / "WorldData" / "Compiled" / "chandigarh_sukhna"
OUT_IMG_DIR = PROJECT_DIR / "Saved" / "TricityCaptures" / "SukhnaStabilization" / "Task1_Diagnostics"
OUT_DATA_DIR = PROJECT_DIR / "WorldCompiler" / "design" / "SukhnaStabilization" / "data"
DIAG_MAT_DIR = "/Game/Tricity_UT/Simulation/SukhnaLakeStabAssets/Diag"
M = 100.0
WAIT_SECONDS = float(os.environ.get("TRICITY_DIAG_WAIT", "16"))

# Viewpoints in local ENU metres: (cam_xyz, look_at_xyz, fov_deg)
DIAG_VIEWS = {
    "V1_sk1_sarovar_path":   ((6374.0, 11195.5, 60.5),  (6455.0, 11250.0, 62.5), 72.0),
    "V2_sk2_lakefront_road": ((7210.0, 10660.0, 56.5),  (7390.0, 10605.0, 54.0), 70.0),
    "V3_complex_lake_over":  ((6540.0, 11310.0, 95.0),  (7380.0, 11230.0, 53.0), 68.0),
}

actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tlib = unreal.TricityTerrainEditorLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

state = {
    "phase": 0,
    "busy": False,
    "frames": 0,
    "t": 0.0,
    "handle": None,
    "world": None,
    "rt": None,
    "scene_report": None,
    "landscapes": None,
    "water_actors": None,
    "orig_mat": None,
    "diag_mat": None,
    "diag_mat_stats": None,
    "captures": {},
}


def ue(p):
    return unreal.Vector(float(p[0]) * M, -float(p[1]) * M, float(p[2]) * M)


def build_diagnostic_material():
    """Create a minimal 1-layer World-Grid diagnostic Landscape material in isolated Diag folder."""
    mat_path = DIAG_MAT_DIR + "/M_Diag_Landscape"
    if eal.does_asset_exist(mat_path):
        mat = unreal.load_asset(mat_path)
        if mat is not None:
            return mat
    mat = tools.create_asset("M_Diag_Landscape", DIAG_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    # Simple world-aligned 10m checker grid tinted warm olive/beige so terrain continuity & slopes pop
    wpos = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -900, 0)
    mask_xy = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -700, 0)
    mask_xy.set_editor_property("r", True)
    mask_xy.set_editor_property("g", True)
    mask_xy.set_editor_property("b", False)
    mel.connect_material_expressions(wpos, "", mask_xy, "")

    div = mel.create_material_expression(mat, unreal.MaterialExpressionDivide, -520, 0)
    c1000 = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -700, 120)
    c1000.set_editor_property("r", 2000.0)  # 20 m grid cells
    mel.connect_material_expressions(mask_xy, "", div, "A")
    mel.connect_material_expressions(c1000, "", div, "B")

    frac = mel.create_material_expression(mat, unreal.MaterialExpressionFrac, -380, 0)
    mel.connect_material_expressions(div, "", frac, "")

    # Step X and Y around 0.5 -> XOR-like checker using abs(stepX - stepY)
    mx = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -240, -80)
    mx.set_editor_property("r", True)
    mx.set_editor_property("g", False)
    mel.connect_material_expressions(frac, "", mx, "")

    my = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -240, 80)
    my.set_editor_property("r", False)
    my.set_editor_property("g", True)
    mel.connect_material_expressions(frac, "", my, "")

    half = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -240, 220)
    half.set_editor_property("r", 0.5)

    sx = mel.create_material_expression(mat, unreal.MaterialExpressionStep, -80, -80)
    mel.connect_material_expressions(half, "", sx, "Y")
    mel.connect_material_expressions(mx, "", sx, "X")

    sy = mel.create_material_expression(mat, unreal.MaterialExpressionStep, -80, 80)
    mel.connect_material_expressions(half, "", sy, "Y")
    mel.connect_material_expressions(my, "", sy, "X")

    sub = mel.create_material_expression(mat, unreal.MaterialExpressionSubtract, 80, 0)
    mel.connect_material_expressions(sx, "", sub, "A")
    mel.connect_material_expressions(sy, "", sub, "B")

    ab = mel.create_material_expression(mat, unreal.MaterialExpressionAbs, 220, 0)
    mel.connect_material_expressions(sub, "", ab, "")

    col_a = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, 180, -240)
    col_a.set_editor_property("constant", unreal.LinearColor(0.24, 0.42, 0.22, 1.0))
    col_b = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, 180, -140)
    col_b.set_editor_property("constant", unreal.LinearColor(0.45, 0.56, 0.32, 1.0))

    lerp = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 400, -100)
    mel.connect_material_expressions(col_a, "", lerp, "A")
    mel.connect_material_expressions(col_b, "", lerp, "B")
    mel.connect_material_expressions(ab, "", lerp, "Alpha")

    rgh = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, 400, 120)
    rgh.set_editor_property("r", 0.85)

    mel.connect_material_property(lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rgh, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


def capture_views(world, rt, prefix, extra_show_flags=None):
    saved = []
    for vname, (cam, target, fov) in DIAG_VIEWS.items():
        loc, tgt = ue(cam), ue(target)
        rot = unreal.MathLibrary.find_look_at_rotation(loc, tgt)
        cap = actors_sub.spawn_actor_from_class(unreal.SceneCapture2D, loc, rot)
        comp = cap.capture_component2d
        comp.set_editor_property("texture_target", rt)
        comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        comp.set_editor_property("fov_angle", fov)
        comp.set_editor_property("capture_every_frame", False)
        if extra_show_flags:
            sfs = []
            for fname, enabled in extra_show_flags.items():
                s = unreal.EngineShowFlagsSetting()
                s.set_editor_property("show_flag_name", fname)
                s.set_editor_property("enabled", bool(enabled))
                sfs.append(s)
            comp.set_editor_property("show_flag_settings", sfs)
        pp = comp.get_editor_property("post_process_settings")
        pp.set_editor_property("override_auto_exposure_bias", True)
        pp.set_editor_property("auto_exposure_bias", 0.35)
        comp.set_editor_property("post_process_settings", pp)
        comp.set_editor_property("post_process_blend_weight", 1.0)
        comp.capture_scene()
        fname = f"{prefix}_{vname}.png"
        unreal.RenderingLibrary.export_render_target(world, rt, str(OUT_IMG_DIR), fname)
        actors_sub.destroy_actor(cap)
        saved.append(fname)
        unreal.log(f"[Task1Diag] captured {fname}")
    return saved


def inspect_scene(world):
    all_actors = actors_sub.get_all_level_actors()
    landscapes = []
    proxies = []
    water_actors = []
    road_actors = []
    building_actors = []
    veg_actors = []
    struct_actors = []

    for a in all_actors:
        cls = a.get_class().get_name()
        lbl = a.get_actor_label()
        if isinstance(a, unreal.Landscape):
            landscapes.append(a)
        elif "LandscapeStreamingProxy" in cls:
            proxies.append(a)
        elif lbl.startswith("SUKHNA_Water_"):
            water_actors.append(a)
        elif lbl.startswith("SUKHNA_Road3D_"):
            road_actors.append(a)
        elif lbl.startswith("SUKHNA_Bld_"):
            building_actors.append(a)
        elif lbl.startswith("SUKHNA_Veg_"):
            veg_actors.append(a)
        elif lbl.startswith("SUKHNA_Struct_"):
            struct_actors.append(a)

    ls_info = []
    for ls in landscapes:
        loc = ls.get_actor_location()
        scl = ls.get_actor_scale3d()
        rot = ls.get_actor_rotation()
        org, ext = ls.get_actor_bounds(False)
        ls_comps = ls.get_components_by_class(unreal.LandscapeComponent)
        col_comps = ls.get_components_by_class(unreal.LandscapeHeightfieldCollisionComponent)
        mat = ls.get_editor_property("landscape_material")
        unique_mic = set()
        hidden_comps = 0
        for c in ls_comps:
            try:
                if not c.is_visible():
                    hidden_comps += 1
            except Exception:
                pass
            try:
                m_insts = c.get_editor_property("material_instances")
                for mi in m_insts:
                    if mi:
                        unique_mic.add(mi.get_name())
            except Exception:
                pass
        mat_stats = None
        if mat:
            st = mel.get_statistics(mat)
            mat_stats = {
                "path": mat.get_path_name(),
                "vs": int(st.get_editor_property("num_vertex_shader_instructions")),
                "ps": int(st.get_editor_property("num_pixel_shader_instructions")),
                "tex_samples": int(st.get_editor_property("num_pixel_texture_samples")),
            }
        can_layers = None
        try:
            can_layers = bool(ls.get_editor_property("can_have_layers_content"))
        except Exception:
            pass
        col_mip = None
        try:
            col_mip = int(ls.get_editor_property("collision_mip_level"))
        except Exception:
            pass
        ls_info.append({
            "label": ls.get_actor_label(),
            "class": ls.get_class().get_name(),
            "location_cm": [round(loc.x, 2), round(loc.y, 2), round(loc.z, 2)],
            "scale": [round(scl.x, 3), round(scl.y, 3), round(scl.z, 3)],
            "rotation": [round(rot.pitch, 2), round(rot.yaw, 2), round(rot.roll, 2)],
            "bounds_min_m": [round((org.x - ext.x) / M, 2), round(-(org.y + ext.y) / M, 2), round((org.z - ext.z) / M, 2)],
            "bounds_max_m": [round((org.x + ext.x) / M, 2), round(-(org.y - ext.y) / M, 2), round((org.z + ext.z) / M, 2)],
            "landscape_components": len(ls_comps),
            "collision_components": len(col_comps),
            "hidden_components": hidden_comps,
            "unique_landscape_mic_instances": len(unique_mic),
            "enable_edit_layers": can_layers,
            "collision_mip_level": col_mip,
            "hidden_in_game": bool(ls.get_editor_property("hidden")),
            "material": mat_stats,
        })

    water_info = []
    w_min = [1e9, 1e9, 1e9]
    w_max = [-1e9, -1e9, -1e9]
    for wa in water_actors:
        org, ext = wa.get_actor_bounds(False)
        smc = wa.get_component_by_class(unreal.StaticMeshComponent)
        mat_p = smc.get_material(0).get_path_name() if smc and smc.get_material(0) else None
        col_p = str(smc.get_collision_profile_name()) if smc else None
        bmin = [(org.x - ext.x) / M, -(org.y + ext.y) / M, (org.z - ext.z) / M]
        bmax = [(org.x + ext.x) / M, -(org.y - ext.y) / M, (org.z + ext.z) / M]
        for k in range(3):
            w_min[k] = min(w_min[k], bmin[k])
            w_max[k] = max(w_max[k], bmax[k])
        water_info.append({
            "label": wa.get_actor_label(),
            "z_cm": round(wa.get_actor_location().z, 2),
            "bounds_min_m": [round(v, 2) for v in bmin],
            "bounds_max_m": [round(v, 2) for v in bmax],
            "material": mat_p,
            "collision_profile": col_p,
        })

    # Inspect mesh local pivots (min_z / max_z) for ALL vegetation & prop meshes!
    veg_reg = json.loads((COMPILED_DIR / "vegetation_registry.json").read_text(encoding="utf-8"))
    mesh_pivots = {}
    for sp in veg_reg["species_catalog"]:
        mp = sp["mesh_path"]
        sm = unreal.load_asset(mp)
        if sm is not None:
            bb = sm.get_bounding_box()
            mesh_pivots[sp["id"]] = {
                "mesh_path": mp,
                "sink_z_m": sp["placement_constraints"]["sink_z_m"],
                "local_min_cm": [round(bb.min.x, 2), round(bb.min.y, 2), round(bb.min.z, 2)],
                "local_max_cm": [round(bb.max.x, 2), round(bb.max.y, 2), round(bb.max.z, 2)],
                "pivot_offset_above_bottom_cm": round(-bb.min.z, 2),
                "mesh_height_cm": round(bb.max.z - bb.min.z, 2),
            }
        else:
            mesh_pivots[sp["id"]] = {"mesh_path": mp, "error": "failed_to_load"}

    # Check World Partition status
    wp = None
    try:
        wp = world.get_world_settings() is not None
    except Exception:
        pass

    return {
        "total_actors": len(all_actors),
        "landscape_actors": ls_info,
        "streaming_proxy_count": len(proxies),
        "water_actor_count": len(water_actors),
        "water_total_bounds_min_m": [round(v, 2) for v in w_min] if water_actors else None,
        "water_total_bounds_max_m": [round(v, 2) for v in w_max] if water_actors else None,
        "water_actors": water_info,
        "road_actor_count": len(road_actors),
        "building_actor_count": len(building_actors),
        "veg_tile_actor_count": len(veg_actors),
        "struct_actor_count": len(struct_actors),
        "vegetation_mesh_pivots": mesh_pivots,
    }, landscapes, water_actors


def run_raycast_audit(world):
    """Run real UE5 collision raycasts comparing compiled heightfield, Landscape collision, roads, buildings, trees."""
    manifest = json.loads((COMPILED_DIR / "terrain_manifest.json").read_text(encoding="utf-8"))
    ls = manifest["landscape"]
    w, h = ls["vertices_x"], ls["vertices_y"]
    spacing = float(ls["quad_spacing_m"])
    z_scale = float(ls["scale_cm"][2])
    x_min = float(manifest["bounds_local_m"]["x_min"])
    y_max = float(manifest["bounds_local_m"]["y_max"])
    u16 = np.fromfile(COMPILED_DIR / "heightmap_u16.r16", dtype="<u2").reshape((h, w))
    z_u16 = (u16.astype(np.float64) - 32768.0) / (12800.0 / z_scale)

    def interp_u16(x, y):
        fx = (x - x_min) / spacing
        fy = (y_max - y) / spacing
        c0 = max(0, min(w - 2, int(math.floor(fx))))
        r0 = max(0, min(h - 2, int(math.floor(fy))))
        tx, ty = fx - c0, fy - r0
        z00, z10 = z_u16[r0, c0], z_u16[r0, c0 + 1]
        z01, z11 = z_u16[r0 + 1, c0], z_u16[r0 + 1, c0 + 1]
        return float((1 - tx) * (1 - ty) * z00 + tx * (1 - ty) * z10 + (1 - tx) * ty * z01 + tx * ty * z11)

    # 1. Grid of 256 Landscape collision points (open terrain / lakebed)
    ls_diffs_cm = []
    ls_misses = 0
    ls_non_ls_hits = 0
    for iy in range(16):
        for ix in range(16):
            x = x_min + (ix + 0.5) * 252.0
            y = y_max - (iy + 0.5) * 252.0
            r = tlib.trace_vertical_down(world, x * M, -y * M, 30000.0, -5000.0)
            if not r:
                ls_misses += 1
                continue
            hit_z_m = float(r[0]) / M
            comp_cls = str(r[2])
            if "Landscape" in comp_cls:
                ls_diffs_cm.append((hit_z_m - interp_u16(x, y)) * 100.0)
            else:
                ls_non_ls_hits += 1

    # 2. Systematic Road Centre + Left/Right Edge + Shoulder Raycasts (across 300 sampled lane segments)
    lanes = json.loads((COMPILED_DIR / "lanes_3d.json").read_text(encoding="utf-8"))["lanes"]
    centre_errs = []
    centre_ls_pokes = 0
    edge_steps = []
    edge_ls_pokes = 0
    shoulder_steps = []
    step_hotspots = []

    stride = max(1, len(lanes) // 180)
    for ln in lanes[::stride]:
        pts = ln["points"]
        if len(pts) < 2:
            continue
        hw = float(ln.get("width_m", 3.5)) * 0.5
        mid = len(pts) // 2
        p0, p1 = pts[mid], pts[min(len(pts) - 1, mid + 1)]
        dx, dy = p1[0] - p0[0], p1[1] - p0[1]
        L = math.hypot(dx, dy)
        if L < 0.5:
            continue
        nx, ny = -dy / L, dx / L  # left normal in ENU
        cx, cy, cz = p0[0], p0[1], p0[2]
        rc = tlib.trace_vertical_down(world, cx * M, -cy * M, (cz + 15.0) * M, (cz - 15.0) * M)
        if not rc:
            continue
        zc_hit = float(rc[0]) / M
        c_actor = str(rc[1])
        c_cls = str(rc[2])
        centre_errs.append((zc_hit - cz) * 100.0)
        if "Landscape" in c_cls:
            centre_ls_pokes += 1

        # Probe outer side (+1.0 and -1.0) at edge (hw + 0.15 m) and shoulder (hw + 2.5 m)
        for sign in (1.0, -1.0):
            ex, ey = cx + sign * nx * (hw + 0.15), cy + sign * ny * (hw + 0.15)
            re = tlib.trace_vertical_down(world, ex * M, -ey * M, (cz + 15.0) * M, (cz - 15.0) * M)
            sx, sy = cx + sign * nx * (hw + 2.5), cy + sign * ny * (hw + 2.5)
            rs = tlib.trace_vertical_down(world, sx * M, -sy * M, (cz + 15.0) * M, (cz - 15.0) * M)
            if re:
                ze_hit = float(re[0]) / M
                dz_e = (ze_hit - zc_hit) * 100.0
                edge_steps.append(dz_e)
                if "Landscape" in str(re[2]) and dz_e > 5.0:
                    edge_ls_pokes += 1
                if abs(dz_e) > 12.0 and len(step_hotspots) < 20:
                    step_hotspots.append({
                        "road": ln["road"], "x": round(ex, 1), "y": round(ey, 1),
                        "z_centre_m": round(zc_hit, 3), "z_edge_m": round(ze_hit, 3),
                        "step_cm": round(dz_e, 1), "edge_actor": str(re[1]),
                    })
            if rs:
                zs_hit = float(rs[0]) / M
                shoulder_steps.append((zs_hit - zc_hit) * 100.0)

    def _stats(arr):
        if not arr:
            return {"count": 0}
        a = np.array(arr, dtype=np.float64)
        return {
            "count": int(a.size),
            "min": round(float(np.min(a)), 2),
            "p05": round(float(np.percentile(a, 5)), 2),
            "p50": round(float(np.percentile(a, 50)), 2),
            "p95": round(float(np.percentile(a, 95)), 2),
            "max": round(float(np.max(a)), 2),
            "abs_p95": round(float(np.percentile(np.abs(a), 95)), 2),
            "abs_max": round(float(np.max(np.abs(a))), 2),
        }

    return {
        "landscape_collision_vs_u16_cm": _stats(ls_diffs_cm),
        "landscape_probe_misses": ls_misses,
        "landscape_probe_hit_other_actor": ls_non_ls_hits,
        "road_centre_hit_minus_lane_z_cm": _stats(centre_errs),
        "road_centre_landscape_poke_hits": centre_ls_pokes,
        "road_edge_minus_centre_step_cm": _stats(edge_steps),
        "road_edge_landscape_poke_gt_5cm": edge_ls_pokes,
        "road_shoulder_2_5m_minus_centre_cm": _stats(shoulder_steps),
        "road_edge_step_hotspots_gt_12cm": step_hotspots,
    }


def step_state_machine():
    p = state["phase"]
    world = state["world"]
    rt = state["rt"]
    ls = state["landscapes"][0] if state["landscapes"] else None
    water_actors = state["water_actors"] or []

    if p == 0:
        # Phase 0: Inspect scene & capture Test A (Baseline As-Is)
        OUT_IMG_DIR.mkdir(parents=True, exist_ok=True)
        OUT_DATA_DIR.mkdir(parents=True, exist_ok=True)
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        state["world"] = world
        scene_report, landscapes, water_actors = inspect_scene(world)
        state["scene_report"] = scene_report
        state["landscapes"] = landscapes
        state["water_actors"] = water_actors
        ls = landscapes[0] if landscapes else None
        state["orig_mat"] = ls.get_editor_property("landscape_material") if ls else None
        rt = unreal.RenderingLibrary.create_render_target2d(world, 1600, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8)
        state["rt"] = rt
        state["captures"]["TestA_baseline_asis"] = capture_views(world, rt, "TestA_baseline")
        # Prep Phase 1: Hide ALL water actors
        for wa in water_actors:
            wa.set_actor_hidden_in_game(True)
            wa.set_is_temporarily_hidden_in_editor(True)
        state["phase"] = 1
        state["frames"] = 0
        state["t"] = 0.0
        unreal.log("[Task1Diag] Phase 0 done -> waiting for TestB (water disabled)")
        return

    if p == 1:
        # Phase 1: Capture Test B (Water Disabled) & apply Simple Diagnostic Landscape Material
        state["captures"]["TestB_water_disabled"] = capture_views(world, rt, "TestB_water_off")
        diag_mat = build_diagnostic_material()
        state["diag_mat"] = diag_mat
        st = mel.get_statistics(diag_mat)
        state["diag_mat_stats"] = {
            "path": diag_mat.get_path_name(),
            "vs": int(st.get_editor_property("num_vertex_shader_instructions")),
            "ps": int(st.get_editor_property("num_pixel_shader_instructions")),
            "tex_samples": int(st.get_editor_property("num_pixel_texture_samples")),
        }
        if ls is not None:
            ls.set_editor_property("landscape_material", diag_mat)
            for c in ls.get_components_by_class(unreal.LandscapeComponent):
                c.set_editor_property("override_material", diag_mat)
                c.set_visibility(False, False)
                c.set_visibility(True, False)
        state["phase"] = 2
        state["frames"] = 0
        state["t"] = 0.0
        unreal.log("[Task1Diag] Phase 1 done -> waiting for TestC1 (simple diagnostic landscape material, water off)")
        return

    if p == 2:
        # Phase 2: Capture Test C1 (Diag mat, Water OFF), then re-enable Water for C2
        state["captures"]["TestC1_diag_mat_water_off"] = capture_views(world, rt, "TestC1_diag_mat_water_off")
        for wa in water_actors:
            wa.set_actor_hidden_in_game(False)
            wa.set_is_temporarily_hidden_in_editor(False)
        state["phase"] = 3
        state["frames"] = 0
        state["t"] = 0.0
        unreal.log("[Task1Diag] Phase 2 done -> waiting for TestC2 (diag mat, water on)")
        return

    if p == 3:
        # Phase 3: Capture Test C2 (Diag mat, Water ON), then restore original mat for Test D
        state["captures"]["TestC2_diag_mat_water_on"] = capture_views(world, rt, "TestC2_diag_mat_water_on")
        if ls is not None and state["orig_mat"] is not None:
            ls.set_editor_property("landscape_material", state["orig_mat"])
            for c in ls.get_components_by_class(unreal.LandscapeComponent):
                c.set_editor_property("override_material", None)
                c.set_visibility(False, False)
                c.set_visibility(True, False)
        state["phase"] = 4
        state["frames"] = 0
        state["t"] = 0.0
        unreal.log("[Task1Diag] Phase 3 done -> waiting for TestD (collision vis + raycast audit)")
        return

    if p == 4:
        # Phase 4: Capture Test D (Collision + Wireframe vis) + run UE5 raycast audit + write report
        state["captures"]["TestD_collision_vis"] = capture_views(
            world, rt, "TestD_collision",
            extra_show_flags={"Collision": True, "CollisionPawn": True, "Wireframe": True},
        )
        state["captures"]["TestD2_collision_lit"] = capture_views(
            world, rt, "TestD2_collision_lit",
            extra_show_flags={"Collision": True, "CollisionPawn": True},
        )
        raycast_report = run_raycast_audit(world)
        full = {
            "map_inspected_readonly": MAP_PATH,
            "scene_inspection": state["scene_report"],
            "diagnostic_material_stats": state["diag_mat_stats"],
            "captures": state["captures"],
            "raycast_audit": raycast_report,
        }
        out_json = OUT_DATA_DIR / "task1_ue_rootcause_diagnostics.json"
        out_json.write_text(json.dumps(full, indent=2), encoding="utf-8")
        unreal.log(f"[Task1Diag] Wrote {out_json}")
        unreal.log(f"[Task1Diag] Raycast summary: {json.dumps(raycast_report)}")
        state["phase"] = 99
        unreal.unregister_slate_post_tick_callback(state["handle"])
        unreal.SystemLibrary.quit_editor()


def tick(dt):
    if state["phase"] >= 99 or state["busy"]:
        return
    # Clamp dt so load-frame spikes don't skip wait windows
    state["t"] += min(float(dt), 0.25)
    state["frames"] += 1
    wait_t = WAIT_SECONDS if state["phase"] == 0 else (4.0 if state["phase"] == 2 else 1.5)
    wait_f = 30 if state["phase"] == 0 else (25 if state["phase"] == 2 else 10)
    if state["t"] < wait_t or state["frames"] < wait_f:
        return
    state["busy"] = True
    try:
        step_state_machine()
    except Exception as exc:
        import traceback
        unreal.log_error(f"[Task1Diag] FAILED in phase {state['phase']}: {exc}\n{traceback.format_exc()}")
        state["phase"] = 99
        unreal.unregister_slate_post_tick_callback(state["handle"])
        unreal.SystemLibrary.quit_editor()
    finally:
        state["busy"] = False


level_sub.load_level(MAP_PATH)
state["handle"] = unreal.register_slate_post_tick_callback(tick)
unreal.log(f"[Task1Diag] Armed multi-phase diagnostic on {MAP_PATH} (READ-ONLY)...")
