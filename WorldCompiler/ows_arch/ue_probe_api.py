"""Read-only UE 5.3 API probe for Phase 3A (creates/saves nothing)."""
import json
import os
import unreal

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "design", "OpenWorldStreaming", "phase3a", "ue_api_probe.json")
R = {}


def doc(obj, n=1200):
    try:
        return (obj.__doc__ or "")[:n]
    except Exception as ex:
        return "ERR %s" % ex


R["engine"] = unreal.SystemLibrary.get_engine_version()
R["new_level_doc"] = doc(unreal.LevelEditorSubsystem.new_level, 800)
R["new_level_from_template_doc"] = doc(unreal.LevelEditorSubsystem.new_level_from_template, 600)
for cls in ("WorldPartitionRuntimeSpatialHash", "SpatialHashRuntimeGrid", "HLODLayer", "WorldPartition", "WorldSettings",
            "HLODBuilderInstancingSettings", "HLODBuilderMeshSimplifySettings", "HLODBuilderMeshMergeSettings", "HLODBuilderMeshApproximateSettings",
            "WorldPartitionBlueprintLibrary", "WorldPartitionEditorLoaderAdapter", "DataLayerAsset", "Material"):
    c = getattr(unreal, cls, None)
    R["has_" + cls] = c is not None
    if c is not None:
        d = doc(c, 4000)
        R["doc_" + cls] = d
props = {}
m = unreal.Material()
for p in ("used_with_instanced_static_meshes", "used_with_static_lighting", "two_sided", "used_with_nanite"):
    try:
        props[p] = m.get_editor_property(p)
    except Exception as ex:
        props[p] = "ERR %s" % ex
R["material_props"] = props
# construction / prop asset bounds (no stretching later)
assets = ["/Game/Scene_RoadsideConstruction/Meshes"]
found = {}
for root in ("/Game/Scene_RoadsideConstruction", "/Game/Megascans/3D_Assets/Concrete_Debris_vlsqei0"):
    for path in unreal.EditorAssetLibrary.list_assets(root, recursive=True, include_folder=False):
        if "/SM_" not in path and "Concrete_Debris" not in path:
            continue
        a = unreal.load_asset(path)
        if isinstance(a, unreal.StaticMesh):
            b = a.get_bounding_box()
            found[path.split(".")[0]] = [round(b.max.x - b.min.x, 1), round(b.max.y - b.min.y, 1), round(b.max.z - b.min.z, 1)]
R["prop_bounds_cm"] = found
# existing environment / road MIs we will reference (read-only)
for p in ("/Game/Tricity_UT/Environment/Materials/MI_Env_Soil", "/Game/Tricity_UT/Environment/Materials/MI_Env_Grass",
          "/Game/Tricity_UT/Shared/Materials/MI_Road_Asphalt", "/Game/Tricity_UT/Shared/Materials/MI_Road_Marking",
          "/Game/Tricity_UT/Shared/Materials/MI_Road_Kerb", "/Game/Tricity_UT/Shared/Materials/MI_Road_Pavement",
          "/Game/Tricity_UT/Shared/Materials/MI_Road_Footpath", "/Game/Tricity_UT/Simulation/BP_TricityLabGameMode",
          "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_Concrete_Pavement_wlrvaf3_2K_D",
          "/Game/Megascans/Surfaces/Concrete_Pavement_wlrvaf3/T_Concrete_Pavement_wlrvaf3_2K_N",
          "/Game/ModularBuildingSet/textures/brick_wall_tiling_c_red", "/Game/ModularBuildingSet/textures/brick_wall_tiling_n",
          "/Game/Megascans/Surfaces/Dry_Sand_xflsfcd/T_Dry_Sand_xflsfcd_2K_D"):
    R["exists:" + p] = unreal.EditorAssetLibrary.does_asset_exist(p)
json.dump(R, open(OUT, "w"), indent=1)
unreal.log("[OWSProbe] wrote " + OUT)
