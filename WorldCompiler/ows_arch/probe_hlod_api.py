"""Probe-first (Phase 3A rule): list the UE 5.3.2 Python API needed for the V5 HLOD lab before writing the builder.
Run: UnrealEditor-Cmd <uproject> -ExecutePythonScript=<this> -unattended -nullrhi ; writes Saved/TricityCaptures/OWS_Phase3A/probe_hlod.json"""
import json
import os
import unreal

out = {}


def members(obj, needle=None):
    return sorted(n for n in dir(obj) if not n.startswith("_") and (needle is None or needle in n.lower()))


def props(cls):
    try:
        o = unreal.new_object(cls)
    except Exception as e:  # noqa: BLE001
        return "new_object failed: %s" % e
    r = {}
    for n in members(o):
        try:
            v = o.get_editor_property(n)
            r[n] = repr(v)[:160]
        except Exception:
            pass
    return r


out["LevelEditorSubsystem.new_level"] = (unreal.LevelEditorSubsystem.new_level.__doc__ or "")[:800]
out["LevelEditorSubsystem.new_level_from_template"] = (unreal.LevelEditorSubsystem.new_level_from_template.__doc__ or "")[:600]
for n in ("HLODLayer", "HLODLayerType", "WorldPartitionHLOD", "HLODBuilderMeshMergeSettings", "HLODBuilderMeshSimplifySettings",
          "HLODBuilderMeshApproximateSettings", "HLODBuilderInstancingSettings", "WorldPartition", "WorldPartitionBlueprintLibrary",
          "WorldPartitionRuntimeHashSet", "WorldPartitionRuntimeSpatialHash", "WorldPartitionEditorSubsystem", "DataLayerEditorSubsystem"):
    c = getattr(unreal, n, None)
    out["has_" + n] = c is not None
    if c is not None and n.startswith("HLODLayerType"):
        out["enum_" + n] = members(c)
    elif c is not None and n in ("WorldPartitionBlueprintLibrary", "WorldPartitionEditorSubsystem"):
        out["members_" + n] = members(c)
for cls in ("HLODLayer", "HLODBuilderMeshApproximateSettings", "HLODBuilderMeshMergeSettings", "HLODBuilderInstancingSettings"):
    c = getattr(unreal, cls, None)
    if c:
        out["props_" + cls] = props(c)
out["actor_hlod_members"] = members(unreal.StaticMeshActor, "hlod") + members(unreal.StaticMeshActor, "spatial")
try:
    a = unreal.new_object(unreal.StaticMeshActor)
    out["actor_has_hlod_layer_prop"] = repr(a.get_editor_property("hlod_layer"))
except Exception as e:  # noqa: BLE001
    out["actor_has_hlod_layer_prop"] = "ERR %s" % e
out["smc_members_hlod"] = members(unreal.StaticMeshComponent, "hlod") + members(unreal.StaticMeshComponent, "auto_lod")
eal = unreal.EditorAssetLibrary
for t in ("/Engine/Maps/Templates/OpenWorld", "/Engine/Maps/Templates/Template_Default", "/Engine/Maps/Templates/OpenWorld/OpenWorld",
          "/Engine/Maps/Templates/HLODs/HLODLayer_Instanced", "/Engine/Maps/Templates/HLODs/HLODLayer_Merged"):
    out["exists " + t] = eal.does_asset_exist(t)
out["hlod_template_assets"] = [str(p) for p in eal.list_assets("/Engine/Maps/Templates", recursive=True)][:60]
p = os.path.join(unreal.Paths.project_saved_dir(), "TricityCaptures", "OWS_Phase3A", "probe_hlod.json")
os.makedirs(os.path.dirname(p), exist_ok=True)
json.dump(out, open(p, "w"), indent=1)
print("PROBE_HLOD_DONE", p)
unreal.SystemLibrary.quit_editor()
