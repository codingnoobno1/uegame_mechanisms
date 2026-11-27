# Read-only: lists sky / atmosphere / lighting actors of the vehicle lab map and engine sky assets.
import unreal, os, json

MAP = "/Game/Tricity_UT/Simulation/Tricity_VehicleLab"
OUT = os.path.join(unreal.Paths.project_saved_dir(), "TricityCaptures", "Android", "mobile_sky_inspect.json")
res = {"map": MAP, "actors": [], "engine_assets": {}}
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
keys = ("Sky", "Atmosphere", "Fog", "Cloud", "Light", "Sun", "PostProcess")
for a in actors:
    cls = a.get_class().get_name()
    if any(k.lower() in cls.lower() or k.lower() in a.get_actor_label().lower() for k in keys):
        e = {"label": a.get_actor_label(), "class": cls, "level": a.get_outer().get_path_name(),
             "loc": [round(v, 1) for v in (a.get_actor_location().x, a.get_actor_location().y, a.get_actor_location().z)],
             "scale": [round(v, 2) for v in (a.get_actor_scale3d().x, a.get_actor_scale3d().y, a.get_actor_scale3d().z)]}
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            sm = c.get_editor_property("static_mesh")
            e.setdefault("meshes", []).append({"mesh": sm.get_path_name() if sm else None,
                                               "mats": [m.get_path_name() if m else None for m in c.get_materials()]})
        res["actors"].append(e)
res["actor_count"] = len(actors)
for p in ("/Engine/EngineSky/SM_SkySphere", "/Engine/EngineMeshes/Sphere", "/Engine/BasicShapes/Sphere",
          "/Engine/EngineSky/M_Sky_Panning_Clouds2", "/Engine/EngineSky/BP_Sky_Sphere"):
    a = unreal.load_asset(p)
    if a and isinstance(a, unreal.StaticMesh):
        b = a.get_bounds()
        res["engine_assets"][p] = {"type": "StaticMesh", "radius_cm": round(b.sphere_radius, 1)}
    else:
        res["engine_assets"][p] = a.get_class().get_name() if a else None
os.makedirs(os.path.dirname(OUT), exist_ok=True)
json.dump(res, open(OUT, "w"), indent=1)
print("wrote", OUT)
