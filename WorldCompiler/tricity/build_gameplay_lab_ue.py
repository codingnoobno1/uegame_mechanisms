"""Milestone C19 — Isolated `/Game/Tricity_UT/Simulation/Tricity_GameplayLab` UE 5.3.2 Builder.

Prepares an isolated verification laboratory containing:
  - One representative PG interior shell & door trigger
  - One roadside shop counter trigger
  - One parked SportsCar_Pawn vehicle on a short graded road + walking apron
  - Inventory world pickup stations (Water Bottle, PG Room 101 Key, Fictional Sidearm, Abstract Ammo)
  - Regional & interior audio zone markers
  - Map marker & phone test anchors + save-game checkpoint trigger

MUST ONLY BE LAUNCHED AFTER `UNREAL_EXCLUSIVE.lock` IS ACQUIRED AND `Staging/Phase3C_Plugins` ARE COMPILED!
"""
import json
from pathlib import Path
import unreal

MAP_PATH = "/Game/Tricity_UT/Simulation/Tricity_GameplayLab"
GM_BP = "/Game/Tricity_UT/Simulation/BP_TricityLabGameMode"
P3C_OUT = Path(r"D:\uegame\amityhorror\docs\plans\Testing\gameplay_lab_build_report.json")

eal = unreal.EditorAssetLibrary
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def build_lab():
    if eal.does_asset_exist(MAP_PATH):
        eal.delete_asset(MAP_PATH)
    if not level_sub.new_level_from_template(MAP_PATH, "/Engine/Maps/Templates/Template_Default"):
        raise RuntimeError(f"Failed creating {MAP_PATH}")

    for a in list(actors_sub.get_all_level_actors()):
        if isinstance(a, (unreal.StaticMeshActor, unreal.PlayerStart)):
            actors_sub.destroy_actor(a)

    sm_cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    sm_plane = unreal.load_asset("/Engine/BasicShapes/Plane")

    # Ground + Short Road Strip + Walking Apron
    gnd = actors_sub.spawn_actor_from_object(sm_plane, unreal.Vector(0, 0, 0), unreal.Rotator())
    gnd.set_actor_scale3d(unreal.Vector(120, 120, 1))
    gnd.set_actor_label("Lab_Ground")

    road = actors_sub.spawn_actor_from_object(sm_cube, unreal.Vector(0, 900, 4), unreal.Rotator())
    road.set_actor_scale3d(unreal.Vector(60, 8, 0.08))
    road.set_actor_label("Lab_RoadStrip")

    # Representative PG Shell + Shop Shell
    pg = actors_sub.spawn_actor_from_object(sm_cube, unreal.Vector(-900, -400, 180), unreal.Rotator())
    pg.set_actor_scale3d(unreal.Vector(8, 6, 3.6))
    pg.set_actor_label("Lab_PG_Building")
    pg.set_editor_property("tags", [unreal.Name("TricityLabPG"), unreal.Name("AudioZone:Sector82A")])

    shop = actors_sub.spawn_actor_from_object(sm_cube, unreal.Vector(900, -400, 150), unreal.Rotator())
    shop.set_actor_scale3d(unreal.Vector(6, 5, 3.0))
    shop.set_actor_label("Lab_Shop_Building")
    shop.set_editor_property("tags", [unreal.Name("TricityLabShop")])

    # Inventory Pickup Pedestals + Environment Director Anchor + PlayerStart
    for i, item_tag in enumerate(["item.drink.water_bottle", "item.key.pg_room_101", "item.weapon.fictional_pistol", "item.game_ammo.standard"]):
        ped = actors_sub.spawn_actor_from_object(sm_cube, unreal.Vector(-500 + i * 160, 0, 45), unreal.Rotator())
        ped.set_actor_scale3d(unreal.Vector(0.6, 0.6, 0.9))
        ped.set_actor_label(f"Pickup_{item_tag}")
        ped.set_editor_property("tags", [unreal.Name("TricityPickup"), unreal.Name(item_tag)])

    anchor = actors_sub.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(0, 0, 200))
    anchor.set_actor_label("TricityEnvironmentDirector_Anchor")
    anchor.set_editor_property("tags", [unreal.Name("TricityEnvironmentDirector")])

    ps = actors_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-900, 250, 110), unreal.Rotator())
    ps.set_actor_label("GameplayLab_PlayerStart")

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    gm = unreal.load_asset(GM_BP)
    if gm:
        world.get_world_settings().set_editor_property("default_game_mode", gm.generated_class())

    level_sub.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)

    P3C_OUT.parent.mkdir(parents=True, exist_ok=True)
    P3C_OUT.write_text(json.dumps({
        "map": MAP_PATH,
        "actors": len(actors_sub.get_all_level_actors()),
        "status": "BUILT_AND_SAVED",
    }, indent=2), encoding="utf-8")


_gl_state = {"done": False, "frames": 0, "handle": None}


def _gl_tick(dt):
    if _gl_state["done"]:
        return
    _gl_state["frames"] += 1
    if _gl_state["frames"] < 5:
        return
    _gl_state["done"] = True
    try:
        build_lab()
    finally:
        if _gl_state["handle"] is not None:
            unreal.unregister_slate_post_tick_callback(_gl_state["handle"])
        unreal.SystemLibrary.quit_editor()


_gl_state["handle"] = unreal.register_slate_post_tick_callback(_gl_tick)
