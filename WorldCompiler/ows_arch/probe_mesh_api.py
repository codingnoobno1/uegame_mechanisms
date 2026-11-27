"""Dump the UE 5.3 Python methods we need (no guessing): StaticMeshEditorSubsystem, StaticMesh, GeometryScript static-mesh utils."""
import json
import unreal

out = {}
for name in ("StaticMeshEditorSubsystem", "StaticMesh", "GeometryScript_AssetUtils", "GeometryScriptLibrary_StaticMeshFunctions",
             "StaticMeshComponent", "EditorStaticMeshLibrary"):
    c = getattr(unreal, name, None)
    out[name] = sorted(m for m in dir(c) if not m.startswith("_")) if c else None
# find any class exposing a per-section material slot setter/getter
hits = []
for n in dir(unreal):
    c = getattr(unreal, n, None)
    if isinstance(c, type):
        for m in dir(c):
            if ("section" in m and ("material" in m or "number" in m or "num" in m)) or m in ("copy_mesh_to_static_mesh", "set_lod_count"):
                hits.append(n + "." + m)
out["section_material_methods"] = sorted(hits)
with open("D:/uegame/amityhorror/Saved/TricityCaptures/OWS_Phase3A/batches/mesh_api_probe.json", "w") as f:
    json.dump(out, f, indent=1)
unreal.log("[PROBE] done %d hits" % len(hits))
