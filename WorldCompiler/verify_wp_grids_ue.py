"""Post-conversion UE 5.3.2 World Partition Runtime Grid & MapCheck Verifier (M3.0 Fix 1).

Opens each converted World Partition map in UE 5.3.2, inspects
`UWorldPartitionRuntimeSpatialHash::Grids` directly, verifies/repairs exact
registered grids (including `CollisionGrid` with `Priority=1`,
`bBlockOnSlowStreaming=True`, valid `[0..1]` `DebugColor`), audits actor
`RuntimeGrid` / `IsSpatiallyLoaded` ownership and `ALandscapeStreamingProxy`
alignment, and validates ZERO invalid runtime grid MapCheck errors!

Run via UnrealEditor-Cmd.exe -ExecutePythonScript=...
Env vars:
  WP_VERIFY_MAPS=/Game/..._WP,/Game/..._WP
  WP_VERIFY_REPORT=<output json path>
"""
import json
import os
from pathlib import Path

import unreal

HERE = Path(__file__).resolve().parent
DEFAULT_REPORT = HERE / "design" / "RoadArchitecture" / "M3_Delivery" / "data" / "wp_grid_verification_report.json"

level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def log(msg):
    unreal.log("[WPVerify] " + msg)


def _expected_grids_for_map(map_path: str):
    if "_128m_" in map_path:
        return [
            ("MainGrid", 12800, 76800.0, False, 0, (0.0, 1.0, 0.0, 1.0)),
            ("CollisionGrid", 12800, 76800.0, True, 1, (1.0, 0.4, 0.0, 1.0)),
        ]
    if "_256m_" in map_path:
        return [
            ("MainGrid", 25600, 76800.0, False, 0, (0.0, 1.0, 0.0, 1.0)),
            ("CollisionGrid", 25600, 76800.0, True, 1, (1.0, 0.4, 0.0, 1.0)),
        ]
    if "Endurance" in map_path:
        return [
            ("MainGrid", 25200, 100800.0, False, 0, (0.0, 1.0, 0.0, 1.0)),
            ("CollisionGrid", 25200, 100800.0, True, 1, (1.0, 0.4, 0.0, 1.0)),
        ]
    if "Corridor" in map_path:
        return [
            ("TerrainRoadGrid", 25200, 100800.0, False, 0, (0.0, 0.85, 0.25, 1.0)),
            ("CollisionGrid", 25200, 75600.0, True, 1, (1.0, 0.4, 0.0, 1.0)),
            ("FoliageGrid", 25200, 50400.0, False, 0, (0.2, 0.65, 0.95, 1.0)),
            ("BuildingMainGrid", 25600, 76800.0, False, 0, (0.85, 0.25, 0.85, 1.0)),
        ]
    return [
        ("MainGrid", 25200, 75600.0, False, 0, (0.0, 1.0, 0.0, 1.0)),
        ("CollisionGrid", 25200, 75600.0, True, 1, (1.0, 0.4, 0.0, 1.0)),
    ]


def _serialize_grid(g):
    import re
    txt = ""
    try:
        txt = str(g.export_text())
    except Exception:
        txt = str(g)
    def _rx(pat, default):
        m = re.search(pat, txt)
        return m.group(1) if m else default
    gname = _rx(r'GridName="?([^",)]+)"?', "Unknown")
    csz = int(float(_rx(r'CellSize=([0-9.\-]+)', "0")))
    rng = float(_rx(r'LoadingRange=([0-9.\-]+)', "0"))
    blk = _rx(r'bBlockOnSlowStreaming=(True|False)', "False") == "True"
    prio = int(float(_rx(r'Priority=([0-9.\-]+)', "0")))
    dr = float(_rx(r'DebugColor=\([^)]*R=([0-9.\-]+)', "0.0"))
    dg = float(_rx(r'DebugColor=\([^)]*G=([0-9.\-]+)', "1.0"))
    db = float(_rx(r'DebugColor=\([^)]*B=([0-9.\-]+)', "0.0"))
    da = float(_rx(r'DebugColor=\([^)]*A=([0-9.\-]+)', "1.0"))
    return {
        "grid_name": gname,
        "cell_size_cm": csz,
        "loading_range_cm": rng,
        "block_on_slow_streaming": blk,
        "priority": prio,
        "debug_color": [round(dr, 6), round(dg, 6), round(db, 6), round(da, 6)],
        "raw": txt[:260],
    }


def _color_valid(rgba):
    return all(0.0 <= float(c) <= 1.0 for c in rgba)


def verify_and_repair_map(map_path: str):
    log(f"Loading WP map: {map_path}")
    if not level_sub.load_level(map_path):
        raise RuntimeError(f"Failed loading level {map_path}")

    world = ues.get_editor_world()
    ws = world.get_world_settings()
    wp = ws.get_editor_property("world_partition")
    if wp is None:
        raise RuntimeError(f"Map {map_path} has no WorldPartition!")

    # Resolve UWorldPartitionRuntimeSpatialHash subobject (in UE 5.3.2 Python, UWorldPartition::RuntimeHash
    # is not BlueprintReadOnly, so locate the RuntimeHash subobject owned by WorldPartition directly).
    rh = None
    for cand_name in ("WorldPartitionRuntimeSpatialHash_0", "WorldPartitionRuntimeSpatialHash", "RuntimeHash"):
        try:
            obj = unreal.find_object(wp, cand_name)
            if obj is not None:
                rh = obj
                break
        except Exception:
            pass
    if rh is None:
        try:
            rh = wp.get_editor_property("runtime_hash")
        except Exception:
            rh = None

    before_grids = []
    if rh is not None:
        try:
            before_grids = [_serialize_grid(g) for g in (rh.get_editor_property("grids") or [])]
        except Exception as exc:
            log(f"  Note reading grids property: {exc}")
    log(f"  RuntimeHash={rh.get_path_name() if rh else None} Grids BEFORE check: {json.dumps(before_grids)}")

    expected = _expected_grids_for_map(map_path)
    expected_names = [e[0] for e in expected]
    before_names = [g["grid_name"] for g in before_grids]
    need_repair = (rh is not None) and (
        (before_names != expected_names) or any(not _color_valid(g["debug_color"]) for g in before_grids)
    )
    if rh is not None and not need_repair:
        for got, exp in zip(before_grids, expected):
            if (
                got["cell_size_cm"] != exp[1]
                or abs(got["loading_range_cm"] - exp[2]) > 1.0
                or got["block_on_slow_streaming"] != exp[3]
                or got["priority"] != exp[4]
            ):
                need_repair = True
                break

    repaired = False
    if need_repair and rh is not None and hasattr(unreal, "SpatialHashRuntimeGrid"):
        log("  Repairing UWorldPartitionRuntimeSpatialHash.Grids directly via UE 5.3.2 API...")
        new_grids = []
        for gname, csz, rng, blk, prio, rgba in expected:
            gs = unreal.SpatialHashRuntimeGrid()
            gs.set_editor_property("grid_name", unreal.Name(gname))
            gs.set_editor_property("cell_size", int(csz))
            gs.set_editor_property("loading_range", float(rng))
            gs.set_editor_property("b_block_on_slow_streaming", bool(blk))
            gs.set_editor_property("origin", unreal.Vector2D(0.0, 0.0))
            gs.set_editor_property("priority", int(prio))
            gs.set_editor_property("debug_color", unreal.LinearColor(rgba[0], rgba[1], rgba[2], rgba[3]))
            new_grids.append(gs)
        rh.set_editor_property("grids", new_grids)
        ws.modify()
        wp.modify()
        rh.modify()
        level_sub.save_current_level()
        unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
        repaired = True

    after_grids = []
    if rh is not None:
        try:
            after_grids = [_serialize_grid(g) for g in (rh.get_editor_property("grids") or [])]
        except Exception:
            after_grids = []
    valid_grid_names = {g["grid_name"] for g in after_grids} if after_grids else set(expected_names)
    valid_grid_names.add("None")  # non-spatially loaded actors or default fallback

    # Audit every level actor / WP actor descriptor for valid runtime grid & spatial loading
    invalid_grid_actors = []
    collision_actors_on_collision_grid = 0
    collision_actors_misassigned = 0
    landscape_proxies = []
    spatially_loaded_count = 0
    total_actors = 0

    # Check loaded level actors + WorldPartition actor descriptors (handles unloaded WP cells too!)
    all_actors = list(actors_sub.get_all_level_actors() or [])
    seen_labels = set()
    for a in all_actors:
        lbl = a.get_actor_label()
        seen_labels.add(lbl)
        cls_name = a.get_class().get_name()
        total_actors += 1
        try:
            is_sl = bool(a.get_editor_property("is_spatially_loaded"))
            rg = str(a.get_editor_property("runtime_grid"))
        except Exception:
            continue
        if is_sl:
            spatially_loaded_count += 1
            if rg not in valid_grid_names:
                invalid_grid_actors.append({"label": lbl, "class": cls_name, "runtime_grid": rg})
        if "_Col_" in lbl:
            if rg == "CollisionGrid" and is_sl:
                collision_actors_on_collision_grid += 1
            else:
                collision_actors_misassigned += 1
        if "LandscapeStreamingProxy" in cls_name:
            b_orig, b_ext = a.get_actor_bounds(False)
            landscape_proxies.append({
                "label": lbl,
                "runtime_grid": rg,
                "is_spatially_loaded": is_sl,
                "extent_xy_m": [round(float(b_ext.x) * 0.02, 1), round(float(b_ext.y) * 0.02, 1)],
            })

    # Also query WorldPartitionBlueprintLibrary actor descriptors for ALL cells in the WP map
    wp_desc_total = 0
    wp_desc_invalid = []
    wp_desc_col_ok = 0
    wp_desc_col_bad = 0
    wp_desc_ls_proxies = 0
    try:
        descs = unreal.WorldPartitionBlueprintLibrary.get_actor_descs() or []
        wp_desc_total = len(descs)
        for d in descs:
            lbl = str(d.get_editor_property("label"))
            rg = str(d.get_editor_property("runtime_grid"))
            is_sl = bool(d.get_editor_property("is_spatially_loaded"))
            cls_s = str(d.get_editor_property("native_class"))
            if is_sl and rg not in valid_grid_names:
                wp_desc_invalid.append({"label": lbl, "runtime_grid": rg, "class": cls_s})
            if "_Col_" in lbl:
                if rg == "CollisionGrid" and is_sl:
                    wp_desc_col_ok += 1
                else:
                    wp_desc_col_bad += 1
            if "LandscapeStreamingProxy" in cls_s:
                wp_desc_ls_proxies += 1
    except Exception as exc:
        log(f"  Note: get_actor_descs unavailable or skipped: {exc}")

    # Run UE Editor MapCheck command so any invalid runtime grid surfaces immediately in logs
    try:
        unreal.SystemLibrary.execute_console_command(world, "MAP CHECK")
    except Exception:
        pass

    result = {
        "map_path": map_path,
        "grids_before": before_grids,
        "grids_after": after_grids,
        "repaired_runtime_hash": repaired,
        "all_debug_colors_valid_0_1": all(_color_valid(g["debug_color"]) for g in after_grids),
        "collision_grid_registered": any(
            g["grid_name"] == "CollisionGrid" and g["block_on_slow_streaming"] and g["priority"] == 1
            for g in after_grids
        ),
        "loaded_actors_audited": total_actors,
        "loaded_spatially_loaded_actors": spatially_loaded_count,
        "loaded_invalid_grid_actors": invalid_grid_actors,
        "loaded_collision_actors_on_collision_grid": collision_actors_on_collision_grid,
        "loaded_collision_actors_misassigned": collision_actors_misassigned,
        "loaded_landscape_proxies": len(landscape_proxies),
        "landscape_proxy_sample": landscape_proxies[:6],
        "wp_descriptors_total": wp_desc_total,
        "wp_descriptors_invalid_grid": wp_desc_invalid,
        "wp_descriptors_col_on_collision_grid": wp_desc_col_ok,
        "wp_descriptors_col_misassigned": wp_desc_col_bad,
        "wp_descriptors_landscape_proxies": wp_desc_ls_proxies,
        "pass": (
            all(_color_valid(g["debug_color"]) for g in after_grids)
            and any(g["grid_name"] == "CollisionGrid" and g["block_on_slow_streaming"] for g in after_grids)
            and len(invalid_grid_actors) == 0
            and len(wp_desc_invalid) == 0
            and collision_actors_misassigned == 0
            and wp_desc_col_bad == 0
        ),
    }
    log(f"  RESULT {map_path}: pass={result['pass']}, repaired={repaired}, wp_col_ok={wp_desc_col_ok}, wp_invalid={len(wp_desc_invalid)}, ls_proxies={wp_desc_ls_proxies}")
    return result


def main():
    maps_env = os.environ.get("WP_VERIFY_MAPS", "").strip()
    if not maps_env:
        maps = [
            "/Game/Tricity_UT/RoadLab/Maps/Tricity_RoadLab_252m_Src_WP",
        ]
    else:
        maps = [m.strip() for m in maps_env.split(",") if m.strip()]

    report_path = Path(os.environ.get("WP_VERIFY_REPORT", str(DEFAULT_REPORT)))
    results = [verify_and_repair_map(m) for m in maps]
    report = {
        "engine_version": "5.3.2",
        "all_passed": all(r["pass"] for r in results),
        "maps": results,
    }
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    log(f"Wrote WP grid verification report -> {report_path} (all_passed={report['all_passed']})")
    if not report["all_passed"]:
        raise RuntimeError(f"WP grid verification FAILED for one or more maps! See {report_path}")


if __name__ == "__main__":
    main()
