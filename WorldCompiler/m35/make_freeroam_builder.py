"""Derive build_freeroam_ue.py (free-roam arcade map, every compiled chunk) from build_m35_playable_ue.py.
Differences: freeroam_selection.json, own map/mesh dir/report names, invisible boundary walls inset 20 m inside the landscape."""
from pathlib import Path
HERE = Path(__file__).parent
s = (HERE / "build_m35_playable_ue.py").read_text(encoding="utf-8")
def rep(a, b):
    global s
    assert a in s, a
    s = s.replace(a, b)
rep('"M35_WORLD_BUILD_REPORT.json"', '"FREEROAM_WORLD_BUILD_REPORT.json"')
rep('"m35_selection.json"', '"freeroam_selection.json"')
rep('"M35_LOD_REGISTRY.json"', '"FREEROAM_LOD_REGISTRY.json"')
rep('MESH_DIR = "/Game/Tricity_UT/Gameplay/M35/Meshes"', 'MESH_DIR = "/Game/Tricity_UT/Gameplay/FreeRoam/Meshes"')
rep('MAP_SRC = f"{MAP_DIR}/LV_Tricity_M35_Playable_Src"', 'MAP_SRC = f"{MAP_DIR}/LV_Tricity_FreeRoam_Arcade_Src"')
rep('unreal.log(f"[Corridor_M35] {msg}")', 'unreal.log(f"[Corridor_FreeRoam] {msg}")')
walls = '''    # Free-roam boundary: invisible BlockAll walls 20 m inside the landscape edge, 400 m tall (no driving off the world)
    tb = json.loads((CORR_DIR / "terrain" / "terrain_manifest.json").read_text(encoding="utf-8-sig"))["bounds_local_m"]
    x0, x1, y0, y1 = tb["x_min"] + 20.0, tb["x_max"] - 20.0, tb["y_min"] + 20.0, tb["y_max"] - 20.0
    for nm, cx, cy, sx, sy in (("N", (x0 + x1) / 2, y1, x1 - x0, 4.0), ("S", (x0 + x1) / 2, y0, x1 - x0, 4.0),
                               ("E", x1, (y0 + y1) / 2, 4.0, y1 - y0), ("W", x0, (y0 + y1) / 2, 4.0, y1 - y0)):
        if not cube_mesh:
            break
        w = eas.spawn_actor_from_object(cube_mesh, unreal.Vector(cx * M, -cy * M, 100.0 * M), unreal.Rotator())
        w.set_actor_scale3d(unreal.Vector(sx, sy, 400.0))
        w.set_actor_label("FreeRoam_BoundaryWall_" + nm)
        w.set_folder_path("FreeRoam/Boundary")
        w.set_editor_property("is_spatially_loaded", False)
        w.set_actor_hidden_in_game(True)
        w.static_mesh_component.set_collision_profile_name("BlockAll")

    # M35 GameMode:'''
rep('    # M35 GameMode:', walls)
(HERE / "build_freeroam_ue.py").write_text(s, encoding="utf-8", newline="\n")
print("build_freeroam_ue.py", len(s.splitlines()), "lines")
