"""EXP-01: after World Partition conversion, put each site's Stage C (near detail) into its own RUNTIME data layer
(initial state Unloaded) and point the site's ATricitySectorAnchor at it. Run with -ExecutePythonScript on the WP map.
Actors were tagged EXP01Near_<SectorId> by build_exp01_v2_ue.py; they are non-spatial, so the editor has them loaded.
"""
import json
from pathlib import Path

import unreal

MAP = "/Game/Tricity_UT/GameplayLabs/EXP01/LV_EXP01_SectorStreaming"
DLDIR = "/Game/Tricity_UT/GameplayLabs/EXP01/DataLayers"
OUT = Path(r"D:\uegame\amityhorror\WorldCompiler\exp01\EXP01_DATALAYERS_REPORT.json")
eal = unreal.EditorAssetLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
dles = unreal.get_editor_subsystem(unreal.DataLayerEditorSubsystem)
at = unreal.AssetToolsHelpers.get_asset_tools()


def log(m):
    unreal.log("[EXP01DL] " + m)


def make_asset(name):
    path = "%s/%s" % (DLDIR, name)
    if eal.does_asset_exist(path):
        a = unreal.load_asset(path)
    else:
        fac = None
        for fn in ("DataLayerFactory", "DataLayerAssetFactory"):
            if hasattr(unreal, fn):
                fac = getattr(unreal, fn)(); break
        a = at.create_asset(name, DLDIR, unreal.DataLayerAsset, fac)
    a.set_editor_property("data_layer_type", unreal.DataLayerType.RUNTIME)
    eal.save_loaded_asset(a)
    return a


def main():
    if not les.load_level(MAP):
        raise RuntimeError("cannot load " + MAP)
    if not eal.does_directory_exist(DLDIR):
        eal.make_directory(DLDIR)
    actors = eas.get_all_level_actors()
    res = {}
    for an in [a for a in actors if isinstance(a, unreal.TricitySectorAnchor)]:
        sid = str(an.get_editor_property("sector_id"))
        asset = make_asset("DLA_%s_Near" % sid)
        inst = None
        for i in (dles.get_all_data_layers() if hasattr(dles, "get_all_data_layers") else []):
            try:
                if i.get_editor_property("data_layer_asset") == asset:
                    inst = i
            except Exception:
                pass
        if inst is None:
            params = unreal.DataLayerCreationParameters()
            params.set_editor_property("data_layer_asset", asset)
            inst = dles.create_data_layer_instance(params)
        if inst is None:
            raise RuntimeError("data layer instance not created for " + sid)
        try:
            inst.set_editor_property("initial_runtime_state", unreal.DataLayerRuntimeState.UNLOADED)
        except Exception as exc:
            log("initial_runtime_state not set (%s) - engine default is Unloaded" % exc)
        tag = unreal.Name("EXP01Near_" + sid)
        near = [a for a in actors if tag in list(a.get_editor_property("tags"))]
        ok = dles.add_actors_to_data_layer(near, inst)
        an.set_editor_property("near_data_layer", asset)
        res[sid] = {"data_layer": asset.get_path_name(), "instance": inst.get_name(), "near_actors": [a.get_actor_label() for a in near], "added": bool(ok)}
        log("%s: %d near actors -> %s (added=%s)" % (sid, len(near), asset.get_name(), ok))
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    OUT.write_text(json.dumps(res, indent=1), encoding="utf-8")
    log("DONE: %d sectors" % len(res))


main()
