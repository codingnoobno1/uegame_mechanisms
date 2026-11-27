"""M3.6 read-only material audit: what do the existing road materials sample, and how (UV vs world-aligned)?
Writes WorldCompiler/m36/M36_MATERIAL_AUDIT.json. Modifies nothing."""
import json
from pathlib import Path

import unreal

OUT = Path(r"D:\uegame\amityhorror\WorldCompiler\m36\M36_MATERIAL_AUDIT.json")
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
CANDS = [
    "/Game/Tricity_UT/Environment/Materials/M_TricitySurface_Weather",
    "/Game/Tricity_UT/Environment/Materials/MI_Env_Asphalt", "/Game/Tricity_UT/Environment/Materials/MI_Env_Kerb",
    "/Game/Tricity_UT/Environment/Materials/MI_Env_Pavement", "/Game/Tricity_UT/Environment/Materials/MI_Env_Footpath",
    "/Game/Tricity_UT/Environment/Materials/MI_Env_RoadMarking", "/Game/Tricity_UT/Environment/Materials/MI_Env_Soil",
    "/Game/Tricity_UT/Simulation/SukhnaLakeRealismAssets/Materials/MI_Realism_Kerb_BW",
    "/Game/Tricity_UT/MaterialLibrary_India/Masters/M_IN_Road", "/Game/Tricity_UT/MaterialLibrary_India/Masters/M_IN_RoadMarking",
]


def describe(path):
    a = unreal.load_asset(path)
    if a is None:
        return {"missing": True}
    d = {"class": a.get_class().get_name()}
    base = a
    if isinstance(a, unreal.MaterialInstance):
        d["parent"] = a.get_editor_property("parent").get_path_name() if a.get_editor_property("parent") else None
        d["scalars"] = {str(p.parameter_info.name): p.parameter_value for p in a.get_editor_property("scalar_parameter_values")}
        d["vectors"] = {str(p.parameter_info.name): [p.parameter_value.r, p.parameter_value.g, p.parameter_value.b] for p in a.get_editor_property("vector_parameter_values")}
        d["textures"] = {str(p.parameter_info.name): (p.parameter_value.get_path_name() if p.parameter_value else None) for p in a.get_editor_property("texture_parameter_values")}
        while isinstance(base, unreal.MaterialInstance):
            base = base.get_editor_property("parent")
    if isinstance(base, unreal.Material):
        d["base_material"] = base.get_path_name()
        d["scalar_params"] = [str(x) for x in mel.get_scalar_parameter_names(base)]
        d["texture_params"] = [str(x) for x in mel.get_texture_parameter_names(base)]
        d["vector_params"] = [str(x) for x in mel.get_vector_parameter_names(base)]
        d["used_textures"] = [t.get_path_name() for t in mel.get_used_textures(base)]
        d["num_expressions"] = mel.get_num_material_expressions(base)
        # world-aligned detection: export the material text and look for WorldPosition / TexCoord / WorldAligned functions
        try:
            txt = unreal.AssetExportTask()
        except Exception:
            txt = None
    return d


def main():
    res = {p: describe(p) for p in CANDS}
    # export the master graph as T3D to inspect coordinate sources
    master = unreal.load_asset(CANDS[0])
    t3d_path = str(OUT.with_name("M_TricitySurface_Weather.t3d"))
    try:
        task = unreal.AssetExportTask()
        task.set_editor_property("object", master)
        task.set_editor_property("filename", t3d_path)
        task.set_editor_property("automated", True)
        task.set_editor_property("prompt", False)
        task.set_editor_property("replace_identical", True)
        ok = unreal.Exporter.run_asset_export_task(task)
        res["_t3d_export"] = {"ok": bool(ok), "file": t3d_path}
    except Exception as exc:
        res["_t3d_export"] = {"ok": False, "error": str(exc)}
    OUT.write_text(json.dumps(res, indent=1, default=str), encoding="utf-8")
    unreal.log("[M36Audit] DONE")


main()
