"""Probe the UE 5.3 Python names used by the interior-extraction batches (no changes made)."""
import json
import unreal
out = {}
les = unreal.LevelEditorSubsystem
out["LevelEditorSubsystem"] = [m for m in dir(les) if "level" in m.lower()]
cls = getattr(unreal, "TricityBuildingInterior", None)
out["TricityBuildingInterior_class"] = bool(cls)
if cls:
    cdo = unreal.get_default_object(cls)
    props = {}
    for p in ("interior_level", "load_radius", "unload_radius", "focus_point"):
        try:
            props[p] = str(cdo.get_editor_property(p))
        except Exception as ex:
            props[p] = "ERR " + str(ex)[:80]
    out["TricityBuildingInterior_props"] = props
out["Actor_has_get_folder_path"] = hasattr(unreal.Actor, "get_folder_path")
out["EditorActorSubsystem"] = [m for m in dir(unreal.EditorActorSubsystem) if "actor" in m.lower()][:30]
json.dump(out, open("D:/uegame/amityhorror/Saved/TricityCaptures/OWS_Phase3A/batches/interior_api_probe.json", "w"), indent=1)
unreal.log("[PROBE] interior api done")
