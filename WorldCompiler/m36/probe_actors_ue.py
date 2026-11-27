"""M3.6 debug probe (read-only): which actors/meshes overlap a point in the pilot map."""
import json
import unreal
P = (4310.33, 6625.91)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level("/Game/Tricity_UT/Experiments/M36/LV_RoadFactoryV4_Pilot")
x, y = P[0] * 100, -P[1] * 100
out = []
for a in eas.get_all_level_actors():
    o, e = a.get_actor_bounds(False)
    if abs(o.x - x) <= e.x + 300 and abs(o.y - y) <= e.y + 300:
        comps = a.get_components_by_class(unreal.StaticMeshComponent)
        info = []
        for c in comps:
            sm = c.static_mesh
            if sm is None:
                continue
            mats = [m.get_name() if m else None for m in c.get_materials()]
            n = c.get_instance_count() if isinstance(c, unreal.InstancedStaticMeshComponent) else 1
            info.append([sm.get_name(), mats, n, c.is_visible()])
        out.append({"actor": a.get_actor_label(), "class": a.get_class().get_name(), "comps": info})
open(r"D:\uegame\amityhorror_build\M36\probe_actors.json", "w").write(json.dumps(out, indent=1))
unreal.log("[M36] DONE probe %d" % len(out))
