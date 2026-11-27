"""Read-only asset inventory from the Unreal asset registry (no asset is loaded, modified or saved).

  UnrealEditor-Cmd.exe <project.uproject> -ExecutePythonScript="D:/uegame/amityhorror/WorldCompiler/asset_audit.py"
      -unattended -nosplash -nullrhi            (env TRICITY_AUDIT_OUT=<file.jsonl>, TRICITY_AUDIT_ROOT=/Game)

Writes one JSON object per asset: package, class, disk path, size, and the registry tags that
describe it (triangles, vertices, LODs, Nanite, collision, approximate size, texture dimensions,
format, material parent ...). Tags are what the engine itself records; absent tags are omitted.
"""
import json
import os

import unreal

OUT = os.environ.get("TRICITY_AUDIT_OUT", "asset_audit.jsonl")
ROOT = os.environ.get("TRICITY_AUDIT_ROOT", "/Game")

TAGS = {
    "StaticMesh": ["Triangles", "Vertices", "UVChannels", "Materials", "ApproxSize", "CollisionPrims", "LODs", "MinLOD",
                   "LODGroup", "SectionsWithCollision", "DefaultCollision", "CollisionComplexity", "NaniteEnabled",
                   "NaniteTriangles", "NaniteVertices", "HasNaniteData", "LightMapResolution"],
    "SkeletalMesh": ["Triangles", "Vertices", "LODs", "Bones", "MorphTargets", "PhysicsAsset", "Skeleton", "NaniteEnabled"],
    "Texture2D": ["Dimensions", "Format", "CompressionSettings", "LODGroup", "SRGB", "NeverStream", "VirtualTextureStreaming",
                  "HasAlphaChannel", "SourceCompression", "ResourceSize"],
    "TextureCube": ["Dimensions", "Format"],
    "MaterialInstanceConstant": ["Parent", "PhysMaterial"],
    "Material": ["BlendMode", "ShadingModel", "MaterialDomain", "TwoSided", "PhysMaterial"],
    "Blueprint": ["ParentClass", "NativeParentClass", "BlueprintType", "NumReplicatedProperties"],
    "World": ["LevelIsPartitioned", "WorldPartition"],
    "FoliageType_InstancedStaticMesh": ["Mesh"],
    "SoundWave": ["Duration", "SampleRate", "Channels"],
    "AnimSequence": ["Skeleton", "SequenceLength", "Number of Frames"],
}

ar = unreal.AssetRegistryHelpers.get_asset_registry()
ar.search_all_assets(True)
assets = ar.get_assets_by_path(ROOT, recursive=True, include_only_on_disk_assets=True)
content_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
n = 0
with open(OUT, "w", encoding="utf-8") as f:
    for a in assets:
        cls = str(a.asset_class_path.asset_name)
        pkg = str(a.package_name)
        rec = {"pkg": pkg, "name": str(a.asset_name), "class": cls}
        if pkg.startswith("/Game/"):
            rel = pkg[len("/Game/"):]
            for ext in (".uasset", ".umap"):
                p = os.path.join(content_dir, rel + ext)
                if os.path.exists(p):
                    rec["disk"] = p.replace("\\", "/")
                    rec["bytes"] = os.path.getsize(p)
                    break
        for t in TAGS.get(cls, []):
            v = a.get_tag_value(t)
            if v not in (None, "", "None"):
                rec[t] = str(v)
        f.write(json.dumps(rec) + "\n")
        n += 1
unreal.log("[TricityAudit] wrote {} assets under {} to {}".format(n, ROOT, OUT))
