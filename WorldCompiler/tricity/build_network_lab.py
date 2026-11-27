"""
Tricity Phase 3E — E4 Isolated Multiplayer Sandbox Builder
Builds /Game/Tricity_UT/Simulation/Tricity_NetworkLab inside Unreal Editor Python.

Includes:
  - Flat collision-tested terrain ground (200m x 200m)
  - One 120m paved road with kerbs
  - One existing representative Chaos vehicle (/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn)
  - Two PlayerStart spawn points
  - One representative Mohali-scale building + interaction target
  - Four authoritative ATricityWorldPickup items (Medkit, 9mm Ammo, Water Bottle, Repair Kit)
  - Golden-hour Chandigarh lighting (DirectionalLight, SkyAtmosphere, SkyLight)
  - WorldSettings DefaultGameMode = /Script/TricityNetwork.TricityMultiplayerGameMode
"""
import unreal

MAP_PATH = "/Game/Tricity_UT/Simulation/Tricity_NetworkLab"

def find_mesh(path):
    return unreal.EditorAssetLibrary.load_asset(path)

def set_actor_color_tint(actor, color_rgba):
    # Safe optional visual tint via BasicShapeMaterial MID if available
    pass

def build_network_lab():
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        unreal.EditorAssetLibrary.delete_asset(MAP_PATH)

    ok = level_sub.new_level(MAP_PATH)
    if not ok:
        raise RuntimeError(f"Failed to create new level {MAP_PATH}")

    # Configure WorldSettings -> ATricityMultiplayerGameMode
    world = unreal.EditorLevelLibrary.get_editor_world()
    ws = world.get_world_settings()
    gm_cls = unreal.load_class(None, "/Script/TricityNetwork.TricityMultiplayerGameMode")
    if gm_cls:
        ws.set_editor_property("default_game_mode", gm_cls)
        unreal.log(f"[NetworkLab] Set DefaultGameMode = {gm_cls.get_name()}")
    else:
        raise RuntimeError("TricityMultiplayerGameMode class not found! Compile TricityNetwork first.")

    cube_mesh = find_mesh("/Engine/BasicShapes/Cube.Cube")
    cyl_mesh = find_mesh("/Engine/BasicShapes/Cylinder.Cylinder")

    def spawn_box(label, loc, scale, rot=(0.0, 0.0, 0.0)):
        a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*loc), unreal.Rotator(*rot))
        a.set_actor_label(label)
        smc = a.static_mesh_component
        smc.set_static_mesh(cube_mesh)
        smc.set_mobility(unreal.ComponentMobility.STATIC)
        a.set_actor_scale3d(unreal.Vector(*scale))
        return a

    # 1. Flat collision-tested terrain ground slab (200m x 200m, top surface exactly at Z = 0 cm)
    spawn_box("NL_Ground_Terrain_200m", (0.0, 0.0, -50.0), (200.0, 200.0, 1.0))

    # 2. Short 120m paved road strip + kerbs (top surface Z = 2 cm for clean tire rolling)
    spawn_box("NL_Road_Asphalt_120m", (2000.0, 0.0, -48.0), (120.0, 10.0, 1.0))
    spawn_box("NL_Road_Kerb_North", (2000.0, -530.0, -40.0), (120.0, 0.4, 1.0))
    spawn_box("NL_Road_Kerb_South", (2000.0, 530.0, -40.0), (120.0, 0.4, 1.0))

    # 3. Representative Sector 82A 3-story building + roof parapet + interaction target pillar
    spawn_box("NL_Building_PG_Block", (-1600.0, -1400.0, 450.0), (14.0, 10.0, 9.0))
    spawn_box("NL_Building_PG_Parapet", (-1600.0, -1400.0, 930.0), (14.4, 10.4, 0.6))
    spawn_box("NL_Target_RangePillar", (1200.0, -900.0, 100.0), (0.8, 0.8, 2.0))

    # 4. Two Character Spawn Points facing the road & car
    ps1 = actor_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-300.0, -250.0, 110.0), unreal.Rotator(0.0, 0.0, 0.0))
    ps1.set_actor_label("PlayerStart_Host_01")
    ps2 = actor_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-300.0, 250.0, 110.0), unreal.Rotator(0.0, 0.0, 0.0))
    ps2.set_actor_label("PlayerStart_Client_02")

    # 5. Existing Representative Chaos Vehicle (/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn)
    car_cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn")
    if not car_cls:
        car_cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/VehicleTemplate/Blueprints/VehicleAdvPawn")
    if car_cls:
        car = actor_sub.spawn_actor_from_class(car_cls, unreal.Vector(420.0, 0.0, 35.0), unreal.Rotator(0.0, 0.0, 0.0))
        car.set_actor_label("NL_SportsCar_01")
        unreal.log(f"[NetworkLab] Spawned Chaos Vehicle: {car_cls.get_name()}")
    else:
        unreal.log_warning("[NetworkLab] SportsCar_Pawn blueprint not found!")

    # 6. Four Authoritative Inventory World Pickups
    pickup_cls = unreal.load_class(None, "/Script/TricityInventory.TricityWorldPickup")
    if pickup_cls:
        pickups = [
            ("NL_Pickup_Medkit",       (-80.0, -180.0, 45.0), "item.medical.first_aid",   2, "Medkit"),
            ("NL_Pickup_Ammo9mm",      (-80.0,  180.0, 45.0), "item.ammo.9mm_abstract",  24, "9mm Ammo"),
            ("NL_Pickup_WaterBottle",  (120.0, -240.0, 45.0), "item.drink.water_bottle",  3, "Water Bottle"),
            ("NL_Pickup_RepairKit",    (120.0,  240.0, 45.0), "item.vehicle.repair_kit",  1, "Repair Kit"),
        ]
        for lbl, loc, iid, qty, dname in pickups:
            p = actor_sub.spawn_actor_from_class(pickup_cls, unreal.Vector(*loc), unreal.Rotator(0.0, 0.0, 0.0))
            p.set_actor_label(lbl)
            p.set_editor_property("ItemId", iid)
            p.set_editor_property("Quantity", qty)
            p.set_editor_property("DisplayLabel", dname)
        unreal.log(f"[NetworkLab] Spawned {len(pickups)} ATricityWorldPickup actors.")

    # 7. Golden-Hour Lighting Setup
    sun = actor_sub.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0.0, 0.0, 1000.0), unreal.Rotator(-24.0, -45.0, 0.0))
    sun.set_actor_label("NL_Sun_GoldenHour")
    sun.light_component.set_intensity(8.0)
    sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)

    sky_atmo = actor_sub.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
    sky_atmo.set_actor_label("NL_SkyAtmosphere")

    sky_light = actor_sub.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0.0, 0.0, 500.0), unreal.Rotator(0.0, 0.0, 0.0))
    sky_light.set_actor_label("NL_SkyLight")
    sky_light.light_component.set_editor_property("real_time_capture", True)
    sky_light.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)

    fog = actor_sub.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
    fog.set_actor_label("NL_HeightFog")

    saved = level_sub.save_current_level()
    unreal.log(f"[NetworkLab] Saved {MAP_PATH} -> {saved}")
    if not saved:
        raise RuntimeError(f"Failed to save {MAP_PATH}")

if __name__ == "__main__":
    build_network_lab()
